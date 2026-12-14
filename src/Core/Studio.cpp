#include "Studio.h"
#include "../Controllers/Push2Controller.h"
#include "../Controllers/DDJ400Controller.h"
#include "../Engine/MacAudioDevices.h"
#include "../Live/LiveSet.h"
#include "PluginScan.h"

namespace pushdj
{
    //==============================================================================
    // Fenêtre d'éditeur de plugin (comme les fenêtres flottantes de FL Studio)
    class PluginWindow : public juce::DocumentWindow
    {
    public:
        PluginWindow (const juce::String& title, juce::AudioProcessor& p, std::function<void (PluginWindow*)> onClose)
            : juce::DocumentWindow (title, juce::Colour (0xff2b3036), juce::DocumentWindow::closeButton),
              processor (p), closeFn (std::move (onClose))
        {
            setUsingNativeTitleBar (true);
            juce::AudioProcessorEditor* ed = p.hasEditor() ? p.createEditorIfNeeded() : nullptr;
            if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor (p);
            if (auto* g = dynamic_cast<juce::GenericAudioProcessorEditor*> (ed)) g->setSize (420, std::min (700, 60 + p.getParameters().size() * 40));
            setContentOwned (ed, true);
            setResizable (ed->isResizable(), false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        ~PluginWindow() override { clearContentComponent(); }
        void closeButtonPressed() override { if (closeFn) closeFn (this); }
        juce::AudioProcessor& processor;
    private:
        std::function<void (PluginWindow*)> closeFn;
    };

    //==============================================================================
    // Horloge MIDI de sortie : 24 impulsions par temps, calées sur l'horloge maître (DAW + deck master)
    class MidiClockSender : public juce::Thread
    {
    public:
        MidiClockSender (AudioEngine& e, std::atomic<bool>& enabled) : juce::Thread ("MIDI clock"), engine (e), on (enabled)
        {
            startThread (juce::Thread::Priority::highest);
        }
        ~MidiClockSender() override { stopThread (2000); }

        void requestStart() { startPending = true; }
        void requestStop() { stopPending = true; }
        bool isRunning() const { return running.load(); }
        juce::StringArray outputNames() const { const juce::ScopedLock sl (lock); return names; }

        // sorties : tout appareil reconnu (OP-1, OP-Z, OP-XY...) + celles choisies dans les réglages
        juce::StringArray extraTargets;

        void run() override
        {
            double lastTick = -1;
            int scan = 0;
            while (! threadShouldExit())
            {
                if (scan-- <= 0) { refreshOutputs(); scan = 2000; }
                double beats, bpm, ms;
                engine.getClockSnapshot (beats, bpm, ms);
                const double now = juce::Time::getMillisecondCounterHiRes();
                const double cur = beats + std::max (0.0, std::min (100.0, now - ms)) / 60000.0 * bpm;
                const double tick = std::floor (cur * 24.0);
                if (lastTick < 0 || tick < lastTick - 48 || tick > lastTick + 96) lastTick = tick - 1;
                if (stopPending.exchange (false)) { send (juce::MidiMessage::midiStop()); running = false; }
                if (startPending.load() && ! running.load())
                {
                    if (startAt < 0) startAt = std::ceil (cur / 4.0 - 1e-6) * 4.0 * 24.0;   // prochaine mesure
                }
                while (lastTick < tick)
                {
                    lastTick += 1;
                    if (startPending.load() && startAt >= 0 && lastTick >= startAt)
                    {
                        startPending = false; startAt = -1;
                        if (on.load()) send (juce::MidiMessage::midiStart());
                        running = true;
                    }
                    if (on.load()) send (juce::MidiMessage::midiClock());
                }
                wait (1);
            }
        }

    private:
        AudioEngine& engine;
        std::atomic<bool>& on;
        std::atomic<bool> startPending { false }, stopPending { false }, running { false };
        double startAt = -1;
        juce::CriticalSection lock;
        std::vector<std::unique_ptr<juce::MidiOutput>> outs;
        juce::StringArray names;

        void send (const juce::MidiMessage& m)
        {
            const juce::ScopedLock sl (lock);
            for (auto& o : outs) o->sendMessageNow (m);
        }

        void refreshOutputs()
        {
            juce::StringArray want;
            for (auto& d : juce::MidiOutput::getAvailableDevices())
            {
                const auto n = d.name;
                if (n.containsIgnoreCase ("Push") || n.containsIgnoreCase ("DDJ")) continue;
                if (n.containsIgnoreCase ("OP-1") || n.containsIgnoreCase ("OP-Z") || n.containsIgnoreCase ("OP-XY")
                    || n.containsIgnoreCase ("OP1") || extraTargets.contains (n))
                    want.add (d.identifier + "|" + n);
            }
            const juce::ScopedLock sl (lock);
            juce::StringArray have;
            for (auto& o : outs) have.add (o->getIdentifier() + "|" + o->getName());
            if (have == want) return;
            outs.clear(); names.clear();
            for (auto& w : want)
                if (auto o = juce::MidiOutput::openDevice (w.upToFirstOccurrenceOf ("|", false, false)))
                {
                    names.add (o->getName());
                    outs.push_back (std::move (o));
                }
        }
    };

    static bool isTestInstance();

    //==============================================================================
    Studio::Studio()
    {
        formats.registerBasicFormats();
        pluginFormats.addDefaultFormats();

        juce::PropertiesFile::Options opts;
        opts.applicationName = "PushDJ";
        opts.folderName = "PushDJ";
        opts.filenameSuffix = ".settings";
        opts.osxLibrarySubFolder = "Application Support";
        // PUSHDJ_SETTINGS_FILE : autre fichier de réglages (captures d'écran, tests sur des réglages vierges)
        if (const auto f = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_SETTINGS_FILE", {}); f.isNotEmpty())
            settings = std::make_unique<juce::PropertiesFile> (juce::File (f), opts);
        else
            settings = std::make_unique<juce::PropertiesFile> (opts);

        // langue de l'interface : réglage "language" (fr / en), sinon celle de macOS ; les tests restent en français
        {
            const auto sys = juce::SystemStats::getUserLanguage().toLowerCase();
            const auto want = settings->getValue ("language", sys.startsWith ("fr") ? "fr" : "en");
            setLanguage (isTestInstance() || want == "fr" ? Language::French : Language::English);
            if (const auto env = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LANG", {}); env.isNotEmpty())   // forcée (captures d'écran en anglais)
                setLanguage (env.startsWithIgnoreCase ("fr") ? Language::French : Language::English);
        }

        if (auto xml = settings->getXmlValue ("pluginList")) knownPlugins.recreateFromXml (*xml);
        knownPlugins.setCustomScanner (std::make_unique<OutOfProcessPluginScanner>());   // un plugin qui plante au scan ne ferme plus PushDJ

        library = std::make_unique<Library> (formats);
        const juce::File djFolder (settings->getValue ("djFolder",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory).getFullPathName()));
        if (library->collectionSize() == 0 && djFolder.isDirectory()) library->setFolder (djFolder);
        lastSampleDir = juce::File (settings->getValue ("sampleDir",
            juce::File::getSpecialLocation (juce::File::userMusicDirectory).getFullPathName()));

        auto savedAudio = settings->getXmlValue ("audioDevice");
        deviceManager.initialise (2, 4, savedAudio.get(), true);
        avoidBluetoothMic();
        engine.inputLatencyMs = (float) settings->getDoubleValue ("inputLatencyMs", 0.0);
        deviceManager.addAudioCallback (&engine);

        engine.cueOutPair = settings->getIntValue ("cueOutPair", 1);
        engine.mainOutPair = settings->getIntValue ("mainOutPair", 0);

        if (auto pm = settings->getXmlValue ("push2DJMap")) push2Map.fromXml (pm.get());
        autoHotCues = settings->getBoolValue ("autoHotCues", true);
        padThreshold = juce::jlimit (1, 127, settings->getIntValue ("padThreshold", 70));
        autoDJRouting = settings->getBoolValue ("autoDJRouting", true);
        routedPair = settings->getValue ("djRoutedPair");
        speakersUid = settings->getValue ("djSpeakersUid");
        headphonesUid = settings->getValue ("djHeadphonesUid");
        engine.cueDelayMs = (float) settings->getDoubleValue ("cueDelayMs", 0.0);
        dj.autoGainOn = settings->getBoolValue ("autoGain", true);
        autoDDJAudio = settings->getBoolValue ("autoDDJAudio", true);
        waveColourMode = settings->getIntValue ("waveColourMode", 0);
        for (auto& l : juce::StringArray::fromLines (settings->getValue ("upNext")))
            if (juce::File::isAbsolutePath (l) && juce::File (l).existsAsFile()) upNext.add (juce::File (l));

        newProject (true);

        push = std::make_unique<Push2Controller> (*this);
        ddj = std::make_unique<DDJ400Controller> (*this);
        ddj->invertTempo = settings->getBoolValue ("ddjInvertTempo", false);
        scanMidiDevices();
        midiClock = std::make_unique<MidiClockSender> (engine, midiClockOn);
        midiClockOn = settings->getBoolValue ("midiClockOn", true);
        midiClock->extraTargets = juce::StringArray::fromLines (settings->getValue ("midiClockOutputs"));
        liveSet = std::make_unique<LiveSet> (*this);
        startTimerHz (30);
    }

    Studio::~Studio()
    {
        stopTimer();
        if (live != nullptr) live->release();
        if (! isTestInstance())
            if (auto xml = deviceManager.createStateXml()) settings->setValue ("audioDevice", xml.get());
        if (library->getFolder() != juce::File()) settings->setValue ("djFolder", library->getFolder().getFullPathName());
        settings->setValue ("autoHotCues", autoHotCues);
        settings->setValue ("padThreshold", padThreshold.load());
        settings->setValue ("autoDJRouting", autoDJRouting);
        settings->setValue ("cueDelayMs", (double) engine.cueDelayMs.load());
        settings->setValue ("autoGain", dj.autoGainOn.load());
        {
            juce::StringArray l;
            for (auto& f : upNext) l.add (f.getFullPathName());
            settings->setValue ("upNext", l.joinIntoString ("\n"));
        }
        if (engine.isMixRecording()) toggleMixRecording();
        settings->setValue ("sampleDir", lastSampleDir.getFullPathName());
        settings->setValue ("cueOutPair", engine.cueOutPair.load());
        settings->setValue ("mainOutPair", engine.mainOutPair.load());
        settings->setValue ("autoDDJAudio", autoDDJAudio);
        settings->setValue ("waveColourMode", waveColourMode);
        saveDeckCues (0); saveDeckCues (1); saveDeckCues (DJEngine::prepDeck);
        savePluginList();
        settings->saveIfNeeded();

        settings->setValue ("midiClockOn", midiClockOn.load());
        settings->setValue ("inputLatencyMs", (double) engine.inputLatencyMs.load());
        if (midiClock != nullptr) settings->setValue ("midiClockOutputs", midiClock->extraTargets.joinIntoString ("\n"));
        midiClock.reset();
        push.reset();
        ddj.reset();
        for (auto& in : midiInputs) in->stop();
        midiInputs.clear();
        deviceManager.removeAudioCallback (&engine);
        deviceManager.closeAudioDevice();
        editorWindows.clear();
        loaderPool.removeAllJobs (true, 5000);
        dj.deckA.setTrack (nullptr);
        dj.deckB.setTrack (nullptr);
        const juce::ScopedLock sl (project.lock);
        project.channels.clear();
        project.inserts.clear();
    }

    juce::File Studio::projectsDir() const
    {
        auto d = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("PushDJ Projects");
        d.createDirectory();
        return d;
    }

    //==============================================================================
    // CANAUX
    //==============================================================================
    Channel& Studio::addChannel (const juce::String& name, ChannelKind kind, std::unique_ptr<juce::AudioProcessor> proc,
                                 const juce::String& builtinId, const juce::PluginDescription* desc, int forcedId)
    {
        auto c = std::make_unique<Channel>();
        c->id = forcedId >= 0 ? forcedId : project.newId();
        if (forcedId >= project.nextId) project.nextId = forcedId + 1;
        c->name = name;
        c->kind = kind;
        c->colour = channelPalette ((int) project.channels.size());
        c->builtinId = builtinId;
        if (desc != nullptr) c->pluginDesc = std::make_unique<juce::PluginDescription> (*desc);
        c->insert = project.firstFreeInsert();
        if (auto* s = dynamic_cast<SamplerProcessor*> (proc.get()))
            s->sampleResolver = [this] (const juce::String& r) { return resolveSample (r); };
        c->processor = std::move (proc);
        if (c->processor != nullptr) engine.prepareProcessor (*c->processor);
        engine.prepareChannelBuffers (*c);
        if (c->insert > 0) project.inserts[(size_t) c->insert]->name = name;

        Channel* raw = c.get();
        {
            const juce::ScopedLock sl (project.lock);
            project.channels.push_back (std::move (c));
        }
        project.dirty = true;
        return *raw;
    }

    Channel* Studio::addSamplerChannel (SampleData::Ptr s, const juce::String& name)
    {
        auto proc = std::make_unique<SamplerProcessor>();
        proc->setSample (s);
        auto& c = addChannel (name.isNotEmpty() ? name : (s != nullptr ? s->name : juce::String ("Sampler")),
                              ChannelKind::Sampler, std::move (proc), "pushdj.sampler");
        selectChannel ((int) project.channels.size() - 1);
        return &c;
    }

    void Studio::addSynthChannel()
    {
        addChannel ("PushDJ Synth", ChannelKind::Synth, createBuiltin ("pushdj.synth"), "pushdj.synth");
        selectChannel ((int) project.channels.size() - 1);
    }

    void Studio::createProcessorAsync (const LoadableItem& item, std::function<void (std::unique_ptr<juce::AudioProcessor>, juce::String)> done)
    {
        if (item.kind == LoadableItem::BuiltinInstrument || item.kind == LoadableItem::BuiltinEffect)
        {
            done (createBuiltin (item.id), {});
            return;
        }
        status (L ("Chargement de ", "Loading ") + item.desc.name + "...");
        pluginFormats.createPluginInstanceAsync (item.desc, engine.getSampleRate(), engine.getBlockSize(),
            [done] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
            {
                done (std::unique_ptr<juce::AudioProcessor> (inst.release()), err);
            });
    }

    void Studio::addPluginChannel (const juce::PluginDescription& desc, std::function<void (Channel*)> done)
    {
        LoadableItem item { LoadableItem::PluginInstrument, desc.name, {}, desc, {} };
        createProcessorAsync (item, [this, desc, done] (std::unique_ptr<juce::AudioProcessor> p, juce::String err)
        {
            if (p == nullptr) { status (L ("Impossible de charger ", "Could not load ") + desc.name + L (" : ", ": ") + err); return; }
            auto& c = addChannel (desc.name, ChannelKind::Plugin, std::move (p), {}, &desc);
            selectChannel ((int) project.channels.size() - 1);
            status (desc.name + L (" charge", " loaded"));
            if (done) done (&c);
            changed();
        });
    }

    void Studio::replaceInstrument (int index, const LoadableItem& item)
    {
        if (! juce::isPositiveAndBelow (index, (int) project.channels.size())) return;
        const int chId = project.channels[(size_t) index]->id;
        createProcessorAsync (item, [this, chId, item] (std::unique_ptr<juce::AudioProcessor> p, juce::String err)
        {
            auto* c = project.channelById (chId);
            if (c == nullptr) return;
            if (p == nullptr) { status (L ("Impossible de charger ", "Could not load ") + item.name + L (" : ", ": ") + err); return; }
            if (auto* s = dynamic_cast<SamplerProcessor*> (p.get()))
                s->sampleResolver = [this] (const juce::String& r) { return resolveSample (r); };
            engine.prepareProcessor (*p);
            std::unique_ptr<juce::AudioProcessor> old;
            {
                const juce::ScopedLock sl (project.lock);
                old = std::move (c->processor);
                c->processor = std::move (p);
                c->builtinId = item.kind == LoadableItem::BuiltinInstrument ? item.id : juce::String();
                c->pluginDesc.reset();
                if (item.kind == LoadableItem::PluginInstrument) c->pluginDesc = std::make_unique<juce::PluginDescription> (item.desc);
                c->kind = item.id == "pushdj.sampler" ? ChannelKind::Sampler
                        : item.kind == LoadableItem::PluginInstrument ? ChannelKind::Plugin : ChannelKind::Synth;
                c->name = item.name;
                c->pendingOffs.clear();
                engine.prepareChannelBuffers (*c);
            }
            closeEditorFor (old.get());
            old.reset();
            status (item.name + L (" charge sur le canal", " loaded on the channel"));
            changed (true);
        });
    }

    void Studio::deleteChannel (int index)
    {
        if (! juce::isPositiveAndBelow (index, (int) project.channels.size())) return;
        std::unique_ptr<Channel> removed;
        {
            const juce::ScopedLock sl (project.lock);
            removed = std::move (project.channels[(size_t) index]);
            project.channels.erase (project.channels.begin() + index);
            project.session.erase (removed->id);
            project.clips.erase (std::remove_if (project.clips.begin(), project.clips.end(),
                                                 [&] (auto& c) { return c.channelId == removed->id; }), project.clips.end());
            for (auto& p : project.patterns) p->notes.erase (removed->id);
            project.selectedChannel = juce::jlimit (0, std::max (0, (int) project.channels.size() - 1), project.selectedChannel);
        }
        closeEditorFor (removed->processor.get());
        removed.reset();
        selectChannel (project.selectedChannel);
        changed (true);
    }

    void Studio::cloneChannel (int index)
    {
        if (! juce::isPositiveAndBelow (index, (int) project.channels.size())) return;
        auto& src = *project.channels[(size_t) index];
        juce::MemoryBlock state;
        if (src.processor) src.processor->getStateInformation (state);
        LoadableItem item;
        if (src.pluginDesc) item = { LoadableItem::PluginInstrument, src.name, {}, *src.pluginDesc, {} };
        else item = { LoadableItem::BuiltinInstrument, src.name, src.builtinId, {}, {} };
        const auto name = src.name + " #2";
        const auto kind = src.kind;
        const float vol = src.volume, pan = src.pan;
        createProcessorAsync (item, [this, item, state, name, kind, vol, pan] (std::unique_ptr<juce::AudioProcessor> p, juce::String)
        {
            if (p == nullptr) return;
            if (auto* s = dynamic_cast<SamplerProcessor*> (p.get()))
                s->sampleResolver = [this] (const juce::String& r) { return resolveSample (r); };
            p->setStateInformation (state.getData(), (int) state.getSize());
            auto& c = addChannel (name, kind, std::move (p), item.id, item.kind == LoadableItem::PluginInstrument ? &item.desc : nullptr);
            c.volume = vol; c.pan = pan;
            selectChannel ((int) project.channels.size() - 1);
            changed (true);
        });
    }

    void Studio::moveChannel (int index, int delta)
    {
        const int j = index + delta;
        if (! juce::isPositiveAndBelow (index, (int) project.channels.size()) || ! juce::isPositiveAndBelow (j, (int) project.channels.size())) return;
        {
            const juce::ScopedLock sl (project.lock);
            std::swap (project.channels[(size_t) index], project.channels[(size_t) j]);
        }
        selectChannel (j);
    }

    void Studio::selectChannel (int index)
    {
        if (project.channels.empty()) { project.selectedChannel = 0; selectedChannelId = -1; changed(); return; }
        project.selectedChannel = juce::jlimit (0, (int) project.channels.size() - 1, index);
        selectedChannelId = project.channels[(size_t) project.selectedChannel]->id;
        changed();
    }

    void Studio::setChannelSample (int index, SampleData::Ptr s)
    {
        if (s == nullptr || ! juce::isPositiveAndBelow (index, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) index];
        if (auto* sp = dynamic_cast<SamplerProcessor*> (c.processor.get()))
        {
            sp->setSample (s);
            c.name = s->name;
            if (c.insert > 0) project.inserts[(size_t) c.insert]->name = s->name;
            changed (true);
        }
        else
        {
            auto proc = std::make_unique<SamplerProcessor>();
            proc->sampleResolver = [this] (const juce::String& r) { return resolveSample (r); };
            proc->setSample (s);
            engine.prepareProcessor (*proc);
            std::unique_ptr<juce::AudioProcessor> old;
            {
                const juce::ScopedLock sl (project.lock);
                old = std::move (c.processor);
                c.processor = std::move (proc);
                c.kind = ChannelKind::Sampler;
                c.builtinId = "pushdj.sampler";
                c.pluginDesc.reset();
                c.name = s->name;
                engine.prepareChannelBuffers (c);
            }
            closeEditorFor (old.get());
            changed (true);
        }
    }

    //==============================================================================
    // EFFETS
    //==============================================================================
    int Studio::firstFreeFxSlot (int insert) const
    {
        if (! juce::isPositiveAndBelow (insert, (int) project.inserts.size())) return -1;
        auto& ins = *project.inserts[(size_t) insert];
        for (int i = 0; i < FX_SLOTS; ++i) if (ins.fx[(size_t) i] == nullptr) return i;
        return -1;
    }

    void Studio::setInsertFx (int insert, int slot, const LoadableItem& item)
    {
        if (! juce::isPositiveAndBelow (insert, (int) project.inserts.size()) || ! juce::isPositiveAndBelow (slot, FX_SLOTS)) return;
        createProcessorAsync (item, [this, insert, slot, item] (std::unique_ptr<juce::AudioProcessor> p, juce::String err)
        {
            if (p == nullptr) { status (L ("Impossible de charger ", "Could not load ") + item.name + L (" : ", ": ") + err); return; }
            engine.prepareProcessor (*p);
            auto s = std::make_unique<FxSlot>();
            s->name = item.name;
            s->builtinId = item.kind == LoadableItem::BuiltinEffect ? item.id : juce::String();
            if (item.kind == LoadableItem::PluginEffect) s->pluginDesc = std::make_unique<juce::PluginDescription> (item.desc);
            s->processor = std::move (p);
            std::unique_ptr<FxSlot> old;
            {
                const juce::ScopedLock sl (project.lock);
                old = std::move (project.inserts[(size_t) insert]->fx[(size_t) slot]);
                project.inserts[(size_t) insert]->fx[(size_t) slot] = std::move (s);
            }
            if (old) closeEditorFor (old->processor.get());
            status (item.name + L (" ajoute sur ", " added to ") + project.inserts[(size_t) insert]->name);
            changed (true);
        });
    }

    void Studio::removeInsertFx (int insert, int slot)
    {
        if (! juce::isPositiveAndBelow (insert, (int) project.inserts.size()) || ! juce::isPositiveAndBelow (slot, FX_SLOTS)) return;
        std::unique_ptr<FxSlot> old;
        {
            const juce::ScopedLock sl (project.lock);
            old = std::move (project.inserts[(size_t) insert]->fx[(size_t) slot]);
        }
        if (old) closeEditorFor (old->processor.get());
        changed (true);
    }

    //==============================================================================
    // SAMPLES
    //==============================================================================
    SampleData::Ptr Studio::loadSample (const juce::File& f)
    {
        const auto key = f.getFullPathName();
        if (auto it = sampleCache.find (key); it != sampleCache.end()) return it->second;
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr) return nullptr;
        SampleData::Ptr s = new SampleData();
        s->file = f;
        s->name = f.getFileNameWithoutExtension();
        s->sampleRate = reader->sampleRate;
        const int len = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600));
        s->buffer.setSize (2, len);
        reader->read (&s->buffer, 0, len, 0, true, true);
        if (reader->numChannels == 1) s->buffer.copyFrom (1, 0, s->buffer, 0, 0, len);
        s->computePeaks();
        analyseSample (*s);
        sampleCache[key] = s;
        lastSampleDir = f.getParentDirectory();
        return s;
    }

    //==============================================================================
    // Analyse d'un son importé (comme pour les morceaux DJ) : boucle sur un nombre entier de temps ?
    // tempo d'origine, tonalité. Le nom du fichier aide ("drums_124bpm", "loop", "kick"...).
    // Le nom contient-il ce mot ? (mots de 3 lettres ou moins : mot entier, sinon sous-chaîne)
    static bool nameHas (const juce::String& lowerName, const char* word)
    {
        const juce::String w (word);
        if (w.length() > 3) return lowerName.contains (w);
        juce::String t;
        for (auto c : lowerName) t << (juce::CharacterFunctions::isLetterOrDigit (c) ? c : (juce::juce_wchar) ' ');
        return juce::StringArray::fromTokens (t, " ", "").contains (w);
    }

    void Studio::analyseSample (SampleData& s)
    {
        const double D = s.lengthSeconds();
        const int len = s.buffer.getNumSamples();
        const auto name = s.name.toLowerCase();
        static const char* percWords[] = { "kick", "snare", "hat", "hh", "clap", "perc", "drum", "top", "shaker", "tom", "cymbal",
                                           "crash", "ride", "rim", "break", "beat", "bd", "sd", "groove", "conga", "bongo", "tamb" };
        for (auto* w : percWords) if (nameHas (name, w)) s.percussive = true;
        if (len < 64 || D > 120.0) return;

        // tempo écrit dans le nom : "124bpm", "124 bpm", "_124_"
        double nameBpm = 0;
        {
            auto t = name.replaceCharacters ("-.()[]", "      ");
            const int b = t.indexOf ("bpm");
            if (b > 0)
            {
                auto before = t.substring (0, b).trimEnd();
                int i = before.length();
                while (i > 0 && juce::CharacterFunctions::isDigit (before[i - 1])) --i;
                nameBpm = before.substring (i).getDoubleValue();
            }
            if (nameBpm <= 0)
                for (auto& tok : juce::StringArray::fromTokens (t.replaceCharacter ('_', ' '), " ", ""))
                    if (tok.containsOnly ("0123456789") && tok.length() >= 2 && tok.length() <= 3)
                        if (const double v = tok.getDoubleValue(); v >= 70 && v <= 190) { nameBpm = v; break; }
            if (nameBpm < 60 || nameBpm > 200) nameBpm = 0;
        }

        std::vector<float> mono ((size_t) len);
        const float* L = s.buffer.getReadPointer (0);
        const float* R = s.buffer.getReadPointer (1);
        for (int i = 0; i < len; ++i) mono[(size_t) i] = 0.5f * (L[i] + R[i]);

        double ref = nameBpm;
        if (ref <= 0 && D >= 2.4) ref = detectBpm (mono.data(), len, s.sampleRate).bpm;

        // durée = nombre entier de temps (puissance de 2) au tempo de référence ?
        int bestBeats = 0; double bestErr = 1e9, bestBpm = 0;
        for (int beats : { 1, 2, 4, 8, 16, 32, 64, 128 })
        {
            const double b = beats * 60.0 / D;
            if (b < 60 || b > 200) continue;
            double err = 1e9;
            if (ref > 0)
            {
                err = std::abs (std::log (b / ref));                                  // tempo de référence lui-même
                err = std::min (err, 0.02 + std::abs (std::log (b / (ref * 2))));    // double / moitié : un peu pénalisés
                err = std::min (err, 0.02 + std::abs (std::log (b / (ref / 2))));
            }
            else err = 0.5 * std::abs (std::log (b / 124.0));
            if (err < bestErr) { bestErr = err; bestBeats = beats; bestBpm = b; }
        }
        const bool nameLoop = name.contains ("loop");
        s.isLoop = bestBeats >= 2 && ((ref > 0 && bestErr < 0.05) || (nameLoop && D >= 0.9));
        if (s.isLoop) { s.loopBpm = bestBpm; s.loopBeats = bestBeats; }

        // tonalité (boucle répétée jusqu'à 10 s pour l'analyse), sauf sons de batterie
        if (! s.percussive && D >= 0.5)
        {
            const int want = std::max (len, (int) (s.sampleRate * 10.0));
            std::vector<float> tiled ((size_t) want);
            for (int i = 0; i < want; ++i) tiled[(size_t) i] = mono[(size_t) (i % len)];
            s.key = detectKey (tiled.data(), want, s.sampleRate);
        }
    }

    SampleData::Ptr Studio::resolveSample (const juce::String& ref)
    {
        if (ref.startsWith ("builtin:"))
        {
            if (auto it = sampleCache.find (ref); it != sampleCache.end()) return it->second;
            auto s = makeBuiltinDrum (ref);
            sampleCache[ref] = s;
            return s;
        }
        juce::File f (ref);
        if (! f.existsAsFile())
        {
            // Recherche à côté du projet (projets déplacés)
            auto alt = project.file.getParentDirectory().getChildFile (f.getFileName());
            if (alt.existsAsFile()) f = alt; else { status (L ("Sample introuvable : ", "Sample not found: ") + ref); return nullptr; }
        }
        return loadSample (f);
    }

    void Studio::previewFile (const juce::File& f)
    {
        if (! Library::isAudioFile (f) || f.getSize() > 60 * 1024 * 1024) return;
        previewData (f, loadSample (f));
    }

    void Studio::previewData (const juce::File& f, SampleData::Ptr data, const juce::String& info)
    {
        if (data == nullptr) return;
        engine.previewSample (data);
        previewing = f;
        if (! hasHeadphoneOutput())
            status (L ("ECOUTE de ", "PREVIEW of ") + f.getFileNameWithoutExtension() + info + L (" sur les ENCEINTES : pas de sortie casque (Reglages > DJ > casque).  ECOUTER a nouveau = stop", " on the SPEAKERS: no headphone output (Settings > DJ > headphones).  PREVIEW again = stop"));
        else
            status (L ("ECOUTE au casque : ", "PREVIEW in headphones: ") + f.getFileNameWithoutExtension() + info);
    }

    void Studio::stopPreview()
    {
        engine.stopPreview();
        previewing = juce::File();
    }

    bool Studio::hasHeadphoneOutput() const
    {
        const int cp = engine.cueOutPair.load();
        if (cp == -2) return true;                               // split
        auto* dev = const_cast<juce::AudioDeviceManager&> (deviceManager).getCurrentAudioDevice();
        if (dev == nullptr || cp < 0) return false;
        const int outs = dev->getActiveOutputChannels().countNumberOfSetBits();
        return cp != engine.mainOutPair.load() && cp * 2 + 1 < outs;
    }

    //==============================================================================
    // PATTERNS
    //==============================================================================
    int Studio::newPattern()
    {
        history.snapshot();
        int id;
        {
            const juce::ScopedLock sl (project.lock);
            id = project.addPattern().id;
            project.currentPatternId = id;
        }
        changed (true);
        return id;
    }

    void Studio::clonePattern (int patternId)
    {
        auto* src = project.patternById (patternId);
        if (src == nullptr) return;
        history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern (src->name + " #2");
            p.notes = src->notes;
            p.lengthTicks = src->lengthTicks;
            project.currentPatternId = p.id;
        }
        changed (true);
    }

    void Studio::deletePattern (int patternId)
    {
        history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            if (project.patterns.size() <= 1)
            {
                project.patterns.front()->notes.clear();
            }
            else
            {
                const int idx = project.patternIndex (patternId);
                if (idx < 0) return;
                project.patterns.erase (project.patterns.begin() + idx);
                project.clips.erase (std::remove_if (project.clips.begin(), project.clips.end(),
                                                     [&] (auto& c) { return c.patternId == patternId; }), project.clips.end());
                for (auto& [k, v] : project.session) for (auto& s : v) if (s == patternId) s = -1;
                if (project.currentPatternId == patternId)
                    project.currentPatternId = project.patterns[(size_t) std::max (0, idx - 1)]->id;
            }
        }
        changed (true);
    }

    void Studio::selectPattern (int patternId)
    {
        if (project.patternById (patternId) == nullptr) return;
        project.currentPatternId = patternId;
        changed();
    }

    void Studio::toggleStep (int channelIndex, int step)
    {
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        auto* p = project.currentPattern();
        if (p == nullptr) return;
        history.snapshot();
        const int chId = project.channels[(size_t) channelIndex]->id;
        const int start = step * TICKS_PER_STEP;
        {
            const juce::ScopedLock sl (project.lock);
            auto& v = p->notesFor (chId);
            auto it = std::remove_if (v.begin(), v.end(), [&] (const Note& n) { return n.start == start; });
            if (it != v.end()) v.erase (it, v.end());
            else
            {
                v.push_back ({ 60, start, TICKS_PER_STEP, 0.78f });
                if (start >= p->lengthTicks) p->lengthTicks = (start / TICKS_PER_BAR + 1) * TICKS_PER_BAR;
            }
        }
        changed (true);
    }

    void Studio::setPatternLength (int patternId, int ticks)
    {
        if (auto* p = project.patternById (patternId))
        {
            history.snapshot();
            const juce::ScopedLock sl (project.lock);
            p->lengthTicks = juce::jlimit (TICKS_PER_STEP, TICKS_PER_BAR * 64, ticks);
        }
        changed (true);
    }

    void Studio::quantizePattern (int patternId, int channelId, int grid)
    {
        auto* p = project.patternById (patternId);
        if (p == nullptr || grid <= 0) return;
        history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            for (auto& [ch, notes] : p->notes)
                if (channelId < 0 || ch == channelId)
                    for (auto& n : notes)
                        n.start = (int) (std::round ((double) n.start / grid) * grid) % std::max (grid, p->lengthTicks);
        }
        status (L ("Quantification appliquee", "Quantize applied"));
        changed (true);
    }

    void Studio::doublePattern (int patternId)
    {
        auto* p = project.patternById (patternId);
        if (p == nullptr || p->lengthTicks * 2 > TICKS_PER_BAR * 64) return;
        history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            const int len = p->lengthTicks;
            for (auto& [ch, notes] : p->notes)
            {
                const size_t n = notes.size();
                for (size_t i = 0; i < n; ++i) if (notes[i].start < len) { auto c = notes[i]; c.start += len; notes.push_back (c); }
            }
            p->lengthTicks = len * 2;
        }
        status (L ("Pattern double : ", "Pattern doubled: ") + juce::String (p->lengthTicks / TICKS_PER_BAR) + L (" mesures", " bars"));
        changed (true);
    }

    void Studio::importMidi (const juce::File& f, int channelIndex)
    {
        juce::FileInputStream in (f);
        juce::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) { status (L ("MIDI illisible", "Unreadable MIDI file")); return; }
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        const int tpq = mf.getTimeFormat() > 0 ? mf.getTimeFormat() : 96;
        history.snapshot();
        const int chId = project.channels[(size_t) channelIndex]->id;
        int maxEnd = 0;
        {
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern (f.getFileNameWithoutExtension());
            auto& v = p.notesFor (chId);
            for (int t = 0; t < mf.getNumTracks(); ++t)
            {
                juce::MidiMessageSequence seq (*mf.getTrack (t));
                seq.updateMatchedPairs();
                for (auto* ev : seq)
                {
                    if (! ev->message.isNoteOn()) continue;
                    const int st = (int) std::llround (ev->message.getTimeStamp() * PPQ / tpq);
                    const int en = ev->noteOffObject ? (int) std::llround (ev->noteOffObject->message.getTimeStamp() * PPQ / tpq) : st + TICKS_PER_STEP;
                    v.push_back ({ ev->message.getNoteNumber(), st, std::max (1, en - st), ev->message.getFloatVelocity() });
                    maxEnd = std::max (maxEnd, en);
                }
            }
            p.lengthTicks = juce::jlimit (TICKS_PER_BAR, TICKS_PER_BAR * 64, (maxEnd + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR);
            project.currentPatternId = p.id;
        }
        status (L ("MIDI importe : ", "MIDI imported: ") + f.getFileName());
        changed (true);
    }

    void Studio::exportPatternMidi (int patternId, const juce::File& f)
    {
        auto* p = project.patternById (patternId);
        if (p == nullptr) return;
        juce::MidiFile mf;
        mf.setTicksPerQuarterNote (PPQ);
        for (auto& [chId, notes] : p->notes)
        {
            juce::MidiMessageSequence seq;
            for (auto& n : notes)
            {
                seq.addEvent (juce::MidiMessage::noteOn (1, n.key, n.velocity), n.start);
                seq.addEvent (juce::MidiMessage::noteOff (1, n.key), n.start + n.length);
            }
            seq.updateMatchedPairs();
            mf.addTrack (seq);
        }
        f.deleteFile();
        juce::FileOutputStream out (f);
        if (out.openedOk()) mf.writeTo (out);
    }

    //==============================================================================
    // SESSION
    //==============================================================================
    void Studio::sessionSlotPressed (int channelIndex, int scene)
    {
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) channelIndex];

        // Fin d'un enregistrement de clip en cours
        if (sessionRec.channelId == c.id && sessionRec.scene == scene)
        {
            if (auto* p = project.patternById (sessionRec.patternId); p != nullptr && fixedLengthBars.load() == 0)
            {
                const auto elapsed = engine.getSessionTick() - c.clipStartTick.load();
                const int bars = (int) juce::jlimit<juce::int64> (1, 64, (elapsed + TICKS_PER_BAR / 2) / TICKS_PER_BAR);
                const juce::ScopedLock sl (project.lock);
                p->lengthTicks = bars * TICKS_PER_BAR;
            }
            sessionRec = {};
            engine.recording = false;
            status (L ("Clip enregistre", "Clip recorded"));
            changed (true);
            return;
        }

        const int pid = project.sessionSlot (c.id, scene);
        if (pid >= 0 && engine.isClipActive (c, scene) && ! engine.recording)
        {
            // BASCULE : re-appui = arrêt (à la mesure, comme le lancement) ; lancement en attente = annulé
            if (c.playingScene.load() == scene) engine.stopClip (c.id);
            else c.queuedScene = -1;
            selectChannel (channelIndex);
            return;
        }
        if (pid >= 0)
        {
            engine.launchClip (c.id, scene);
            project.currentPatternId = pid;
            selectChannel (channelIndex);
            return;
        }

        if (engine.recording)
        {
            history.snapshot();
            int newId;
            {
                const juce::ScopedLock sl (project.lock);
                auto& p = project.addPattern (c.name + " clip");
                const int fl = fixedLengthBars.load();
                p.lengthTicks = (fl > 0 ? fl : 64) * TICKS_PER_BAR;
                p.colour = c.colour;
                newId = p.id;
                project.setSessionSlot (c.id, scene, newId);
                project.currentPatternId = newId;
            }
            sessionRec = { c.id, scene, newId, engine.getSessionTick() };
            engine.launchClip (c.id, scene);
            selectChannel (channelIndex);
            status (L ("Enregistrement du clip...", "Recording clip..."));
            changed (true);
            return;
        }

        engine.stopClip (c.id);
        selectChannel (channelIndex);
    }

    void Studio::sessionPad (int channelIndex, int scene, bool down)
    {
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) channelIndex];
        const int pid = project.sessionSlot (c.id, scene);
        if (pid >= 0 && c.launchMode.load() == 1 && sessionRec.channelId != c.id && ! engine.recording)
        {
            // MAINTIEN : départ à la double-croche (reste dans le groove), arrêt immédiat au relâchement
            if (down) { engine.launchClip (c.id, scene, TICKS_PER_STEP); project.currentPatternId = pid; }
            else if (engine.isClipActive (c, scene)) engine.stopClip (c.id, 0);
            return;
        }
        if (down) sessionSlotPressed (channelIndex, scene);
    }

    void Studio::toggleLaunchMode (int channelIndex)
    {
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) channelIndex];
        c.launchMode = c.launchMode.load() == 0 ? 1 : 0;
        status (c.name + (c.launchMode.load() == 1 ? L (" : MAINTIEN (joue tant que le pad est tenu)", ": GATE (plays while the pad is held)") : L (" : BASCULE (appui = lance a la mesure, re-appui = stop)", ": TOGGLE (press = launch on the bar, press again = stop)")));
        changed (true);
    }

    int Studio::firstEmptyScene (int channelId) const
    {
        int sc = 0;
        while (project.sessionSlot (channelId, sc) >= 0) ++sc;
        return sc;
    }

    int Studio::setKeyDeck() const
    {
        int m = dj.masterDeck.load();
        auto ok = [this] (int d) { auto t = const_cast<DJEngine&> (dj).deck (d).getTrack(); return t != nullptr && t->key >= 0; };
        auto playing = [this] (int d) { return const_cast<DJEngine&> (dj).deck (d).playing.load(); };
        if (m >= 0 && ok (m) && playing (m)) return m;
        for (int d = 0; d < 2; ++d) if (ok (d) && playing (d)) return d;
        if (m >= 0 && ok (m)) return m;
        return -1;
    }

    int Studio::setKey() const
    {
        const int d = setKeyDeck();
        if (d < 0) return liveSet != nullptr ? liveSet->heardKey() : -1;     // aucun deck : la tonalité du kit LIVE
        return const_cast<DJEngine&> (dj).deck (d).effectiveKey (project.bpm.load());
    }

    void Studio::addSoundToSession (const juce::File& f, int channelIndex, int scene)
    {
        auto s = loadSample (f);
        if (s == nullptr) { status (L ("Format audio non reconnu : ", "Unrecognised audio format: ") + f.getFileName()); return; }

        // même son déjà sur cette colonne : on garde le canal, sinon nouveau canal
        Channel* ch = nullptr;
        if (juce::isPositiveAndBelow (channelIndex, (int) project.channels.size()))
            if (auto* sp = dynamic_cast<SamplerProcessor*> (project.channels[(size_t) channelIndex]->processor.get()))
                if (sp->getSample() == s) ch = project.channels[(size_t) channelIndex].get();
        if (ch == nullptr) ch = addSamplerChannel (s);
        if (ch == nullptr) return;
        auto* sp = dynamic_cast<SamplerProcessor*> (ch->processor.get());
        if (sp == nullptr) return;
        if (scene < 0 || project.sessionSlot (ch->id, scene) >= 0) scene = firstEmptyScene (ch->id);

        history.snapshot();
        int length = TICKS_PER_BAR;
        std::vector<pushdj::Note> notes;
        juce::String info;
        if (s->isLoop)
        {
            sp->setWarp (true);
            sp->setKeyFollow (s->key >= 0 && ! s->percussive);
            sp->setOneShot (false);
            length = s->loopBeats * PPQ;
            notes.push_back ({ 60, 0, length, 0.8f });
            info = L ("boucle ", "loop ") + juce::String (s->loopBeats / 4.0, s->loopBeats % 4 == 0 ? 0 : 2) + L (" mesure(s), ", " bar(s), ")
                 + juce::String (s->loopBpm, 1) + L (" BPM -> calee sur le set", " BPM -> synced to the set")
                 + (s->key >= 0 && ! s->percussive ? ", " + Keys::camelot (s->key) + L (" (suit la tonalite)", " (follows the key)") : juce::String());
        }
        else
        {
            const auto n = s->name.toLowerCase();
            auto at = [&] (std::initializer_list<int> steps) { for (int st : steps) notes.push_back ({ 60, st * TICKS_PER_STEP, TICKS_PER_STEP, 0.8f }); };
            if (nameHas (n, "kick") || nameHas (n, "bd")) at ({ 0, 4, 8, 12 });
            else if (nameHas (n, "snare") || nameHas (n, "clap") || nameHas (n, "sd")) at ({ 4, 12 });
            else if (nameHas (n, "hat") || nameHas (n, "hh") || nameHas (n, "shaker")) at ({ 2, 6, 10, 14 });
            else at ({ 0 });
            info = L ("one-shot : rythme de depart a editer (piano roll / mode Note)", "one-shot: starter rhythm to edit (piano roll / Note mode)");
        }
        {
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern (s->name);
            p.colour = ch->colour;
            p.lengthTicks = length;
            p.notes[ch->id] = notes;
            project.ensureScenes (scene + 1);
            project.setSessionSlot (ch->id, scene, p.id);
        }
        status (s->name + " : " + info);
        changed (true);
    }

    void Studio::deleteSessionSlot (int channelIndex, int scene)
    {
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) channelIndex];
        history.snapshot();
        if (c.playingScene == scene) engine.stopClip (c.id);
        {
            const juce::ScopedLock sl (project.lock);
            project.setSessionSlot (c.id, scene, -1);
        }
        changed (true);
    }

    void Studio::duplicateSessionSlot (int channelIndex, int scene)
    {
        if (! juce::isPositiveAndBelow (channelIndex, (int) project.channels.size())) return;
        auto& c = *project.channels[(size_t) channelIndex];
        auto* src = project.patternById (project.sessionSlot (c.id, scene));
        if (src == nullptr) return;
        int target = scene + 1;
        while (project.sessionSlot (c.id, target) >= 0) ++target;
        history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern (src->name + " #2");
            p.notes = src->notes; p.lengthTicks = src->lengthTicks; p.colour = src->colour;
            project.setSessionSlot (c.id, target, p.id);
        }
        status (L ("Clip duplique en scene ", "Clip duplicated to scene ") + juce::String (target + 1));
        changed (true);
    }

    void Studio::sceneToPlaylist (int scene)
    {
        history.snapshot();
        {
            const juce::ScopedLock sl (project.lock);
            const int start = (project.songLengthTicks() + TICKS_PER_BAR - 1) / TICKS_PER_BAR * TICKS_PER_BAR;
            std::vector<int> done;
            int track = 0;
            for (auto& c : project.channels)
            {
                const int pid = project.sessionSlot (c->id, scene);
                if (pid < 0 || std::find (done.begin(), done.end(), pid) != done.end()) continue;
                done.push_back (pid);
                if (auto* p = project.patternById (pid))
                {
                    PlaylistClip clip;
                    clip.track = track++;
                    clip.start = start;
                    clip.length = p->lengthTicks;
                    clip.patternId = pid;
                    project.clips.push_back (clip);
                }
            }
        }
        status ("Scene " + juce::String (scene + 1) + L (" ajoutee a la playlist", " added to the playlist"));
        changed (true);
    }

    void Studio::playLive (int channelId, const juce::MidiMessage& m)
    {
        engine.sendLiveMidi (channelId, m);
        if (! (m.isNoteOn() || m.isNoteOff())) return;
        const double tick = engine.getClockBeats() * PPQ;
        const juce::SpinLock::ScopedLockType sl (captureLock);
        const auto key = std::make_pair (channelId, m.getNoteNumber());
        if (m.isNoteOn()) captureOpen[key] = { channelId, m.getNoteNumber(), m.getFloatVelocity(), tick, 0 };
        else if (auto it = captureOpen.find (key); it != captureOpen.end())
        {
            auto c = it->second;
            c.length = std::max (1.0, tick - c.tick);
            captureOpen.erase (it);
            captureBuf.push_back (c);
            if (captureBuf.size() > 2048) captureBuf.erase (captureBuf.begin(), captureBuf.begin() + 512);
        }
    }

    void Studio::captureMidi()
    {
        auto* ch = project.selected();
        if (ch == nullptr) return;
        std::vector<Captured> notes;
        {
            const juce::SpinLock::ScopedLockType sl (captureLock);
            for (auto& c : captureBuf) if (c.channelId == ch->id) notes.push_back (c);
        }
        if (notes.empty()) { status (L ("Rien a capturer : jouez quelques notes d'abord", "Nothing to capture: play a few notes first")); return; }
        const double lastEnd = notes.back().tick + notes.back().length;
        const double from = lastEnd - 8.0 * TICKS_PER_BAR;
        notes.erase (std::remove_if (notes.begin(), notes.end(), [&] (auto& n) { return n.tick < from; }), notes.end());
        const double base = std::floor (notes.front().tick / TICKS_PER_BAR) * TICKS_PER_BAR;
        const int bars = juce::jlimit (1, 8, (int) std::ceil ((lastEnd - base) / TICKS_PER_BAR));

        history.snapshot();
        int scene = 0;
        while (project.sessionSlot (ch->id, scene) >= 0) ++scene;
        {
            const juce::ScopedLock sl (project.lock);
            auto& p = project.addPattern (ch->name + " capture");
            p.lengthTicks = bars * TICKS_PER_BAR;
            p.colour = ch->colour;
            auto& v = p.notesFor (ch->id);
            for (auto& n : notes)
            {
                int st = (int) (n.tick - base);
                if (engine.recordQuantize) st = (int) std::round (st / (double) TICKS_PER_STEP) * TICKS_PER_STEP;
                v.push_back ({ n.key, st % p.lengthTicks, std::max (6, (int) n.length), n.vel });
            }
            project.setSessionSlot (ch->id, scene, p.id);
            project.currentPatternId = p.id;
        }
        engine.launchClip (ch->id, scene);
        status (L ("Capture MIDI : ", "MIDI capture: ") + juce::String (bars) + L (" mesure(s) -> scene ", " bar(s) -> scene ") + juce::String (scene + 1));
        changed (true);
    }

    void Studio::drainRecorded()
    {
        RecordedEvent evs[256];
        const int n = engine.popRecorded (evs, 256);
        if (n == 0) return;
        bool any = false;
        const juce::ScopedLock sl (project.lock);
        for (int i = 0; i < n; ++i)
        {
            auto& e = evs[i];
            const auto key = std::make_pair (e.channelId, e.key);
            if (e.noteOn) { pendingRec[key] = e; continue; }
            auto it = pendingRec.find (key);
            if (it == pendingRec.end()) continue;
            auto on = it->second;
            pendingRec.erase (it);
            auto* p = project.patternById (on.patternId);
            if (p == nullptr) continue;
            const int len = p->lengthTicks;
            int length = ((e.tick - on.tick) % len + len) % len;
            if (length < 4) length = TICKS_PER_STEP;
            int start = on.tick;
            if (engine.recordQuantize) start = ((int) std::round (start / (double) TICKS_PER_STEP) * TICKS_PER_STEP) % len;
            auto& v = p->notesFor (on.channelId);
            v.erase (std::remove_if (v.begin(), v.end(), [&] (const Note& x) { return x.start == start && x.key == on.key; }), v.end());
            v.push_back ({ on.key, start, length, on.velocity });
            any = true;
        }
        if (any) { project.dirty = true; sendChangeMessage(); }
    }

    //==============================================================================
    void Studio::undo() { if (history.undo()) { status (L ("Annuler", "Undo")); changed(); } }
    void Studio::redo() { if (history.redo()) { status (L ("Retablir", "Redo")); changed(); } }

    void Studio::setBpm (double b)
    {
        project.bpm = juce::jlimit (20.0, 300.0, std::round (b * 100.0) / 100.0);
        project.dirty = true;
        changed();
    }

    void Studio::tapTempo()
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (! tapTimes.isEmpty() && now - tapTimes.getLast() > 2000) tapTimes.clear();
        tapTimes.add (now);
        if (tapTimes.size() > 8) tapTimes.remove (0);
        if (tapTimes.size() >= 2)
        {
            const double avg = (tapTimes.getLast() - tapTimes.getFirst()) / (tapTimes.size() - 1);
            setBpm (60000.0 / avg);
            status (L ("Tap tempo : ", "Tap tempo: ") + juce::String (project.bpm.load(), 1) + " BPM");
        }
    }

    //==============================================================================
    std::vector<LoadableItem> Studio::instrumentItems() const
    {
        std::vector<LoadableItem> v;
        for (auto& b : builtinList()) if (b.instrument) v.push_back ({ LoadableItem::BuiltinInstrument, b.name, b.id, {}, {} });
        auto types = knownPlugins.getTypes();
        std::sort (types.begin(), types.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
        for (auto& d : types)
            if (d.isInstrument) v.push_back ({ LoadableItem::PluginInstrument, d.name + " (" + d.pluginFormatName + ")", {}, d, {} });
        return v;
    }

    std::vector<LoadableItem> Studio::effectItems() const
    {
        std::vector<LoadableItem> v;
        for (auto& b : builtinList()) if (! b.instrument) v.push_back ({ LoadableItem::BuiltinEffect, b.name, b.id, {}, {} });
        auto types = knownPlugins.getTypes();
        std::sort (types.begin(), types.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
        for (auto& d : types)
            if (! d.isInstrument) v.push_back ({ LoadableItem::PluginEffect, d.name + " (" + d.pluginFormatName + ")", {}, d, {} });
        return v;
    }

    void Studio::savePluginList()
    {
        if (auto xml = knownPlugins.createXml()) settings->setValue ("pluginList", xml.get());
        settings->saveIfNeeded();
    }

    void Studio::openEditor (juce::AudioProcessor* p, const juce::String& title)
    {
        if (p == nullptr) return;
        for (auto* w : editorWindows)
            if (&static_cast<PluginWindow*> (w)->processor == p) { w->setVisible (true); w->toFront (true); return; }
        editorWindows.add (new PluginWindow (title, *p, [this] (PluginWindow* w)
        {
            juce::MessageManager::callAsync ([this, w] { editorWindows.removeObject (w); });
        }));
    }

    void Studio::closeEditorFor (juce::AudioProcessor* p)
    {
        if (p == nullptr) return;
        for (int i = editorWindows.size(); --i >= 0;)
            if (&static_cast<PluginWindow*> (editorWindows[i])->processor == p) editorWindows.remove (i);
    }

    //==============================================================================
    // FICHIERS
    //==============================================================================
    void Studio::buildTemplate()
    {
        const char* drums[] = { "builtin:kick", "builtin:clap", "builtin:hat", "builtin:snare" };
        for (auto* d : drums)
        {
            auto s = resolveSample (d);
            auto proc = std::make_unique<SamplerProcessor>();
            proc->setSample (s);
            addChannel (s->name, ChannelKind::Sampler, std::move (proc), "pushdj.sampler");
        }
        addChannel ("PushDJ Synth", ChannelKind::Synth, createBuiltin ("pushdj.synth"), "pushdj.synth");
        for (auto& c : project.channels) c->volume = c->kind == ChannelKind::Synth ? 0.62f : 0.72f;

        // Limiteur sur le master (comme le Fruity Limiter du modèle par défaut de FL Studio)
        if (auto lim = createBuiltin ("pushdj.fx.limiter"))
        {
            engine.prepareProcessor (*lim);
            auto slot = std::make_unique<FxSlot>();
            slot->name = lim->getName();
            slot->builtinId = "pushdj.fx.limiter";
            slot->processor = std::move (lim);
            const juce::ScopedLock sl (project.lock);
            if (! project.inserts.empty()) project.inserts[0]->fx[0] = std::move (slot);
        }

        auto& p1 = *project.patterns.front();
        p1.name = "Beat";
        auto ids = [&] (int i) { return project.channels[(size_t) i]->id; };
        for (int s : { 0, 4, 8, 12 }) p1.notesFor (ids (0)).push_back ({ 60, s * TICKS_PER_STEP, TICKS_PER_STEP, 0.85f });
        for (int s : { 4, 12 })       p1.notesFor (ids (1)).push_back ({ 60, s * TICKS_PER_STEP, TICKS_PER_STEP, 0.75f });
        for (int s : { 2, 6, 10, 14 }) p1.notesFor (ids (2)).push_back ({ 60, s * TICKS_PER_STEP, TICKS_PER_STEP, 0.6f });

        auto& p2 = project.addPattern ("Bassline");
        const int keys[] = { 36, 36, 48, 36, 39, 36, 46, 43 };
        for (int i = 0; i < 8; ++i) p2.notesFor (ids (4)).push_back ({ keys[i], i * 2 * TICKS_PER_STEP + TICKS_PER_STEP, TICKS_PER_STEP, 0.8f });

        for (int i = 0; i < 3; ++i) project.setSessionSlot (ids (i), 0, p1.id);
        project.setSessionSlot (ids (4), 0, p2.id);
        project.setSessionSlot (ids (0), 1, p1.id);
        project.setSessionSlot (ids (2), 1, p1.id);
        project.currentPatternId = p1.id;
        project.clips.push_back ({ 0, 0, TICKS_PER_BAR * 4, p1.id, -1, 0, false });
        project.clips.push_back ({ 1, TICKS_PER_BAR * 2, TICKS_PER_BAR * 2, p2.id, -1, 0, false });
    }

    void Studio::newProject (bool withTemplate)
    {
        engine.stop();
        editorWindows.clear();
        {
            const juce::ScopedLock sl (project.lock);
            project.clearAll();
            project.bpm = 128.0;
            project.swing = 0.0f;
        }
        for (auto& ins : project.inserts) ins->buffer.setSize (2, 2048);
        engine.prepareAll();
        if (withTemplate) buildTemplate();
        history.clear();
        project.dirty = false;
        selectChannel (0);
        status (L ("Nouveau projet", "New project"));
    }

    std::unique_ptr<juce::XmlElement> Studio::processorToXml (const char* tag, juce::AudioProcessor* p,
                                                              const juce::String& builtinId, const juce::PluginDescription* desc)
    {
        auto e = std::make_unique<juce::XmlElement> (tag);
        e->setAttribute ("builtin", builtinId);
        if (desc != nullptr) e->addChildElement (desc->createXml().release());
        if (p != nullptr)
        {
            juce::MemoryBlock mb;
            p->getStateInformation (mb);
            e->setAttribute ("state", mb.toBase64Encoding());
        }
        return e;
    }

    bool Studio::saveProject (const juce::File& f)
    {
        juce::XmlElement root ("PUSHDJ");
        root.setAttribute ("version", 1);
        {
            const juce::ScopedLock sl (project.lock);
            root.addChildElement (project.musicalState().release());
        }
        auto* inst = root.createNewChildElement ("INSTRUMENTS");
        for (auto& c : project.channels)
        {
            auto e = processorToXml ("CH", c->processor.get(), c->builtinId, c->pluginDesc.get());
            e->setAttribute ("id", c->id);
            e->setAttribute ("name", c->name);
            e->setAttribute ("kind", (int) c->kind);
            e->setAttribute ("launchMode", c->launchMode.load());
            inst->addChildElement (e.release());
        }
        auto* fx = root.createNewChildElement ("FX");
        for (size_t i = 0; i < project.inserts.size(); ++i)
            for (int s = 0; s < FX_SLOTS; ++s)
                if (auto& slot = project.inserts[i]->fx[(size_t) s]; slot != nullptr)
                {
                    auto e = processorToXml ("SLOT", slot->processor.get(), slot->builtinId, slot->pluginDesc.get());
                    e->setAttribute ("insert", (int) i);
                    e->setAttribute ("slot", s);
                    e->setAttribute ("name", slot->name);
                    e->setAttribute ("bypass", slot->bypass);
                    fx->addChildElement (e.release());
                }
        auto* d = root.createNewChildElement ("DJ");
        d->setAttribute ("crossfaderSide", dj.dawCrossfaderSide.load());

        if (! root.writeTo (f)) { status (L ("Erreur d'ecriture : ", "Write error: ") + f.getFullPathName()); return false; }
        project.file = f;
        project.dirty = false;
        status (L ("Projet sauvegarde : ", "Project saved: ") + f.getFileName());
        changed();
        return true;
    }

    bool Studio::loadProject (const juce::File& f)
    {
        auto root = juce::XmlDocument::parse (f);
        if (root == nullptr || ! (root->hasTagName ("PUSHDJ") || root->hasTagName ("TORNADAW"))) { status (L ("Fichier projet invalide", "Invalid project file")); return false; }
        newProject (false);
        project.file = f;

        // Instruments (les plugins sont créés de façon asynchrone)
        if (auto* inst = root->getChildByName ("INSTRUMENTS"))
            for (auto* e : inst->getChildIterator())
            {
                const auto builtin = canonicalBuiltinId (e->getStringAttribute ("builtin"));
                const auto state = e->getStringAttribute ("state");
                const auto kind = (ChannelKind) e->getIntAttribute ("kind");
                juce::PluginDescription desc;
                const bool isPlugin = builtin.isEmpty() && e->getChildByName ("PLUGIN") != nullptr && desc.loadFromXml (*e->getChildByName ("PLUGIN"));
                auto& c = addChannel (e->getStringAttribute ("name"), kind,
                                      isPlugin ? nullptr : createBuiltin (builtin), builtin, isPlugin ? &desc : nullptr,
                                      e->getIntAttribute ("id"));
                c.launchMode = e->getIntAttribute ("launchMode", 0);
                auto applyState = [state] (juce::AudioProcessor& p)
                {
                    juce::MemoryBlock mb;
                    if (mb.fromBase64Encoding (state)) p.setStateInformation (mb.getData(), (int) mb.getSize());
                };
                if (! isPlugin && c.processor) applyState (*c.processor);
                if (isPlugin)
                {
                    const int chId = c.id;
                    LoadableItem item { LoadableItem::PluginInstrument, desc.name, {}, desc, {} };
                    createProcessorAsync (item, [this, chId, applyState, desc] (std::unique_ptr<juce::AudioProcessor> p, juce::String err)
                    {
                        auto* ch = project.channelById (chId);
                        if (ch == nullptr) return;
                        if (p == nullptr) { status (L ("Plugin manquant : ", "Missing plugin: ") + desc.name + " (" + err + ")"); return; }
                        applyState (*p);
                        engine.prepareProcessor (*p);
                        const juce::ScopedLock sl (project.lock);
                        ch->processor = std::move (p);
                        engine.prepareChannelBuffers (*ch);
                    });
                }
            }

        {
            const juce::ScopedLock sl (project.lock);
            if (auto* m = root->getChildByName ("MUSIC")) project.restoreMusicalState (*m);
        }

        if (auto* fx = root->getChildByName ("FX"))
            for (auto* e : fx->getChildIterator())
            {
                const int insert = e->getIntAttribute ("insert"), slot = e->getIntAttribute ("slot");
                const auto builtin = canonicalBuiltinId (e->getStringAttribute ("builtin"));
                const auto state = e->getStringAttribute ("state");
                const bool bypass = e->getBoolAttribute ("bypass");
                LoadableItem item;
                if (builtin.isNotEmpty()) item = { LoadableItem::BuiltinEffect, e->getStringAttribute ("name"), builtin, {}, {} };
                else if (auto* pd = e->getChildByName ("PLUGIN"))
                {
                    item.kind = LoadableItem::PluginEffect;
                    item.desc.loadFromXml (*pd);
                    item.name = e->getStringAttribute ("name", item.desc.name);
                }
                else continue;
                createProcessorAsync (item, [this, insert, slot, item, state, bypass] (std::unique_ptr<juce::AudioProcessor> p, juce::String)
                {
                    if (p == nullptr || ! juce::isPositiveAndBelow (insert, (int) project.inserts.size())) return;
                    juce::MemoryBlock mb;
                    if (mb.fromBase64Encoding (state)) p->setStateInformation (mb.getData(), (int) mb.getSize());
                    engine.prepareProcessor (*p);
                    auto s = std::make_unique<FxSlot>();
                    s->name = item.name; s->bypass = bypass;
                    s->builtinId = item.kind == LoadableItem::BuiltinEffect ? item.id : juce::String();
                    if (item.kind == LoadableItem::PluginEffect) s->pluginDesc = std::make_unique<juce::PluginDescription> (item.desc);
                    s->processor = std::move (p);
                    const juce::ScopedLock sl (project.lock);
                    project.inserts[(size_t) insert]->fx[(size_t) slot] = std::move (s);
                });
            }

        if (auto* d = root->getChildByName ("DJ")) dj.dawCrossfaderSide = d->getIntAttribute ("crossfaderSide");

        history.clear();
        project.dirty = false;
        selectChannel (0);
        status (L ("Projet ouvert : ", "Project opened: ") + f.getFileName());
        changed();
        return true;
    }

    void Studio::exportWav (const juce::File& f)
    {
        const bool song = ! project.clips.empty();
        const auto oldMode = engine.playMode.load();
        engine.playMode = song ? PlayMode::Song : PlayMode::Pattern;
        const double sr = engine.getSampleRate() > 0 ? engine.getSampleRate() : 44100.0;
        const int ticks = song ? project.songLengthTicks() : (project.currentPattern() ? project.currentPattern()->lengthTicks : TICKS_PER_BAR);
        const double seconds = ticks * 60.0 / (project.bpm.load() * PPQ) + 2.0;
        const int total = (int) (seconds * sr);

        deviceManager.removeAudioCallback (&engine);
        engine.beginOffline (sr, 512);

        f.deleteFile();
        std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> writer;
        if (os != nullptr)
            writer.reset (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
        if (writer != nullptr)
        {
            os.release();
            juce::AudioBuffer<float> buf (2, 4096);
            for (int done = 0; done < total; done += 4096)
            {
                const int n = std::min (4096, total - done);
                buf.clear();
                engine.renderOffline (buf, n);
                writer->writeFromAudioSampleBuffer (buf, 0, n);
            }
            writer.reset();
            status (L ("Export termine : ", "Export finished: ") + f.getFileName());
        }
        else status (L ("Impossible d'ecrire ", "Could not write ") + f.getFullPathName());

        engine.endOffline();
        engine.playMode = oldMode;
        deviceManager.addAudioCallback (&engine);
    }

    //==============================================================================
    void Studio::loadDeck (int deck, const juce::File& f, std::function<void()> onLoaded)
    {
        touchDeck (deck);   // deck touche en dernier (touch strip du Push = son tempo)
        if (! Library::isAudioFile (f)) return;
        // comme Rekordbox : on ne remplace pas le morceau qui passe à l'antenne
        if (deckOnAir (deck)) { status ("Deck " + juce::String (deck == 0 ? "A" : "B") + L (" a l'antenne : arretez-le avant de charger", " is on air: stop it before loading")); return; }
        if (previewing != juce::File()) stopPreview();         // charger sur un deck arrête l'écoute (comme Rekordbox)
        if (deck != DJEngine::prepDeck) dj.deckP.playing = false;
        deckStatus[deck] = L ("Analyse...", "Analysing...");
        status (L ("Chargement deck ", "Loading deck ") + deckName (deck) + " : " + f.getFileName());
        changed();
        loaderPool.addJob ([this, deck, f, onLoaded]
        {
            // grille analysée au préalable (collection) : pas de détection pendant le chargement
            const auto known = library->info (f);
            const bool hasGrid = known.bpm > 0 && (known.gridEdited || known.gridVersion >= gridAnalysisVersion);
            auto t = loadTrack (f, formats, hasGrid ? known.bpm : std::max (0.0, known.rbBpm));   // sinon : prepareGrid
            if (t != nullptr) library->prepareGrid (*t);
            juce::MessageManager::callAsync ([this, deck, t, onLoaded]
            {
                if (deck == liveDeck && isLiveCapturing() && t != nullptr) stopLiveCapture (L ("deck remplace", "deck replaced"));
                saveDeckCues (deck);
                auto& d = dj.deck (deck);
                if (t != nullptr)
                {
                    library->trackLoaded (*t);
                }
                d.playing = false;
                juce::String syncNote;
                if (t != nullptr && (deck == 0 || deck == 1))
                {
                    auto& o = dj.deck (1 - deck);
                    // 1) le deck qu'on charge était MASTER et l'autre deck joue : le MASTER passe à celui qui joue (SYNC coupé,
                    //    il garde exactement son BPM). Sinon, dès que le nouveau morceau partirait, son BPM deviendrait
                    //    celui du set et le deck qui joue (en SYNC) changerait de tempo d'un coup.
                    if (d.isMaster.load() && o.playing.load() && o.getTrack() != nullptr && o.getTrack()->bpm > 0)
                    {
                        o.setSync (false, 0.0);
                        dj.setMaster (1 - deck);
                        dj.dawFollowsMaster = true;
                        syncNote << "   |   MASTER -> deck " << deckName (1 - deck) << L (" (il joue)", " (it is playing)");
                    }
                    // 2) nouveau morceau : SYNC coupé (on le remet à la main) ; le fader de tempo, qui ne faisait que
                    //    suivre le SYNC, revient à 0 % : le morceau part à son BPM d'origine
                    if (d.syncOn.load())
                    {
                        d.syncOn = false;
                        if (! d.isMaster.load()) d.tempoSlider = 0.0f;
                        syncNote << "   |   SYNC " << deckName (deck) << L (" coupe (nouveau morceau)", " off (new track)");
                    }
                }
                d.setTrack (t);
                if (applyPlayBpm (deck))
                    syncNote << L ("   |   BPM DE JEU ", "   |   PLAY BPM ") << juce::String (d.effectiveBpm (project.bpm.load()), 2) << L (" (origine ", " (original ") << juce::String (t->bpm, 2) << ")";
                d.keyShift = 0;
                d.padFx = 0;
                d.autoGain = (t != nullptr && dj.autoGainOn.load()) ? t->autoGainDb() : 0.0f;
                restoreDeckCues (deck);
                audibleSecs[deck] = 0; countedPlay[deck] = false;
                deckStatus[deck] = t != nullptr ? juce::String() : L ("Echec du chargement", "Loading failed");
                if (t != nullptr)
                {
                    juce::String msg = "Deck " + deckName (deck) + " : " + t->title + "  " + juce::String (t->bpm, 2) + " BPM  "
                                       + Keys::camelot (t->key) + "  " + juce::String (t->lufs, 1) + " LUFS";
                    // enchaînements prévus en préparation
                    if (deck != DJEngine::prepDeck)
                        if (const auto nx = plannedNextText (t->file); nx.isNotEmpty()) msg << L ("   |   ENSUITE (prevu) : ", "   |   NEXT (planned): ") << nx;
                    status (msg + syncNote);
                    if (syncNote.isNotEmpty() && push) push->flashMessage (syncNote.fromFirstOccurrenceOf ("|", false, false).trim());
                }
                if (t != nullptr && onLoaded) onLoaded();
                if (deck != DJEngine::prepDeck) updateLibraryReference();     // enchaînements prévus rangés tout de suite
                changed();
            });
        });
    }

    void Studio::savePush2Map()
    {
        if (isTestInstance()) return;
        if (auto x = push2Map.toXml()) settings->setValue ("push2DJMap", x.get());
        settings->saveIfNeeded();
    }

    int Studio::samplerLoopState (int loop, juce::String* name) const
    {
        juce::StringArray names;
        bool playing = false, queued = false, any = false;
        const juce::ScopedLock sl (project.lock);
        for (auto& c : project.channels)
        {
            const int pid = project.sessionSlot (c->id, loop);
            if (pid < 0) continue;
            any = true;
            if (auto* p = project.patternById (pid)) names.addIfNotAlreadyThere (p->name);
            const int ps = c->playingScene.load(), qs = c->queuedScene.load();
            if (ps == loop && qs != -2) playing = true;
            if ((qs == loop && ps != loop) || (ps == loop && qs == -2)) queued = true;
        }
        if (name != nullptr) *name = names.joinIntoString (" + ");
        return ! any ? 0 : queued ? 3 : playing ? 2 : 1;
    }

    void Studio::toggleSamplerLoop (int loop)
    {
        juce::String name;
        const int st = samplerLoopState (loop, &name);
        if (st == 0) { status (L ("Boucle ", "Loop ") + juce::String (loop + 1) + L (" vide : onglet SAMPLER & BOUCLES de la vue DJ", " empty: SAMPLER & LOOPS tab in the DJ view")); return; }
        bool queuedLaunch = false;
        {
            const juce::ScopedLock sl (project.lock);
            for (auto& c : project.channels)
                if (c->queuedScene.load() == loop && c->playingScene.load() != loop) queuedLaunch = true;
        }
        // joue -> arrêt ; lancement en attente -> annulé ; arrêt en attente ou prête -> lancement
        const bool stop = st == 2 || queuedLaunch;
        {
            const juce::ScopedLock sl (project.lock);
            for (auto& c : project.channels)
            {
                if (project.sessionSlot (c->id, loop) < 0) continue;
                // chaque boucle se lance à part : les autres boucles continuent (superposition)
                if (stop)
                {
                    if (c->queuedScene.load() == loop && c->playingScene.load() != loop) c->queuedScene = -1;
                    else if (c->playingScene.load() == loop) engine.stopClip (c->id);
                }
                else engine.launchClip (c->id, loop);
            }
        }
        if (! stop && ! dj.dawFollowsMaster.load())
            status (L ("Attention : le DAW ne suit pas le deck MASTER (bouton MASTER d'un deck pour caler les boucles)", "Warning: the DAW is not following the MASTER deck (press a deck's MASTER button to sync the loops)"));
        else
            status ((stop ? L ("Arret de ", "Stopping ") : L ("Lancement de ", "Launching ")) + name + L (" a la prochaine mesure", " on the next bar"));
    }

    void Studio::playSamplerShot (int pad, bool down)
    {
        int id = -1;
        {
            const juce::ScopedLock sl (project.lock);
            if (juce::isPositiveAndBelow (pad, (int) project.channels.size())) id = project.channels[(size_t) pad]->id;
        }
        if (id < 0) return;
        playLive (id, down ? juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110) : juce::MidiMessage::noteOff (1, 60));
    }

    bool Studio::isFollowing (int d) const
    {
        if (d != 0 && d != 1) return false;
        auto& e = const_cast<DJEngine&> (dj);
        auto me = e.deck (d).getTrack(); auto other = e.deck (1 - d).getTrack();
        return me != nullptr && other != nullptr && library->nextOf (other->file).contains (me->file.getFullPathName());
    }

    Studio::TempoGlide Studio::tempoGlide (int d)
    {
        TempoGlide g;
        auto& me = dj.deck (d);
        auto& other = dj.deck (1 - d);
        const double daw = project.bpm.load();
        auto t = me.getTrack();
        auto o = other.getTrack();
        const juce::String md = d == 0 ? "A" : "B", od = d == 0 ? "B" : "A";
        if (t == nullptr || t->bpm <= 0)                       { g.why = L ("pas de morceau", "no track"); return g; }
        if (o == nullptr || o->bpm <= 0)                       { g.why = "deck " + od + L (" vide", " empty"); return g; }
        // l'autre deck suit celui-ci en SYNC : il bougerait avec lui, pas de cible
        if (other.syncOn.load() && ! other.isMaster.load() && me.isMaster.load()) { g.why = od + L (" suit ", " follows ") + md + L (" en SYNC", " in SYNC"); return g; }
        // ce deck est en SYNC : la barre part de son BPM actuel ; la bouger coupe SYNC sans saut (setTempoGlide)
        g.from = t->bpm;
        g.to = other.effectiveBpm (daw);
        g.now = me.effectiveBpm (daw);
        g.ok = true;
        if (std::abs (g.to - g.from) < 0.005) { g.same = true; g.amount = 1.0; return g; }
        g.amount = juce::jlimit (0.0, 1.0, (g.now - g.from) / (g.to - g.from));
        return g;
    }

    bool Studio::applyPlayBpm (int deck)
    {
        auto& d = dj.deck (deck);
        auto t = d.getTrack();
        if (t == nullptr || t->bpm <= 0) return false;
        const double play = library->info (t->file).playBpm;
        if (play <= 0) return false;
        if (d.syncOn.load() && ! d.isMaster.load()) return false;     // en SYNC : c'est le MASTER qui décide
        d.keyLock = true;                                              // Master Tempo : la hauteur ne change pas
        setDeckBpm (deck, play);
        return true;
    }

    juce::String Studio::setTrackPlayBpm (const juce::File& f, double bpm)
    {
        const auto e = library->info (f);
        if (e.bpm <= 0) return L ("BPM du morceau inconnu : analysez-le d'abord", "Track BPM unknown: analyse it first");
        if (bpm > 0) bpm = juce::jlimit (e.bpm * 0.5, e.bpm * 1.5, bpm);
        if (bpm > 0 && std::abs (bpm - e.bpm) < 0.005) bpm = 0.0;     // = BPM d'origine
        library->update (f, [bpm] (LibraryEntry& x) { x.playBpm = bpm; });
        // lecteur de préparation et decks à l'arrêt qui ont ce morceau : au nouveau tempo tout de suite
        for (int k : { (int) DJEngine::prepDeck, 0, 1 })
        {
            auto& d = dj.deck (k);
            auto t = d.getTrack();
            if (t == nullptr || t->file != f) continue;
            if (k != DJEngine::prepDeck && d.playing.load()) continue;  // un deck qui joue ne change jamais de tempo tout seul
            if (bpm > 0) applyPlayBpm (k);
            else if (! (d.syncOn.load() && ! d.isMaster.load())) setDeckBpm (k, t->bpm);
        }
        changed();
        const auto pct = bpm > 0 ? (bpm / e.bpm - 1.0) * 100.0 : 0.0;
        return bpm > 0 ? L ("BPM DE JEU : ", "PLAY BPM: ") + juce::String (bpm, 2) + L (" (origine ", " (original ") + juce::String (e.bpm, 2) + ", " + (pct >= 0 ? "+" : "") + juce::String (pct, 1)
                             + L (" %, hauteur inchangee) - le morceau se chargera a ce tempo", " %, pitch unchanged) - the track will load at this tempo")
                       : L ("BPM DE JEU : origine (", "PLAY BPM: original (") + juce::String (e.bpm, 2) + ")";
    }

    void Studio::setDeckBpm (int d, double target)
    {
        auto& deck = dj.deck (d);
        auto t = deck.getTrack();
        if (t == nullptr || t->bpm <= 0) return;
        target = juce::jlimit (t->bpm * 0.3, t->bpm * 2.0, target);
        // plage élargie si besoin (comme passer le slider de ±8 % à ±16 %, ±50 %…)
        static const float ranges[] = { 0.06f, 0.08f, 0.10f, 0.16f, 0.25f, 0.5f, 1.0f };
        const double need = std::abs (target / t->bpm - 1.0);
        if (need > deck.tempoRange.load() + 1e-6)
            for (float r : ranges) if (r + 1e-6 >= need) { deck.tempoRange = r; break; }
        deck.tempoSlider = juce::jlimit (-1.0f, 1.0f, (float) ((target / t->bpm - 1.0) / deck.tempoRange.load()));
    }

    void Studio::setTempoGlide (int d, double amount)
    {
        touchDeck (d);   // deck touche en dernier (touch strip du Push = son tempo)
        const auto g = tempoGlide (d);
        if (! g.ok) return;
        auto& deck = dj.deck (d);
        if (deck.syncOn.load() && ! deck.isMaster.load()) deck.setSync (false, 0);   // garde le BPM entendu, puis glisse
        setDeckBpm (d, g.from + juce::jlimit (0.0, 1.0, amount) * (g.to - g.from));
    }

    void Studio::toggleFollow (int d)
    {
        touchDeck (d);   // deck touche en dernier (touch strip du Push = son tempo)
        if (d != 0 && d != 1) return;
        auto me = dj.deck (d).getTrack(); auto other = dj.deck (1 - d).getTrack();
        const juce::String od = d == 0 ? "B" : "A";
        if (me == nullptr || other == nullptr) { status (L ("Chargez un morceau sur chaque deck : APRES ", "Load a track on each deck: AFTER ") + od + L (" note que ce morceau peut suivre celui du deck ", " marks this track as able to follow the one on deck ") + od); return; }
        if (library->nextOf (other->file).contains (me->file.getFullPathName()))
        {
            library->removeNext (other->file, me->file);
            status (L ("Enchainement retire : ", "Transition removed: ") + me->title + L (" ne suit plus ", " no longer follows ") + other->title);
        }
        else
        {
            library->addNext (other->file, { me->file });
            status (L ("Enchainement prevu : ", "Transition planned: ") + other->title + "  ->  " + me->title
                    + "   (" + juce::String (library->nextOf (other->file).size()) + L (" apres ce morceau ; re-cliquer pour retirer)", " after this track; click again to remove)"));
        }
    }

    juce::String Studio::plannedNextText (const juce::File& f, int maxItems) const
    {
        if (library == nullptr || f == juce::File()) return {};
        const auto nx = library->nextOf (f);
        juce::String s;
        for (int i = 0; i < nx.size() && i < maxItems; ++i)
        {
            const juce::File n (nx[i]);
            const auto e = library->info (n);
            s << (s.isEmpty() ? "" : "  /  ") << (e.title.isNotEmpty() ? e.title : n.getFileNameWithoutExtension());
            if (e.key >= 0) s << " (" << Keys::camelot (e.key) << ")";
        }
        if (nx.size() > maxItems) s << "  +" << (nx.size() - maxItems);
        return s;
    }

    bool Studio::toggleUpNext (const juce::File& f)
    {
        if (! f.existsAsFile()) return false;
        bool added = false;
        if (upNext.contains (f)) upNext.removeFirstMatchingValue (f);
        else { upNext.add (f); added = true; }
        changed();
        return added;
    }

    void Studio::moveUpNext (int index, int delta)
    {
        const int to = juce::jlimit (0, upNext.size() - 1, index + delta);
        if (juce::isPositiveAndBelow (index, upNext.size()) && to != index) { upNext.move (index, to); changed(); }
    }

    int Studio::freeDeck() const
    {
        const bool a = dj.deckA.playing.load(), b = dj.deckB.playing.load();
        if (a != b) return a ? 1 : 0;                       // celui qui ne joue pas
        if (! dj.deckA.hasTrack()) return 0;
        if (! dj.deckB.hasTrack()) return 1;
        if (const int m = dj.masterDeck.load(); m >= 0) return 1 - m;
        return dj.deckA.fader.load() <= dj.deckB.fader.load() ? 0 : 1;
    }

    void Studio::prepareNext (int deck)
    {
        const int d = deck >= 0 ? deck : freeDeck();
        auto& dk = dj.deck (d);
        const juce::String dn = d == 0 ? "A" : "B";
        if (dk.playing && dk.hasTrack() && dk.fader.load() > 0.05f && ! dk.cueOnly.load())
        {
            status ("Deck " + dn + L (" a l'antenne : baissez son volume (ou arretez-le) avant de preparer le suivant", " is on air: turn its volume down (or stop it) before preparing the next one"));
            return;
        }
        juce::File f;
        bool fromQueue = false;
        while (! upNext.isEmpty() && ! f.existsAsFile()) { f = upNext.removeAndReturn (0); fromQueue = true; }
        if (! f.existsAsFile()) f = library->entry (library->cursor.load()).file;
        if (! f.existsAsFile()) { status (L ("Rien a preparer : choisissez un morceau (BIBLIO) ou ajoutez-le A SUIVRE", "Nothing to prepare: pick a track (LIBRARY) or add it to UP NEXT")); return; }
        juce::ignoreUnused (fromQueue);

        dk.playing = false;
        // volume du deck inchangé (celui qu'on a réglé) ; CASQUE SEUL : on le relâche en salle avec le bouton CASQUE
        dk.pfl = true;             // au casque
        dk.cueOnly = true;
        loadDeck (d, f, [this, d]
        {
            auto& k = dj.deck (d);
            auto t = k.getTrack();
            const juce::String n = d == 0 ? "A" : "B";
            int m = dj.masterDeck.load();
            if (m < 0 && dj.deck (1 - d).hasTrack() && dj.deck (1 - d).playing.load()) { deckToMaster (1 - d); m = 1 - d; }
            juce::String info = "Deck " + n + L (" PRET : au casque seulement (CASQUE pour l'envoyer en salle)", " READY: headphones only (PHONES to send it to the main)");
            if (m >= 0 && m != d && t != nullptr && t->bpm > 0)
            {
                k.setSync (true, 0);
                info << ", SYNC " << juce::String (k.effectiveBpm (project.bpm.load()), 1) << " BPM";
                const int a = k.effectiveKey (project.bpm.load()), b = dj.deck (m).effectiveKey (project.bpm.load());
                if (a >= 0 && b >= 0)
                {
                    const int c = Keys::compatibility (a, b);
                    info << "  |  " << Keys::camelot (a) << L (" sur ", " on ") << Keys::camelot (b)
                         << (c <= 1 ? " : compatible" : c == 2 ? " : acceptable" : " : dissonant -> KEY SYNC");
                }
            }
            info << L ("  |  CUE = ecouter, PLAY = lancer", "  |  CUE = listen, PLAY = start");
            status (info);
            if (onDeckPrepared) onDeckPrepared (d, info);
        });
        changed();
    }

    juce::String Studio::toggleDeckCue (int d)
    {
        touchDeck (d);   // deck touche en dernier (touch strip du Push = son tempo)
        auto& k = dj.deck (d);
        const juce::String dn = d == 0 ? "A" : "B";
        juce::String m;
        if (! k.pfl.load())
        {
            // seul deck qu'on entend en salle : il y reste (la musique ne se coupe jamais par erreur)
            const bool alone = deckOnAir (d) && ! deckOnAir (1 - d);
            k.pfl = true;
            k.cueOnly = ! alone;
            m = alone ? "Deck " + dn + L (" au casque (reste en salle : seul deck qui joue)", " in headphones (stays on the speakers: only deck playing)")
                      : "Deck " + dn + L (" : CASQUE SEUL (hors salle)", ": PHONES ONLY (off the main)");
        }
        else
        {
            const bool wasOnly = k.cueOnly.load();
            k.pfl = false;
            k.cueOnly = false;
            m = "Deck " + dn + L (" : retour en salle", ": back on the speakers");
            juce::ignoreUnused (wasOnly);      // le volume du deck n'est jamais touché : il reste celui qu'on a réglé
            const float x = dj.crossfader.load();
            if ((d == 0 && x >= 0.95f) || (d == 1 && x <= -0.95f)) m << L (" - crossfader de l'autre cote !", " - crossfader is on the other side!");
            else if (k.fader.load() <= 0.05f) m << L (" - volume a 0", " - volume at 0");
        }
        status (m);
        return m;
    }

    void Studio::prepListen (const juce::File& f)
    {
        if (! Library::isAudioFile (f)) return;
        auto& p = dj.deckP;
        if (auto t = p.getTrack(); t != nullptr && t->file == f)
        {
            p.playPause();
            return;
        }
        if (previewing != juce::File()) stopPreview();
        p.syncOn = false; p.keyShift = 0; p.tempoSlider = 0.0f; p.pfl = false; p.cueOnly = false; p.fader = 1.0f;
        loadDeck (DJEngine::prepDeck, f, [this]
        {
            auto& k = dj.deckP;
            if (auto t = k.getTrack())
            {
                // départ sur le premier temps (ou le CUE enregistré)
                k.seekSeconds (std::max (0.0, k.cuePoint.load()));
                if (! k.playing.load()) k.playPause();
            }
        });
    }

    bool Studio::deckOnAir (int d) const
    {
        if (d != 0 && d != 1) return false;     // deck de préparation : jamais à l'antenne
        const auto& k = d == 0 ? dj.deckA : dj.deckB;
        if (! k.playing.load() || ! k.hasTrack() || k.fader.load() <= 0.05f || k.cueOnly.load()) return false;
        return d == 0 ? dj.crossfader.load() < 0.95f : dj.crossfader.load() > -0.95f;
    }

    //==============================================================================
    // DECK LIVE
    //==============================================================================
    juce::String Studio::startLiveCapture (int deck, const LiveSource& src, bool restartSpotify)
    {
        const juce::String dn = deck == 0 ? "A" : "B";
        if (! LiveCapture::isSupported()) return L ("La capture live demande macOS 14.2 ou plus recent", "Live capture requires macOS 14.2 or later");
        if (deckOnAir (deck)) return "Deck " + dn + L (" a l'antenne : choisissez l'autre deck", " is on air: choose the other deck");
        if (isLiveCapturing()) stopLiveCapture (L ("nouvelle capture", "new capture"));
        if (live == nullptr) live = std::make_unique<LiveCapture>();
        // Une nouvelle capture rend le son à la source précédente : si elle joue encore, elle partirait sur les enceintes
        if (live->isHolding() && live->sourceName() != src.name && live->heldSourcePlaying())
            return L ("Mettez d'abord ", "Pause ") + live->sourceName() + L (" en pause : sinon il repartirait sur les enceintes", " first: otherwise it would come back on the speakers");

        juce::String err;
        auto t = live->start (src, 12.0 * 60.0, err);
        if (t == nullptr) return err;
        t->title = src.name + " (live)";
        t->artist = L ("Capture de ", "Captured at ") + juce::Time::getCurrentTime().formatted ("%H:%M");
        liveSpotifyId = {};
        if (src.isSpotify && spotify::isRunning())
        {
            const auto info = restartSpotify ? spotify::restartAndPlay() : spotify::current();
            if (info.ok)
            {
                t->title = info.title;
                t->artist = info.artist;
                t->expectedSeconds = restartSpotify ? info.duration : std::max (0.0, info.duration - info.position);
                liveSpotifyId = info.id;
            }
        }

        saveDeckCues (deck);
        auto& d = dj.deck (deck);
        d.playing = false;
        d.setTrack (t);
        d.keyShift = 0;
        d.padFx = 0;
        d.autoGain = 0.0f;
        d.fader = 0.0f;            // comme PRÉPARER : volume 0, au casque
        d.pfl = true;
        restoreDeckCues (deck);
        audibleSecs[deck] = 0; countedPlay[deck] = false;
        deckStatus[deck] = {};
        liveDeck = deck;
        liveTrack = t;
        liveNextAnalysis = 6.0;
        liveNextSpotifyCheck = 3.0;
        liveAppliedBpm = -1;
        liveCueSet = false;
        status ("Deck " + dn + L (" LIVE : capture de ", " LIVE: capturing ") + src.name + L (" (casque, volume 0). PLAY quand vous voulez : "
                "plus vous attendez, plus vous avez d'avance", " (headphones, volume 0). Hit PLAY whenever you like: "
                "the longer you wait, the more lead you have"));
        changed();
        return {};
    }

    void Studio::stopLiveCapture (const juce::String& why)
    {
        if (live == nullptr || ! live->isRunning()) return;
        // Spotify : pause AVANT tout, sinon la suite partirait sur la sortie par défaut du Mac quand on rendra le son
        if (liveSpotifyId.isNotEmpty()) spotify::pause();
        live->stop();
        const auto secs = live->recordedSeconds();
        analyseLive (true);
        status (L ("Capture live terminee", "Live capture finished") + (why.isNotEmpty() ? " (" + why + ")" : juce::String()) + " : "
                + juce::String ((int) secs / 60) + ":" + juce::String ((int) secs % 60).paddedLeft ('0', 2) + L (" enregistrees", " recorded")
                + (live->isHolding() ? ", " + live->sourceName() + L (" reste coupe sur les enceintes", " stays muted on the speakers") : juce::String()));
        changed();
    }

    void Studio::liveTick()
    {
        if (live == nullptr || ! live->isRunning() || liveTrack == nullptr) return;
        const double rec = live->recordedSeconds();
        if (live->isFull()) { stopLiveCapture ("12 min maximum"); return; }

        if (liveSpotifyId.isNotEmpty())
        {
            if (liveTrack->expectedSeconds > 0 && rec > liveTrack->expectedSeconds + 3.0) { stopLiveCapture (L ("fin du morceau", "end of track")); return; }
            if (rec >= liveNextSpotifyCheck)
            {
                liveNextSpotifyCheck = rec + 2.0;
                const auto info = spotify::current();
                if (info.ok && info.id != liveSpotifyId) { stopLiveCapture (L ("Spotify est passe au morceau suivant", "Spotify moved on to the next track")); return; }
                if (info.ok && info.state != "playing" && info.duration > 0 && info.position >= info.duration - 1.5) { stopLiveCapture (L ("fin du morceau", "end of track")); return; }
            }
        }

        if (! liveAnalysing && rec >= liveNextAnalysis)
        {
            liveNextAnalysis = rec < 20 ? rec + 6 : rec < 90 ? rec + 15 : rec + 30;
            analyseLive (false);
        }
    }

    // Analyse de ce qui est déjà capturé : BPM + grille (tant que le deck n'est pas à l'antenne et que la grille
    // n'a pas été retouchée à la main), tonalité, loudness, phrases, auto-gain, point de cue
    void Studio::analyseLive (bool final)
    {
        auto t = liveTrack;
        if (t == nullptr) return;
        if (liveAnalysing) { if (final) liveNextAnalysis = -1; return; }   // -1 : analyse finale à relancer
        const int len = t->frames();
        if (len < (int) (t->sampleRate * 4)) return;
        liveAnalysing = true;
        loaderPool.addJob ([this, t, len]
        {
            const auto a = analyseTrackRange (*t, len);
            juce::MessageManager::callAsync ([this, t, a]
            {
                liveAnalysing = false;
                if (t != liveTrack) return;
                if (live != nullptr && live->getTrack() == t) live->normaliseWaveform();
                const int d = dj.deckA.getTrack() == t ? 0 : dj.deckB.getTrack() == t ? 1 : -1;
                const bool onAir = d >= 0 && deckOnAir (d);
                const bool userGrid = liveAppliedBpm >= 0
                                      && (std::abs (t->bpm - liveAppliedBpm) > 1e-6 || std::abs (t->firstBeat - liveAppliedFirst) > 1e-6);
                if (a.bpm > 0 && ! userGrid && ! onAir)
                {
                    t->bpm = a.bpm; t->firstBeat = a.firstBeat;
                    liveAppliedBpm = a.bpm; liveAppliedFirst = a.firstBeat;
                }
                if (a.key >= 0) t->key = a.key;
                t->lufs = a.lufs; t->peak = a.peak; t->energy = a.energy;
                t->computePhrases();
                if (d >= 0)
                {
                    auto& k = dj.deck (d);
                    if (! onAir && dj.autoGainOn.load()) k.autoGain = t->autoGainDb();
                    if (! liveCueSet && ! k.playing.load() && t->bpm > 0)
                    {
                        // point de cue sur le premier temps audible (sans hot cues : les phrases ne sont pas encore connues)
                        const bool keep = autoHotCues;
                        autoHotCues = false;
                        applyAutoCues (d);
                        autoHotCues = keep;
                        k.seekSeconds (k.cuePoint.load());
                        liveCueSet = true;
                    }
                }
                if (liveNextAnalysis < 0 && ! (live != nullptr && live->isRunning())) { liveNextAnalysis = 0; analyseLive (true); }
                changed();
            });
        });
    }

    void Studio::loadSelectedToDeck (int deck)
    {
        const auto e = library->entry (library->cursor.load());
        if (e.file.existsAsFile()) loadDeck (deck, e.file);
    }

    void Studio::deckToMaster (int di)
    {
        touchDeck (di);   // deck touche en dernier (touch strip du Push = son tempo)
        auto& deck = dj.deck (di);
        auto t = deck.getTrack();
        if (t == nullptr || t->bpm <= 0) return;
        dj.setMaster (di);
        dj.dawFollowsMaster = true;
        status ("Deck " + juce::String (di == 0 ? "A" : "B") + L (" MASTER : le DAW, le Push et l'horloge MIDI suivent (", " MASTER: the DAW, the Push and the MIDI clock follow (")
                + juce::String (deck.effectiveBpm (project.bpm.load()), 2) + " BPM)");
        changed();
    }

    //==============================================================================
    // Pads de performance
    static const double padLoopSizes[] = { 0.25, 0.5, 1, 2, 4, 8, 16, 32 };
    static const double padJumps[] = { -1, 1, -2, 2, -4, 4, -8, 8 };
    static const int padKeyShifts[] = { -3, -2, -1, 0, 1, 2, 3, 99 };

    void Studio::setPadMode (int deck, int mode)
    {
        touchDeck (deck);   // deck touche en dernier (touch strip du Push = son tempo)
        dj.deck (deck).padMode = juce::jlimit (0, 7, mode);
        changed();
    }

    void Studio::djPad (int di, int mode, int pad, bool down, bool shift)
    {
        touchDeck (di);   // deck touche en dernier (touch strip du Push = son tempo)
        if (! juce::isPositiveAndBelow (pad, 8) || ! juce::isPositiveAndBelow (di, 2)) return;
        auto& deck = dj.deck (di);
        switch ((PadMode) mode)
        {
            case PadMode::HotCue:
                if (down) deck.hotCue (pad, shift); else deck.hotCueUp (pad);
                break;
            case PadMode::Keyboard:
                // comme Rekordbox : le hot cue choisi (dernier pressé) rejoué à 8 hauteurs ; SHIFT = octave en dessous
                if (down) deck.keyboardPlay (shift ? pad - 8 : pad);
                break;
            case PadMode::BeatLoop:
                if (down) deck.beatLoop (padLoopSizes[pad] * (shift ? 0.125 : 1.0));
                break;
            case PadMode::PadFx1:
            case PadMode::PadFx2:
            {
                const auto& bank = padFxBank (mode == (int) PadMode::PadFx1 ? 0 : 1);
                // SHIFT + BACKSPIN = backspin long (2 mesures au lieu d'1)
                const auto& slot = bank[(size_t) pad];
                if (down) deck.padFxDown (slot.type, slot.beats * (shift && slot.type == PadFxType::Backspin ? 2.0 : 1.0));
                else if (deck.padFx.load() == (int) bank[(size_t) pad].type) deck.padFxUp();
                break;
            }
            case PadMode::BeatJump:
                if (down) deck.beatJump (padJumps[pad] * (shift ? 16.0 : 1.0) * deck.jumpMultiplier.load());
                break;
            case PadMode::Sampler:
            {
                const int idx = di * 8 + pad;
                const juce::ScopedLock sl (project.lock);
                if (juce::isPositiveAndBelow (idx, (int) project.channels.size()))
                {
                    const int chId = project.channels[(size_t) idx]->id;
                    if (shift && down) { juce::MessageManager::callAsync ([this, idx] { selectChannel (idx); }); break; }
                    if (down) playLive (chId, juce::MidiMessage::noteOn (1, 60, (juce::uint8) 110));
                    else playLive (chId, juce::MidiMessage::noteOff (1, 60));
                }
                break;
            }
            case PadMode::KeyShift:
                if (! down) break;
                if (padKeyShifts[pad] == 99) deckKeySync (di);
                else if (shift) deck.keyShift = juce::jlimit (-12, 12, deck.keyShift.load() + (pad < 3 ? -12 : pad > 3 ? 12 : 0));
                else deck.keyShift = padKeyShifts[pad];
                break;
        }
        if (down) deck.padMode = mode;
    }

    juce::String Studio::padLabel (int di, int mode, int pad) const
    {
        auto& deck = const_cast<DJEngine&> (dj).deck (di);
        switch ((PadMode) mode)
        {
            case PadMode::HotCue:   return juce::String::charToString ((juce::juce_wchar) ('A' + pad));
            case PadMode::Keyboard: return (pad > 0 ? "+" : "") + juce::String (pad);
            case PadMode::BeatLoop:
            {
                const double b = padLoopSizes[pad];
                return b < 1 ? "1/" + juce::String (juce::roundToInt (1.0 / b)) : juce::String (juce::roundToInt (b));
            }
            case PadMode::PadFx1:   return padFxBank (0)[(size_t) pad].name;
            case PadMode::PadFx2:   return padFxBank (1)[(size_t) pad].name;
            case PadMode::BeatJump: return juce::String (padJumps[pad] < 0 ? "<" : "") + juce::String (std::abs ((int) padJumps[pad])) + (padJumps[pad] > 0 ? ">" : "");
            case PadMode::Sampler:
            {
                const int idx = di * 8 + pad;
                return juce::isPositiveAndBelow (idx, (int) project.channels.size()) ? project.channels[(size_t) idx]->name.substring (0, 8) : juce::String ("-");
            }
            case PadMode::KeyShift:
                return padKeyShifts[pad] == 99 ? juce::String ("SYNC") : padKeyShifts[pad] == 0 ? juce::String ("0")
                     : (padKeyShifts[pad] > 0 ? "+" : "") + juce::String (padKeyShifts[pad]);
        }
        juce::ignoreUnused (deck);
        return {};
    }

    juce::Colour Studio::padColour (int di, int mode, int pad) const
    {
        auto& deck = const_cast<DJEngine&> (dj).deck (di);
        switch ((PadMode) mode)
        {
            case PadMode::HotCue:
            {
                static const juce::uint32 c[] = { 0xff28e214, 0xffe6262c, 0xffff8c00, 0xffffe600, 0xff1f8fff, 0xffb432ff, 0xff00e6c8, 0xffff3cb4 };
                return deck.hotCues[(size_t) pad].load() >= 0 ? juce::Colour (c[pad]) : juce::Colours::transparentBlack;
            }
            case PadMode::Keyboard: return juce::Colour (0xffd04de0).withMultipliedBrightness (pad == 0 ? 1.0f : 0.6f);
            case PadMode::BeatLoop: return juce::Colour (0xffe0a020);
            case PadMode::PadFx1:   return juce::Colour (0xff3aa0ff);
            case PadMode::PadFx2:   return juce::Colour (0xff35d0a0);
            case PadMode::BeatJump: return juce::Colour (0xff9a6cff);
            case PadMode::Sampler:
            {
                const int idx = di * 8 + pad;
                return juce::isPositiveAndBelow (idx, (int) project.channels.size()) ? project.channels[(size_t) idx]->colour : juce::Colours::transparentBlack;
            }
            case PadMode::KeyShift: return padKeyShifts[pad] == 99 ? juce::Colour (0xff40e070) : juce::Colour (0xffe05050).interpolatedWith (juce::Colour (0xff5080ff), (pad / 6.0f));
        }
        return juce::Colours::transparentBlack;
    }

    bool Studio::padActive (int di, int mode, int pad) const
    {
        auto& deck = const_cast<DJEngine&> (dj).deck (di);
        auto t = deck.getTrack();
        switch ((PadMode) mode)
        {
            case PadMode::HotCue:   return false;
            case PadMode::Keyboard: return deck.keyShift.load() == pad;
            case PadMode::BeatLoop:
                return t != nullptr && deck.loopActive.load()
                       && std::abs ((deck.loopEnd.load() - deck.loopStart.load()) - padLoopSizes[pad] * t->beatSeconds()) < 0.002;
            case PadMode::PadFx1:   return deck.padFx.load() == (int) padFxBank (0)[(size_t) pad].type && std::abs (deck.padFxBeats.load() - padFxBank (0)[(size_t) pad].beats) < 1e-6;
            case PadMode::PadFx2:   return deck.padFx.load() == (int) padFxBank (1)[(size_t) pad].type && std::abs (deck.padFxBeats.load() - padFxBank (1)[(size_t) pad].beats) < 1e-6;
            case PadMode::BeatJump: return false;
            case PadMode::Sampler:  return false;
            case PadMode::KeyShift: return padKeyShifts[pad] != 99 && deck.keyShift.load() == padKeyShifts[pad];
        }
        return false;
    }

    juce::String Studio::deckSetDownbeatHere (int di)
    {
        auto& deck = dj.deck (di);
        auto t = deck.getTrack();
        const juce::String dn = deckName (di);
        if (t == nullptr) return "Deck " + dn + L (" : pas de morceau", ": no track");
        gridAnchor[di] = deck.positionSeconds();          // repère pour FIN MESURE ICI / AFFINER ICI
        gridAnchorTrack[di] = t.get();
        if (t->bpm <= 0)
        {
            const auto msg = "Deck " + dn + L (" : temps 1 note a ", ": beat 1 marked at ") + juce::String (gridAnchor[di], 3)
                             + L (" s - placez maintenant le curseur sur le temps 1 de la mesure suivante, puis FIN MESURE ICI", " s - now put the cursor on beat 1 of the next bar, then BAR END HERE");
            status (msg);
            return msg;
        }
        deck.gridSetDownbeatHere();
        saveDeckCues (di);
        if (t->file != juce::File())
        {
            const double bpm = t->bpm, first = t->firstBeat;
            library->update (t->file, [=] (LibraryEntry& e) { e.gridEdited = true; e.bpm = bpm; e.firstBeat = first; });
        }
        const auto msg = "Deck " + dn + L (" : grille recalee, temps 1 a ", ": grid realigned, beat 1 at ") + juce::String (deck.positionSeconds(), 3) + " s";
        status (msg);
        return msg;
    }

    double Studio::gridAnchorFor (int di) const
    {
        auto t = const_cast<DJEngine&> (dj).deck (di).getTrack();
        return t != nullptr && gridAnchorTrack[di] == t.get() ? gridAnchor[di] : -1.0;
    }

    void Studio::applyManualGrid (int di, double bpm, double anchor)
    {
        auto& deck = dj.deck (di);
        auto t = deck.getTrack();
        if (t == nullptr) return;
        const double bar = 240.0 / bpm;
        t->bpm = bpm;
        t->firstBeat = anchor - bar * std::floor (anchor / bar);     // le repère reste un temps 1
        t->computePhrases();
        saveDeckCues (di);
        if (t->file != juce::File())
        {
            const double first = t->firstBeat;
            library->update (t->file, [=] (LibraryEntry& e) { e.gridEdited = true; e.bpm = bpm; e.firstBeat = first; });
        }
        changed();
    }

    juce::String Studio::deckSetBarEndHere (int di)
    {
        auto& deck = dj.deck (di);
        auto t = deck.getTrack();
        const juce::String dn = deckName (di);
        if (t == nullptr) return "Deck " + dn + L (" : pas de morceau", ": no track");
        auto fail = [this] (const juce::String& m) { status (m); return m; };
        const double anchor = gridAnchorFor (di);
        if (anchor < 0) return fail (L ("Placez d'abord le curseur sur le temps 1 d'une mesure et cliquez TEMPS 1 ICI", "First put the cursor on beat 1 of a bar and click BEAT 1 HERE"));
        const double dt = deck.positionSeconds() - anchor;
        if (dt < 0.8 || dt > 6.0)
            return fail (L ("FIN MESURE ICI : ", "BAR END HERE: ") + juce::String (dt, 2) + L (" s apres le TEMPS 1 - placez le curseur sur le temps 1 de la mesure SUIVANTE "
                         "(entre 0,8 et 6 s plus loin)", " s after BEAT 1 - put the cursor on beat 1 of the NEXT bar "
                         "(between 0.8 and 6 s later)"));
        const double old = t->bpm, bpm = 240.0 / dt;
        applyManualGrid (di, bpm, anchor);
        return fail ("Deck " + dn + L (" : BPM ", ": BPM ") + (old > 0 ? juce::String (old, 2) : juce::String ("-")) + " -> " + juce::String (bpm, 2)
                     + L (" (1 mesure). Pour plus de precision : un temps 1 bien plus loin, puis AFFINER ICI", " (1 bar). For more precision: a beat 1 much further on, then REFINE HERE"));
    }

    juce::String Studio::deckRefineBpmHere (int di)
    {
        auto& deck = dj.deck (di);
        auto t = deck.getTrack();
        const juce::String dn = deckName (di);
        auto fail = [this] (const juce::String& m) { status (m); return m; };
        if (t == nullptr || t->bpm <= 0) return fail ("Deck " + dn + L (" : pas encore de BPM (TEMPS 1 ICI puis FIN MESURE ICI)", ": no BPM yet (BEAT 1 HERE then BAR END HERE)"));
        double anchor = gridAnchorFor (di);
        const bool noAnchor = anchor < 0;
        if (noAnchor) anchor = t->firstBeat;                             // sans repère : le temps 1 de la grille
        const double dt = deck.positionSeconds() - anchor;
        const double bar = 240.0 / t->bpm;
        const double bars = std::round (std::abs (dt) / bar);
        if (bars < 2) return fail (L ("AFFINER ICI : allez plus loin (au moins 4 mesures apres le TEMPS 1, sur un temps 1)", "REFINE HERE: go further (at least 4 bars after BEAT 1, on a beat 1)"));
        const double old = t->bpm, bpm = 240.0 * bars / std::abs (dt);
        const double errMs = (std::abs (dt) - bars * bar) * 1000.0;     // décalage de l'ancienne grille à cet endroit
        applyManualGrid (di, bpm, anchor);
        return fail ("Deck " + dn + L (" : BPM ", ": BPM ") + juce::String (old, 3) + " -> " + juce::String (bpm, 3) + L (" sur ", " over ") + juce::String ((int) bars)
                     + L (" mesures (l'ancienne grille etait a ", " bars (the old grid was ") + juce::String (errMs, 0) + L (" ms)", " ms off)")
                     + (noAnchor ? L (" - repere : premier temps de la grille", " - reference: first beat of the grid") : juce::String()));
    }

    juce::String Studio::setTrackBpm (const juce::File& f, double bpm)
    {
        bpm = juce::jlimit (40.0, 300.0, bpm);
        const auto e = library->info (f);
        const auto name = e.title.isNotEmpty() ? e.title : f.getFileNameWithoutExtension();
        library->update (f, [=] (LibraryEntry& x) { x.bpm = bpm; x.gridEdited = true; });   // jamais remplacé par l'analyse
        for (int d : { 0, 1, (int) DJEngine::prepDeck })
        {
            auto& deck = dj.deck (d);
            if (auto t = deck.getTrack(); t != nullptr && t->file == f)
            {
                deck.gridSetBpm (bpm);
                saveDeckCues (d);
            }
        }
        const auto msg = name + " : " + juce::String (bpm, 2) + L (" BPM (saisi a la main)", " BPM (entered manually)");
        status (msg);
        changed();
        return msg;
    }

    juce::String Studio::deckSyncAll (int di)
    {
        auto& deck = dj.deck (di);
        auto& other = dj.deck (1 - di);
        const juce::String dn = di == 0 ? "A" : "B", on = di == 0 ? "B" : "A";
        auto t = deck.getTrack(), to = other.getTrack();
        if (t == nullptr || to == nullptr) return L ("SYNC + TON : chargez les deux decks", "SYNC + KEY: load both decks");
        // tempo : l'autre deck mène, celui-ci le suit (calé sur les temps)
        if (dj.masterDeck.load() != 1 - di) deckToMaster (1 - di);
        const double cb = engine.getClockBeats();
        deck.setSync (true, cb - std::floor (cb));
        deck.keyLock = true;       // le tempo change, pas la hauteur
        // tonalité : même tonalité (ou relative) que l'autre deck, au plus près (octaves repliées)
        const double bpm = project.bpm.load();
        const int target = other.effectiveKey (bpm);
        juce::String msg = "SYNC " + dn + L (" sur ", " to ") + on + L (" : ", ": ") + juce::String (other.effectiveBpm (bpm), 2) + " BPM";
        if (t->key >= 0 && target >= 0)
        {
            const int before = deck.effectiveKey (bpm);
            const int gap = Keys::semitoneDiff (before, target);
            deck.keyShift = juce::jlimit (-12, 12, deck.keyShift.load() + gap);
            msg << L (", ton ", ", key ") << Keys::camelot (before) << " -> " << Keys::camelot (deck.effectiveKey (bpm))
                << " (" << (deck.keyShift.load() > 0 ? "+" : "") << deck.keyShift.load() << L (" demi-ton", " semitone") << (std::abs (deck.keyShift.load()) > 1 ? "s" : "") << ")";
            if (std::abs (gap) >= 4) msg << L (" : grand ecart, son modifie", ": big jump, sound altered");
        }
        else msg << L (", tonalite inconnue", ", key unknown");
        status (msg);
        changed();
        return msg;
    }

    void Studio::deckKeySync (int di)
    {
        touchDeck (di);   // deck touche en dernier (touch strip du Push = son tempo)
        auto& deck = dj.deck (di);
        auto& other = dj.deck (1 - di);
        const double bpm = project.bpm.load();
        const int target = other.effectiveKey (bpm);
        auto t = deck.getTrack();
        if (t == nullptr || t->key < 0 || target < 0) { status (L ("KEY SYNC : tonalite inconnue", "KEY SYNC: key unknown")); return; }
        deck.keySyncTo (target, bpm);
        status ("KEY SYNC deck " + juce::String (di == 0 ? "A" : "B") + " : " + Keys::camelot (t->key) + " -> "
                + Keys::camelot (deck.effectiveKey (bpm)) + " (" + (deck.keyShift.load() > 0 ? "+" : "") + juce::String (deck.keyShift.load())
                + L (" demi-tons), compatible avec ", " semitones), compatible with ") + Keys::camelot (target));
        changed();
    }

    void Studio::deckCensor (int di, bool down)
    {
        touchDeck (di);   // deck touche en dernier (touch strip du Push = son tempo)
        auto& deck = dj.deck (di);
        static bool slipBefore[2] {};
        if (down) { slipBefore[di] = deck.slip.load(); deck.slip = true; deck.setReverse (true); }
        else { deck.setReverse (false); deck.slip = slipBefore[di]; }
    }

    //==============================================================================
    // Enregistrement du mix
    juce::File Studio::recordingsDir() const
    {
        return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("PushDJ Recordings");
    }

    bool Studio::isRecordingMix() const { return engine.isMixRecording(); }
    double Studio::mixRecordSeconds() const { return engine.mixRecordedSeconds(); }

    void Studio::toggleMixRecording()
    {
        if (engine.isMixRecording())
        {
            engine.stopMixRecording();
            // liste des morceaux : .txt lisible + .cue (importable dans les logiciels de mix / Mixcloud)
            juce::String txt, cue;
            cue << "TITLE \"" << mixFile.getFileNameWithoutExtension() << "\"\nFILE \"" << mixFile.getFileName() << "\" WAVE\n";
            for (size_t i = 0; i < mixTracklist.size(); ++i)
            {
                const auto& e = mixTracklist[i];
                const int s = (int) e.seconds;
                txt << juce::String::formatted ("%02d:%02d:%02d  ", s / 3600, (s / 60) % 60, s % 60)
                    << (e.artist.isNotEmpty() ? e.artist + " - " : juce::String()) << e.title << "\n";
                const int frames = (int) (e.seconds * 75.0);
                cue << juce::String::formatted ("  TRACK %02d AUDIO\n", (int) i + 1)
                    << "    TITLE \"" << e.title << "\"\n    PERFORMER \"" << e.artist << "\"\n"
                    << juce::String::formatted ("    INDEX 01 %02d:%02d:%02d\n", frames / (75 * 60), (frames / 75) % 60, frames % 75);
            }
            mixFile.withFileExtension ("txt").replaceWithText (txt);
            mixFile.withFileExtension ("cue").replaceWithText (cue);
            status (L ("Mix enregistre : ", "Mix saved: ") + mixFile.getFullPathName() + " (" + juce::String ((int) mixTracklist.size()) + L (" morceaux)", " tracks)"));
            mixFile.revealToUser();
        }
        else
        {
            mixFile = recordingsDir().getChildFile ("Mix " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %Hh%M") + ".wav");
            mixTracklist.clear();
            if (engine.startMixRecording (mixFile))
            {
                // les morceaux déjà à l'antenne ouvrent la liste
                for (int d = 0; d < 2; ++d)
                    if (auto t = dj.deck (d).getTrack(); t != nullptr && dj.deck (d).playing.load())
                        mixTracklist.push_back ({ 0.0, t->title, t->artist });
                status (L ("Enregistrement du mix : ", "Recording mix: ") + mixFile.getFileName());
            }
            else status (L ("Impossible d'enregistrer dans ", "Could not record to ") + mixFile.getFullPathName());
        }
        changed();
    }

    //==============================================================================
    // Collection : cues, grille, historique
    void Studio::saveDeckCues (int d)
    {
        auto& deck = dj.deck (d);
        auto t = deck.getTrack();
        if (t == nullptr || t->file == juce::File()) return;    // deck LIVE : rien à enregistrer dans la collection
        const auto sig = deck.cueSignature();
        if (sig == cueSig[d]) return;
        cueSig[d] = sig;
        const double cue = deck.cuePoint.load();
        std::array<double, 8> hot;
        for (size_t i = 0; i < 8; ++i) hot[i] = deck.hotCues[i].load();
        const auto mem = deck.memoryCues;
        const double bpm = t->bpm, first = t->firstBeat;
        library->update (t->file, [=] (LibraryEntry& e)
        {
            e.hasCues = true;
            e.cue = cue; e.hot = hot; e.mem = mem;
            if (e.analysed && (std::abs (e.bpm - bpm) > 1e-4 || std::abs (e.firstBeat - first) > 1e-4)) e.gridEdited = true;
            e.bpm = bpm; e.firstBeat = first;
        });
    }

    void Studio::restoreDeckCues (int d)
    {
        auto& deck = dj.deck (d);
        auto t = deck.getTrack();
        if (t == nullptr) return;
        for (auto& h : deck.hotCues) h = -1.0;
        deck.memoryCues.clear();
        deck.cuePoint = 0.0;
        if (t->file == juce::File()) { cueSig[d] = deck.cueSignature(); return; }
        const auto e = library->info (t->file);
        if (e.hasCues)
        {
            deck.cuePoint = e.cue;
            for (size_t i = 0; i < 8; ++i) deck.hotCues[i] = e.hot[i];
            deck.memoryCues = e.mem;
        }
        else applyAutoCues (d);
        deck.seekSeconds (deck.cuePoint.load());
        cueSig[d] = deck.cueSignature();
    }

    // Morceau jamais préparé : cue sur le premier temps audible, hot cues sur les changements de phrase
    void Studio::applyAutoCues (int d)
    {
        auto& deck = dj.deck (d);
        auto t = deck.getTrack();
        if (t == nullptr) return;
        const int len = t->frames();
        int first = 0;
        for (int i = 0; i < len; i += 64)
            if (std::abs (t->audio.getSample (0, i)) + std::abs (t->audio.getSample (1, i)) > 0.03f) { first = i; break; }
        double c = first / t->sampleRate;
        if (t->bpm > 0)
        {
            const double bs = t->beatSeconds();
            c = t->firstBeat + std::floor ((c - t->firstBeat) / bs + 0.25) * bs;   // temps le plus proche (en arrière si on est juste après)
            if (c < 0) c += bs;
        }
        deck.cuePoint = std::max (0.0, c);
        if (! autoHotCues || t->phrases.empty()) return;
        int k = 0;
        PhraseType last = (PhraseType) -1;
        for (auto& p : t->phrases)
        {
            if (k >= 8) break;
            if (p.type == last) continue;
            last = p.type;
            if (p.start < 0.5 && k == 0) { deck.hotCues[0] = deck.cuePoint.load(); ++k; continue; }
            deck.hotCues[(size_t) k++] = p.start;
        }
    }

    void Studio::updateLibraryReference()
    {
        {
            // morceaux chargés : leurs enchaînements prévus sont rangés sous eux dans la liste
            auto ta = dj.deckA.getTrack(); auto tb = dj.deckB.getTrack();
            library->setLoadedTracks (ta != nullptr ? ta->file : juce::File(), tb != nullptr ? tb->file : juce::File());
        }
        int m = dj.masterDeck.load();
        if (m < 0) m = dj.deckA.playing.load() ? 0 : dj.deckB.playing.load() ? 1 : (dj.deckA.hasTrack() ? 0 : 1);
        auto& deck = dj.deck (m);
        auto t = deck.getTrack();
        if (t == nullptr) return;
        const double bpm = project.bpm.load();
        library->setReference (t->file, deck.effectiveKey (bpm), deck.effectiveBpm (bpm), t->energy);
    }

    // Un morceau compte comme "joué" après 30 s audibles en salle (historique, compteur, liste du mix)
    void Studio::trackPlayCounts()
    {
        const float x = (dj.crossfader.load() + 1.0f) * 0.5f;
        for (int d = 0; d < 2; ++d)
        {
            auto& deck = dj.deck (d);
            auto t = deck.getTrack();
            if (t == nullptr || ! deck.playing.load() || countedPlay[d]) continue;
            const float xg = d == 0 ? std::min (1.0f, 2.0f * (1.0f - x)) : std::min (1.0f, 2.0f * x);
            if (deck.fader.load() * xg < 0.15f) continue;
            audibleSecs[d] += 1.0 / 30.0;
            if (audibleSecs[d] >= 30.0)
            {
                countedPlay[d] = true;
                if (t->file != juce::File()) library->markPlayed (t->file);
                if (engine.isMixRecording())
                {
                    const double at = std::max (0.0, engine.mixRecordedSeconds() - 30.0);
                    bool already = false;
                    for (auto& e : mixTracklist) already |= e.title == t->title && e.artist == t->artist;
                    if (! already) mixTracklist.push_back ({ at, t->title, t->artist });
                }
            }
        }
    }

    juce::String Studio::setupHeadphones (const juce::String& speakersUid, const juce::String& headphonesUid)
    {
        const auto devs = macaudio::outputDevices();
        auto find = [&] (const juce::String& uid) -> const macaudio::OutputDevice* { for (auto& d : devs) if (d.uid == uid) return &d; return nullptr; };
        const auto* spk = find (speakersUid);
        const auto* hp = find (headphonesUid);
        if (spk == nullptr || hp == nullptr) return L ("Carte son introuvable", "Audio device not found");

        juce::String deviceName; int mainOuts = 2, totalOuts = 2;
        if (spk == hp)
        {
            if (spk->outputs < 4) return spk->name + L (" n'a que ", " only has ") + juce::String (spk->outputs) + L (" sorties : choisissez une 2e carte pour le casque (ex. la prise casque du Mac), ou le mode Split", " outputs: choose a 2nd audio device for the headphones (e.g. the Mac's headphone jack), or Split mode");
            deviceName = spk->name; mainOuts = 2; totalOuts = spk->outputs;
        }
        else
        {
            // l'agrégat est recréé : on ferme d'abord la carte s'il est en cours d'utilisation
            if (auto* cur = deviceManager.getCurrentAudioDevice(); cur != nullptr && cur->getName() == "PushDJ Sortie") deviceManager.closeAudioDevice();
            const auto err = macaudio::createDJAggregate (speakersUid, headphonesUid, deviceName, mainOuts);
            if (err.isNotEmpty()) return err;
            totalOuts = mainOuts + hp->outputs;
        }

        // sélection dans JUCE (CoreAudio)
        deviceManager.setCurrentAudioDeviceType ("CoreAudio", true);
        if (auto* type = deviceManager.getCurrentDeviceTypeObject()) type->scanForDevices();
        auto setup = deviceManager.getAudioDeviceSetup();
        setup.outputDeviceName = deviceName;
        // entrées : pas celles d'un appareil Bluetooth (son "téléphone" à 24 kHz dès que son micro est ouvert)
        setup.inputDeviceName = (spk->bluetooth || hp->bluetooth) ? juce::String() : deviceName;
        setup.useDefaultOutputChannels = false;
        setup.outputChannels.clear();
        setup.outputChannels.setRange (0, totalOuts, true);
        const auto err = deviceManager.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty()) return L ("Carte son : ", "Audio device: ") + err;
        engine.mainOutPair = 0;
        engine.cueOutPair = spk == hp ? 1 : mainOuts / 2;
        settings->setValue ("cueOutPair", engine.cueOutPair.load());
        this->speakersUid = spk->uid;
        this->headphonesUid = hp->uid;
        settings->setValue ("djSpeakersUid", this->speakersUid);
        settings->setValue ("djHeadphonesUid", this->headphonesUid);
        routedPair = spk->uid + "|" + hp->uid;              // le mode automatique garde ce choix
        settings->setValue ("djRoutedPair", routedPair);
        // enceinte Bluetooth : le son arrive ~150-250 ms plus tard que dans le casque -> on retarde le casque d'autant
        float delay = 0.0f;
        if (spk != hp && spk->bluetooth) delay = (float) juce::jlimit (120.0, 400.0, spk->latencyMs - hp->latencyMs);
        else if (spk != hp) delay = (float) juce::jlimit (0.0, 60.0, spk->latencyMs - hp->latencyMs);
        if (delay < 3.0f) delay = 0.0f;
        engine.cueDelayMs = delay;
        settings->setValue ("cueDelayMs", (double) delay);
        changed();
        return L ("Enceintes : ", "Speakers: ") + spk->name + (spk->bluetooth ? " (Bluetooth)" : "") + L ("   |   Casque : ", "   |   Headphones: ") + hp->name
             + (spk == hp ? L ("  (sorties 3/4)", "  (outputs 3/4)") : L ("  (carte agregee \"", "  (aggregate device \"") + deviceName + "\")")
             + (delay > 0 ? L ("   |   casque retarde de ", "   |   headphones delayed by ") + juce::String (juce::roundToInt (delay)) + L (" ms pour rester cale sur les enceintes", " ms to stay in time with the speakers") : juce::String());
    }

    static bool isTestInstance()
    {
        // instances de test (lancées à côté de l'application) : ne jamais modifier les réglages de l'utilisateur
        for (auto* v : { "PUSHDJ_DJ_TEST", "PUSHDJ_CLICK_TEST", "PUSHDJ_SESSION_TEST", "PUSHDJ_IMPORT", "PUSHDJ_AUDIO_TEST",
                         "PUSHDJ_SNAPSHOT_DIR", "PUSHDJ_LIVE_TEST", "PUSHDJ_PREP_TEST", "PUSHDJ_GRID_TEST", "PUSHDJ_SAMPLER_TEST", "PUSHDJ_SPLICE_TEST", "PUSHDJ_PUSHMAP_TEST", "PUSHDJ_GLIDE_TEST", "PUSHDJ_LEDTRAFFIC_TEST", "PUSHDJ_PUSHGUARD_TEST", "PUSHDJ_AUTOMASTER_TEST", "PUSHDJ_SNAPLIVE_TEST" })
            if (juce::SystemStats::getEnvironmentVariable (v, {}).isNotEmpty()) return true;
        return false;
    }

    void Studio::avoidBluetoothMic()
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        auto* dev = deviceManager.getCurrentAudioDevice();
        if (setup.inputDeviceName.isEmpty() || dev == nullptr) return;
        bool bt = macaudio::isBluetoothName (setup.inputDeviceName);
        // carte agrégée DJ : elle reprend les entrées de ses cartes, dont le micro d'un casque Bluetooth
        if (! bt && setup.inputDeviceName == "PushDJ Sortie")
            for (auto& d : macaudio::outputDevices())
                if (d.bluetooth && (d.uid == speakersUid || d.uid == headphonesUid)) bt = true;
        // Entrée sur une AUTRE carte que la sortie : macOS doit les combiner (deux horloges). Avec une sortie
        // Bluetooth, ou sans aucune voie d'entrée utilisée, ce mélange peut ne jamais démarrer : plus aucun son
        // n'est calculé (decks, lecteur de préparation figés). On garde la sortie seule.
        const bool otherCard = setup.inputDeviceName != setup.outputDeviceName && setup.outputDeviceName.isNotEmpty();
        const bool noInputUsed = dev->getActiveInputChannels().isZero();
        const bool combinedRisky = otherCard && (noInputUsed || macaudio::isBluetoothName (setup.outputDeviceName));
        if (! bt && ! combinedRisky) return;
        const auto was = setup.inputDeviceName;
        setup.inputDeviceName = {};
        setup.useDefaultInputChannels = false;
        setup.inputChannels.clear();
        if (deviceManager.setAudioDeviceSetup (setup, true).isEmpty())
            status (bt ? L ("Micro de ", "Ignored the microphone of ") + was + L (" ignore : sinon le Bluetooth passe en qualite telephone (24 kHz). Son en pleine qualite.", ": otherwise Bluetooth drops to phone quality (24 kHz). Full-quality sound.")
                       : L ("Entree ", "Input ") + was + L (" retiree : elle bloquait la carte ", " removed: it was blocking the device ") + setup.outputDeviceName + L (" (carte de sortie seule)", " (output device only)"));
    }

    void Studio::checkAudioAlive()
    {
        // Carte ouverte mais plus aucun bloc audio reçu (carte bloquée, Bluetooth qui change de mode...) :
        // on la relance, sinon plus rien ne joue.
        auto* dev = deviceManager.getCurrentAudioDevice();
        const auto count = engine.callbackCount.load();
        const bool stalled = dev != nullptr && dev->isPlaying() && count == lastCallbackCount;
        lastCallbackCount = count;
        if (! stalled) { audioStallChecks = 0; return; }
        if (++audioStallChecks < 2) return;          // ~4 s sans aucun bloc
        audioStallChecks = 0;
        const auto name = dev->getName();
        auto setup = deviceManager.getAudioDeviceSetup();
        if (setup.inputDeviceName.isNotEmpty() && setup.inputDeviceName != setup.outputDeviceName)
        {
            // carte combinée (entrée sur une autre carte) : on retire l'entrée
            setup.inputDeviceName = {};
            setup.useDefaultInputChannels = false;
            setup.inputChannels.clear();
            deviceManager.setAudioDeviceSetup (setup, true);
        }
        else
        {
            deviceManager.closeAudioDevice();
            deviceManager.restartLastAudioDevice();
        }
        status (L ("Carte son ", "Audio device ") + name + L (" bloquee (aucun son calcule) : relancee", " stalled (no audio processed): restarted"));
    }

    void Studio::checkDJRouting()
    {
        if (! autoDJRouting) return;
        // instances de test (lancées à côté de l'application) : ne jamais toucher à la carte son
        if (isTestInstance()) return;
        const auto devs = macaudio::outputDevices();
        auto find = [&] (const juce::String& uid) -> const macaudio::OutputDevice*
        {
            if (uid.isEmpty()) return nullptr;
            for (auto& d : devs) if (! d.isAggregate && d.uid == uid) return &d;
            return nullptr;
        };
        // 1) les cartes choisies (Réglages > DJ), si elles sont branchées
        const macaudio::OutputDevice* ext = find (speakersUid);
        const macaudio::OutputDevice* hp = find (headphonesUid);
        // 2) sinon : casque = prise casque du Mac, enceintes = Scarlett / Focusrite
        for (auto& d : devs)
        {
            if (d.isAggregate || &d == ext || &d == hp) continue;
            const bool isHeadphone = d.uid.containsIgnoreCase ("Headphone") || d.name.containsIgnoreCase ("casque")
                                     || d.name.containsIgnoreCase ("couteurs") || d.name.containsIgnoreCase ("Headphones");
            if (hp == nullptr && isHeadphone) hp = &d;
            else if (ext == nullptr && (d.name.containsIgnoreCase ("Scarlett") || d.name.containsIgnoreCase ("Focusrite"))) ext = &d;
        }
        auto* cur = deviceManager.getCurrentAudioDevice();
        const juce::String curName = cur != nullptr ? cur->getName() : juce::String();

        if (ext != nullptr && hp != nullptr)
        {
            const auto want = ext->uid + "|" + hp->uid;
            if (routedPair == want && (curName == "PushDJ Sortie" || (ext == hp && curName == ext->name))) return;   // déjà en place
            if (ext == hp && ext->outputs < 4) return;
            routedPair = want;
            settings->setValue ("djRoutedPair", routedPair);
            const auto msg = setupHeadphones (ext->uid, hp->uid);
            status (L ("Enceintes + casque detectes, comme une DDJ-400 : ", "Speakers + headphones detected, like a DDJ-400: ") + msg);
            if (push) push->flashMessage (L ("ENCEINTES = ", "SPEAKERS = ") + ext->name + (ext->bluetooth ? " (BT)" : "") + L ("   CASQUE = ", "   HEADPHONES = ") + hp->name);
            return;
        }
        if (curName == "PushDJ Sortie" && (ext == nullptr || hp == nullptr))
        {
            // casque (ou Scarlett) débranché : on bascule sur la carte qui reste, sans couper le son
            const auto* keep = ext != nullptr ? ext : hp;
            routedPair = {};
            settings->setValue ("djRoutedPair", routedPair);
            deviceManager.closeAudioDevice();
            auto setup = deviceManager.getAudioDeviceSetup();
            setup.outputDeviceName = keep != nullptr ? keep->name : juce::String();
            setup.inputDeviceName = keep != nullptr && keep->inputs > 0 ? keep->name : juce::String();
            setup.useDefaultOutputChannels = true;
            deviceManager.setAudioDeviceSetup (setup, true);
            engine.mainOutPair = 0;
            engine.cueOutPair = -1;
            engine.cueDelayMs = 0.0f;
            status (ext != nullptr ? L ("Casque debranche : enceintes seules sur ", "Headphones unplugged: speakers only on ") + ext->name + L (" (pas de pre-ecoute)", " (no cueing)")
                                   : L ("Enceintes debranchees : tout passe dans le casque du Mac", "Speakers unplugged: everything goes to the Mac's headphones"));
            if (push) push->flashMessage (ext != nullptr ? L ("CASQUE DEBRANCHE : enceintes seules", "HEADPHONES UNPLUGGED: speakers only") : L ("ENCEINTES DEBRANCHEES", "SPEAKERS UNPLUGGED"));
            changed();
        }
    }

    juce::String Studio::macSpeakersAndHeadphones()
    {
        const auto devs = macaudio::outputDevices();
        const macaudio::OutputDevice* spk = nullptr; const macaudio::OutputDevice* hp = nullptr;
        for (auto& d : devs)
        {
            if (d.isAggregate) continue;
            const bool isHeadphone = d.uid.containsIgnoreCase ("Headphone") || d.name.containsIgnoreCase ("casque")
                                     || d.name.containsIgnoreCase ("couteurs") || d.name.containsIgnoreCase ("Headphones");
            if (isHeadphone) hp = &d;
            else if (d.uid.containsIgnoreCase ("BuiltInSpeaker") || d.name.containsIgnoreCase ("Haut-parleurs") || d.name.containsIgnoreCase ("Speakers")) spk = &d;
        }
        if (hp == nullptr) return L ("Branchez d'abord le casque sur la prise du Mac", "Plug the headphones into the Mac's jack first");
        if (spk == nullptr) return L ("Haut-parleurs du Mac introuvables", "Mac speakers not found");
        routedPair = spk->uid + "|" + hp->uid;   // devient les enceintes choisies (le mode automatique les garde)
        settings->setValue ("djRoutedPair", routedPair);
        return setupHeadphones (spk->uid, hp->uid);
    }

    juce::String Studio::autoHeadphones()
    {
        const auto devs = macaudio::outputDevices();
        const macaudio::OutputDevice* ext = nullptr; const macaudio::OutputDevice* builtIn = nullptr;
        for (auto& d : devs)
        {
            if (d.isAggregate) continue;
            const bool isHeadphone = d.uid.containsIgnoreCase ("Headphone") || d.name.containsIgnoreCase ("casque")
                                     || d.name.containsIgnoreCase ("couteurs") || d.name.containsIgnoreCase ("Headphones");
            if (isHeadphone || d.uid.startsWith ("BuiltIn") || d.name.containsIgnoreCase ("MacBook") || d.name.containsIgnoreCase ("Built-in") || d.name.containsIgnoreCase ("Haut-parleurs"))
            {
                // casque branché sur le Mac : appareil "Écouteurs externes" distinct des haut-parleurs (Mac Apple Silicon)
                if (builtIn == nullptr || isHeadphone) builtIn = &d;
            }
            else if (d.name.containsIgnoreCase ("Scarlett") || d.name.containsIgnoreCase ("Focusrite") || ext == nullptr)
            {
                if (d.name.containsIgnoreCase ("HDMI") || d.name.containsIgnoreCase ("DisplayPort") || d.name.containsIgnoreCase ("LG ")) continue;
                if (ext == nullptr || d.name.containsIgnoreCase ("Scarlett") || d.name.containsIgnoreCase ("Focusrite")) ext = &d;
            }
        }
        if (ext == nullptr) return L ("Aucune carte son externe (Scarlett...) branchee : utilisez le mode Split (gauche = master, droite = casque)", "No external audio interface (Scarlett...) connected: use Split mode (left = master, right = headphones)");
        if (ext->outputs >= 4) return setupHeadphones (ext->uid, ext->uid);
        if (builtIn == nullptr) return L ("Prise casque du Mac introuvable", "Mac headphone jack not found");
        return setupHeadphones (ext->uid, builtIn->uid);
    }

    void Studio::routeAudioToDDJ (bool force)
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        if (! force && setup.outputDeviceName.containsIgnoreCase ("DDJ-400")) return;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            type->scanForDevices();
            for (auto& name : type->getDeviceNames (false))
            {
                if (! name.containsIgnoreCase ("DDJ-400")) continue;
                deviceManager.setCurrentAudioDeviceType (type->getTypeName(), true);
                setup = deviceManager.getAudioDeviceSetup();
                setup.outputDeviceName = name;
                setup.useDefaultOutputChannels = false;
                setup.outputChannels.clear();
                setup.outputChannels.setRange (0, 4, true);
                const auto err = deviceManager.setAudioDeviceSetup (setup, true);
                if (err.isEmpty())
                {
                    engine.mainOutPair = 0;
                    engine.cueOutPair = 1;
                    status (L ("Carte son DDJ-400 : master sur sorties 1/2, casque (CUE) sur sorties 3/4", "DDJ-400 audio: master on outputs 1/2, headphones (CUE) on outputs 3/4"));
                }
                else status (L ("Carte son DDJ-400 : ", "DDJ-400 audio: ") + err);
                return;
            }
        }
    }

    void Studio::autoMasterTick()
    {
        if (! autoMasterOnAir.load()) { autoMasterTicks = 0; return; }
        const int m = dj.masterDeck.load();
        int cand = -1;
        for (int d : { 0, 1 })
        {
            if (d == m || ! deckOnAir (d)) continue;
            if (auto t = dj.deck (d).getTrack(); t == nullptr || t->bpm <= 0) continue;
            if (m >= 0 && deckOnAir (m)) continue;          // le master s'entend encore : l'enchaînement n'est pas fini
            cand = d;
        }
        if (cand < 0) { autoMasterTicks = 0; return; }
        if (++autoMasterTicks < 9) return;                      // ~0,3 s : pas de bascule sur un passage du crossfader
        autoMasterTicks = 0;
        auto& nd = dj.deck (cand);
        auto& od = dj.deck (1 - cand);
        const bool hadSync = nd.syncOn.load() || od.syncOn.load();
        nd.setSync (false, 0.0);      // garde le BPM qu'il joue (fader de tempo recalé)
        od.syncOn = false;            // l'ancien master (encore master ici : son tempo est celui de son fader, inchangé)
        dj.setMaster (cand);
        dj.dawFollowsMaster = true;
        touchDeck (cand);
        const auto msg = "MASTER -> deck " + deckName (cand) + L (" (a l'antenne, ", " (on air, ") + juce::String (nd.effectiveBpm (project.bpm.load()), 2) + " BPM)"
                         + (hadSync ? L (" - SYNC coupe : SYNC pour caler le deck suivant", " - SYNC off: press SYNC to match the next deck") : juce::String());
        status (msg);
        if (push) push->flashMessage (msg);
        changed();
    }

    void Studio::logSyncSnaps()
    {
        for (int d = 0; d < 2; ++d)
        {
            auto& k = dj.deck (d);
            const int seq = k.snapSeq.load();
            if (seq == loggedSnap[d]) continue;
            loggedSnap[d] = seq;
            auto t = k.getTrack(); auto o = dj.deck (1 - d).getTrack();
            if (t == nullptr || t->bpm <= 0) continue;
            const double ref = k.snapRef.load(), before = k.snapBefore.load(), shift = k.snapShift.load(), after = before + shift;
            const double cueBeat = (k.cuePoint.load() - t->firstBeat) / t->beatSeconds();
            auto inBar = [] (double b) { return b - 4.0 * std::floor (b / 4.0); };
            auto fmtBar = [&] (double b) { return "temps " + juce::String (inBar (b) + 1.0, 2) + " (mesure " + juce::String ((int) std::floor (b / 4.0) + 1) + ")"; };
            const double cueOnA = ref + (cueBeat - after);                   // position, dans la mesure de A, où tombe le cue
            auto* dev = deviceManager.getCurrentAudioDevice();
            const double latMs = dev != nullptr ? 1000.0 * (dev->getOutputLatencyInSamples() + dev->getCurrentBufferSizeSamples()) / std::max (1.0, dev->getCurrentSampleRate()) : 0.0;
            juce::String line;
            line << "deck " << deckName (d) << (k.isMaster.load() ? " (MASTER)" : "") << " lance en SYNC, periode " << k.snapPeriod.load() << " temps"
                 << " | appui -> calage " << juce::String (k.snapMs.load() - k.launchMs.load(), 1) << " ms, latence sortie ~" << juce::String (latMs, 0) << " ms"
                 << (k.snapWaitMs.load() > 0.0 ? " | appui AVANT le temps : attente " + juce::String (k.snapWaitMs.load(), 0) + " ms, depart pile du cue" : juce::String())
                 << " | " << deckName (1 - d) << " (" << (o != nullptr ? juce::String (o->bpm, 2) : juce::String ("-")) << " BPM) au " << "temps " << juce::String (ref + 1.0, 2) << " de sa mesure"
                 << " | " << deckName (d) << " (" << juce::String (t->bpm, 2) << " BPM) avant : " << fmtBar (before) << ", decale de " << juce::String (shift, 3) << " temps -> " << fmtBar (after)
                 << " | cue " << deckName (d) << " : " << fmtBar (cueBeat) << ", a " << juce::String (cueBeat - before, 2) << " temps de la position avant"
                 << " | le cue tombe sur le temps " << juce::String (inBar (cueOnA) + 1.0, 2) << " de la mesure de " << deckName (1 - d);
            if (isTestInstance()) { std::printf ("[sync.log] %s\n", line.toRawUTF8()); std::fflush (stdout); continue; }
            const auto f = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Library/Logs/PushDJ/sync.log");
            f.getParentDirectory().createDirectory();
            if (f.getSize() > 512 * 1024) f.deleteFile();
            f.appendText (juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S") + "  " + line + "\n");
        }
    }

    void Studio::timerCallback()
    {
        autoMasterTick();
        logSyncSnaps();
        drainRecorded();
        trackPlayCounts();
        liveTick();
        if (midiScanCounter % 60 == 30) { checkDJRouting(); avoidBluetoothMic(); checkAudioAlive(); }      // toutes les 2 s : casque / Scarlett branchés ?
        SamplerProcessor::setKey = setKey();
        if (midiScanCounter % 15 == 0) { saveDeckCues (0); saveDeckCues (1); saveDeckCues (DJEngine::prepDeck); updateLibraryReference(); }
        if (++midiScanCounter % 60 == 0) scanMidiDevices();
    }

    void Studio::scanMidiDevices()
    {
        if (push) push->checkDevices();
        if (ddj)
        {
            ddj->checkDevices();
            if (ddj->isConnected() && ! ddjAudioDone && autoDDJAudio) { ddjAudioDone = true; routeAudioToDDJ(); }
            if (! ddj->isConnected()) ddjAudioDone = false;
        }
        bool op1 = false;
        for (auto& d : juce::MidiInput::getAvailableDevices()) op1 |= d.name.containsIgnoreCase ("OP-1") || d.name.containsIgnoreCase ("OP1");
        if (op1 && ! op1Seen && ! op1Routed && settings->getBoolValue ("autoOP1Audio", true)) op1Routed = routeOP1Input();
        if (! op1) op1Routed = false;
        op1Seen = op1;
        for (auto& d : juce::MidiInput::getAvailableDevices())
        {
            if (d.name.containsIgnoreCase ("Push 2") || d.name.containsIgnoreCase ("DDJ-400")) continue;
            if (openMidiInputs.contains (d.identifier)) continue;
            if (auto in = juce::MidiInput::openDevice (d.identifier, this))
            {
                in->start();
                openMidiInputs.add (d.identifier);
                midiInputs.push_back (std::move (in));
                status (L ("Clavier MIDI connecte : ", "MIDI keyboard connected: ") + d.name);
            }
        }
    }


    void Studio::midiClockStart() { if (midiClock) midiClock->requestStart(); }
    void Studio::midiClockStop() { if (midiClock) midiClock->requestStop(); }
    bool Studio::midiClockRunning() const { return midiClock != nullptr && midiClock->isRunning(); }
    juce::StringArray Studio::midiClockOutputs() const { return midiClock != nullptr ? midiClock->outputNames() : juce::StringArray(); }
    juce::StringArray Studio::midiClockExtraTargets() const { return midiClock != nullptr ? midiClock->extraTargets : juce::StringArray(); }

    void Studio::setMidiClockTarget (const juce::String& name, bool on)
    {
        if (midiClock == nullptr) return;
        if (on) midiClock->extraTargets.addIfNotAlreadyThere (name);
        else midiClock->extraTargets.removeString (name);
        settings->setValue ("midiClockOutputs", midiClock->extraTargets.joinIntoString ("\n"));
    }

    bool Studio::routeOP1Input()
    {
        auto setup = deviceManager.getAudioDeviceSetup();
        auto* type = deviceManager.getCurrentDeviceTypeObject();
        if (type == nullptr) return false;
        type->scanForDevices();
        for (auto& name : type->getDeviceNames (true))
        {
            if (! (name.containsIgnoreCase ("OP-1") || name.containsIgnoreCase ("OP1"))) continue;
            setup.inputDeviceName = name;
            setup.useDefaultInputChannels = false;
            setup.inputChannels.clear();
            setup.inputChannels.setRange (0, 2, true);
            const auto err = deviceManager.setAudioDeviceSetup (setup, true);
            if (err.isNotEmpty()) { status ("OP-1 : " + err); return false; }
            dj.aux.inputPair = 0;
            dj.aux.enabled = true;
            status (L ("OP-1 branche : entree audio dans la voie AUX du mix DJ, horloge MIDI envoyee (PLAY de l'OP-1 = START a la mesure)", "OP-1 connected: audio input on the AUX channel of the DJ mix, MIDI clock sent (OP-1 PLAY = START on the bar)"));
            changed();
            return true;
        }
        return false;
    }

    //==============================================================================
    // Captures (boucle de deck, entrée OP-1) -> canal sampler / slicer
    juce::File Studio::saveCapture (const juce::AudioBuffer<float>& b, double sr, const juce::String& name)
    {
        auto dir = recordingsDir().getChildFile ("Captures");
        dir.createDirectory();
        auto f = dir.getNonexistentChildFile (juce::File::createLegalFileName (name), ".wav", false);
        if (auto os = std::unique_ptr<juce::OutputStream> (f.createOutputStream()))
            if (auto w = std::unique_ptr<juce::AudioFormatWriter> (juce::WavAudioFormat().createWriterFor (os.get(), sr, 2, 24, {}, 0)))
            {
                os.release();
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                return f;
            }
        return {};
    }

    void Studio::captureDeckLoop (int di)
    {
        touchDeck (di);   // deck touche en dernier (touch strip du Push = son tempo)
        auto& deck = dj.deck (di);
        auto t = deck.getTrack();
        if (t == nullptr) return;
        double s0, s1;
        if (deck.loopActive.load() && deck.loopEnd.load() > deck.loopStart.load()) { s0 = deck.loopStart.load(); s1 = deck.loopEnd.load(); }
        else
        {
            const double bs = t->beatSeconds();
            s0 = t->bpm > 0 ? t->firstBeat + std::floor ((deck.positionSeconds() - t->firstBeat) / bs) * bs : deck.positionSeconds();
            s1 = s0 + 4 * bs;
        }
        if (t->frames() < 2) return;
        const int a = juce::jlimit (0, t->frames() - 1, (int) (s0 * t->sampleRate));
        const int b = juce::jlimit (a + 1, t->frames(), (int) (s1 * t->sampleRate));
        juce::AudioBuffer<float> buf (2, b - a);
        buf.copyFrom (0, 0, t->audio, 0, a, b - a);
        buf.copyFrom (1, 0, t->audio, 1, a, b - a);
        const double beats = t->bpm > 0 ? (s1 - s0) / t->beatSeconds() : 4.0;
        const auto f = saveCapture (buf, t->sampleRate, t->title + " - loop " + juce::String (beats, 2) + " temps");
        if (f == juce::File()) { status (L ("Capture impossible", "Capture failed")); return; }
        if (auto s = loadSample (f))
            if (auto* ch = addSamplerChannel (s, "Slices " + t->title.substring (0, 14)))
                if (auto* sp = dynamic_cast<SamplerProcessor*> (ch->processor.get()))
                {
                    int grid = 16;
                    for (int g : { 4, 8, 16, 32, 64 }) if (std::abs (g - beats * 4) < std::abs (grid - beats * 4)) grid = g;
                    sp->setSliceMode (SamplerProcessor::SliceGrid, grid);
                    status (L ("Boucle capturee : ", "Loop captured: ") + juce::String (grid) + L (" slices sur les pads (Push : LAYOUT en mode DJ)", " slices on the pads (Push: LAYOUT in DJ mode)"));
                }
        changed (true);
    }

    void Studio::captureInputLoop (int bars)
    {
        juce::AudioBuffer<float> buf;
        double sr = 0;
        if (! engine.captureInput (bars * 4.0, buf, sr)) { status (L ("Capture : pas assez d'audio enregistre", "Capture: not enough audio recorded")); return; }
        if (buf.getMagnitude (0, buf.getNumSamples()) < 0.003f)
        {
            status (L ("Capture : aucun signal sur l'entree ", "Capture: no signal on input ") + juce::String (dj.aux.inputPair.load() * 2 + 1) + "/" + juce::String (dj.aux.inputPair.load() * 2 + 2));
            return;
        }
        const auto f = saveCapture (buf, sr, "OP-1 " + juce::String (bars) + " mesures " + juce::Time::getCurrentTime().formatted ("%H%M%S"));
        auto s = loadSample (f);
        if (s == nullptr) return;
        auto* ch = addSamplerChannel (s, "OP-1 loop");
        if (ch == nullptr) return;
        // clip de session qui rejoue la boucle en rythme
        const int pid = newPattern();
        {
            const juce::ScopedLock sl (project.lock);
            if (auto* p = project.patternById (pid))
            {
                p->name = "OP-1 " + juce::String (bars) + L (" mes.", " bars");
                p->lengthTicks = bars * TICKS_PER_BAR;
                p->notesFor (ch->id).push_back ({ 60, 0, bars * TICKS_PER_BAR - TICKS_PER_STEP, 0.85f });
            }
            project.ensureScenes (1);
            project.setSessionSlot (ch->id, 0, pid);
        }
        engine.launchClip (ch->id, 0);
        if (! engine.isPlaying()) engine.play();
        status (L ("OP-1 capture : ", "OP-1 capture: ") + juce::String (bars) + L (" mesures en boucle (canal ", " bars looping (channel ") + ch->name + ")");
        changed (true);
    }

    void Studio::instantDouble (int from)
    {
        auto& a = dj.deck (from);
        auto& b = dj.deck (1 - from);
        auto t = a.getTrack();
        if (t == nullptr) return;
        if (b.playing.load() && b.fader.load() > 0.05f) { status (L ("INSTANT DOUBLE : l'autre deck est a l'antenne", "INSTANT DOUBLE: the other deck is on air")); return; }
        saveDeckCues (1 - from);
        b.setTrack (t);
        b.cuePoint = a.cuePoint.load();
        for (size_t i = 0; i < 8; ++i) b.hotCues[i] = a.hotCues[i].load();
        b.memoryCues = a.memoryCues;
        b.tempoSlider = a.tempoSlider.load();
        b.keyShift = a.keyShift.load();
        b.keyLock = a.keyLock.load();
        b.autoGain = a.autoGain.load();
        b.seekSeconds (a.positionSeconds());
        b.setSync (true, 0);
        b.playing = a.playing.load();
        cueSig[1 - from] = b.cueSignature();
        status (L ("INSTANT DOUBLE : ", "INSTANT DOUBLE: ") + t->title + L (" sur le deck ", " on deck ") + juce::String (from == 0 ? "B" : "A"));
        changed();
    }

    //==============================================================================
    // OP-1 en contrôleur (mode MIDI de l'OP-1) : 4 encodeurs + boutons ; le clavier joue le canal sélectionné
    void Studio::handleOP1 (const juce::MidiMessage& m)
    {
        const int cc = m.getControllerNumber(), v = m.getControllerValue();
        const int rel = v == 0 ? 0 : (v < 64 ? v : v - 128);   // encodeurs relatifs (1 / 127)
        auto clampAdd = [] (std::atomic<float>& x, float d, float lo, float hi) { x = juce::jlimit (lo, hi, x.load() + d); };
        auto& A = dj.deckA; auto& B = dj.deckB;
        switch (cc)
        {
            case 1: if (op1Shift) clampAdd (A.eqLow, rel * 0.6f, -26.0f, 6.0f); else clampAdd (A.filter, rel * 0.02f, -1.0f, 1.0f); return;
            case 2: if (op1Shift) clampAdd (B.eqLow, rel * 0.6f, -26.0f, 6.0f); else clampAdd (B.filter, rel * 0.02f, -1.0f, 1.0f); return;
            case 3: if (op1Shift) clampAdd (dj.fxLevel, rel * 0.02f, 0.0f, 1.0f); else clampAdd (dj.crossfader, rel * 0.03f, -1.0f, 1.0f); return;
            case 4:
                if (op1Shift) { if (rel != 0) dj.fxType = ((dj.fxType.load() + (rel > 0 ? 1 : -1)) % (int) BeatFxType::NumTypes + (int) BeatFxType::NumTypes) % (int) BeatFxType::NumTypes; }
                else clampAdd (dj.aux.fader, rel * 0.02f, 0.0f, 1.0f);
                return;
            case 43: op1Shift = v > 0; return;   // SHIFT
            default: break;
        }
        if (v == 0) return;    // boutons : appui seulement
        juce::MessageManager::callAsync ([this, cc]
        {
            switch (cc)
            {
                case 38: captureInputLoop (4); break;                        // REC : capture 4 mesures
                case 39: midiClockStart(); status (L ("OP-1 : START a la prochaine mesure", "OP-1: START on the next bar")); break;   // PLAY
                case 40: midiClockStop(); status ("OP-1 : STOP"); break;     // STOP
                case 41: dj.fxOn = ! dj.fxOn.load(); break;                  // < : Beat FX on/off
                case 42: dj.fxTarget = (dj.fxTarget.load() + 1) % 4; break;  // > : cible du Beat FX
                case 11: dj.deckA.playPause(); break;                        // T1..T4
                case 12: { const double cb = engine.getClockBeats(); dj.deckA.setSync (! dj.deckA.syncOn.load(), cb - std::floor (cb)); break; }
                case 13: { const double cb = engine.getClockBeats(); dj.deckB.setSync (! dj.deckB.syncOn.load(), cb - std::floor (cb)); break; }
                case 14: dj.deckB.playPause(); break;
                default: break;
            }
            changed();
        });
    }

    void Studio::handleIncomingMidiMessage (juce::MidiInput* src, const juce::MidiMessage& m)
    {
        if (src != nullptr && m.isController() && (src->getName().containsIgnoreCase ("OP-1") || src->getName().containsIgnoreCase ("OP1")))
        {
            handleOP1 (m);
            return;
        }
        if (m.isMidiClock() || m.isMidiStart() || m.isMidiStop() || m.isMidiContinue()) return;
        const int ch = selectedChannelId.load();
        if (ch < 0) return;
        if (m.isNoteOnOrOff() || m.isPitchWheel() || m.isController() || m.isAftertouch() || m.isChannelPressure())
        {
            auto msg = m;
            msg.setChannel (1);
            playLive (ch, msg);
        }
    }
}

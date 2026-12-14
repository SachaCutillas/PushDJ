#include "LiveSet.h"
#include "../Core/Studio.h"
#include "../Controllers/Push2Controller.h"

namespace pushdj
{
    namespace
    {
        const char* synthChannelName = "LIVE Synthe";
        const char* chopsChannelName = "LIVE Chops";
    }

    LiveSet::LiveSet (Studio& s) : builder (*s.library), studio (s)
    {
        builder.onDone = [this] (const juce::File& f, const juce::String& err)
        {
            if (err.isNotEmpty())
            {
                flash ("LIVE : " + f.getFileNameWithoutExtension() + " - " + err);
                if (f == pending) pending = juce::File();
            }
            else
            {
                studio.status (L ("Kit LIVE pret : ", "LIVE kit ready: ") + f.getFileNameWithoutExtension());
                if (f == pending) load (f);
                else if (current != nullptr && current->source == f) load (f);   // réanalyse du kit chargé
                // morceau sur un deck : ses (nouveaux) stems y sont rattachés
                for (int d = 0; d < 2; ++d)
                    if (deckSt[(size_t) d].track != nullptr && deckSt[(size_t) d].track->file == f) { deckSt[(size_t) d].track = nullptr; }
                watchDecks();
            }
            sendChangeMessage();
        };
        startTimerHz (10);
    }

    LiveSet::~LiveSet()
    {
        *alive = false;
        stopTimer();
        builder.onDone = nullptr;
        loader.removeAllJobs (true, 10000);
        stemLoader.removeAllJobs (true, 10000);
    }

    LiveEngine& LiveSet::engine() { return *studio.dj.live; }

    void LiveSet::flash (const juce::String& s)
    {
        studio.status (s);
        if (studio.push != nullptr) studio.push->flashMessage (s);
    }

    juce::String LiveSet::stateText() const
    {
        const auto w = builder.current();
        if (w != juce::File())
            return "LIVE : " + w.getFileNameWithoutExtension().substring (0, 28) + " - " + builder.stage()
                   + " " + juce::String (juce::roundToInt (builder.progress() * 100)) + " %"
                   + (builder.queueSize() > 1 ? "  (+" + juce::String (builder.queueSize() - 1) + L (" en file)", " queued)") : juce::String());
        if (loading) return L ("LIVE : chargement du kit...", "LIVE: loading kit...");
        return {};
    }

    //==============================================================================
    void LiveSet::prepare (const juce::File& f)
    {
        if (! f.existsAsFile()) return;
        if (! LiveKitBuilder::hasDemucs()) { flash (LiveKitBuilder::installHint()); return; }
        builder.enqueue (f);
        flash (L ("LIVE : preparation de ", "LIVE: preparing ") + f.getFileNameWithoutExtension() + L (" (stems + analyse, ~20 s)", " (stems + analysis, ~20 s)"));
        sendChangeMessage();
    }

    void LiveSet::load (const juce::File& f)
    {
        if (! f.existsAsFile()) return;
        if (! LiveKit::exists (f))
        {
            pending = f;
            prepare (f);
            return;
        }
        pending = juce::File();
        loading = true;
        sendChangeMessage();
        auto flag = alive;
        loader.addJob ([this, flag, f]
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::shared_ptr<LiveKit> kit (LiveKit::load (f).release());
            std::array<Track::Ptr, live::numStems> tracks;
            bool ok = kit != nullptr;
            for (int s = 0; s < live::numStems && ok; ++s) ok = (tracks[(size_t) s] = loadStemTrack (*kit, s, fm)) != nullptr;
            juce::MessageManager::callAsync ([this, flag, kit, tracks, ok, f]
            {
                if (! flag->load()) return;
                loading = false;
                if (! ok) { flash (L ("LIVE : kit illisible, a preparer de nouveau", "LIVE: unreadable kit, prepare it again")); sendChangeMessage(); return; }
                current = std::make_unique<LiveKit> (*kit);
                engine().setTracks (tracks, studio.dj.autoGainOn.load() ? current->gainDb : 0.0f);
                kitKey = current->key;
                kitNumBars = current->numBars;
                refreshCopies();
                // rien ne joue : le set prend le tempo du morceau
                const bool decksPlaying = studio.dj.deckA.playing.load() || studio.dj.deckB.playing.load();
                if (! decksPlaying && ! studio.engine.isPlaying()) studio.setBpm (current->bpm);
                installChannels (current->numChops > 0 ? current->chopsFile() : juce::File());
                lastShift = 99;
                flash ("LIVE : " + current->title + "  -  " + Keys::name (current->key) + " (" + Keys::camelot (current->key) + ")  "
                       + juce::String (current->bpm, 1) + L (" BPM  -  pads = sections, bas = clavier", " BPM  -  pads = sections, bottom = keyboard"));
                sendChangeMessage();
                studio.changed();
            });
        });
    }

    void LiveSet::kitEdited()
    {
        if (current == nullptr) return;
        current->save();
        refreshCopies();
        sendChangeMessage();
    }

    void LiveSet::refreshCopies()
    {
        const juce::SpinLock::ScopedLockType sl (copyLock);
        clipPos = {};
        chordsCopy.clear();
        voxPos = {};
        if (current == nullptr) return;
        for (int s = 0; s < live::numStems; ++s)
            for (int c = 0; c < live::numSections; ++c)
            {
                const auto& clip = current->clips[(size_t) s][(size_t) c];
                if (! clip.isEmpty()) clipPos[(size_t) s][(size_t) c] = { current->barStart (clip.startBar), clip.bars * current->barSeconds() };
            }
        chordsCopy = current->chords;
        voxPos = {};
        for (int slot = 0; slot < 2 * live::numVoxPerKind; ++slot)
            if (auto* v = current->voxSlot (slot)) voxPos[(size_t) slot] = { v->start, v->len };
        kitBpm = current->bpm;
        kitFirst = current->firstBeat;
    }

    //==============================================================================
    bool LiveSet::launch (int s, int c, bool now)
    {
        if (! juce::isPositiveAndBelow (s, live::numStems) || ! juce::isPositiveAndBelow (c, live::numSections)) return false;
        ClipPos p;
        {
            const juce::SpinLock::ScopedLockType sl (copyLock);
            p = clipPos[(size_t) s][(size_t) c];
        }
        if (p.len <= 0) return false;
        auto& eng = engine();
        // rien ne joue (ni deck, ni DAW, ni stem) : la mesure 1 commence maintenant
        const bool decksPlaying = studio.dj.deckA.playing.load() || studio.dj.deckB.playing.load();
        if (! now && ! decksPlaying && ! studio.engine.isPlaying() && ! eng.anyPlaying())
        {
            bool queuedAny = false;
            for (int k = 0; k < live::numStems; ++k) queuedAny |= eng.queuedClip (k) >= 0;
            if (! queuedAny)
            {
                const double cb = studio.engine.getClockBeats();
                const double toBar = std::ceil (cb / 4.0) * 4.0 - cb;
                if (toBar > 0.02 && toBar < 3.98) studio.engine.shiftClockPhase (toBar);
            }
        }
        eng.launch (s, c, p.start, p.len, now);
        return true;
    }

    void LiveSet::launchSection (int c, bool now)
    {
        bool any = false;
        for (int s = 0; s < live::numStems; ++s) any |= launch (s, c, now);
        if (! any) return;
        for (int s = 0; s < live::numStems; ++s)
        {
            const juce::SpinLock::ScopedLockType sl (copyLock);
            if (clipPos[(size_t) s][(size_t) c].len <= 0) engine().stop (s, now);
        }
    }

    //==============================================================================
    bool LiveSet::voxHas (int slot) const
    {
        if (! juce::isPositiveAndBelow (slot, 2 * live::numVoxPerKind)) return false;
        const juce::SpinLock::ScopedLockType sl (copyLock);
        return voxPos[(size_t) slot].len > 0;
    }

    bool LiveSet::voxPlay (int slot, bool now)
    {
        if (! juce::isPositiveAndBelow (slot, 2 * live::numVoxPerKind)) return false;
        VoxPos p;
        { const juce::SpinLock::ScopedLockType sl (copyLock); p = voxPos[(size_t) slot]; }
        if (p.len <= 0) return false;
        voxSelected = slot;
        engine().voxTrigger (slot, p.start, p.len, now ? 0.0 : voxQuantBeats (voxQuant.load()), 0, voxGate.load());
        return true;
    }

    bool LiveSet::voxPlayPitched (int padId, int semitones, bool now)
    {
        const int slot = voxSelected.load();
        if (! juce::isPositiveAndBelow (slot, 2 * live::numVoxPerKind)) return false;
        VoxPos p;
        { const juce::SpinLock::ScopedLockType sl (copyLock); p = voxPos[(size_t) slot]; }
        if (p.len <= 0) return false;
        engine().voxTrigger (padId, p.start, p.len, now ? 0.0 : voxQuantBeats (voxQuant.load()), semitones, voxGate.load());
        return true;
    }

    void LiveSet::voxRelease (int id) { engine().voxRelease (id); }
    void LiveSet::voxStopAll() { engine().voxStop(); }

    int LiveSet::voxPlayingSlot() const
    {
        const int id = studio.dj.live->voxPlaying();
        return id >= 1000 ? voxSelected.load() : id;
    }

    int LiveSet::voxQueuedSlot() const
    {
        const int id = studio.dj.live->voxQueued();
        return id >= 1000 ? voxSelected.load() : id;
    }

    void LiveSet::stop (int s, bool now) { engine().stop (s, now); }
    void LiveSet::stopAll (bool now) { engine().stopAll (now); }
    int LiveSet::playingSection (int s) const { return studio.dj.live->playingClip (s); }
    int LiveSet::queuedSection (int s) const { return studio.dj.live->queuedClip (s); }

    int LiveSet::shift() const { return studio.dj.live->keyShift.load(); }

    int LiveSet::heardKey() const
    {
        const int k = kitKey.load();
        return k < 0 ? -1 : Keys::transpose (k, shift());
    }

    int LiveSet::currentChord() const
    {
        if (current == nullptr) return -1;
        // l'harmonie vient d'abord des synthés, puis de la basse, puis de la voix
        for (int s : { 3, 1, 2 })
        {
            const int c = playingSection (s);
            if (c < 0) continue;
            const auto& clip = current->clips[(size_t) s][(size_t) c];
            if (clip.isEmpty()) continue;
            const int bar = clip.startBar + juce::jlimit (0, clip.bars - 1, (int) std::floor (studio.dj.live->loopProgress (s) * clip.bars));
            const int ch = current->chordAtBar (bar);
            if (ch >= 0) return Keys::transpose (ch, shift());
        }
        return -1;
    }

    //==============================================================================
    void LiveSet::installChannels (const juce::File& chopsFile)
    {
        auto& project = studio.project;
        auto findByName = [&] (const char* name) -> Channel*
        {
            for (auto& c : project.channels) if (c->name == name) return c.get();
            return nullptr;
        };

        // synthé de surcouche (gardé d'un kit à l'autre : c'est votre instrument)
        Channel* syn = project.channelById (synthId.load());
        if (syn == nullptr) syn = findByName (synthChannelName);
        if (syn == nullptr)
        {
            const juce::String want = current != nullptr ? current->synth : juce::String ("pushdj.synth");
            juce::PluginDescription desc;
            bool isPlugin = false;
            for (auto& d : studio.knownPlugins.getTypes())
                if (d.isInstrument && d.createIdentifierString() == want) { desc = d; isPlugin = true; break; }
            if (isPlugin)
                studio.addPluginChannel (desc, [this] (Channel* c) { if (c != nullptr) synthId = c->id; });
            else
            {
                auto& c = studio.addChannel (synthChannelName, ChannelKind::Synth, createBuiltin ("pushdj.synth"), "pushdj.synth");
                syn = &c;
            }
        }
        if (syn != nullptr) synthId = syn->id;

        // chops de la voix : Sampler en 32 slices (le pad joue tant qu'il est tenu)
        if (chopsFile.existsAsFile())
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (chopsFile));
            if (r != nullptr)
            {
                SampleData::Ptr sd = new SampleData();
                sd->file = chopsFile;
                sd->name = "Chops " + (current != nullptr ? current->title : juce::String());
                sd->sampleRate = r->sampleRate;
                sd->buffer.setSize (2, (int) r->lengthInSamples);
                r->read (&sd->buffer, 0, (int) r->lengthInSamples, 0, true, true);
                sd->computePeaks();
                Channel* ch = project.channelById (chopsId.load());
                if (ch == nullptr) ch = findByName (chopsChannelName);
                if (ch == nullptr || dynamic_cast<SamplerProcessor*> (ch->processor.get()) == nullptr)
                {
                    const int sel = project.selectedChannel;
                    ch = studio.addSamplerChannel (sd, chopsChannelName);
                    studio.selectChannel (sel);
                }
                else studio.setChannelSample (project.indexOfChannel (ch->id), sd);
                if (ch != nullptr)
                {
                    chopsId = ch->id;
                    if (auto* sp = dynamic_cast<SamplerProcessor*> (ch->processor.get()))
                    {
                        sp->setWarp (false);
                        sp->setKeyFollow (false);
                        sp->setOneShot (false);
                        sp->setSliceMode (SamplerProcessor::SliceGrid, live::numChops);
                    }
                }
            }
        }
        studio.changed (true);
    }

    void LiveSet::setSynth (int index)
    {
        const auto items = studio.instrumentItems();
        if (! juce::isPositiveAndBelow (index, (int) items.size())) return;
        const auto& item = items[(size_t) index];
        const int chIndex = studio.project.indexOfChannel (synthId.load());
        if (chIndex < 0) { installChannels ({}); return; }
        studio.replaceInstrument (chIndex, item);
        if (current != nullptr)
        {
            current->synth = item.kind == LoadableItem::PluginInstrument ? item.desc.createIdentifierString() : item.id;
            current->save();
        }
    }

    juce::String LiveSet::synthName() const
    {
        if (auto* c = studio.project.channelById (synthId.load())) return c->name;
        return "-";
    }

    //==============================================================================
    void LiveSet::timerCallback()
    {
        // les stems (et les chops) suivent la tonalité du deck MASTER : même tonalité ou sa relative
        int sh = 0;
        if (current != nullptr && keyFollow.load() && current->key >= 0)
        {
            const int d = studio.setKeyDeck();
            if (d >= 0)
            {
                const int target = studio.dj.deck (d).effectiveKey (studio.project.bpm.load());
                sh = Keys::semitoneDiff (current->key, target);
            }
        }
        if (sh != lastShift)
        {
            const bool first = lastShift == 99;
            lastShift = sh;
            engine().keyShift = sh;
            if (auto* ch = studio.project.channelById (chopsId.load()))
                if (auto* sp = dynamic_cast<SamplerProcessor*> (ch->processor.get()))
                    if (auto* tp = dynamic_cast<juce::RangedAudioParameter*> (sp->getParameters()[0]))     // "Pitch" (demi-tons)
                        tp->setValueNotifyingHost (tp->convertTo0to1 ((float) sh));
            if (! first && current != nullptr)
                flash (L ("LIVE suit la tonalite du set : ", "LIVE follows the set's key: ") + Keys::name (current->key) + " -> " + Keys::name (Keys::transpose (current->key, sh))
                       + " (" + (sh > 0 ? "+" : "") + juce::String (sh) + L (" demi-tons)", " semitones)") + (std::abs (sh) > 3 ? L ("  - son nettement modifie", "  - sound clearly altered") : juce::String()));
            sendChangeMessage();
        }
        if (builder.queueSize() > 0) sendChangeMessage();      // progression de la préparation
        watchDecks();
    }

    //==============================================================================
    // STEMS sur les decks
    int LiveSet::DeckStems::blockAt (double seconds) const
    {
        if (kit == nullptr || blocks.empty()) return -1;
        const int bar = barAt (seconds);
        if (bar < blocks.front().startBar) return 0;
        for (int b = 0; b < (int) blocks.size(); ++b)
            if (bar < blocks[(size_t) b].endBar) return b;
        return (int) blocks.size() - 1;
    }

    float LiveSet::DeckStems::level (int stem, int b) const
    {
        if (! juce::isPositiveAndBelow (b, (int) blocks.size()) || ! juce::isPositiveAndBelow (stem, live::numStems)) return -100.0f;
        double a = 0; int n = 0;
        for (int bar = blocks[(size_t) b].startBar; bar < blocks[(size_t) b].endBar; ++bar)
            if (juce::isPositiveAndBelow (bar, (int) barDb.size())) { a += std::pow (10.0, barDb[(size_t) bar][(size_t) stem] / 10.0); ++n; }
        return n > 0 ? (float) (10.0 * std::log10 (a / n + 1.0e-12)) : -100.0f;
    }

    void LiveSet::watchDecks()
    {
        for (int d = 0; d < 2; ++d)
        {
            auto t = studio.dj.deck (d).getTrack();
            auto& ds = deckSt[(size_t) d];
            if (t == ds.track) continue;
            ds = DeckStems();
            ds.track = t;
            if (t != nullptr && ! t->isLive() && t->file.existsAsFile() && LiveKit::exists (t->file)) loadDeckStems (d);
            sendChangeMessage();
        }
    }

    void LiveSet::loadDeckStems (int d)
    {
        auto& ds = deckSt[(size_t) d];
        ds.loading = true;
        auto flag = alive;
        Track::Ptr track = ds.track;
        stemLoader.addJob ([this, flag, track, d]
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::shared_ptr<const LiveKit> kit (LiveKit::load (track->file).release());
            Deck::Stems::Ptr st = new Deck::Stems();
            std::vector<std::array<float, live::numStems>> barDb;
            std::vector<LiveBlock> blocks;
            juce::String err;
            if (kit == nullptr) err = L ("kit illisible", "unreadable kit");
            const int len = track->audio.getNumSamples();
            for (int s = 0; s < live::numStems && err.isEmpty(); ++s)
            {
                if (! flag->load()) return;
                auto stem = loadStemTrack (*kit, s, fm);
                if (stem == nullptr) { err = L ("stem illisible", "unreadable stem"); break; }
                auto& dst = st->audio[(size_t) s];
                const int ch = std::max (1, std::min (2, stem->audio.getNumChannels()));
                dst.setSize (2, len);
                dst.clear();
                if (std::abs (stem->sampleRate - track->sampleRate) < 0.5)
                {
                    const int n = std::min (len, stem->audio.getNumSamples());
                    for (int c = 0; c < 2; ++c) dst.copyFrom (c, 0, stem->audio, std::min (c, ch - 1), 0, n);
                }
                else
                {
                    // autre cadence (ne devrait pas arriver : même décodage) : rééchantillonné
                    const double ratio = stem->sampleRate / track->sampleRate;
                    for (int c = 0; c < 2; ++c)
                    {
                        juce::LagrangeInterpolator li;
                        const int avail = (int) ((stem->audio.getNumSamples() - 4) / ratio);
                        li.process (ratio, stem->audio.getReadPointer (std::min (c, ch - 1)), dst.getWritePointer (c), std::max (0, std::min (len, avail)));
                    }
                }
            }
            if (err.isEmpty())
            {
                st->engine = kit->engine;
                // niveau de chaque stem, mesure par mesure (grille du kit)
                const double sr = track->sampleRate;
                const int nb = std::max (1, kit->numBars);
                barDb.assign ((size_t) nb, {});
                for (int b = 0; b < nb; ++b)
                    for (int s = 0; s < live::numStems; ++s)
                    {
                        const int a = juce::jlimit (0, len, (int) (kit->barStart (b) * sr)), e = juce::jlimit (0, len, (int) (kit->barStart (b + 1) * sr));
                        double acc = 0;
                        const auto& buf = st->audio[(size_t) s];
                        for (int c = 0; c < 2; ++c)
                        {
                            const float* p = buf.getReadPointer (c);
                            for (int i = a; i < e; i += 4) acc += (double) p[i] * p[i];
                        }
                        const int cnt = std::max (1, (e - a) / 4 * 2);
                        barDb[(size_t) b][(size_t) s] = (float) (10.0 * std::log10 (acc / cnt + 1.0e-12));
                    }
                blocks = kit->blocks;
                if (blocks.empty())
                {
                    // ancien kit (sans découpage) : blocs de 8 mesures ; la section d'après les cases du kit
                    for (int b = 0; b < nb; b += 8)
                    {
                        LiveBlock blk { b, std::min (nb, b + 8), -1 };
                        for (int c = 0; c < live::numSections && blk.section < 0; ++c)
                            for (int s = 0; s < live::numStems; ++s)
                                if (kit->clips[(size_t) s][(size_t) c].startBar == b) { blk.section = c; break; }
                        blocks.push_back (blk);
                    }
                }
            }
            juce::MessageManager::callAsync ([this, flag, track, d, kit, st, barDb, blocks, err]
            {
                if (! flag->load()) return;
                auto& ds = deckSt[(size_t) d];
                if (ds.track != track) return;      // le deck a changé de morceau entre-temps
                ds.loading = false;
                ds.error = err;
                if (err.isEmpty())
                {
                    ds.kit = kit;
                    ds.barDb = barDb;
                    ds.blocks = blocks;
                    ds.ready = studio.dj.deck (d).setStems (track, st);
                    if (ds.ready)
                        studio.status (L ("STEMS prets sur le deck ", "STEMS ready on deck ") + (d == 0 ? "A" : "B") + " : " + track->title
                                       + (kit->engine == "demucs" ? L ("  (stems demucs : Refaire... dans Preparation = meilleure qualite)", "  (demucs stems: Redo... in the Prep tab = better quality)") : juce::String()));
                }
                else flash (juce::String ("STEMS deck ") + (d == 0 ? "A" : "B") + " : " + err);
                sendChangeMessage();
            });
        });
    }

    void LiveSet::deckJumpToBlock (int d, int b)
    {
        const auto& ds = deckSt[(size_t) juce::jlimit (0, 1, d)];
        if (ds.kit == nullptr || ! juce::isPositiveAndBelow (b, (int) ds.blocks.size())) return;
        auto& deck = studio.dj.deck (d);
        const double target = ds.blockStart (b);
        if (deck.playing.load())
        {
            // saut de mesures entières : on garde la place dans la mesure (le mix reste calé)
            const double pos = deck.targetSeconds();
            const int curBar = ds.barAt (pos);
            const int bars = ds.blocks[(size_t) b].startBar - curBar;
            if (bars != 0) deck.beatJump (bars * 4.0);
        }
        else
        {
            deck.cuePoint = target;
            deck.seekSeconds (target);
        }
    }

    void LiveSet::setDeckStem (int d, int stem, bool on)
    {
        if (juce::isPositiveAndBelow (stem, live::numStems)) studio.dj.deck (d).stemOn[(size_t) stem] = on;
    }

    void LiveSet::soloDeckStem (int d, int stem)
    {
        auto& deck = studio.dj.deck (d);
        bool alreadySolo = true;
        for (int s = 0; s < live::numStems; ++s) alreadySolo &= deck.stemOn[(size_t) s].load() == (s == stem);
        for (int s = 0; s < live::numStems; ++s) deck.stemOn[(size_t) s] = alreadySolo || s == stem;
    }

    void LiveSet::allDeckStems (int d)
    {
        for (auto& o : studio.dj.deck (d).stemOn) o = true;
    }

    juce::String LiveSet::deckStemsState (int d) const
    {
        const auto& ds = deckSt[(size_t) juce::jlimit (0, 1, d)];
        if (ds.track == nullptr) return L ("deck vide", "empty deck");
        if (ds.loading) return L ("chargement des stems...", "loading stems...");
        if (ds.error.isNotEmpty()) return L ("stems : ", "stems: ") + ds.error;
        if (ds.ready) return juce::String ("stems ") + (ds.kit != nullptr && ds.kit->engine == "demucs" ? "demucs" : "RoFormer");
        if (builder.isQueued (ds.track->file) || builder.current() == ds.track->file) return L ("preparation des stems en cours...", "preparing stems...");
        return L ("pas de stems (NEW sur cette page = preparer)", "no stems (NEW on this page = prepare)");
    }
}

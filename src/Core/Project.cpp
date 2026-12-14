#include "Project.h"

namespace pushdj
{
    void SampleData::computePeaks()
    {
        const int block = 256;
        const int n = buffer.getNumSamples();
        peaks.assign ((size_t) (n / block + 1), 0.0f);
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            auto* d = buffer.getReadPointer (ch);
            for (int i = 0; i < n; ++i)
            {
                auto& p = peaks[(size_t) (i / block)];
                p = std::max (p, std::abs (d[i]));
            }
        }
    }

    //==============================================================================
    Project::Project()
    {
        clearAll();
    }

    void Project::clearAll()
    {
        channels.clear();
        patterns.clear();
        clips.clear();
        session.clear();
        tracks.clear();
        inserts.clear();
        nextId = 1;
        numScenes = 8;
        sceneNames.clear();
        for (int i = 0; i < numScenes; ++i) sceneNames.add ("Scene " + juce::String (i + 1));

        for (int i = 0; i < 24; ++i)
            tracks.push_back ({ "Track " + juce::String (i + 1), juce::Colour (0xff4a5560) });

        for (int i = 0; i <= MAX_INSERTS; ++i)
        {
            auto ins = std::make_unique<MixerInsert>();
            ins->name = i == 0 ? juce::String ("Master") : "Insert " + juce::String (i);
            inserts.push_back (std::move (ins));
        }
        selectedChannel = 0;
        currentPatternId = addPattern().id;
        file = juce::File();
        dirty = false;
    }

    Channel* Project::channelById (int id) const
    {
        for (auto& c : channels) if (c->id == id) return c.get();
        return nullptr;
    }

    int Project::indexOfChannel (int id) const
    {
        for (size_t i = 0; i < channels.size(); ++i) if (channels[i]->id == id) return (int) i;
        return -1;
    }

    Channel* Project::selected() const
    {
        if (juce::isPositiveAndBelow (selectedChannel, (int) channels.size()))
            return channels[(size_t) selectedChannel].get();
        return nullptr;
    }

    Pattern* Project::patternById (int id) const
    {
        for (auto& p : patterns) if (p->id == id) return p.get();
        return nullptr;
    }

    int Project::patternIndex (int id) const
    {
        for (size_t i = 0; i < patterns.size(); ++i) if (patterns[i]->id == id) return (int) i;
        return -1;
    }

    Pattern& Project::addPattern (const juce::String& name)
    {
        auto p = std::make_unique<Pattern>();
        p->id = newId();
        p->name = name.isNotEmpty() ? name : "Pattern " + juce::String ((int) patterns.size() + 1);
        p->colour = channelPalette ((int) patterns.size() * 5 + 2);
        patterns.push_back (std::move (p));
        return *patterns.back();
    }

    int Project::sessionSlot (int channelId, int scene) const
    {
        auto it = session.find (channelId);
        if (it == session.end() || ! juce::isPositiveAndBelow (scene, (int) it->second.size())) return -1;
        return it->second[(size_t) scene];
    }

    void Project::setSessionSlot (int channelId, int scene, int patternId)
    {
        ensureScenes (scene + 1);
        auto& v = session[channelId];
        if ((int) v.size() < numScenes) v.resize ((size_t) numScenes, -1);
        v[(size_t) scene] = patternId;
    }

    void Project::ensureScenes (int n)
    {
        if (n <= numScenes) return;
        for (int i = numScenes; i < n; ++i) sceneNames.add ("Scene " + juce::String (i + 1));
        numScenes = n;
        for (auto& [k, v] : session) v.resize ((size_t) numScenes, -1);
    }

    int Project::songLengthTicks() const
    {
        int end = 0;
        for (auto& c : clips) end = std::max (end, c.end());
        return end;
    }

    int Project::firstFreeInsert() const
    {
        for (int i = 1; i <= MAX_INSERTS; ++i)
        {
            bool used = false;
            for (auto& c : channels) if (c->insert == i) { used = true; break; }
            if (! used) return i;
        }
        return 0;
    }

    //==============================================================================
    std::unique_ptr<juce::XmlElement> Project::musicalState() const
    {
        auto root = std::make_unique<juce::XmlElement> ("MUSIC");
        root->setAttribute ("bpm", bpm.load());
        root->setAttribute ("swing", (double) swing.load());
        root->setAttribute ("beatsPerBar", beatsPerBar);
        root->setAttribute ("currentPattern", currentPatternId);
        root->setAttribute ("nextId", nextId);
        root->setAttribute ("scenes", numScenes);
        root->setAttribute ("sceneNames", sceneNames.joinIntoString ("|"));

        auto* pats = root->createNewChildElement ("PATTERNS");
        for (auto& p : patterns)
        {
            auto* pe = pats->createNewChildElement ("PATTERN");
            pe->setAttribute ("id", p->id);
            pe->setAttribute ("name", p->name);
            pe->setAttribute ("colour", p->colour.toString());
            pe->setAttribute ("length", p->lengthTicks);
            for (auto& [chId, notes] : p->notes)
            {
                if (notes.empty()) continue;
                auto* ce = pe->createNewChildElement ("CH");
                ce->setAttribute ("id", chId);
                juce::MemoryOutputStream mo;
                for (auto& n : notes)
                    mo << n.key << ',' << n.start << ',' << n.length << ',' << juce::String (n.velocity, 3) << ';';
                ce->addTextElement (mo.toString());
            }
        }

        auto* chans = root->createNewChildElement ("CHANNELS");
        for (auto& c : channels)
        {
            auto* ce = chans->createNewChildElement ("CH");
            ce->setAttribute ("id", c->id);
            ce->setAttribute ("name", c->name);
            ce->setAttribute ("colour", c->colour.toString());
            ce->setAttribute ("insert", c->insert);
            ce->setAttribute ("volume", (double) c->volume);
            ce->setAttribute ("pan", (double) c->pan);
            ce->setAttribute ("mute", c->mute);
        }

        auto* trs = root->createNewChildElement ("TRACKS");
        for (auto& t : tracks)
        {
            auto* te = trs->createNewChildElement ("TRACK");
            te->setAttribute ("name", t.name);
            te->setAttribute ("colour", t.colour.toString());
            te->setAttribute ("mute", t.mute);
        }

        auto* cls = root->createNewChildElement ("CLIPS");
        for (auto& c : clips)
        {
            auto* ce = cls->createNewChildElement ("CLIP");
            ce->setAttribute ("track", c.track);
            ce->setAttribute ("start", c.start);
            ce->setAttribute ("length", c.length);
            ce->setAttribute ("pattern", c.patternId);
            ce->setAttribute ("channel", c.channelId);
            ce->setAttribute ("offset", c.offset);
            ce->setAttribute ("muted", c.muted);
        }

        auto* ses = root->createNewChildElement ("SESSION");
        for (auto& [chId, slots] : session)
        {
            auto* se = ses->createNewChildElement ("CH");
            se->setAttribute ("id", chId);
            juce::StringArray s;
            for (auto v : slots) s.add (juce::String (v));
            se->setAttribute ("slots", s.joinIntoString (","));
        }

        auto* mix = root->createNewChildElement ("MIXER");
        for (size_t i = 0; i < inserts.size(); ++i)
        {
            auto& ins = *inserts[i];
            auto* ie = mix->createNewChildElement ("INSERT");
            ie->setAttribute ("index", (int) i);
            ie->setAttribute ("name", ins.name);
            ie->setAttribute ("colour", ins.colour.toString());
            ie->setAttribute ("volume", (double) ins.volume);
            ie->setAttribute ("pan", (double) ins.pan);
            ie->setAttribute ("mute", ins.mute);
            ie->setAttribute ("solo", ins.solo);
        }
        return root;
    }

    void Project::restoreMusicalState (const juce::XmlElement& root)
    {
        bpm = root.getDoubleAttribute ("bpm", 128.0);
        swing = (float) root.getDoubleAttribute ("swing", 0.0);
        beatsPerBar = root.getIntAttribute ("beatsPerBar", 4);
        nextId = std::max (nextId, root.getIntAttribute ("nextId", nextId));
        numScenes = root.getIntAttribute ("scenes", 8);
        sceneNames = juce::StringArray::fromTokens (root.getStringAttribute ("sceneNames"), "|", "");
        while (sceneNames.size() < numScenes) sceneNames.add ("Scene " + juce::String (sceneNames.size() + 1));

        patterns.clear();
        if (auto* pats = root.getChildByName ("PATTERNS"))
        {
            for (auto* pe : pats->getChildIterator())
            {
                auto p = std::make_unique<Pattern>();
                p->id = pe->getIntAttribute ("id");
                p->name = pe->getStringAttribute ("name");
                p->colour = juce::Colour::fromString (pe->getStringAttribute ("colour", "ff5ac8e0"));
                p->lengthTicks = std::max (TICKS_PER_STEP, pe->getIntAttribute ("length", TICKS_PER_BAR));
                for (auto* ce : pe->getChildIterator())
                {
                    auto& vec = p->notes[ce->getIntAttribute ("id")];
                    for (auto& tok : juce::StringArray::fromTokens (ce->getAllSubText(), ";", ""))
                    {
                        auto parts = juce::StringArray::fromTokens (tok, ",", "");
                        if (parts.size() < 4) continue;
                        vec.push_back ({ parts[0].getIntValue(), parts[1].getIntValue(),
                                         std::max (1, parts[2].getIntValue()), (float) parts[3].getDoubleValue() });
                    }
                }
                patterns.push_back (std::move (p));
            }
        }
        if (patterns.empty()) addPattern();
        currentPatternId = root.getIntAttribute ("currentPattern", patterns.front()->id);
        if (patternById (currentPatternId) == nullptr) currentPatternId = patterns.front()->id;

        if (auto* chans = root.getChildByName ("CHANNELS"))
            for (auto* ce : chans->getChildIterator())
                if (auto* c = channelById (ce->getIntAttribute ("id")))
                {
                    c->name = ce->getStringAttribute ("name", c->name);
                    c->colour = juce::Colour::fromString (ce->getStringAttribute ("colour", c->colour.toString()));
                    c->insert = juce::jlimit (0, MAX_INSERTS, ce->getIntAttribute ("insert", c->insert));
                    c->volume = (float) ce->getDoubleAttribute ("volume", c->volume);
                    c->pan = (float) ce->getDoubleAttribute ("pan", c->pan);
                    c->mute = ce->getBoolAttribute ("mute", false);
                }

        if (auto* trs = root.getChildByName ("TRACKS"))
        {
            tracks.clear();
            for (auto* te : trs->getChildIterator())
                tracks.push_back ({ te->getStringAttribute ("name"),
                                    juce::Colour::fromString (te->getStringAttribute ("colour", "ff4a5560")),
                                    te->getBoolAttribute ("mute") });
        }

        clips.clear();
        if (auto* cls = root.getChildByName ("CLIPS"))
            for (auto* ce : cls->getChildIterator())
            {
                PlaylistClip c;
                c.track = ce->getIntAttribute ("track");
                c.start = ce->getIntAttribute ("start");
                c.length = std::max (1, ce->getIntAttribute ("length", TICKS_PER_BAR));
                c.patternId = ce->getIntAttribute ("pattern", -1);
                c.channelId = ce->getIntAttribute ("channel", -1);
                c.offset = ce->getIntAttribute ("offset");
                c.muted = ce->getBoolAttribute ("muted");
                clips.push_back (c);
            }

        session.clear();
        if (auto* ses = root.getChildByName ("SESSION"))
            for (auto* se : ses->getChildIterator())
            {
                std::vector<int> slots;
                for (auto& s : juce::StringArray::fromTokens (se->getStringAttribute ("slots"), ",", ""))
                    slots.push_back (s.getIntValue());
                slots.resize ((size_t) numScenes, -1);
                session[se->getIntAttribute ("id")] = slots;
            }

        if (auto* mix = root.getChildByName ("MIXER"))
            for (auto* ie : mix->getChildIterator())
            {
                const int i = ie->getIntAttribute ("index", -1);
                if (! juce::isPositiveAndBelow (i, (int) inserts.size())) continue;
                auto& ins = *inserts[(size_t) i];
                ins.name = ie->getStringAttribute ("name", ins.name);
                ins.colour = juce::Colour::fromString (ie->getStringAttribute ("colour", ins.colour.toString()));
                ins.volume = (float) ie->getDoubleAttribute ("volume", 0.8);
                ins.pan = (float) ie->getDoubleAttribute ("pan", 0.0);
                ins.mute = ie->getBoolAttribute ("mute");
                ins.solo = ie->getBoolAttribute ("solo");
            }
    }

    //==============================================================================
    void UndoHistory::snapshot()
    {
        const juce::ScopedLock sl (project.lock);
        undoStack.push_back (project.musicalState());
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
        project.dirty = true;
    }

    bool UndoHistory::undo()
    {
        if (undoStack.empty()) return false;
        const juce::ScopedLock sl (project.lock);
        redoStack.push_back (project.musicalState());
        project.restoreMusicalState (*undoStack.back());
        undoStack.pop_back();
        return true;
    }

    bool UndoHistory::redo()
    {
        if (redoStack.empty()) return false;
        const juce::ScopedLock sl (project.lock);
        undoStack.push_back (project.musicalState());
        project.restoreMusicalState (*redoStack.back());
        redoStack.pop_back();
        return true;
    }
}

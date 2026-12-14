#include "DDJ400Controller.h"

namespace pushdj
{
    DDJ400Controller::DDJ400Controller (Studio& s) : studio (s)
    {
        startTimerHz (30);
    }

    DDJ400Controller::~DDJ400Controller()
    {
        stopTimer();
        if (in != nullptr) in->stop();
    }

    void DDJ400Controller::checkDevices()
    {
        if (in != nullptr)
        {
            bool still = false;
            for (auto& d : juce::MidiInput::getAvailableDevices()) still |= d.identifier == in->getIdentifier();
            if (still) return;
            in->stop(); in.reset(); out.reset();
            studio.status (L ("DDJ-400 deconnecte", "DDJ-400 disconnected"));
        }
        juce::String inId, outId;
        for (auto& d : juce::MidiInput::getAvailableDevices()) if (d.name.containsIgnoreCase ("DDJ-400")) inId = d.identifier;
        for (auto& d : juce::MidiOutput::getAvailableDevices()) if (d.name.containsIgnoreCase ("DDJ-400")) outId = d.identifier;
        if (inId.isEmpty()) return;
        in = juce::MidiInput::openDevice (inId, this);
        if (outId.isNotEmpty()) out = juce::MidiOutput::openDevice (outId);
        if (in == nullptr) return;
        in->start();
        ledCache.clear();
        if (out != nullptr)
        {
            // Demande au contrôleur d'envoyer la position actuelle de ses potentiomètres/faders
            const juce::uint8 q[] = { 0x00, 0x40, 0x05, 0x00, 0x00, 0x02, 0x06, 0x00, 0x03, 0x01 };
            out->sendMessageNow (juce::MidiMessage::createSysExMessage (q, (int) sizeof (q)));
        }
        studio.status (L ("Pioneer DDJ-400 connecte", "Pioneer DDJ-400 connected"));
    }

    float DDJ400Controller::knob14 (int key, int lsbValue)
    {
        const int m = msb.count (key) ? msb[key] : 64;
        return (float) ((m << 7) | lsbValue) / 16383.0f;
    }

    void DDJ400Controller::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
    {
        if (m.getRawDataSize() < 3) return;
        const int status = m.getRawData()[0], d1 = m.getRawData()[1], v = m.getRawData()[2];
        auto& dj = studio.dj;

        // Chemin rapide (thread MIDI) : jogs, faders, potards
        if ((status == 0xB0 || status == 0xB1))
        {
            auto& deck = dj.deck (status & 0x0f);
            const int rel = v - 64;
            switch (d1)
            {
                case 0x21: deck.jogTurn (rel, false); return;          // côté du jog : pitch bend
                case 0x22: deck.jogTurn (rel, true); return;           // plateau touché : scratch
                case 0x23: deck.jogTurn (rel, false); return;          // plateau non touché : bend
                case 0x29: deck.jogSearch (rel); return;               // SHIFT + jog : recherche
                case 0x00: tempoMsb[(size_t) (status & 0x0f)] = v; return;
                case 0x20:
                {
                    const int full = (tempoMsb[(size_t) (status & 0x0f)] << 7) | v;
                    float r = 1.0f - full / 8192.0f;
                    deck.tempoSlider = invertTempo ? -r : r;
                    return;
                }
                case 0x04: case 0x07: case 0x0B: case 0x0F: case 0x13: msb[(status << 8) | d1] = v; return;
                case 0x24: deck.trim = juce::jmap (knob14 ((status << 8) | 0x04, v), -12.0f, 12.0f); return;
                case 0x27: case 0x2B: case 0x2F:
                {
                    const float x = knob14 ((status << 8) | (d1 - 0x20), v);
                    const float db = x < 0.5f ? juce::jmap (x, 0.0f, 0.5f, DJEngine::eqMinDb, 0.0f) : juce::jmap (x, 0.5f, 1.0f, 0.0f, 6.0f);
                    (d1 == 0x27 ? deck.eqHi : d1 == 0x2B ? deck.eqMid : deck.eqLow) = std::abs (db) < 0.3f ? 0.0f : db;
                    return;
                }
                case 0x33: deck.fader = knob14 ((status << 8) | 0x13, v); return;
                default: break;
            }
        }
        if (status == 0xB6)
        {
            switch (d1)
            {
                case 0x0D: case 0x17: case 0x18: case 0x1F: msb[(status << 8) | d1] = v; return;
                case 0x2D: dj.headphoneLevel = knob14 ((status << 8) | 0x0D, v); return;
                case 0x37: case 0x38:
                {
                    const float x = knob14 ((status << 8) | (d1 - 0x20), v) * 2.0f - 1.0f;
                    dj.deck (d1 == 0x37 ? 0 : 1).filter = std::abs (x) < 0.04f ? 0.0f : x;
                    return;
                }
                case 0x3F: dj.crossfader = knob14 ((status << 8) | 0x1F, v) * 2.0f - 1.0f; return;
                default: break;
            }
        }
        if (status == 0xB4)
        {
            if (d1 == 0x02) { msb[(status << 8) | d1] = v; return; }
            if (d1 == 0x22) { dj.fxLevel = knob14 ((status << 8) | 0x02, v); return; }
        }
        if ((status == 0x90 || status == 0x91) && (d1 == 0x36 || d1 == 0x67))
        {
            dj.deck (status & 0x0f).jogTouch (v > 0);
            return;
        }

        // Pads SAMPLER -> sons du Channel Rack (latence minimale)
        if ((status == 0x97 || status == 0x99) && d1 >= 0x30 && d1 <= 0x37)
        {
            const int idx = (status == 0x97 ? 0 : 8) + (d1 - 0x30);
            const auto& chans = studio.project.channels;
            if (juce::isPositiveAndBelow (idx, (int) chans.size()))
            {
                const int chId = chans[(size_t) idx]->id;
                if (v > 0) studio.playLive (chId, juce::MidiMessage::noteOn (1, 60, (juce::uint8) std::max (1, v)));
                else studio.playLive (chId, juce::MidiMessage::noteOff (1, 60));
            }
            return;
        }

        juce::MessageManager::callAsync ([this, m] { handleOnMessageThread (m); });
    }

    void DDJ400Controller::handleOnMessageThread (const juce::MidiMessage& m)
    {
        const int status = m.getRawData()[0], d1 = m.getRawData()[1], v = m.getRawData()[2];
        auto& dj = studio.dj;
        const bool press = v > 0;

        if (status == 0x90 || status == 0x91)
        {
            const int di = status & 0x0f;
            auto& deck = dj.deck (di);
            if (d1 == 0x3F) { shift[(size_t) di] = press; return; }
            if (d1 == 0x0C) { if (press) deck.cueDown(); else deck.cueUp(); return; }
            if (! press) return;
            switch (d1)
            {
                case 0x0B: deck.playPause(); break;
                case 0x47: deck.seekSeconds (deck.cuePoint.load()); if (! deck.playing) deck.playPause(); break;
                case 0x48: deck.jumpToStart(); break;
                case 0x10: deck.loopIn(); break;
                case 0x11: deck.loopOut(); break;
                case 0x4D: case 0x50: deck.reloopExit(); break;
                case 0x4C: deck.beatLoop (4); break;
                case 0x4E: deck.scaleLoop (2.0); break;
                case 0x51: deck.callCue (false); break;
                case 0x53: deck.callCue (true); break;
                case 0x3D: deck.addMemoryCue(); studio.status (L ("Memory cue ajoute", "Memory cue added")); break;      // SHIFT + ▶ = MEMORY
                case 0x3E: deck.deleteMemoryCue(); studio.status (L ("Memory cue supprime", "Memory cue deleted")); break;  // SHIFT + ◀ = DELETE
                case 0x54: studio.toggleDeckCue (di); break;
                case 0x58: deck.setSync (! deck.syncOn, 0); break;
                case 0x5C: studio.deckToMaster (di); break;   // appui long BEAT SYNC : le DAW suit ce deck
                case 0x60:
                {
                    static const float ranges[] = { 0.06f, 0.10f, 0.16f, 0.25f };
                    int cur = 0;
                    for (int k = 0; k < 4; ++k) if (std::abs (ranges[k] - deck.tempoRange.load()) < 0.001f) cur = k;
                    deck.tempoRange = ranges[(cur + 1) % 4];
                    studio.status (L ("Plage de tempo deck ", "Tempo range deck ") + juce::String (di == 0 ? "A" : "B") + L (" : +/-", ": +/-") + juce::String (juce::roundToInt (deck.tempoRange.load() * 100)) + "%");
                    break;
                }
                case 0x68: deck.quantize = ! deck.quantize; break;
                default: break;
            }
            return;
        }

        // Pads des decks
        if (status == 0x97 || status == 0x98 || status == 0x99 || status == 0x9A)
        {
            if (! press) return;
            const int di = (status == 0x97 || status == 0x98) ? 0 : 1;
            const bool sh = status == 0x98 || status == 0x9A;
            auto& deck = dj.deck (di);
            if (d1 <= 0x07) { deck.hotCue (d1, sh); return; }
            if (d1 >= 0x20 && d1 <= 0x27)
            {
                static const double jumps[] = { -1, 1, -2, 2, -4, 4, -8, 8 };
                deck.beatJump (jumps[d1 - 0x20] * (sh ? 4 : 1));
                return;
            }
            if (d1 >= 0x60 && d1 <= 0x67)
            {
                static const double loops[] = { 0.25, 0.5, 1, 2, 4, 8, 16, 32 };
                deck.beatLoop (loops[d1 - 0x60]);
                return;
            }
            if (d1 >= 0x30 && d1 <= 0x37 && sh)
            {
                // SHIFT + pad sampler : sélectionne le canal du Channel Rack
                studio.selectChannel ((di == 0 ? 0 : 8) + d1 - 0x30);
                return;
            }
            return;
        }

        if (status == 0x96 && press)
        {
            switch (d1)
            {
                case 0x46: studio.loadDeck (0, studio.library->entry (studio.library->cursor).file); break;
                case 0x47: studio.loadDeck (1, studio.library->entry (studio.library->cursor).file); break;
                case 0x41: studio.previewFile (studio.library->entry (studio.library->cursor).file); break;
                case 0x42:
                {
                    // SHIFT + BROWSE : dossier racine suivant
                    auto roots = studio.library->getRoots();
                    if (! roots.isEmpty())
                    {
                        rootIndex = (rootIndex + 1) % roots.size();
                        studio.library->setFolder (roots[rootIndex]);
                        studio.status (L ("Bibliotheque : ", "Library: ") + roots[rootIndex].getFullPathName());
                    }
                    break;
                }
                default: break;
            }
            return;
        }

        if (status == 0xB6 && d1 == 0x40)
        {
            const int delta = v < 64 ? v : v - 128;
            studio.library->moveCursor (delta);
            return;
        }

        if (status == 0x94)
        {
            if (d1 == 0x10 || d1 == 0x11 || d1 == 0x14)
            {
                if (press) dj.fxTarget = d1 == 0x10 ? 0 : d1 == 0x11 ? 1 : 2;
                return;
            }
            if (! press) return;
            switch (d1)
            {
                case 0x47: dj.fxOn = ! dj.fxOn; break;
                case 0x43: dj.fxOn = false; break;
                case 0x4A: dj.fxBeatIndex = std::max (0, dj.fxBeatIndex.load() - 1); break;
                case 0x4B: dj.fxBeatIndex = std::min (DJEngine::numFxBeats - 1, dj.fxBeatIndex.load() + 1); break;
                case 0x63: dj.fxType = (dj.fxType.load() + 1) % (int) BeatFxType::NumTypes; break;
                case 0x64: dj.fxType = (dj.fxType.load() + (int) BeatFxType::NumTypes - 1) % (int) BeatFxType::NumTypes; break;
                default: break;
            }
            studio.status (L ("Beat FX : ", "Beat FX: ") + beatFxName ((BeatFxType) dj.fxType.load()) + "  "
                           + juce::String (DJEngine::fxBeats[dj.fxBeatIndex.load()], 3) + L (" temps", " beats") + (dj.fxOn ? "  ON" : ""));
        }
    }

    void DDJ400Controller::led (int status, int data1, int value)
    {
        if (out == nullptr) return;
        const int key = (status << 8) | data1;
        if (auto it = ledCache.find (key); it != ledCache.end() && it->second == value) return;
        ledCache[key] = value;
        out->sendMessageNow (juce::MidiMessage ((juce::uint8) status, (juce::uint8) data1, (juce::uint8) value));
    }

    void DDJ400Controller::timerCallback()
    {
        if (out == nullptr) return;
        auto& dj = studio.dj;
        const bool blink = (juce::Time::getMillisecondCounter() / 400) % 2 == 0;
        for (int d = 0; d < 2; ++d)
        {
            auto& deck = dj.deck (d);
            const int st = 0x90 + d;
            const bool has = deck.hasTrack();
            led (st, 0x0B, deck.playing ? 0x7F : (has && blink ? 0x7F : 0));
            led (st, 0x0C, has && ! deck.playing ? 0x7F : 0);
            led (st, 0x58, deck.syncOn ? 0x7F : 0);
            led (st, 0x54, deck.pfl ? 0x7F : 0);
            led (st, 0x4D, deck.loopActive ? 0x7F : 0);
            led (st, 0x10, deck.loopActive ? 0x7F : 0);
            led (st, 0x11, deck.loopActive ? 0x7F : 0);
            led (0x9F, d, has ? 0x7F : 0);
            led (0xB0 + d, 0x02, juce::jlimit (0, 127, (int) (std::sqrt (deck.meter.load()) * 127)));
            const int padSt = d == 0 ? 0x97 : 0x99;
            for (int i = 0; i < 8; ++i)
            {
                led (padSt, i, deck.hotCues[(size_t) i].load() >= 0 ? 0x7F : 0);
                const int ch = d * 8 + i;
                led (padSt, 0x30 + i, ch < (int) studio.project.channels.size() ? 0x7F : 0);
            }
        }
        led (0x94, 0x47, dj.fxOn ? 0x7F : 0);
    }
}

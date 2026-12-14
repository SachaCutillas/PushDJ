#include "LiveKit.h"
#include "../Engine/BuiltinProcessors.h"
#include "../DJ/StreamFetch.h"

namespace pushdj
{
    //==============================================================================
    namespace live
    {
        juce::String stemName (int s)
        {
            static const char* n[] = { "DRUMS", "BASSE", "VOIX", "SYNTHES" };
            static const char* e[] = { "DRUMS", "BASS", "VOCALS", "SYNTHS" };
            return juce::isPositiveAndBelow (s, numStems) ? (english() ? e[s] : n[s]) : "";
        }

        juce::String sectionDisplayName (const juce::String& name)
        {
            if (! english()) return name;
            // noms enregistrés en français (kit.xml) -> anglais à l'affichage, numéro gardé ("Couplet 2" -> "Verse 2")
            static const char* fr[] = { "Couplet", "Montee", "Refrain", "Pont" };
            static const char* en[] = { "Verse", "Build", "Chorus", "Bridge" };
            const auto first = name.upToFirstOccurrenceOf (" ", false, false);
            for (int i = 0; i < 4; ++i)
                if (first == fr[i]) return juce::String (en[i]) + name.substring (first.length());
            return name;
        }

        juce::String stemFileName (int s)
        {
            static const char* n[] = { "drums", "bass", "vocals", "other" };
            return juce::isPositiveAndBelow (s, numStems) ? n[s] : "";
        }

        juce::Colour stemColour (int s)
        {
            static const juce::uint32 c[] = { 0xffff4a3d, 0xff3d8bff, 0xffffd23d, 0xffb46cff };
            return juce::Colour (c[(size_t) juce::jlimit (0, numStems - 1, s)]);
        }
    }

    //==============================================================================
    // KIT : fichiers
    //==============================================================================
    juce::File LiveKit::rootDir()
    {
        // PUSHDJ_LIVE_DIR : autre dossier (tests)
        const auto env = juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVE_DIR", {});
        auto d = env.isNotEmpty() ? juce::File (env) : appDataDir().getChildFile ("Live");
        d.createDirectory();
        return d;
    }

    juce::File LiveKit::dirFor (const juce::File& source)
    {
        const auto path = source.getFullPathName();
        const auto id = juce::String::toHexString (path.hashCode64())
                      + "_" + juce::File::createLegalFileName (source.getFileNameWithoutExtension()).substring (0, 40).trim();
        return rootDir().getChildFile (id);
    }

    bool LiveKit::exists (const juce::File& source)
    {
        const auto d = dirFor (source);
        if (! d.getChildFile ("kit.xml").existsAsFile()) return false;
        for (int s = 0; s < live::numStems; ++s)
            if (! d.getChildFile (live::stemFileName (s) + ".flac").existsAsFile()) return false;
        return true;
    }

    bool LiveKit::save() const
    {
        juce::XmlElement x ("PUSHDJ_LIVE_KIT");
        x.setAttribute ("version", version);
        x.setAttribute ("engine", engine);
        x.setAttribute ("source", source.getFullPathName());
        x.setAttribute ("title", title);
        x.setAttribute ("artist", artist);
        x.setAttribute ("bpm", bpm);
        x.setAttribute ("first", firstBeat);
        x.setAttribute ("rate", sampleRate);
        x.setAttribute ("duration", duration);
        x.setAttribute ("bars", numBars);
        x.setAttribute ("key", key);
        x.setAttribute ("scale", scale);
        x.setAttribute ("gainDb", (double) gainDb);
        x.setAttribute ("stemGain", (double) stemGain);
        x.setAttribute ("chops", numChops);
        x.setAttribute ("synth", synth);
        for (int c = 0; c < live::numSections; ++c)
        {
            auto* sec = x.createNewChildElement ("SECTION");
            sec->setAttribute ("name", sectionNames[(size_t) c]);
            for (int s = 0; s < live::numStems; ++s)
            {
                const auto& clip = clips[(size_t) s][(size_t) c];
                sec->setAttribute (live::stemFileName (s), clip.isEmpty() ? juce::String ("-") : juce::String (clip.startBar) + ":" + juce::String (clip.bars));
            }
        }
        juce::StringArray ch;
        for (int k : chords) ch.add (juce::String (k));
        x.createNewChildElement ("CHORDS")->addTextElement (ch.joinIntoString (" "));
        for (const auto& v : vox)
        {
            auto* e = x.createNewChildElement ("VOX");
            e->setAttribute ("kind", v.kind);
            e->setAttribute ("start", v.start);
            e->setAttribute ("len", v.len);
            e->setAttribute ("db", (double) v.db);
            e->setAttribute ("section", v.section);
        }
        for (const auto& b : blocks)
        {
            auto* e = x.createNewChildElement ("BLOCK");
            e->setAttribute ("start", b.startBar);
            e->setAttribute ("end", b.endBar);
            e->setAttribute ("section", b.section);
        }
        dir().createDirectory();
        return x.writeTo (dir().getChildFile ("kit.xml"));
    }

    std::unique_ptr<LiveKit> LiveKit::load (const juce::File& src)
    {
        if (! exists (src)) return nullptr;
        auto x = juce::XmlDocument::parse (dirFor (src).getChildFile ("kit.xml"));
        if (x == nullptr || ! x->hasTagName ("PUSHDJ_LIVE_KIT")) return nullptr;
        auto k = std::make_unique<LiveKit>();
        k->source = src;
        k->version = x->getIntAttribute ("version", 1);
        k->engine = x->getStringAttribute ("engine", "demucs");
        k->title = x->getStringAttribute ("title");
        k->artist = x->getStringAttribute ("artist");
        k->bpm = x->getDoubleAttribute ("bpm");
        k->firstBeat = x->getDoubleAttribute ("first");
        k->sampleRate = x->getDoubleAttribute ("rate", 44100.0);
        k->duration = x->getDoubleAttribute ("duration");
        k->numBars = x->getIntAttribute ("bars");
        k->key = x->getIntAttribute ("key", -1);
        k->scale = x->getIntAttribute ("scale", 1);
        k->gainDb = (float) x->getDoubleAttribute ("gainDb");
        k->stemGain = (float) x->getDoubleAttribute ("stemGain", 1.0);
        k->numChops = x->getIntAttribute ("chops");
        k->synth = canonicalBuiltinId (x->getStringAttribute ("synth"));
        int c = 0;
        for (auto* sec : x->getChildWithTagNameIterator ("SECTION"))
        {
            if (c >= live::numSections) break;
            k->sectionNames[(size_t) c] = sec->getStringAttribute ("name");
            for (int s = 0; s < live::numStems; ++s)
            {
                const auto v = sec->getStringAttribute (live::stemFileName (s), "-");
                auto& clip = k->clips[(size_t) s][(size_t) c];
                if (v == "-" || ! v.containsChar (':')) clip = {};
                else { clip.startBar = v.upToFirstOccurrenceOf (":", false, false).getIntValue(); clip.bars = v.fromFirstOccurrenceOf (":", false, false).getIntValue(); }
            }
            ++c;
        }
        if (auto* ch = x->getChildByName ("CHORDS"))
            for (auto& t : juce::StringArray::fromTokens (ch->getAllSubText(), " ", ""))
                if (t.isNotEmpty()) k->chords.push_back (t.getIntValue());
        if (k->bpm <= 0) return nullptr;
        for (auto* e : x->getChildWithTagNameIterator ("VOX"))
            k->vox.push_back ({ e->getDoubleAttribute ("start"), e->getDoubleAttribute ("len"), e->getIntAttribute ("kind"),
                                (float) e->getDoubleAttribute ("db", -100.0), e->getIntAttribute ("section", -1) });
        for (auto* e : x->getChildWithTagNameIterator ("BLOCK"))
            k->blocks.push_back ({ e->getIntAttribute ("start"), e->getIntAttribute ("end"), e->getIntAttribute ("section", -1) });
        return k;
    }

    //==============================================================================
    namespace
    {
        bool readAudio (juce::AudioFormatManager& fm, const juce::File& f, juce::AudioBuffer<float>& out, double& rate)
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            if (r == nullptr || r->lengthInSamples <= 0) return false;
            rate = r->sampleRate;
            const int len = (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 60 * 30));
            out.setSize (2, len);
            r->read (&out, 0, len, 0, true, true);
            return true;
        }

        bool writeAudio (juce::AudioFormat& fmt, const juce::File& f, const juce::AudioBuffer<float>& b, double rate, int bits)
        {
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
            if (os == nullptr) return false;
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), bits, {}, 0));
            if (w == nullptr) return false;
            os.release();
            return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }

        float dbOf (double meanSquare) { return (float) (10.0 * std::log10 (meanSquare + 1.0e-10)); }

        // Chromagramme par mesure (FFT sur le signal sous-échantillonné à ~11 kHz, 55 Hz .. 2 kHz)
        std::vector<std::array<float, 12>> chromaPerBar (const float* mono, int n, double sr, double firstBeat, double barSec, int numBars)
        {
            std::vector<std::array<float, 12>> out ((size_t) std::max (0, numBars));
            for (auto& a : out) a.fill (0.0f);
            if (numBars <= 0 || n < 4096) return out;
            const int dec = std::max (1, (int) std::round (sr / 11025.0));
            const double dsr = sr / dec;
            using Coefs = juce::dsp::IIR::Coefficients<float>;
            juce::dsp::IIR::Filter<float> lp1 (Coefs::makeLowPass (sr, 2400.0)), lp2 (Coefs::makeLowPass (sr, 2400.0));
            std::vector<float> x;
            x.reserve ((size_t) (n / dec + 1));
            for (int i = 0; i < n; ++i)
            {
                const float v = lp2.processSample (lp1.processSample (mono[i]));
                if (i % dec == 0) x.push_back (v);
            }
            constexpr int order = 12, N = 1 << order;   // 4096 points : ~2,7 Hz par bin, ~0,37 s
            juce::dsp::FFT fft (order);
            std::vector<float> win ((size_t) N), buf ((size_t) N * 2);
            for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / (N - 1));
            std::vector<int> binPc ((size_t) N / 2, -1);
            std::vector<float> binW ((size_t) N / 2, 0.0f);
            for (int b = 1; b < N / 2; ++b)
            {
                const double f = b * dsr / N;
                if (f < 55.0 || f > 2000.0) continue;
                const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
                const double nearest = std::round (midi);
                binPc[(size_t) b] = ((int) nearest % 12 + 12) % 12;
                binW[(size_t) b] = (float) std::pow (std::cos ((midi - nearest) * juce::MathConstants<double>::pi), 2.0);
            }
            const int hop = N / 2;
            for (int start = 0; start + N <= (int) x.size(); start += hop)
            {
                const double centre = (start + N * 0.5) / dsr;
                const int bar = (int) std::floor ((centre - firstBeat) / barSec);
                if (bar < 0 || bar >= numBars) continue;
                std::fill (buf.begin(), buf.end(), 0.0f);
                for (int i = 0; i < N; ++i) buf[(size_t) i] = x[(size_t) (start + i)] * win[(size_t) i];
                fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                auto& c = out[(size_t) bar];
                for (int b = 1; b < N / 2; ++b)
                    if (binPc[(size_t) b] >= 0) c[(size_t) binPc[(size_t) b]] += std::sqrt (buf[(size_t) b]) * binW[(size_t) b];
            }
            return out;
        }

        std::array<float, 12> normalised (std::array<float, 12> c)
        {
            double s = 0;
            for (float v : c) s += (double) v * v;
            const float k = s > 1.0e-12 ? (float) (1.0 / std::sqrt (s)) : 0.0f;
            for (auto& v : c) v *= k;
            return c;
        }
    }

    //==============================================================================
    // ANALYSE : sections, tonalité, gamme, accords, chops
    //==============================================================================
    namespace
    {
        // Découpe de la voix séparée en phrases et en mots (mode VOIX).
        //  - enveloppe toutes les 5 ms ; seuil sous la crête (robuste) ;
        //  - phrases : parties chantées séparées par plus de 300 ms de silence (1 temps à 2 mesures ; une phrase
        //    plus longue est coupée au creux le plus profond) ;
        //  - mots / syllabes : attaques (montée de 6 dB en 40 ms), jusqu'à l'attaque suivante (au plus 1 temps) ;
        //  - doublons (refrains répétés) écartés : même hauteur (chroma), même forme, même durée ;
        //  - 32 de chaque, les plus présents, rangés dans l'ordre du morceau.
        std::vector<LiveVox> sliceVocals (const std::vector<float>& v, double sr, double beatSec, double fb)
        {
            juce::ignoreUnused (fb);
            std::vector<LiveVox> out;
            const int hop = std::max (1, (int) std::round (sr * 0.005));
            const int frames = (int) v.size() / hop;
            if (frames < 100) return out;
            std::vector<float> env ((size_t) frames);
            for (int f = 0; f < frames; ++f)
            {
                double a = 0;
                for (int i = f * hop; i < (f + 1) * hop; ++i) a += (double) v[(size_t) i] * v[(size_t) i];
                env[(size_t) f] = (float) (10.0 * std::log10 (a / hop + 1.0e-12));
            }
            std::vector<float> sorted (env);
            std::sort (sorted.begin(), sorted.end());
            const float peak = sorted[(size_t) (frames * 0.995)];
            const float thr = std::max (-52.0f, peak - 34.0f);
            const double fsec = (double) hop / sr;
            auto frameAt = [&] (double sec) { return juce::jlimit (0, frames - 1, (int) std::round (sec / fsec)); };

            // parties actives (petits trous bouchés)
            struct Reg { int a, e; };
            std::vector<Reg> regs;
            for (int f = 0; f < frames;)
            {
                if (env[(size_t) f] < thr) { ++f; continue; }
                int e = f, gap = 0;
                while (e < frames && gap < 20) { gap = env[(size_t) e] < thr ? gap + 1 : 0; ++e; }
                e -= gap;
                if ((e - f) * fsec >= 0.06) regs.push_back ({ f, e });
                f = e + gap;
            }

            auto levelOf = [&] (int a, int e)
            {
                std::vector<float> x (env.begin() + a, env.begin() + std::max (a + 1, e));
                std::nth_element (x.begin(), x.begin() + (long) (x.size() * 3 / 4), x.end());
                return x[x.size() * 3 / 4];
            };

            // ---- phrases ----
            std::vector<LiveVox> phrases;
            for (size_t i = 0; i < regs.size();)
            {
                int a = regs[i].a, e = regs[i].e;
                size_t j = i + 1;
                while (j < regs.size() && (regs[j].a - e) * fsec < 0.30) { e = regs[j].e; ++j; }
                i = j;
                // trop longue : coupée au creux le plus profond entre 2 et 8 temps
                while ((e - a) * fsec > 8.0 * beatSec)
                {
                    const int lo = a + (int) (2.0 * beatSec / fsec), hi = std::min (e - 1, a + (int) (8.0 * beatSec / fsec));
                    int cut = hi; float best = 1.0e9f;
                    for (int f = lo; f < hi; ++f)
                    {
                        float m = 0; for (int k = 0; k < 12 && f + k < frames; ++k) m += env[(size_t) (f + k)];
                        if (m < best) { best = m; cut = f + 6; }
                    }
                    phrases.push_back ({ a * fsec - 0.010, (cut - a) * fsec + 0.010, 0, levelOf (a, cut), -1 });
                    a = cut;
                    while (a < e && env[(size_t) a] < thr) ++a;
                }
                if ((e - a) * fsec >= 0.25 * beatSec)
                    phrases.push_back ({ a * fsec - 0.010, (e - a) * fsec + 0.09, 0, levelOf (a, e), -1 });
            }

            // ---- mots / syllabes ----
            std::vector<LiveVox> words;
            for (const auto& r : regs)
            {
                std::vector<int> on { r.a };
                for (int f = r.a + 8; f < r.e; ++f)
                {
                    float mn = env[(size_t) (f - 1)];
                    for (int k = 2; k <= 8; ++k) mn = std::min (mn, env[(size_t) (f - k)]);
                    if (env[(size_t) f] - mn >= 6.0f && env[(size_t) f] > thr + 6.0f && (f - on.back()) * fsec >= 0.09)
                    {
                        on.push_back (f);
                        f += 4;
                    }
                }
                // départ : le creux juste avant la montée (l'attaque entière) ; fin : le creux avant le mot suivant
                std::vector<int> st (on.size());
                for (size_t k = 0; k < on.size(); ++k)
                {
                    int a = on[k];
                    const int lim = std::max (k > 0 ? on[k - 1] + 6 : r.a - 4, a - 14);
                    while (a - 1 >= std::max (0, lim) && env[(size_t) (a - 1)] < env[(size_t) a] + 0.5f) --a;
                    st[k] = a;
                }
                for (size_t k = 0; k < on.size(); ++k)
                {
                    const int a = st[k];
                    int e = std::min (frames - 1, r.e + 6);
                    if (k + 1 < on.size())
                    {
                        e = st[k + 1];
                        for (int f = on[k] + 6; f < st[k + 1]; ++f) if (env[(size_t) f] < env[(size_t) e]) e = f;
                    }
                    double len = (e - a) * fsec + 0.005;
                    if (len < 0.08) continue;
                    len = std::min (len, beatSec);
                    words.push_back ({ a * fsec - 0.005, len, 1, levelOf (a, std::min (e, a + (int) (len / fsec))), -1 });
                }
            }

            // ---- empreinte : chroma (hauteur) + forme de l'enveloppe ----
            juce::dsp::FFT fft (11);
            std::vector<float> win (2048), buf (4096);
            for (int i = 0; i < 2048; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / 2047.0f);
            struct Print { std::array<float, 12> chroma {}; std::array<float, 16> shape {}; };
            auto printOf = [&] (const LiveVox& s)
            {
                Print p;
                const int a = juce::jlimit (0, (int) v.size() - 1, (int) (s.start * sr)), len = (int) (s.len * sr);
                const int nWin = juce::jlimit (1, 8, len / 1024);
                for (int w = 0; w < nWin; ++w)
                {
                    const int st = a + (len - 2048) * (w + 1) / (nWin + 1);
                    std::fill (buf.begin(), buf.end(), 0.0f);
                    for (int i = 0; i < 2048; ++i) { const int ix = st + i; buf[(size_t) i] = ix >= 0 && ix < (int) v.size() ? v[(size_t) ix] * win[(size_t) i] : 0.0f; }
                    fft.performFrequencyOnlyForwardTransform (buf.data());
                    for (int b = 8; b < 700; ++b)
                    {
                        const double hz = b * sr / 2048.0;
                        const int pc = ((int) std::round (12.0 * std::log2 (hz / 440.0)) + 9 + 1200) % 12;
                        p.chroma[(size_t) pc] += buf[(size_t) b];
                    }
                }
                const int fa = frameAt (s.start), fe = std::max (fa + 16, frameAt (s.start + s.len));
                for (int k = 0; k < 16; ++k) p.shape[(size_t) k] = env[(size_t) juce::jlimit (0, frames - 1, fa + (fe - fa) * k / 16)];
                return p;
            };
            auto cosine = [] (const float* x, const float* y, int n, bool centre)
            {
                double mx = 0, my = 0;
                if (centre) { for (int i = 0; i < n; ++i) { mx += x[i]; my += y[i]; } mx /= n; my /= n; }
                double xy = 0, xx = 0, yy = 0;
                for (int i = 0; i < n; ++i) { xy += (x[i] - mx) * (y[i] - my); xx += (x[i] - mx) * (x[i] - mx); yy += (y[i] - my) * (y[i] - my); }
                return xx > 0 && yy > 0 ? xy / std::sqrt (xx * yy) : 0.0;
            };
            // netteté : un chop qui part du silence et y retourne (mot isolé, fin de phrase) sonne mieux seul
            auto clean = [&] (const LiveVox& c)
            {
                const int fa = frameAt (c.start), fe = std::max (fa + 4, frameAt (c.start + c.len));
                float pk = -200.0f;
                for (int f = fa; f < fe; ++f) pk = std::max (pk, env[(size_t) f]);
                const float s0 = env[(size_t) fa] - pk, s1 = env[(size_t) std::min (frames - 1, fe - 1)] - pk;
                return 0.5f * juce::jlimit (0.0f, 30.0f, -s0) + 0.35f * juce::jlimit (0.0f, 30.0f, -s1);
            };
            auto choose = [&] (std::vector<LiveVox> cand)
            {
                std::vector<std::pair<float, LiveVox>> scored;
                for (auto& c : cand) scored.push_back ({ c.db + clean (c), c });
                std::sort (scored.begin(), scored.end(), [] (const auto& x, const auto& y) { return x.first > y.first; });
                cand.clear();
                for (auto& sc : scored) cand.push_back (sc.second);
                std::vector<LiveVox> keep;
                std::vector<Print> prints;
                for (auto& c : cand)
                {
                    if (c.db < thr + 8.0f) continue;
                    const auto pc = printOf (c);
                    bool dup = false;
                    for (size_t k = 0; k < keep.size() && ! dup; ++k)
                    {
                        const double dr = c.len / keep[k].len;
                        dup = dr > 0.88 && dr < 1.14 && cosine (pc.chroma.data(), prints[k].chroma.data(), 12, false) > 0.97
                              && cosine (pc.shape.data(), prints[k].shape.data(), 16, true) > 0.90;
                    }
                    if (dup) continue;
                    keep.push_back (c);
                    prints.push_back (pc);
                    if ((int) keep.size() >= live::numVoxPerKind) break;
                }
                std::sort (keep.begin(), keep.end(), [] (const LiveVox& x, const LiveVox& y) { return x.start < y.start; });
                for (auto& k : keep) k.start = std::max (0.0, k.start);
                return keep;
            };
            for (auto& x : choose (phrases)) out.push_back (x);
            for (auto& x : choose (words)) out.push_back (x);
            return out;
        }
    }

    std::unique_ptr<LiveKit> LiveKitBuilder::analyse (const juce::File& source, const LibraryEntry& info,
                                                      const std::array<juce::AudioBuffer<float>, live::numStems>& stems,
                                                      double sr, juce::AudioBuffer<float>* chopsOut, juce::String& error)
    {
        using namespace live;
        auto kit = std::make_unique<LiveKit>();
        kit->source = source;
        kit->title = info.title.isNotEmpty() ? info.title : source.getFileNameWithoutExtension();
        kit->artist = info.artist;
        kit->bpm = info.bpm;
        kit->sampleRate = sr;
        kit->gainDb = info.autoGainDb();
        kit->synth = "pushdj.synth";
        if (kit->bpm <= 0) { error = L ("BPM inconnu (analysez d'abord le morceau)", "Unknown BPM (analyse the track first)"); return nullptr; }
        const int n = stems[0].getNumSamples();
        for (auto& b : stems) if (b.getNumSamples() != n || b.getNumChannels() < 2) { error = L ("stems incomplets", "incomplete stems"); return nullptr; }
        kit->duration = n / sr;
        const double beatSec = 60.0 / kit->bpm, barSec = 4.0 * beatSec;
        double fb = std::fmod (info.firstBeat, barSec);
        if (fb < 0) fb += barSec;
        kit->firstBeat = fb;
        const int numBars = (int) std::floor ((kit->duration - fb) / barSec);
        kit->numBars = numBars;
        if (numBars < 4) { error = L ("morceau trop court", "track too short"); return nullptr; }

        // ---- mono par stem ----
        std::array<std::vector<float>, numStems> mono;
        for (int s = 0; s < numStems; ++s)
        {
            mono[(size_t) s].resize ((size_t) n);
            const float* l = stems[(size_t) s].getReadPointer (0);
            const float* r = stems[(size_t) s].getReadPointer (1);
            for (int i = 0; i < n; ++i) mono[(size_t) s][(size_t) i] = 0.5f * (l[i] + r[i]);
        }
        auto sampleAt = [&] (double sec) { return juce::jlimit (0, n, (int) std::round (sec * sr)); };

        // ---- énergie par temps et par stem (dB) ----
        const int numBeats = numBars * 4;
        std::array<std::vector<float>, numStems> beatDb;
        for (int s = 0; s < numStems; ++s)
        {
            auto& v = beatDb[(size_t) s];
            v.resize ((size_t) numBeats);
            const auto& m = mono[(size_t) s];
            for (int b = 0; b < numBeats; ++b)
            {
                const int a = sampleAt (fb + b * beatSec), e = sampleAt (fb + (b + 1) * beatSec);
                double acc = 0;
                for (int i = a; i < e; ++i) acc += (double) m[(size_t) i] * m[(size_t) i];
                v[(size_t) b] = dbOf (acc / std::max (1, e - a));
            }
        }
        auto barDb = [&] (int s, int bar) { double a = 0; for (int k = 0; k < 4; ++k) a += std::pow (10.0, beatDb[(size_t) s][(size_t) (bar * 4 + k)] / 10.0); return dbOf (a / 4.0); };

        // ---- chromas par mesure (basse, voix, autres) + harmonie sans batterie ----
        std::vector<float> harm ((size_t) n);
        for (int i = 0; i < n; ++i) harm[(size_t) i] = mono[1][(size_t) i] * 0.6f + mono[2][(size_t) i] * 0.5f + mono[3][(size_t) i];
        const auto chBass = chromaPerBar (mono[1].data(), n, sr, fb, barSec, numBars);
        const auto chVox = chromaPerBar (mono[2].data(), n, sr, fb, barSec, numBars);
        const auto chOther = chromaPerBar (mono[3].data(), n, sr, fb, barSec, numBars);

        // ---- tonalité (sans la batterie) et gamme ----
        kit->key = detectKey (harm.data(), n, sr);
        if (kit->key < 0) kit->key = info.key;
        std::array<double, 12> global {};
        for (int b = 0; b < numBars; ++b)
            for (int p = 0; p < 12; ++p)
                global[(size_t) p] += chOther[(size_t) b][(size_t) p] + 0.7 * chBass[(size_t) b][(size_t) p] + 0.5 * chVox[(size_t) b][(size_t) p];
        if (kit->key >= 0)
        {
            static const std::vector<std::pair<int, std::vector<int>>> minorModes {
                { 1, { 0, 2, 3, 5, 7, 8, 10 } }, { 2, { 0, 2, 3, 5, 7, 9, 10 } }, { 5, { 0, 1, 3, 5, 7, 8, 10 } }, { 7, { 0, 2, 3, 5, 7, 8, 11 } } };
            static const std::vector<std::pair<int, std::vector<int>>> majorModes {
                { 0, { 0, 2, 4, 5, 7, 9, 11 } }, { 3, { 0, 2, 4, 5, 7, 9, 10 } }, { 4, { 0, 2, 4, 6, 7, 9, 11 } } };
            const auto& modes = Keys::isMinor (kit->key) ? minorModes : majorModes;
            double tot = 0;
            for (double v : global) tot += v;
            const int root = kit->key % 12;
            auto fit = [&] (const std::vector<int>& steps) { double a = 0; for (int st : steps) a += global[(size_t) ((root + st) % 12)]; return tot > 0 ? a / tot : 0.0; };
            const double base = fit (modes[0].second);
            kit->scale = modes[0].first;
            double best = base + 0.02;                     // une gamme modale doit coller nettement mieux
            for (size_t m = 1; m < modes.size(); ++m)
                if (const double f = fit (modes[m].second); f > best) { best = f; kit->scale = modes[m].first; }
        }

        // ---- accords par mesure ----
        kit->chords.assign ((size_t) numBars, -1);
        {
            std::array<bool, 12> inScale {};
            if (kit->key >= 0)
            {
                static const int maj[] = { 0, 2, 4, 5, 7, 9, 11 }, mnr[] = { 0, 2, 3, 5, 7, 8, 10 };
                for (int st : (Keys::isMinor (kit->key) ? mnr : maj)) inScale[(size_t) ((kit->key % 12 + st) % 12)] = true;
            }
            for (int b = 0; b < numBars; ++b)
            {
                if (std::max (barDb (1, b), barDb (3, b)) < -50.0f) continue;     // ni basse ni synthés
                std::array<float, 12> h {};
                const auto o = normalised (chOther[(size_t) b]), bs = normalised (chBass[(size_t) b]), vx = normalised (chVox[(size_t) b]);
                for (int p = 0; p < 12; ++p) h[(size_t) p] = o[(size_t) p] + 0.5f * bs[(size_t) p] + 0.35f * vx[(size_t) p];
                h = normalised (h);
                float bestScore = -1.0f; int best = -1;
                for (int k = 0; k < 24; ++k)
                {
                    const int r = k % 12, third = (r + (k >= 12 ? 3 : 4)) % 12, fifth = (r + 7) % 12;
                    std::array<float, 12> t {};
                    t[(size_t) r] = 1.0f; t[(size_t) third] = 0.8f; t[(size_t) fifth] = 0.8f;
                    t = normalised (t);
                    float sc = 0;
                    for (int p = 0; p < 12; ++p) sc += h[(size_t) p] * t[(size_t) p];
                    sc += 0.15f * bs[(size_t) r];                                    // la basse sur la fondamentale
                    if (inScale[(size_t) r] && inScale[(size_t) third] && inScale[(size_t) fifth]) sc += 0.05f;   // accord de la gamme
                    if (sc > bestScore) { bestScore = sc; best = k; }
                }
                kit->chords[(size_t) b] = bestScore > 0.55f ? best : -1;
            }
        }

        // ---- sections : blocs de 8 mesures calés sur les changements du morceau ----
        // caractéristiques par mesure : énergie de chaque stem + harmonie
        std::vector<std::vector<float>> feat ((size_t) numBars);
        for (int b = 0; b < numBars; ++b)
        {
            auto& f = feat[(size_t) b];
            for (int s = 0; s < numStems; ++s) f.push_back (juce::jlimit (-1.5f, 0.0f, barDb (s, b) / 40.0f) * 2.0f);
            const auto o = normalised (chOther[(size_t) b]);
            for (int p = 0; p < 12; ++p) f.push_back (o[(size_t) p] * 0.5f);
        }
        auto dist = [] (const std::vector<float>& a, const std::vector<float>& c) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d += (a[i] - c[i]) * (a[i] - c[i]); return std::sqrt (d); };
        std::vector<double> novelty ((size_t) numBars, 0.0);
        for (int b = 2; b + 1 < numBars; ++b)
        {
            std::vector<float> before (feat[0].size(), 0.0f), after (feat[0].size(), 0.0f);
            for (size_t i = 0; i < before.size(); ++i)
            {
                before[i] = 0.5f * (feat[(size_t) b - 1][i] + feat[(size_t) b - 2][i]);
                after[i] = 0.5f * (feat[(size_t) b][i] + feat[(size_t) b + 1][i]);
            }
            novelty[(size_t) b] = dist (before, after);
        }
        int offset = 0;
        {
            double best = -1;
            for (int o = 0; o < 8; ++o)
            {
                double sum = 0;
                for (int b = o; b < numBars; b += 8) sum += novelty[(size_t) b];
                if (sum > best + 1.0e-9) { best = sum; offset = o; }
            }
        }
        std::vector<int> starts { 0 };
        for (int b = offset; b < numBars; b += 8)
            if (b - starts.back() >= 4) starts.push_back (b);
        if (numBars - starts.back() < 2 && starts.size() > 1) starts.pop_back();
        struct Block { int start, end, loop; };
        std::vector<Block> blocks;
        for (size_t i = 0; i < starts.size(); ++i)
        {
            const int s = starts[i], e = i + 1 < starts.size() ? starts[i + 1] : numBars;
            int L = 1;
            while (L * 2 <= std::min (8, e - s)) L *= 2;
            blocks.push_back ({ s, e, L });
        }

        // énergie de chaque stem sur la boucle de chaque bloc
        const int nb = (int) blocks.size();
        std::vector<std::array<float, numStems>> blockDb ((size_t) nb);
        std::array<float, numStems> stemMax;
        stemMax.fill (-100.0f);
        for (int i = 0; i < nb; ++i)
            for (int s = 0; s < numStems; ++s)
            {
                double a = 0;
                for (int b = blocks[(size_t) i].start; b < blocks[(size_t) i].start + blocks[(size_t) i].loop; ++b) a += std::pow (10.0, barDb (s, b) / 10.0);
                blockDb[(size_t) i][(size_t) s] = dbOf (a / blocks[(size_t) i].loop);
                stemMax[(size_t) s] = std::max (stemMax[(size_t) s], blockDb[(size_t) i][(size_t) s]);
            }
        auto present = [&] (int i, int s) { const float d = blockDb[(size_t) i][(size_t) s]; return d > -50.0f && d > stemMax[(size_t) s] - 20.0f; };

        // distance entre deux blocs : par stem, temps par temps (rythme) + harmonie mesure par mesure
        auto stemChroma = [&] (int s, int bar) -> std::array<float, 12>
        {
            if (s == 1) return normalised (chBass[(size_t) bar]);
            if (s == 2) return normalised (chVox[(size_t) bar]);
            if (s == 3) return normalised (chOther[(size_t) bar]);
            return {};
        };
        auto blockDist = [&] (int i, int j)
        {
            const int L = std::min (blocks[(size_t) i].loop, blocks[(size_t) j].loop);
            double num = 0, den = 0;
            for (int s = 0; s < numStems; ++s)
            {
                const double w = std::max (present (i, s), present (j, s)) ? 1.0 : 0.15;
                double d = 0;
                for (int k = 0; k < L; ++k)
                {
                    const int ba = blocks[(size_t) i].start + k, bb = blocks[(size_t) j].start + k;
                    for (int q = 0; q < 4; ++q)
                    {
                        const float x = juce::jlimit (-60.0f, 0.0f, beatDb[(size_t) s][(size_t) (ba * 4 + q)]) / 20.0f;
                        const float y = juce::jlimit (-60.0f, 0.0f, beatDb[(size_t) s][(size_t) (bb * 4 + q)]) / 20.0f;
                        d += std::abs (x - y) * 0.25;
                    }
                    if (s > 0)
                    {
                        const auto ca = stemChroma (s, ba), cb = stemChroma (s, bb);
                        double c = 0;
                        for (int p = 0; p < 12; ++p) c += ca[(size_t) p] * cb[(size_t) p];
                        d += (1.0 - c) * 1.5;
                    }
                }
                num += w * d / L; den += w;
            }
            return den > 0 ? num / den : 0.0;
        };

        // regroupement : les blocs qui se ressemblent (refrain 1 / refrain 2) ne font qu'une section ; au plus 8.
        // Regroupement hiérarchique (lien moyen) : on fusionne les deux groupes les plus proches tant qu'il y en a
        // plus de 8, ou tant que deux groupes sont quasi identiques.
        std::vector<std::vector<double>> D ((size_t) nb, std::vector<double> ((size_t) nb, 0.0));
        for (int i = 0; i < nb; ++i) for (int j = i + 1; j < nb; ++j) D[(size_t) i][(size_t) j] = D[(size_t) j][(size_t) i] = blockDist (i, j);
        std::vector<std::vector<int>> clusters;
        for (int i = 0; i < nb; ++i) clusters.push_back ({ i });
        auto link = [&] (const std::vector<int>& x, const std::vector<int>& y) { double a = 0; for (int i : x) for (int j : y) a += D[(size_t) i][(size_t) j]; return a / (double) (x.size() * y.size()); };
        constexpr double sameThreshold = 0.30;      // en dessous : la même section (répétition)
        for (;;)
        {
            double best = 1.0e9; int bi = -1, bj = -1;
            for (int i = 0; i < (int) clusters.size(); ++i)
                for (int j = i + 1; j < (int) clusters.size(); ++j)
                    if (const double d = link (clusters[(size_t) i], clusters[(size_t) j]); d < best) { best = d; bi = i; bj = j; }
            if (bi < 0 || ((int) clusters.size() <= numSections && best > sameThreshold)) break;
            auto& A = clusters[(size_t) bi];
            A.insert (A.end(), clusters[(size_t) bj].begin(), clusters[(size_t) bj].end());
            std::sort (A.begin(), A.end());
            clusters.erase (clusters.begin() + bj);
        }
        std::sort (clusters.begin(), clusters.end(), [] (const auto& x, const auto& y) { return x[0] < y[0]; });   // ordre du morceau
        if (juce::SystemStats::getEnvironmentVariable ("PUSHDJ_LIVEKIT_DEBUG", {}).isNotEmpty())
        {
            std::printf ("decalage des phrases : %d mesures\n", offset);
            for (int i = 0; i < nb; ++i)
            {
                int cl = -1;
                for (int c = 0; c < (int) clusters.size(); ++c) for (int m : clusters[(size_t) c]) if (m == i) cl = c;
                std::printf ("bloc %2d  m%-3d-%-3d boucle %d  dB D %6.1f B %6.1f V %6.1f S %6.1f  groupe %d  | dist.", i, blocks[(size_t) i].start + 1, blocks[(size_t) i].end,
                             blocks[(size_t) i].loop, blockDb[(size_t) i][0], blockDb[(size_t) i][1], blockDb[(size_t) i][2], blockDb[(size_t) i][3], cl);
                for (int j = 0; j < nb; ++j) std::printf (" %.2f", D[(size_t) i][(size_t) j]);
                std::printf ("\n");
            }
        }

        // noms : Intro, Montée, Drop, Break, Couplet, Outro (numérotés s'ils reviennent)
        auto blockKind = [&] (int i)
        {
            const bool drums = present (i, 0), bass = present (i, 1);
            const bool loud = drums && blockDb[(size_t) i][0] > stemMax[0] - 4.0f && (! bass || blockDb[(size_t) i][1] > stemMax[1] - 5.0f);
            if (loud) return juce::String ("Drop");
            if (i == 0) return juce::String ("Intro");
            if (i == nb - 1) return juce::String ("Outro");
            const bool nextLoud = i + 1 < nb && present (i + 1, 0) && blockDb[(size_t) i + 1][0] > stemMax[0] - 4.0f;
            if (nextLoud && blockDb[(size_t) i][0] < blockDb[(size_t) i + 1][0] - 1.0f) return juce::String ("Montee");
            if (! drums || blockDb[(size_t) i][0] < stemMax[0] - 12.0f) return juce::String ("Break");
            return juce::String ("Couplet");
        };
        std::map<juce::String, int> seen;
        for (int c = 0; c < live::numSections; ++c)
        {
            kit->sectionNames[(size_t) c] = {};
            for (int s = 0; s < numStems; ++s) kit->clips[(size_t) s][(size_t) c] = {};
        }
        // les sections calmes (intro, outro) : seuil de présence plus bas ; une section où rien ne joue est sautée
        auto presentRelaxed = [&] (int i, int s) { const float d = blockDb[(size_t) i][(size_t) s]; return d > -50.0f && d > stemMax[(size_t) s] - 32.0f; };
        int col = 0;
        kit->blocks.clear();
        for (int i = 0; i < nb; ++i) kit->blocks.push_back ({ blocks[(size_t) i].start, blocks[(size_t) i].end, -1 });
        for (int k = 0; k < (int) clusters.size() && col < live::numSections; ++k)
        {
            const auto& members = clusters[(size_t) k];
            std::array<LiveClip, numStems> clipsOf {};
            bool any = false;
            for (int pass = 0; pass < 2 && ! any; ++pass)
                for (int s = 0; s < numStems; ++s)
                {
                    // le bloc où ce stem est le plus présent (ex. la voix n'arrive qu'au 2e refrain)
                    int best = -1; float bestDb = -1000.0f;
                    for (int i : members)
                        if ((pass == 0 ? present (i, s) : presentRelaxed (i, s)) && blockDb[(size_t) i][(size_t) s] > bestDb) { bestDb = blockDb[(size_t) i][(size_t) s]; best = i; }
                    if (best >= 0) { clipsOf[(size_t) s] = { blocks[(size_t) best].start, blocks[(size_t) best].loop }; any = true; }
                }
            if (! any) continue;
            const auto kind = blockKind (members[0]);
            const int count = ++seen[kind];
            kit->sectionNames[(size_t) col] = count > 1 ? kind + " " + juce::String (count) : kind;
            for (int s = 0; s < numStems; ++s) kit->clips[(size_t) s][(size_t) col] = clipsOf[(size_t) s];
            for (int i : members) kit->blocks[(size_t) i].section = col;
            ++col;
        }

        // ---- mode VOIX : phrases et mots de la voix séparée ----
        kit->numChops = 0;
        kit->vox = sliceVocals (mono[2], sr, beatSec, fb);
        for (auto& v : kit->vox)
        {
            // section d'où vient le chop : la case de la voix (sinon d'un autre stem) qui contient sa mesure
            const int bar = (int) std::floor ((v.start + 0.05 - fb) / barSec);
            for (int pass = 0; pass < 2 && v.section < 0; ++pass)
                for (int c = 0; c < live::numSections && v.section < 0; ++c)
                    for (int st = (pass == 0 ? 2 : 0); st < (pass == 0 ? 3 : numStems); ++st)
                    {
                        const auto& cl = kit->clips[(size_t) st][(size_t) c];
                        if (! cl.isEmpty() && bar >= cl.startBar && bar < cl.startBar + cl.bars) { v.section = c; break; }
                    }
        }
        juce::ignoreUnused (chopsOut);
        return kit;
    }

    //==============================================================================
    // FILE DE PRÉPARATION
    //==============================================================================
    LiveKitBuilder::LiveKitBuilder (Library& lib) : juce::Thread ("LIVE kits"), library (lib)
    {
        formats.registerBasicFormats();
        startThread (juce::Thread::Priority::low);
    }

    LiveKitBuilder::~LiveKitBuilder()
    {
        *alive = false;
        signalThreadShouldExit();
        notify();
        stopThread (20000);
    }

    juce::File LiveKitBuilder::findDemucs()
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        for (auto f : { home.getChildFile (".local/bin/demucs"), juce::File ("/opt/homebrew/bin/demucs"), juce::File ("/usr/local/bin/demucs") })
            if (f.existsAsFile()) return f;
        return StreamFetcher::findTool ("demucs");
    }

    juce::String LiveKitBuilder::installHint()
    {
        return L ("Separateur de stems introuvable. Dans le Terminal : ", "Stem separator not found. In Terminal: ") + "brew install uv && "
               "uv tool install --python 3.12 \"audio-separator[cpu]\" --with audioread --with imageio-ffmpeg";
    }

    juce::File LiveKitBuilder::findSeparator()
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        for (auto f : { home.getChildFile (".local/bin/audio-separator"), juce::File ("/opt/homebrew/bin/audio-separator"), juce::File ("/usr/local/bin/audio-separator") })
            if (f.existsAsFile()) return f;
        return {};
    }

    juce::File LiveKitBuilder::modelsDir() { return appDataDir().getChildFile ("Models"); }

    namespace
    {
        // audio-separator veut "ffmpeg" dans le PATH : celui de Homebrew, sinon celui livré avec l'outil (imageio-ffmpeg),
        // exposé sous le nom "ffmpeg" dans ~/Library/Application Support/PushDJ/bin
        juce::String separatorPath (const juce::File& tool)
        {
            juce::StringArray dirs;
            for (auto d : { juce::File ("/opt/homebrew/bin"), juce::File ("/usr/local/bin") })
                if (d.getChildFile ("ffmpeg").existsAsFile()) dirs.add (d.getFullPathName());
            if (dirs.isEmpty())
            {
                const auto bin = appDataDir().getChildFile ("bin");
                auto link = bin.getChildFile ("ffmpeg");
                if (! link.existsAsFile())
                {
                    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
                    juce::Array<juce::File> found;
                    home.getChildFile (".local/share/uv/tools/audio-separator").findChildFiles (found, juce::File::findFiles, true, "ffmpeg-macos-*");
                    if (! found.isEmpty())
                    {
                        bin.createDirectory();
                        link.deleteFile();
                        found[0].createSymbolicLink (link, true);
                    }
                }
                dirs.add (bin.getFullPathName());
            }
            dirs.add (tool.getParentDirectory().getFullPathName());
            dirs.addArray ({ "/usr/bin", "/bin", "/usr/sbin", "/sbin" });
            return dirs.joinIntoString (":");
        }
    }

    void LiveKitBuilder::enqueue (const juce::File& f)
    {
        {
            const juce::ScopedLock sl (lock);
            if (queue.contains (f) || working == f) return;
            queue.add (f);
        }
        notify();
    }

    void LiveKitBuilder::reanalyse (const juce::File& f)
    {
        {
            const juce::ScopedLock sl (lock);
            if (queue.contains (f) || working == f) return;
            queue.add (f);
            reanalyseOnly.addIfNotAlreadyThere (f);
        }
        notify();
    }

    bool LiveKitBuilder::isQueued (const juce::File& f) const { const juce::ScopedLock sl (lock); return queue.contains (f) || working == f; }
    juce::File LiveKitBuilder::current() const { const juce::ScopedLock sl (lock); return working; }
    juce::String LiveKitBuilder::stage() const { const juce::ScopedLock sl (lock); return stageText; }
    int LiveKitBuilder::queueSize() const { const juce::ScopedLock sl (lock); return queue.size() + (working != juce::File() ? 1 : 0); }

    void LiveKitBuilder::setStage (const juce::String& s, float p)
    {
        { const juce::ScopedLock sl (lock); stageText = s; }
        prog = p;
    }

    void LiveKitBuilder::run()
    {
        while (! threadShouldExit())
        {
            juce::File f;
            bool analyseOnly = false;
            {
                const juce::ScopedLock sl (lock);
                if (! queue.isEmpty())
                {
                    f = queue.removeAndReturn (0);
                    working = f;
                    analyseOnly = reanalyseOnly.contains (f);
                    reanalyseOnly.removeFirstMatchingValue (f);
                }
            }
            if (f == juce::File()) { wait (-1); continue; }
            setStage (L ("preparation", "preparing"), 0.0f);
            const auto err = build (f, analyseOnly);
            {
                const juce::ScopedLock sl (lock);
                working = juce::File();
                stageText = {};
            }
            prog = 0.0f;
            auto flag = alive;
            juce::MessageManager::callAsync ([this, flag, f, err]
            {
                if (flag->load() && onDone) onDone (f, err);
            });
        }
    }

    juce::String LiveKitBuilder::build (const juce::File& f, bool analyseOnly)
    {
        if (! f.existsAsFile()) return L ("fichier introuvable", "file not found");
        auto info = library.info (f);
        if (info.bpm <= 0 || ! info.analysed)
        {
            setStage (L ("analyse du tempo", "tempo analysis"), 0.02f);
            if (auto t = loadTrack (f, formats))
            {
                info.bpm = t->bpm; info.firstBeat = t->firstBeat;
                if (info.key < 0) info.key = t->key;
                info.lufs = t->lufs; info.peak = t->peak;
                if (info.title.isEmpty()) { info.title = t->title; info.artist = t->artist; }
            }
        }
        if (info.bpm <= 0) return L ("tempo introuvable", "tempo not found");
        return makeKit (formats, f, info, analyseOnly, [this] (const juce::String& st, float p) { setStage (st, p); },
                        [this] (float p) { prog = p; }, [this] { return threadShouldExit(); });
    }

    juce::String LiveKitBuilder::makeKit (juce::AudioFormatManager& formats, const juce::File& f, const LibraryEntry& info, bool analyseOnly,
                                          std::function<void (const juce::String&, float)> setStage,
                                          std::function<void (float)> setProgress, std::function<bool()> cancelled)
    {
        using namespace live;
        const auto dir = LiveKit::dirFor (f);
        dir.createDirectory();
        std::array<juce::AudioBuffer<float>, numStems> stems;
        double rate = 44100.0;
        float stemGain = 1.0f;
        juce::String usedEngine;
        bool haveStems = analyseOnly;
        for (int s = 0; s < numStems && haveStems; ++s) haveStems = dir.getChildFile (stemFileName (s) + ".flac").existsAsFile();

        if (haveStems)
        {
            setStage (L ("lecture des stems", "reading stems"), 0.1f);
            if (auto old = LiveKit::load (f)) { stemGain = old->stemGain; usedEngine = old->engine; }
            for (int s = 0; s < numStems; ++s)
                if (! readAudio (formats, dir.getChildFile (stemFileName (s) + ".flac"), stems[(size_t) s], rate)) return L ("stem illisible", "unreadable stem");
        }
        else
        {
            const auto separator = findSeparator();
            const auto demucs = findDemucs();
            if (! separator.existsAsFile() && ! demucs.existsAsFile()) return installHint();

            // 1. décodage par PushDJ (comme les decks) -> WAV flottant (pas de normalisation : l'équilibre des stems est gardé)
            setStage (L ("decodage", "decoding"), 0.03f);
            juce::AudioBuffer<float> src;
            double srcRate = 44100.0;
            if (! readAudio (formats, f, src, srcRate)) return L ("format audio non reconnu", "unrecognised audio format");
            const auto tmp = dir.getChildFile ("_tmp");
            tmp.deleteRecursively();
            tmp.createDirectory();
            const auto wav = tmp.getChildFile ("input.wav");
            constexpr float inputGain = 0.5f;      // -6 dB : la normalisation de l'outil (crête > 1) ne se déclenche jamais
            src.applyGain (inputGain);
            {
                juce::WavAudioFormat wf;
                if (! writeAudio (wf, wav, src, srcRate, 32)) return L ("ecriture impossible : ", "cannot write: ") + wav.getFullPathName();
            }
            src.setSize (0, 0);

            // lance un outil, suit sa barre de progression (tqdm : "  42%|####")
            juce::String out;
            auto runTool = [&] (const juce::StringArray& args, float p0, float p1, const juce::String& name) -> int
            {
                juce::ChildProcess p;
                if (! p.start (args, juce::ChildProcess::wantStdOut | juce::ChildProcess::wantStdErr)) { out = name + L (" ne demarre pas", " won't start"); return -1; }
                out.clear();
                char buf[512];
                const auto t0 = juce::Time::getMillisecondCounter();
                for (;;)
                {
                    const int got = p.readProcessOutput (buf, (int) sizeof (buf));
                    if (got > 0)
                    {
                        out += juce::String::fromUTF8 (buf, got);
                        if (out.length() > 20000) out = out.getLastCharacters (8000);
                        const int pc = out.lastIndexOfChar ('%');
                        if (pc > 0)
                        {
                            int a = pc;
                            while (a > 0 && juce::CharacterFunctions::isDigit (out[a - 1])) --a;
                            const int v = out.substring (a, pc).getIntValue();
                            if (v >= 0 && v <= 100 && a < pc) setProgress (p0 + (p1 - p0) * (float) v / 100.0f);
                        }
                    }
                    else if (! p.isRunning()) break;
                    else juce::Thread::sleep (40);
                    if (cancelled()) { p.kill(); return -2; }
                    if (juce::Time::getMillisecondCounter() - t0 > 40u * 60u * 1000u) { p.kill(); out = name + L (" : trop long", ": took too long"); return -1; }
                }
                return (int) p.getExitCode();
            };

            // 2a. RoFormer (BS-Roformer-SW, 6 stems : voix, drums, basse, guitare, piano, autres) : les fuites d'un stem
            //     à l'autre quasi nulles. Le modèle (700 Mo) est téléchargé au premier usage.
            std::array<juce::File, numStems> stemFiles;
            std::vector<juce::File> extraOther;      // guitare et piano : ajoutés aux SYNTHES
            juce::String engine, failure;
            if (separator.existsAsFile())
            {
                const bool firstTime = ! modelsDir().getChildFile ("BS-Roformer-SW.ckpt").existsAsFile();
                setStage (firstTime ? L ("telechargement du modele RoFormer (700 Mo, une seule fois) puis separation", "downloading the RoFormer model (700 MB, once only) then separating")
                                    : L ("separation des stems (RoFormer)", "stem separation (RoFormer)"), 0.06f);
                modelsDir().createDirectory();
                const auto outDir = tmp.getChildFile ("sep");
                juce::StringArray args { "/usr/bin/env", "PATH=" + separatorPath (separator), separator.getFullPathName(), wav.getFullPathName(),
                                         "-m", "BS-Roformer-SW.ckpt", "--model_file_dir", modelsDir().getFullPathName(),
                                         "--output_dir", outDir.getFullPathName(), "--output_format", "WAV",
                                         "--use_soundfile", "--normalization", "1.0" };
                const int rc = runTool (args, 0.06f, 0.80f, "audio-separator");
                if (rc == -2) { tmp.deleteRecursively(); return L ("annule", "cancelled"); }
                auto find = [&] (const juce::String& n)
                {
                    for (const auto& c : outDir.findChildFiles (juce::File::findFiles, false, "*.wav"))
                        if (c.getFileName().containsIgnoreCase ("(" + n + ")")) return c;
                    return juce::File();
                };
                if (rc == 0)
                {
                    static const char* names[] = { "drums", "bass", "vocals", "other" };
                    bool all = true;
                    for (int s = 0; s < numStems; ++s) { stemFiles[(size_t) s] = find (names[s]); all &= stemFiles[(size_t) s].existsAsFile(); }
                    for (auto n : { "guitar", "piano" }) if (auto x = find (n); x.existsAsFile()) extraOther.push_back (x);
                    if (all) engine = "roformer";
                }
                if (engine.isEmpty()) failure = "audio-separator : " + out.trim().getLastCharacters (300);
            }

            // 2b. demucs (secours ; GPU du Mac, sinon processeur)
            if (engine.isEmpty() && demucs.existsAsFile())
            {
                for (const char* device : { "mps", "cpu" })
                {
                    setStage (L ("separation des stems (demucs)", "stem separation (demucs)") + (juce::String (device) == "cpu" ? L (" (processeur)", " (CPU)") : juce::String()), 0.08f);
                    juce::StringArray args { demucs.getFullPathName(), "-n", "htdemucs", "-d", device, "--float32", "--clip-mode", "none",
                                             "-o", tmp.getFullPathName(), "--filename", "{stem}.{ext}", wav.getFullPathName() };
                    const int rc = runTool (args, 0.08f, 0.80f, "demucs");
                    if (rc == -2) { tmp.deleteRecursively(); return L ("annule", "cancelled"); }
                    if (rc == 0 && tmp.getChildFile ("htdemucs/vocals.wav").existsAsFile())
                    {
                        for (int s = 0; s < numStems; ++s) stemFiles[(size_t) s] = tmp.getChildFile ("htdemucs/" + stemFileName (s) + ".wav");
                        engine = "demucs";
                        break;
                    }
                }
                if (engine.isEmpty()) failure << (failure.isNotEmpty() ? "  |  " : "") << "demucs : " << out.trim().getLastCharacters (300);
            }
            if (engine.isEmpty())
            {
                tmp.deleteRecursively();
                return L ("separation impossible", "separation failed") + (failure.isNotEmpty() ? " - " + failure : juce::String());
            }
            usedEngine = engine;

            // 3. stems en FLAC 24 bits (normalisés si besoin : le gain est gardé dans le kit)
            setStage (L ("enregistrement des stems", "saving stems"), 0.82f);
            float peak = 0.0f;
            for (int s = 0; s < numStems; ++s)
            {
                if (! readAudio (formats, stemFiles[(size_t) s], stems[(size_t) s], rate)) { tmp.deleteRecursively(); return L ("stem manquant", "missing stem"); }
                stems[(size_t) s].applyGain (1.0f / inputGain);        // niveau d'origine
                if (s == 3)
                    for (const auto& x : extraOther)
                    {
                        juce::AudioBuffer<float> e; double er = rate;
                        if (readAudio (formats, x, e, er))
                            for (int ch = 0; ch < 2; ++ch)
                                stems[3].addFrom (ch, 0, e, std::min (ch, e.getNumChannels() - 1), 0, std::min (e.getNumSamples(), stems[3].getNumSamples()), 1.0f / inputGain);
                    }
                for (int ch = 0; ch < 2; ++ch) peak = std::max (peak, stems[(size_t) s].getMagnitude (ch, 0, stems[(size_t) s].getNumSamples()));
            }
            const float scale = peak > 0.98f ? 0.98f / peak : 1.0f;
            stemGain = 1.0f / scale;
            juce::FlacAudioFormat flac;
            for (int s = 0; s < numStems; ++s)
            {
                juce::AudioBuffer<float> w (stems[(size_t) s]);
                if (scale != 1.0f) w.applyGain (scale);
                if (! writeAudio (flac, dir.getChildFile (stemFileName (s) + ".flac"), w, rate, 24)) { tmp.deleteRecursively(); return L ("ecriture des stems impossible", "cannot write stems"); }
            }
            tmp.deleteRecursively();
            if (scale != 1.0f) for (auto& b : stems) b.applyGain (scale);   // même niveau que les fichiers
        }

        // 4. analyse
        setStage (L ("analyse (sections, tonalite, accords)", "analysis (sections, key, chords)"), 0.88f);
        juce::String err;
        juce::AudioBuffer<float> chops;
        auto kit = analyse (f, info, stems, rate, &chops, err);
        if (kit == nullptr) return err;
        kit->stemGain = stemGain;
        kit->engine = usedEngine;
        if (auto old = LiveKit::load (f); old != nullptr && old->synth.isNotEmpty()) kit->synth = old->synth;   // choix gardé
        if (kit->numChops > 0)
        {
            juce::FlacAudioFormat flac;
            writeAudio (flac, kit->chopsFile(), chops, rate, 24);
        }
        setStage (L ("enregistrement", "saving"), 0.98f);
        if (! kit->save()) return L ("kit.xml : ecriture impossible", "kit.xml: cannot write");
        return {};
    }

    //==============================================================================
    Track::Ptr loadStemTrack (const LiveKit& kit, int stem, juce::AudioFormatManager& fm)
    {
        Track::Ptr t = new Track();
        double rate = 44100.0;
        if (! readAudio (fm, kit.stemFile (stem), t->audio, rate)) return nullptr;
        if (kit.stemGain != 1.0f) t->audio.applyGain (kit.stemGain);
        t->file = kit.stemFile (stem);
        t->title = kit.title + " (" + live::stemName (stem) + ")";
        t->artist = kit.artist;
        t->sampleRate = rate;
        t->bpm = kit.bpm;
        t->firstBeat = kit.firstBeat;
        t->key = kit.key;
        t->lufs = -100.0f;
        return t;
    }
}

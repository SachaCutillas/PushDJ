#include "LiveCapture.h"

#import <Foundation/Foundation.h>
#import <AppKit/AppKit.h>
#include <CoreAudio/CoreAudio.h>
#include <CoreAudio/AudioHardwareTapping.h>
#import <CoreAudio/CATapDescription.h>
#include <libproc.h>
#include <unistd.h>

// Fichier compilé sans ARC (comme JUCE) : les objets créés par alloc sont libérés à la main.

namespace pushdj
{
    namespace
    {
        juce::String nsToString (NSString* s) { return s != nil ? juce::String::fromUTF8 ([s UTF8String]) : juce::String(); }

        template <typename T>
        bool getProp (AudioObjectID id, AudioObjectPropertySelector sel, T& out)
        {
            AudioObjectPropertyAddress a { sel, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            UInt32 size = sizeof (T);
            return AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, &out) == noErr;
        }

        juce::String cfStringProp (AudioObjectID id, AudioObjectPropertySelector sel)
        {
            CFStringRef s = nullptr;
            if (! getProp (id, sel, s) || s == nullptr) return {};
            auto r = nsToString ((NSString*) s);
            CFRelease (s);
            return r;
        }

        // Normalisation d'une bande (mêmes proportions que l'analyse des fichiers dans loadTrack)
        inline juce::uint8 packWave (float v, float ref, float target)
        {
            return (juce::uint8) juce::jlimit (0.0f, 255.0f, std::pow (v / ref, 0.85f) * target * 255.0f);
        }
        constexpr float targetLow = 0.95f, targetMid = 0.68f, targetHigh = 0.42f;
    }

    //==============================================================================
    struct LiveCapture::Impl
    {
        AudioObjectID tapID = kAudioObjectUnknown, aggID = kAudioObjectUnknown;
        AudioDeviceIOProcID procID = nullptr;
        Track::Ptr track;
        float* dst[2] {};
        int capacity = 0;
        double rate = 48000.0;
        bool interleaved = true;
        int tapChannels = 2;
        std::atomic<int> written { 0 };
        std::atomic<bool> running { false };      // appareil de capture actif (la source est coupée)
        std::atomic<bool> recording { false };    // on écrit dans le morceau
        juce::String sourceName;
        std::vector<juce::uint32> sourceObjects;
        std::atomic<float> peak { 0.0f };
        std::atomic<int> silentFrames { 0 };

        // forme d'onde 3 bandes calculée au fil de l'eau
        juce::dsp::IIR::Filter<float> lo1, lo2, hp1, hp2, ml1, ml2, hi1, hi2;
        double sL = 0, sM = 0, sH = 0;
        int cnt = 0;
        std::vector<float> rawL, rawM, rawH;
        std::atomic<float> refL { 0.25f }, refM { 0.12f }, refH { 0.05f };

        static OSStatus ioProc (AudioObjectID, const AudioTimeStamp*, const AudioBufferList* in, const AudioTimeStamp*,
                                AudioBufferList*, const AudioTimeStamp*, void* user)
        {
            static_cast<Impl*> (user)->process (in);
            return noErr;
        }

        void process (const AudioBufferList* in)
        {
            if (! recording.load() || in == nullptr || in->mNumberBuffers == 0) return;

            // Les flux du tap sont les derniers de l'appareil agrégé (après les entrées éventuelles de la carte)
            const UInt32 nb = in->mNumberBuffers;
            const float* chL = nullptr;
            const float* chR = nullptr;
            int stride = 1;
            UInt32 frames = 0;
            if (interleaved)
            {
                const auto& b = in->mBuffers[nb - 1];
                const int ch = (int) std::max<UInt32> (1, b.mNumberChannels);
                frames = b.mDataByteSize / (UInt32) (sizeof (float) * (size_t) ch);
                chL = static_cast<const float*> (b.mData);
                chR = ch > 1 ? chL + 1 : chL;
                stride = ch;
            }
            else
            {
                if ((int) nb < tapChannels) return;
                const auto& bl = in->mBuffers[nb - (UInt32) tapChannels];
                const auto& br = in->mBuffers[nb - 1];
                frames = bl.mDataByteSize / (UInt32) sizeof (float);
                chL = static_cast<const float*> (bl.mData);
                chR = static_cast<const float*> (br.mData);
            }
            if (chL == nullptr || chR == nullptr) return;

            const int w = written.load (std::memory_order_relaxed);
            const int n = std::min ((int) frames, capacity - w);
            if (n <= 0) { peak = 0.0f; return; }

            auto& t = *track;
            const float rl = refL.load(), rm = refM.load(), rh = refH.load();
            float pk = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                const float l = chL[i * stride], r = chR[i * stride];
                dst[0][w + i] = l;
                dst[1][w + i] = r;
                pk = std::max (pk, std::max (std::abs (l), std::abs (r)));

                const float x = 0.5f * (l + r);
                const float lo = lo2.processSample (lo1.processSample (x));
                const float md = ml2.processSample (ml1.processSample (hp2.processSample (hp1.processSample (x))));
                const float hi = hi2.processSample (hi1.processSample (x));
                sL += lo * lo; sM += md * md; sH += hi * hi; ++cnt;
                const int g = w + i;
                if ((g + 1) % Track::hop == 0)
                {
                    const auto k = (size_t) (g / Track::hop);
                    if (k < rawL.size())
                    {
                        rawL[k] = (float) std::sqrt (sL / cnt); rawM[k] = (float) std::sqrt (sM / cnt); rawH[k] = (float) std::sqrt (sH / cnt);
                        t.wLow[k] = packWave (rawL[k], rl, targetLow);
                        t.wMid[k] = packWave (rawM[k], rm, targetMid);
                        t.wHigh[k] = packWave (rawH[k], rh, targetHigh);
                    }
                    sL = sM = sH = 0; cnt = 0;
                }
            }
            written.store (w + n, std::memory_order_release);
            t.liveFrames.store (w + n, std::memory_order_release);
            peak = std::max (pk, peak.load() * 0.9f);
            if (pk > 0.0005f) silentFrames = 0;
            else silentFrames = silentFrames.load() + n;
        }

        void stopRecording()
        {
            recording = false;
            if (track != nullptr) track->liveRecording = false;
        }

        void cleanup()
        {
            stopRecording();
            running = false;
            if (@available (macOS 14.2, *))
            {
                if (procID != nullptr && aggID != kAudioObjectUnknown)
                {
                    AudioDeviceStop (aggID, procID);
                    AudioDeviceDestroyIOProcID (aggID, procID);
                }
                procID = nullptr;
                if (aggID != kAudioObjectUnknown) AudioHardwareDestroyAggregateDevice (aggID);
                aggID = kAudioObjectUnknown;
                if (tapID != kAudioObjectUnknown) AudioHardwareDestroyProcessTap (tapID);
                tapID = kAudioObjectUnknown;
            }
            if (track != nullptr) track->liveRecording = false;
        }
    };

    //==============================================================================
    LiveCapture::LiveCapture() : impl (std::make_unique<Impl>()) {}
    LiveCapture::~LiveCapture() { release(); }

    bool LiveCapture::isSupported()
    {
        if (@available (macOS 14.2, *)) return true;
        return false;
    }

    std::vector<LiveSource> LiveCapture::listSources()
    {
        std::vector<LiveSource> out;
        if (@available (macOS 14.2, *))
        {
            AudioObjectPropertyAddress a { kAudioHardwarePropertyProcessObjectList, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            UInt32 size = 0;
            if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &a, 0, nullptr, &size) != noErr || size == 0) return out;
            std::vector<AudioObjectID> ids (size / sizeof (AudioObjectID));
            if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &a, 0, nullptr, &size, ids.data()) != noErr) return out;
            ids.resize (size / sizeof (AudioObjectID));

            const pid_t self = getpid();
            for (auto id : ids)
            {
                pid_t pid = 0;
                if (! getProp (id, kAudioProcessPropertyPID, pid) || pid == self || pid <= 0) continue;
                UInt32 isOut = 0;
                getProp (id, kAudioProcessPropertyIsRunningOutput, isOut);
                const auto bundle = cfStringProp (id, kAudioProcessPropertyBundleID);

                char pathBuf[PROC_PIDPATHINFO_MAXSIZE] {};
                juce::String path;
                if (proc_pidpath (pid, pathBuf, sizeof (pathBuf)) > 0) path = juce::String::fromUTF8 (pathBuf);

                // Les processus auxiliaires (Chrome Helper...) sont rattachés à l'application qui les contient
                juce::String key, name;
                const int app = path.indexOfIgnoreCase (".app/");
                if (app > 0)
                {
                    key = path.substring (0, app + 4);
                    name = juce::File (key).getFileNameWithoutExtension();
                }
                else if (bundle.startsWith ("com.apple.WebKit"))
                {
                    key = "webkit"; name = "Safari (WebKit)";
                }
                else if (isOut != 0)
                {
                    key = bundle.isNotEmpty() ? bundle : path;
                    name = bundle.isNotEmpty() ? bundle : juce::File (path).getFileName();
                }
                if (key.isEmpty() || name.isEmpty()) continue;
                if (name.startsWithIgnoreCase ("PushDJ")) continue;                        // jamais soi-même (larsen)
                if (isOut == 0 && (path.startsWith ("/System/") || path.startsWith ("/usr/") || path.startsWith ("/Library/"))) continue;   // services système muets

                auto it = std::find_if (out.begin(), out.end(), [&] (const LiveSource& s) { return s.key == key; });
                if (it == out.end())
                {
                    LiveSource s;
                    s.key = key; s.name = name;
                    s.isSpotify = bundle.startsWith ("com.spotify") || name == "Spotify";
                    out.push_back (s);
                    it = out.end() - 1;
                }
                it->processObjects.push_back (id);
                it->playing = it->playing || isOut != 0;
                it->isSpotify = it->isSpotify || bundle.startsWith ("com.spotify");
            }
            std::sort (out.begin(), out.end(), [] (const LiveSource& x, const LiveSource& y)
            {
                if (x.playing != y.playing) return x.playing;
                if (x.isSpotify != y.isSpotify) return x.isSpotify;
                return x.name.compareIgnoreCase (y.name) < 0;
            });
        }
        return out;
    }

    Track::Ptr LiveCapture::start (const LiveSource& src, double maxSeconds, juce::String& error)
    {
        release();
        auto& m = *impl;
        if (! isSupported()) { error = L ("La capture live demande macOS 14.2 ou plus recent", "Live capture requires macOS 14.2 or later"); return nullptr; }
        if (src.processObjects.empty()) { error = L ("Source introuvable : lancez la lecture dans l'application puis actualisez", "Source not found: start playback in the app, then refresh"); return nullptr; }

        if (@available (macOS 14.2, *))
        {
            @autoreleasepool
            {
                NSMutableArray<NSNumber*>* ids = [NSMutableArray array];
                for (auto id : src.processObjects) [ids addObject: [NSNumber numberWithUnsignedInt: id]];

                CATapDescription* desc = [[CATapDescription alloc] initStereoMixdownOfProcesses: ids];
                [desc setName: @"PushDJ Capture"];
                [desc setPrivate: YES];
                [desc setMuteBehavior: CATapMutedWhenTapped];   // l'app est coupée sur les enceintes pendant la capture
                NSString* tapUID = [[desc UUID] UUIDString];
                OSStatus err = AudioHardwareCreateProcessTap (desc, &m.tapID);
                [desc release];
                if (err != noErr || m.tapID == kAudioObjectUnknown)
                {
                    m.tapID = kAudioObjectUnknown;
                    error = L ("Capture refusee par macOS (", "Capture denied by macOS (") + juce::String ((int) err)
                            + L (") : autorisez PushDJ dans "
                                 "Reglages Systeme > Confidentialite et securite > Enregistrement de l'ecran et de l'audio",
                                 "): allow PushDJ in "
                                 "System Settings > Privacy & Security > Screen & System Audio Recording");
                    return nullptr;
                }

                AudioStreamBasicDescription fmt {};
                if (! getProp (m.tapID, kAudioTapPropertyFormat, fmt) || fmt.mFormatID != kAudioFormatLinearPCM
                    || (fmt.mFormatFlags & kAudioFormatFlagIsFloat) == 0 || fmt.mBitsPerChannel != 32)
                {
                    m.cleanup();
                    error = L ("Format audio du tap non pris en charge", "Unsupported tap audio format");
                    return nullptr;
                }
                m.interleaved = (fmt.mFormatFlags & kAudioFormatFlagIsNonInterleaved) == 0;
                m.tapChannels = (int) std::max<UInt32> (1, fmt.mChannelsPerFrame);

                // Appareil agrégé privé : la sortie par défaut donne l'horloge, le tap fournit l'entrée
                AudioObjectID outDev = kAudioObjectUnknown;
                getProp (kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice, outDev);
                const auto outUID = cfStringProp (outDev, kAudioDevicePropertyDeviceUID);
                NSString* aggUID = [[NSUUID UUID] UUIDString];
                NSMutableDictionary* d = [NSMutableDictionary dictionary];
                d[@kAudioAggregateDeviceNameKey] = @"PushDJ Capture";
                d[@kAudioAggregateDeviceUIDKey] = aggUID;
                d[@kAudioAggregateDeviceIsPrivateKey] = @YES;
                d[@kAudioAggregateDeviceIsStackedKey] = @NO;
                d[@kAudioAggregateDeviceTapAutoStartKey] = @YES;
                if (outUID.isNotEmpty())
                {
                    NSString* o = [NSString stringWithUTF8String: outUID.toRawUTF8()];
                    d[@kAudioAggregateDeviceMainSubDeviceKey] = o;
                    d[@kAudioAggregateDeviceSubDeviceListKey] = @[ @{ @kAudioSubDeviceUIDKey: o } ];
                }
                d[@kAudioAggregateDeviceTapListKey] = @[ @{ @kAudioSubTapDriftCompensationKey: @YES, @kAudioSubTapUIDKey: tapUID } ];

                err = AudioHardwareCreateAggregateDevice ((CFDictionaryRef) d, &m.aggID);
                if (err != noErr || m.aggID == kAudioObjectUnknown)
                {
                    m.aggID = kAudioObjectUnknown;
                    m.cleanup();
                    error = L ("Impossible de creer l'appareil de capture (", "Cannot create the capture device (") + juce::String ((int) err) + ")";
                    return nullptr;
                }

                Float64 rate = 0;
                if (! getProp (m.aggID, kAudioDevicePropertyNominalSampleRate, rate) || rate < 8000) rate = fmt.mSampleRate > 8000 ? fmt.mSampleRate : 48000.0;
                m.rate = rate;

                // Morceau vide, alloué d'avance (aucune allocation dans le thread de capture)
                Track::Ptr t = new Track();
                t->sampleRate = rate;
                m.capacity = (int) (rate * maxSeconds);
                t->audio.setSize (2, m.capacity);
                const size_t pts = (size_t) (m.capacity / Track::hop + 1);
                t->wLow.assign (pts, 0); t->wMid.assign (pts, 0); t->wHigh.assign (pts, 0);
                m.rawL.assign (pts, 0.0f); m.rawM.assign (pts, 0.0f); m.rawH.assign (pts, 0.0f);
                t->liveSource = src.name;
                t->liveFrames = 0;
                t->liveRecording = true;
                m.dst[0] = t->audio.getWritePointer (0);
                m.dst[1] = t->audio.getWritePointer (1);
                m.track = t;
                m.sourceName = src.name;
                m.sourceObjects = src.processObjects;
                m.written = 0;
                m.peak = 0.0f;
                m.silentFrames = 0;
                m.refL = 0.25f; m.refM = 0.12f; m.refH = 0.05f;
                m.sL = m.sM = m.sH = 0; m.cnt = 0;
                using Coefs = juce::dsp::IIR::Coefficients<float>;
                m.lo1.coefficients = Coefs::makeLowPass (rate, 200.0);   m.lo2.coefficients = Coefs::makeLowPass (rate, 200.0);
                m.hp1.coefficients = Coefs::makeHighPass (rate, 200.0);  m.hp2.coefficients = Coefs::makeHighPass (rate, 200.0);
                m.ml1.coefficients = Coefs::makeLowPass (rate, 3500.0);  m.ml2.coefficients = Coefs::makeLowPass (rate, 3500.0);
                m.hi1.coefficients = Coefs::makeHighPass (rate, 3500.0); m.hi2.coefficients = Coefs::makeHighPass (rate, 3500.0);
                for (auto* f : { &m.lo1, &m.lo2, &m.hp1, &m.hp2, &m.ml1, &m.ml2, &m.hi1, &m.hi2 }) f->reset();

                err = AudioDeviceCreateIOProcID (m.aggID, &Impl::ioProc, &m, &m.procID);
                if (err == noErr)
                {
                    m.running = true;
                    m.recording = true;
                    err = AudioDeviceStart (m.aggID, m.procID);
                }
                if (err != noErr)
                {
                    m.cleanup();
                    m.track = nullptr;
                    error = L ("Impossible de demarrer la capture (", "Cannot start the capture (") + juce::String ((int) err) + ")";
                    return nullptr;
                }
                return t;
            }
        }
        error = L ("La capture live demande macOS 14.2 ou plus recent", "Live capture requires macOS 14.2 or later");
        return nullptr;
    }

    void LiveCapture::stop() { impl->stopRecording(); }
    void LiveCapture::release() { impl->cleanup(); }
    bool LiveCapture::isRunning() const { return impl->recording.load(); }
    bool LiveCapture::isHolding() const { return impl->running.load(); }
    juce::String LiveCapture::sourceName() const { return impl->sourceName; }

    bool LiveCapture::heldSourcePlaying() const
    {
        if (! impl->running.load()) return false;
        if (@available (macOS 14.2, *))
            for (auto id : impl->sourceObjects)
            {
                UInt32 isOut = 0;
                if (getProp (id, kAudioProcessPropertyIsRunningOutput, isOut) && isOut != 0) return true;
            }
        return false;
    }
    Track::Ptr LiveCapture::getTrack() const { return impl->track; }
    double LiveCapture::recordedSeconds() const { return impl->written.load() / impl->rate; }
    bool LiveCapture::isFull() const { return impl->capacity > 0 && impl->written.load() >= impl->capacity; }
    float LiveCapture::level() const { return impl->peak.load(); }
    double LiveCapture::secondsSinceSignal() const { return impl->silentFrames.load() / impl->rate; }

    void LiveCapture::normaliseWaveform()
    {
        auto& m = *impl;
        auto t = m.track;
        if (t == nullptr) return;
        const size_t pts = std::min (m.rawL.size(), (size_t) (m.written.load() / Track::hop));
        if (pts < 64) return;
        auto ref98 = [pts] (const std::vector<float>& v)
        {
            std::vector<float> s (v.begin(), v.begin() + (std::ptrdiff_t) pts);
            const size_t q = std::min (s.size() - 1, (size_t) (s.size() * 0.98));
            std::nth_element (s.begin(), s.begin() + (std::ptrdiff_t) q, s.end());
            return std::max (1.0e-5f, s[q]);
        };
        const float rl = ref98 (m.rawL), rm = ref98 (m.rawM), rh = ref98 (m.rawH);
        m.refL = rl; m.refM = rm; m.refH = rh;
        for (size_t k = 0; k < pts; ++k)
        {
            t->wLow[k] = packWave (m.rawL[k], rl, targetLow);
            t->wMid[k] = packWave (m.rawM[k], rm, targetMid);
            t->wHigh[k] = packWave (m.rawH[k], rh, targetHigh);
        }
    }

    //==============================================================================
    namespace spotify
    {
        static NSString* const bundleId = @"com.spotify.client";

        static juce::String runScript (const juce::String& source)
        {
            JUCE_ASSERT_MESSAGE_THREAD
            juce::String out;
            @autoreleasepool
            {
                NSAppleScript* s = [[NSAppleScript alloc] initWithSource: [NSString stringWithUTF8String: source.toRawUTF8()]];
                NSDictionary* err = nil;
                NSAppleEventDescriptor* r = [s executeAndReturnError: &err];
                if (r != nil) out = nsToString ([r stringValue]);
                [s release];
            }
            return out;
        }

        bool isRunning()
        {
            @autoreleasepool { return [[NSRunningApplication runningApplicationsWithBundleIdentifier: bundleId] count] > 0; }
        }

        Info current()
        {
            Info info;
            if (! isRunning()) return info;
            const auto r = runScript ("tell application id \"com.spotify.client\"\n"
                                      "  set t to current track\n"
                                      "  return (id of t) & \"|~|\" & (name of t) & \"|~|\" & (artist of t) & \"|~|\" & ((duration of t) as string)"
                                      " & \"|~|\" & ((player position) as string) & \"|~|\" & ((player state) as string)\n"
                                      "end tell");
            juce::StringArray parts;
            int start = 0;
            for (;;)
            {
                const int i = r.indexOf (start, "|~|");
                parts.add (r.substring (start, i < 0 ? r.length() : i));
                if (i < 0) break;
                start = i + 3;
            }
            if (parts.size() < 6) return info;
            info.ok = true;
            info.id = parts[0];
            info.title = parts[1];
            info.artist = parts[2];
            info.duration = parts[3].replaceCharacter (',', '.').getDoubleValue() / 1000.0;
            info.position = parts[4].replaceCharacter (',', '.').getDoubleValue();
            info.state = parts[5].trim();
            return info;
        }

        Info restartAndPlay()
        {
            if (! isRunning()) return {};
            runScript ("tell application id \"com.spotify.client\"\n  set player position to 0\n  play\nend tell");
            return current();
        }

        void pause()
        {
            if (isRunning()) runScript ("tell application id \"com.spotify.client\" to pause");
        }
    }
}

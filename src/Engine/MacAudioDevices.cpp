#include "MacAudioDevices.h"

#if JUCE_MAC
 #include <CoreAudio/CoreAudio.h>
 #include <CoreFoundation/CoreFoundation.h>
#endif

namespace pushdj::macaudio
{
#if JUCE_MAC
    namespace
    {
        juce::String cfToString (CFStringRef s)
        {
            if (s == nullptr) return {};
            char buf[512] {};
            CFStringGetCString (s, buf, sizeof (buf), kCFStringEncodingUTF8);
            return juce::String::fromUTF8 (buf);
        }

        juce::String stringProperty (AudioObjectID id, AudioObjectPropertySelector sel)
        {
            AudioObjectPropertyAddress a { sel, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            CFStringRef s = nullptr;
            UInt32 size = sizeof (s);
            if (AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, &s) != noErr || s == nullptr) return {};
            auto r = cfToString (s);
            CFRelease (s);
            return r;
        }

        int channelCount (AudioObjectID id, AudioObjectPropertyScope scope)
        {
            AudioObjectPropertyAddress a { kAudioDevicePropertyStreamConfiguration, scope, kAudioObjectPropertyElementMain };
            UInt32 size = 0;
            if (AudioObjectGetPropertyDataSize (id, &a, 0, nullptr, &size) != noErr || size == 0) return 0;
            juce::HeapBlock<char> mem (size);
            auto* list = reinterpret_cast<AudioBufferList*> (mem.get());
            if (AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, list) != noErr) return 0;
            int n = 0;
            for (UInt32 i = 0; i < list->mNumberBuffers; ++i) n += (int) list->mBuffers[i].mNumberChannels;
            return n;
        }

        std::vector<AudioObjectID> allDevices()
        {
            AudioObjectPropertyAddress a { kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            UInt32 size = 0;
            if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &a, 0, nullptr, &size) != noErr) return {};
            std::vector<AudioObjectID> ids (size / sizeof (AudioObjectID));
            if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &a, 0, nullptr, &size, ids.data()) != noErr) return {};
            return ids;
        }

        AudioObjectID deviceForUid (const juce::String& uid)
        {
            for (auto id : allDevices()) if (stringProperty (id, kAudioDevicePropertyDeviceUID) == uid) return id;
            return kAudioObjectUnknown;
        }

        CFStringRef cfStr (const juce::String& s) { return CFStringCreateWithCString (nullptr, s.toRawUTF8(), kCFStringEncodingUTF8); }
    }

    std::vector<OutputDevice> outputDevices()
    {
        std::vector<OutputDevice> v;
        for (auto id : allDevices())
        {
            OutputDevice d;
            d.name = stringProperty (id, kAudioObjectPropertyName);
            d.uid = stringProperty (id, kAudioDevicePropertyDeviceUID);
            d.outputs = channelCount (id, kAudioObjectPropertyScopeOutput);
            d.inputs = channelCount (id, kAudioObjectPropertyScopeInput);
            AudioObjectPropertyAddress a { kAudioObjectPropertyClass, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            AudioClassID cls = 0; UInt32 size = sizeof (cls);
            if (AudioObjectGetPropertyData (id, &a, 0, nullptr, &size, &cls) == noErr) d.isAggregate = cls == kAudioAggregateDeviceClassID;
            {
                AudioObjectPropertyAddress ta { kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
                UInt32 tt = 0; UInt32 ts = sizeof (tt);
                if (AudioObjectGetPropertyData (id, &ta, 0, nullptr, &ts, &tt) == noErr)
                    d.bluetooth = tt == kAudioDeviceTransportTypeBluetooth || tt == kAudioDeviceTransportTypeBluetoothLE;
                auto u32 = [&] (AudioObjectPropertySelector sel) -> UInt32
                {
                    AudioObjectPropertyAddress la { sel, kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain };
                    UInt32 v = 0; UInt32 vs = sizeof (v);
                    return AudioObjectGetPropertyData (id, &la, 0, nullptr, &vs, &v) == noErr ? v : 0;
                };
                AudioObjectPropertyAddress ra { kAudioDevicePropertyNominalSampleRate, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
                Float64 sr = 0; UInt32 rs = sizeof (sr);
                AudioObjectGetPropertyData (id, &ra, 0, nullptr, &rs, &sr);
                if (sr > 0) d.latencyMs = (u32 (kAudioDevicePropertyLatency) + u32 (kAudioDevicePropertySafetyOffset)) * 1000.0 / sr;
            }
            if (d.outputs > 0 && d.uid.isNotEmpty()) v.push_back (d);
        }
        return v;
    }

    bool isBluetoothName (const juce::String& name)
    {
        if (name.isEmpty()) return false;
        for (auto id : allDevices())
        {
            if (stringProperty (id, kAudioObjectPropertyName) != name) continue;
            AudioObjectPropertyAddress ta { kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            UInt32 tt = 0; UInt32 ts = sizeof (tt);
            if (AudioObjectGetPropertyData (id, &ta, 0, nullptr, &ts, &tt) == noErr
                && (tt == kAudioDeviceTransportTypeBluetooth || tt == kAudioDeviceTransportTypeBluetoothLE))
                return true;
        }
        return false;
    }

    juce::String createDJAggregate (const juce::String& mainUid, const juce::String& cueUid, juce::String& aggregateName, int& mainOutputs)
    {
        if (mainUid.isEmpty() || cueUid.isEmpty() || mainUid == cueUid) return L ("Choisissez deux cartes son differentes (enceintes et casque)", "Choose two different audio devices (speakers and headphones)");
        const auto mainId = deviceForUid (mainUid), cueId = deviceForUid (cueUid);
        if (mainId == kAudioObjectUnknown || cueId == kAudioObjectUnknown) return L ("Carte son introuvable (debranchee ?)", "Audio device not found (unplugged?)");
        mainOutputs = channelCount (mainId, kAudioObjectPropertyScopeOutput);
        const auto mainName = stringProperty (mainId, kAudioObjectPropertyName);
        const auto cueName = stringProperty (cueId, kAudioObjectPropertyName);

        // ancien agrégat PushDJ : on le remplace
        if (auto old = deviceForUid (aggregateUid); old != kAudioObjectUnknown) AudioHardwareDestroyAggregateDevice (old);
        // agrégat laissé par TornaDAW (ancien nom du logiciel)
        if (auto legacy = deviceForUid ("com.tornadaw.dj-aggregate"); legacy != kAudioObjectUnknown) AudioHardwareDestroyAggregateDevice (legacy);

        aggregateName = "PushDJ Sortie";
        CFMutableDictionaryRef desc = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
        auto put = [&] (CFMutableDictionaryRef d, const char* key, CFTypeRef value)
        {
            auto k = CFStringCreateWithCString (nullptr, key, kCFStringEncodingUTF8);
            CFDictionarySetValue (d, k, value);
            CFRelease (k);
        };
        auto nameRef = cfStr (aggregateName), uidRef = cfStr (aggregateUid), mainRef = cfStr (mainUid), cueRef = cfStr (cueUid);
        int zero = 0, one = 1;
        auto zeroRef = CFNumberCreate (nullptr, kCFNumberIntType, &zero), oneRef = CFNumberCreate (nullptr, kCFNumberIntType, &one);
        put (desc, kAudioAggregateDeviceNameKey, nameRef);
        put (desc, kAudioAggregateDeviceUIDKey, uidRef);
        put (desc, kAudioAggregateDeviceIsPrivateKey, zeroRef);
        put (desc, kAudioAggregateDeviceIsStackedKey, zeroRef);
        // horloge maître : la carte des enceintes, sauf si c'est du Bluetooth (horloge instable) -> la carte du casque
        bool mainIsBluetooth = false;
        {
            AudioObjectPropertyAddress ta { kAudioDevicePropertyTransportType, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain };
            UInt32 tt = 0; UInt32 ts = sizeof (tt);
            if (AudioObjectGetPropertyData (mainId, &ta, 0, nullptr, &ts, &tt) == noErr)
                mainIsBluetooth = tt == kAudioDeviceTransportTypeBluetooth || tt == kAudioDeviceTransportTypeBluetoothLE;
        }
        put (desc, kAudioAggregateDeviceMasterSubDeviceKey, mainIsBluetooth ? cueRef : mainRef);

        CFMutableArrayRef subs = CFArrayCreateMutable (nullptr, 0, &kCFTypeArrayCallBacks);
        for (auto [uid, drift] : { std::make_pair (mainRef, mainIsBluetooth ? oneRef : zeroRef), std::make_pair (cueRef, mainIsBluetooth ? zeroRef : oneRef) })
        {
            CFMutableDictionaryRef sd = CFDictionaryCreateMutable (nullptr, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
            put (sd, kAudioSubDeviceUIDKey, uid);
            put (sd, kAudioSubDeviceDriftCompensationKey, drift);
            CFArrayAppendValue (subs, sd);
            CFRelease (sd);
        }
        put (desc, kAudioAggregateDeviceSubDeviceListKey, subs);

        AudioObjectID agg = kAudioObjectUnknown;
        const OSStatus err = AudioHardwareCreateAggregateDevice (desc, &agg);
        for (CFTypeRef r : { (CFTypeRef) subs, (CFTypeRef) desc, (CFTypeRef) nameRef, (CFTypeRef) uidRef, (CFTypeRef) mainRef,
                             (CFTypeRef) cueRef, (CFTypeRef) zeroRef, (CFTypeRef) oneRef })
            CFRelease (r);
        if (err != noErr) return L ("macOS refuse de creer la carte agregee (erreur ", "macOS refused to create the aggregate device (error ") + juce::String ((int) err) + ")";
        juce::Thread::sleep (300);   // le temps que CoreAudio publie l'appareil
        juce::ignoreUnused (mainName, cueName);
        return {};
    }
#else
    std::vector<OutputDevice> outputDevices() { return {}; }
    bool isBluetoothName (const juce::String&) { return false; }
    juce::String createDJAggregate (const juce::String&, const juce::String&, juce::String&, int&) { return L ("macOS uniquement", "macOS only"); }
#endif
}

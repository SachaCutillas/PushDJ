#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "Lang.h"

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <vector>
#include <functional>

namespace pushdj
{
    // Résolution temporelle du séquenceur (ticks par noire), comme FL Studio (96 PPQ en interne).
    constexpr int PPQ = 96;
    constexpr int TICKS_PER_STEP = PPQ / 4;   // une double-croche
    constexpr int STEPS_PER_BAR = 16;
    constexpr int TICKS_PER_BAR = PPQ * 4;
    constexpr int MAX_INSERTS = 32;           // inserts mixer (hors master)
    constexpr int FX_SLOTS = 10;

    inline juce::Colour channelPalette (int i)
    {
        static const juce::uint32 cols[] = {
            0xffe8735a, 0xfff0b45a, 0xffd4e05a, 0xff7fd65a, 0xff5ad6a1, 0xff5ac8e0,
            0xff5a8de8, 0xff8a6ef0, 0xffc56ef0, 0xfff06ec2, 0xfff06e7d, 0xffa0a0a0 };
        return juce::Colour (cols[(size_t) (std::abs (i) % (int) std::size (cols))]);
    }

    inline juce::String noteName (int key)
    {
        static const char* n[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (n[(key % 12 + 12) % 12]) + juce::String (key / 12 - 1);
    }

    inline float gainToDb (float g) { return juce::Decibels::gainToDecibels (g, -100.0f); }

    // Courbe "fader" type FL : 0..1 -> gain (0.8 ~ 0 dB)
    inline float faderToGain (float f)
    {
        if (f <= 0.0f) return 0.0f;
        const float db = f >= 0.8f ? juce::jmap (f, 0.8f, 1.0f, 0.0f, 5.6f)
                                   : juce::jmap (std::pow (f / 0.8f, 0.5f), 0.0f, 1.0f, -60.0f, 0.0f);
        return juce::Decibels::decibelsToGain (db, -60.0f);
    }

    inline juce::File appDataDir()
    {
        auto d = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                    .getChildFile ("PushDJ");
        d.createDirectory();
        return d;
    }
}

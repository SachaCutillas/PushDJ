#pragma once
#include "../Core/Studio.h"

namespace pushdj
{
    // Pioneer DDJ-400 : contrôle des decks DJ + pads sampler reliés au Channel Rack
    class DDJ400Controller : private juce::MidiInputCallback, private juce::Timer
    {
    public:
        explicit DDJ400Controller (Studio& s);
        ~DDJ400Controller() override;

        void checkDevices();
        bool isConnected() const { return in != nullptr; }
        std::atomic<bool> invertTempo { false };

    private:
        Studio& studio;
        std::unique_ptr<juce::MidiInput> in;
        std::unique_ptr<juce::MidiOutput> out;
        std::array<bool, 2> shift { false, false };
        std::array<int, 2> tempoMsb { 64, 64 };
        std::map<int, int> msb;                     // valeurs MSB des contrôles 14 bits
        std::map<int, int> ledCache;
        std::array<int, 2> samplerHeld { -1, -1 };
        int rootIndex = 0;

        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
        void handleOnMessageThread (const juce::MidiMessage& m);
        void timerCallback() override;
        void led (int status, int data1, int value);
        float knob14 (int key, int lsbValue);
    };
}

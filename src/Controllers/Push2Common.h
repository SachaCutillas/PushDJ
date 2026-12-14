#pragma once
#include "../Core/Common.h"

// Définitions partagées par Push2Controller.cpp et Push2DJ.cpp
namespace pushdj
{
    namespace push2
    {
        // Index de palette (palette personnalisée envoyée au Push à la connexion)
        enum Pal { BLACK = 0, WHITE = 61, LGRAY = 62, DGRAY = 63, VDARK = 64, GREEN = 65, GREEN_DIM = 66,
                   RED = 67, RED_DIM = 68, ORANGE = 69, BLUE = 70, YELLOW = 71, WDIM = 72, WON = 73 };
        constexpr int NUM_HUES = 20;

        // Animations (canal MIDI) : pulsation / clignotement
        constexpr int PULSE_8TH = 8, PULSE_4TH = 9, BLINK_8TH = 13, BLINK_4TH = 14;

        inline juce::Font font (float h, bool bold = false)
        {
            return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
        }

        inline int padIndex (int rowTop, int col) { return (7 - rowTop) * 8 + col; }
        inline int padRowTop (int pad) { return 7 - pad / 8; }
        inline int padCol (int pad) { return pad % 8; }
    }
}

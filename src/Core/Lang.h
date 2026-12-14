#pragma once
#include <juce_core/juce_core.h>

namespace pushdj
{
    //==============================================================================
    // Interface language (French or English). Chosen once at startup from the settings
    // (Settings > "Langue / Language"); a change takes effect at the next launch.
    // Default: the macOS language (French if it starts with "fr", otherwise English).
    // Test instances always run in French, since some tests compare displayed texts.
    enum class Language { French, English };

    Language currentLanguage();
    void setLanguage (Language);                       // once, at startup (Studio)
    inline bool english() { return currentLanguage() == Language::English; }

    // Bilingual text: L ("Réglages", "Settings"). Both literals are UTF-8.
    // Never use it to initialise a namespace-scope static (it would run before the language is set).
    inline juce::String L (const char* fr, const char* en) { return juce::String::fromUTF8 (english() ? en : fr); }
    // Same, for places that need a const char* (arrays of labels...)
    inline const char* Lc (const char* fr, const char* en) { return english() ? en : fr; }
}

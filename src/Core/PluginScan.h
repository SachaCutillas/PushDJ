#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

namespace torna
{
    // Scan des plugins hors processus : chaque fichier VST3 / AU est ouvert par une copie de TornaDAW
    // lancée en arrière-plan. Si le plugin plante pendant le scan, seule cette copie meurt :
    // le plugin est mis sur liste noire et TornaDAW continue.
    class OutOfProcessPluginScanner : public juce::KnownPluginList::CustomScanner
    {
    public:
        bool findPluginTypesFor (juce::AudioPluginFormat& format,
                                 juce::OwnedArray<juce::PluginDescription>& result,
                                 const juce::String& fileOrIdentifier) override;
    };

    // Côté copie : si la ligne de commande est un scan de plugin, le fait et renvoie le code de sortie (sinon -1).
    int runPluginScanChild();
    bool isPluginScanChild();
}

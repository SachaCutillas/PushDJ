#pragma once
#include "../Core/Common.h"

// Cartes son macOS (CoreAudio) : liste des sorties et création d'une carte "agrégée" DJ
// (ex. enceintes sur la Scarlett + casque sur la prise du Mac) pour pré-écouter sans carte 4 sorties.
namespace pushdj::macaudio
{
    struct OutputDevice
    {
        juce::String name, uid;
        int outputs = 0, inputs = 0;
        bool isAggregate = false;
        bool bluetooth = false;          // enceinte / casque Bluetooth (latence ~150-250 ms)
        double latencyMs = 0.0;          // latence de sortie annoncée par macOS
    };

    std::vector<OutputDevice> outputDevices();

    // Un appareil (entrée ou sortie) de ce nom est-il en Bluetooth ? Ouvrir le micro d'un casque Bluetooth
    // (AirPods...) le fait passer en mode "appel" : son mono-bande à 16-24 kHz, très dégradé.
    bool isBluetoothName (const juce::String& name);

    // Crée (ou recrée) l'appareil agrégé "PushDJ Sortie" : sorties de `mainUid` d'abord (horloge maître),
    // puis celles de `cueUid` (correction de dérive). Renvoie un message d'erreur, vide si tout va bien.
    juce::String createDJAggregate (const juce::String& mainUid, const juce::String& cueUid,
                                    juce::String& aggregateName, int& mainOutputs);

    constexpr const char* aggregateUid = "com.pushdj.dj-aggregate";
}

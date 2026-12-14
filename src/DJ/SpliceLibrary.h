#pragma once
#include "Analysis.h"

namespace pushdj
{
    //==============================================================================
    // Son de la bibliothèque d'échantillons (Splice ou dossier du Mac) : boucle ou one-shot
    struct LoopSample
    {
        juce::File file;
        juce::String name, pack, tags;
        juce::String category;       // "kick", "clap", "snare", "hat", "perc", "drums", "top", "fill", "bass", "vocal", "fx", "music"
        double bpm = 0.0;            // 0 = inconnu (one-shot)
        int key = -1;                // voir Keys
        bool isLoop = false;
        bool fromSplice = false;
    };

    //==============================================================================
    // Connecteur Splice : lit la bibliothèque locale de l'application Splice (base sounds.db, en lecture
    // seule) et le dossier ~/Splice/sounds. Splice n'a pas d'API publique : seuls les sons téléchargés
    // dans l'application Splice (présents sur le disque) sont utilisables.
    namespace SpliceLibrary
    {
        juce::File soundsFolder();                         // ~/Splice/sounds (ou dossier réglé dans Splice)
        juce::Array<juce::File> databases();               // ~/Library/Application Support/com.splice.Splice/users/*/*/sounds.db
        bool isInstalled();
        // Packs d'échantillons installés avec FL Studio et ajoutés d'office (KSHMR Vol. 4), du plus récent FL Studio
        juce::Array<juce::File> bundledPacks();
        // Tous les sons disponibles sur le disque, métadonnées Splice (BPM, tonalité, type, tags, pack)
        // complétées par le nom de fichier ; `extraFolders` : autres dossiers d'échantillons à parcourir.
        std::vector<LoopSample> scan (const juce::Array<juce::File>& extraFolders = {});
        // Déduit BPM, tonalité, type et catégorie d'un nom de fichier ("..._drum_loop_127_Am.wav")
        LoopSample fromFileName (const juce::File& f);
        juce::String categoryFrom (const juce::String& text);
    }
}

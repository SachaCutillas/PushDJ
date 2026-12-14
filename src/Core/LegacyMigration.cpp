#include "LegacyMigration.h"

namespace pushdj
{
    static bool moveIfNew (const juce::File& from, const juce::File& to)
    {
        if (! from.exists() || to.exists()) return false;
        to.getParentDirectory().createDirectory();
        return from.moveFileTo (to);
    }

    // Remplace les anciens chemins de dossiers de Musique dans un fichier texte (XML)
    static void rewritePaths (const juce::File& f, const juce::StringPairArray& renamed)
    {
        if (! f.existsAsFile() || renamed.size() == 0) return;
        auto text = f.loadFileAsString();
        const auto before = text;
        for (auto& key : renamed.getAllKeys())
            text = text.replace (key, renamed[key]);
        if (text != before) f.replaceWithText (text);
    }

    void migrateFromTornaDAW()
    {
        const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
        const auto lib = home.getChildFile ("Library");
        const auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);

        // données (collection, cues, kits LIVE, modèles de séparation)
        const auto oldData = lib.getChildFile ("TornaDAW"), newData = lib.getChildFile ("PushDJ");
        moveIfNew (oldData, newData);

        // réglages : le fichier change aussi de nom
        const auto oldSupport = lib.getChildFile ("Application Support/TornaDAW");
        const auto newSupport = lib.getChildFile ("Application Support/PushDJ");
        const auto newSettings = newSupport.getChildFile ("PushDJ.settings");
        if (oldSupport.isDirectory() && ! newSupport.exists() && moveIfNew (oldSupport, newSupport))
            moveIfNew (newSupport.getChildFile ("TornaDAW.settings"), newSettings);

        moveIfNew (lib.getChildFile ("Logs/TornaDAW"), lib.getChildFile ("Logs/PushDJ"));

        // dossiers de Musique, et les chemins qui y mènent
        juce::StringPairArray renamed;
        for (auto* name : { "Projects", "Recordings", "Streams" })
        {
            const auto from = music.getChildFile ("TornaDAW " + juce::String (name));
            const auto to = music.getChildFile ("PushDJ " + juce::String (name));
            if (moveIfNew (from, to))
                renamed.set (from.getFullPathName() + "/", to.getFullPathName() + "/");
        }
        for (auto* f : { "collection.xml", "library-cache.xml", "cues.xml" })
            rewritePaths (newData.getChildFile (f), renamed);
        rewritePaths (newSettings, renamed);
    }
}

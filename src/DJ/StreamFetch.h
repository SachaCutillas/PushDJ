#pragma once
#include "../Core/Common.h"

namespace torna
{
    //==============================================================================
    // Morceau à la demande : recherche et téléchargement via yt-dlp (YouTube, SoundCloud),
    // puis chargement dans un deck comme un fichier ordinaire (analyse complète).
    // Outils externes (non fournis) : brew install yt-dlp ffmpeg
    struct StreamHit
    {
        juce::String id, title, uploader, url;
        double duration = 0;                    // secondes, 0 = inconnue
        juce::String displayName() const;       // "Artiste - Titre" nettoyé (sert aussi de nom de fichier)
    };

    class StreamFetcher
    {
    public:
        StreamFetcher();
        ~StreamFetcher();

        enum class Site { YouTube = 0, SoundCloud };

        static juce::File findTool (const juce::String& name);   // Homebrew, /usr/local, ~/.local/bin
        bool hasYtDlp() const { return findTool ("yt-dlp").existsAsFile(); }
        bool hasFfmpeg() const { return findTool ("ffmpeg").existsAsFile(); }
        static juce::File downloadsDir();                        // ~/Music/TornaDAW Streams

        // Les rappels arrivent sur le thread de messages (jamais après la destruction de l'objet)
        void search (Site site, const juce::String& query, std::function<void (std::vector<StreamHit>, juce::String error)> done);
        void download (const StreamHit& hit, std::function<void (float progress01)> progress,
                       std::function<void (juce::File file, juce::String error)> done);
        void cancel();
        bool isBusy() const { return busy.load() > 0; }

        // Fichier déjà téléchargé pour ce résultat (même nom), sinon File()
        static juce::File existingFile (const StreamHit& hit);

    private:
        juce::ThreadPool pool { 1 };
        std::atomic<bool> cancelFlag { false };
        std::atomic<int> busy { 0 };
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);
        void post (std::function<void()> fn);
    };
}

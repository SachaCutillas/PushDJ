#pragma once
#include "DJEngine.h"
#include "BeatGrid.h"
#include <set>

namespace torna
{
    //==============================================================================
    // Fiche d'un morceau de la collection (comme la collection Rekordbox)
    struct LibraryEntry
    {
        juce::File file;
        juce::String title, artist, album, genre, comment;
        double bpm = 0.0, firstBeat = 0.0, duration = 0.0;
        int key = -1;                 // voir Keys
        float lufs = -100.0f, peak = 1.0f;
        int energy = 0;               // 1..10
        int rating = 0;               // 0..5 étoiles
        int colour = 0;               // 0 = aucune, 1..8 (couleurs de tag Rekordbox)
        int playCount = 0;
        juce::int64 added = 0, lastPlayed = 0;     // ms depuis 1970
        bool analysed = false, inCollection = false;
        bool gridEdited = false;      // grille corrigée à la main : jamais remplacée par l'analyse
        int gridVersion = 0;          // version de l'analyse de grille (< gridAnalysisVersion : à refaire)
        double rbBpm = 0.0, rbFirst = 0.0;   // grille Rekordbox importée (temps Rekordbox, avant recalage)
        bool rbRaw = false;           // cues Rekordbox pas encore recalées sur notre décodage (MP3 : ~26 ms)
        bool keyEdited = false;       // tonalité reprise de Rekordbox : prioritaire sur l'analyse
        // BPM DE JEU (Préparation) : tempo auquel le morceau se charge sur un deck (Master Tempo : hauteur inchangée).
        // 0 = BPM d'origine. La grille (bpm) reste celle du morceau.
        double playBpm = 0.0;
        double refBpm() const { return playBpm > 0 ? playBpm : bpm; }      // BPM de référence (listes, filtres, tri)
        // Cues (secondes ; -1 = vide)
        bool hasCues = false;
        double cue = 0.0;
        std::array<double, 8> hot { -1, -1, -1, -1, -1, -1, -1, -1 };
        std::vector<double> mem;
        // Enchaînements prévus en préparation : morceaux à jouer après celui-ci (chemins, dans l'ordre)
        juce::StringArray next;
        // Vue seulement (jamais enregistré) : morceau rangé sous le morceau chargé sur le deck plannedDeck,
        // dont il est l'enchaînement prévu n° plannedRank (1..n)
        int plannedDeck = -1, plannedRank = 0;

        float autoGainDb() const;
        juce::String path() const { return file.getFullPathName(); }
        bool needsAnalysis() const;   // jamais analysé, grille d'une ancienne version, ou cues Rekordbox à recaler
        // joué depuis le lancement de TornaDAW (grisé dans les listes ; un redémarrage remet tout en clair)
        bool playedThisRun() const;
    };

    // Couleurs de tag (comme Rekordbox : rose, rouge, orange, jaune, vert, aqua, bleu, violet)
    juce::Colour tagColour (int index);
    juce::String tagColourName (int index);

    // Smart : classement automatique (index = SmartKey + tonalité, SmartTempo + tranche, SmartGenre + n°, SmartEnergy + niveau)
    enum class SourceKind { Collection, Suggestions, History, Playlist, Folder, Smart };
    constexpr int SmartKey = 0, SmartTempo = 100, SmartGenre = 200, SmartEnergy = 1000;
    struct LibrarySource
    {
        SourceKind kind = SourceKind::Collection;
        juce::String name;
        juce::File folder;          // Folder
        int index = -1;             // Playlist / History
        bool operator== (const LibrarySource& o) const { return kind == o.kind && folder == o.folder && index == o.index; }
    };

    //==============================================================================
    // Bibliothèque : collection persistante, dossiers, playlists, historique, suggestions,
    // analyse complète (BPM, grille, tonalité, loudness, énergie) en tâche de fond.
    class Library : public juce::Thread, public juce::ChangeBroadcaster, private juce::AsyncUpdater
    {
    public:
        explicit Library (juce::AudioFormatManager& fm);
        ~Library() override;

        // ---- sources (colonne de gauche) ----
        std::vector<LibrarySource> getSources() const;
        void setSource (const LibrarySource& s);
        LibrarySource getSource() const { const juce::ScopedLock sl (lock); return source; }
        void setFolder (const juce::File& folder);
        juce::File getFolder() const { const juce::ScopedLock sl (lock); return source.kind == SourceKind::Folder ? source.folder : juce::File(); }
        juce::Array<juce::File> getRoots() const;
        void addRoot (const juce::File& f);
        void removeRoot (const juce::File& f);

        // ---- vue courante (source + recherche + filtres + tri) ----
        std::vector<LibraryEntry> getEntries() const { const juce::ScopedLock sl (lock); return entries; }
        int size() const { const juce::ScopedLock sl (lock); return (int) entries.size(); }
        LibraryEntry entry (int i) const;
        enum Column { colTitle = 0, colArtist, colBpm, colDuration, colKey, colEnergy, colRating, colColour,
                      colLufs, colAdded, colPlays, colGenre, colAlbum, colMatch, colShift };
        void sortBy (int column, bool forwards);
        int getSortColumn() const { return sortColumn; }
        bool getSortForwards() const { return sortForwards; }
        void setSearch (const juce::String& text);
        juce::String getSearch() const { const juce::ScopedLock sl (lock); return search; }
        void setHarmonicFilter (bool on);            // tonalités compatibles avec le morceau de référence
        void setBpmFilter (bool on);                 // BPM à ±bpmRange % (moitié / double inclus)
        void setColourFilter (int colour);           // 0 = toutes
        // Morceaux harmoniques avec la référence (même tonalité, relative, voisins Camelot) OU qu'un décalage
        // d'au plus maxSemitones demi-tons met dans sa tonalité : 0 = désactivé, 2 = ±1 ton, 4 = ±2 tons.
        // Exclusif avec le filtre "Compatibles".
        void setKeyShiftFilter (int maxSemitones);
        int keyShiftFilter() const { return filterShift; }
        // décalage en demi-tons (-5..+6) pour tomber dans la tonalité de la référence ; 99 si inconnu
        int keyShiftToReference (const LibraryEntry& e) const;
        // Code d'accord avec la référence : texte ("=", "H", "+1", "-2"...), vide si inconnu ; kind = 0 même
        // tonalité (ou relative), 1 harmonique tel quel, 2 transposition proche (<= 2 demi-tons), 3 <= 4, 4 loin
        juce::String keyMatchCode (const LibraryEntry& e, int& kind) const;
        bool harmonicFilter() const { return filterKey; }
        bool bpmFilter() const { return filterBpm; }
        int colourFilter() const { return filterColour; }
        float bpmRange = 6.0f;

        // Morceau de référence (deck master) : filtres et suggestions
        void setReference (const juce::File& f, int key, double bpm, int energy);
        juce::File getReferenceFile() const { const juce::ScopedLock sl (lock); return refFile; }
        int referenceKey() const { return refKey; }
        double referenceBpm() const { return refBpm; }
        // 0..100 : à quel point le morceau s'enchaîne bien après la référence
        int matchScore (const LibraryEntry& e) const;

        // Curseur partagé (DDJ-400 BROWSE, Push 2 Browse, souris)
        std::atomic<int> cursor { 0 };
        void moveCursor (int delta);

        // ---- collection ----
        void importFiles (const juce::Array<juce::File>& filesOrFolders);
        void removeFromCollection (const juce::StringArray& paths);
        bool contains (const juce::File& f) const;
        LibraryEntry info (const juce::File& f) const;          // fiche (vide si inconnue)
        // Au chargement d'un deck : grille de la collection (analysée au préalable) ; si le morceau
        // n'a pas encore été analysé, analyse de grille maintenant (même algorithme) et enregistrement.
        void prepareGrid (Track& t);
        void update (const juce::File& f, std::function<void (LibraryEntry&)> fn);   // modifie + sauvegarde
        void setRating (const juce::File& f, int stars) { update (f, [stars] (LibraryEntry& e) { e.rating = juce::jlimit (0, 5, stars); }); }
        void setColour (const juce::File& f, int c) { update (f, [c] (LibraryEntry& e) { e.colour = juce::jlimit (0, 8, c); }); }
        void reanalyse (const juce::StringArray& paths);
        int collectionSize() const;

        // ---- enchaînements prévus (préparation de set) ----
        void addNext (const juce::File& from, const juce::Array<juce::File>& to);   // ajoute à la fin (sans doublon)
        void removeNext (const juce::File& from, const juce::File& to);
        void moveNext (const juce::File& from, const juce::File& to, int delta);   // réordonne
        juce::StringArray nextOf (const juce::File& from) const;
        // rang (1..n) du morceau dans les enchaînements prévus après la référence (deck master), 0 sinon
        int plannedRank (const juce::File& f) const;
        // Morceaux chargés sur les decks A / B : leurs enchaînements prévus sont rangés juste en dessous
        // d'eux dans la liste, le temps qu'ils restent chargés (sinon : ordre de tri normal)
        void setLoadedTracks (const juce::File& a, const juce::File& b);

        // Retours du chargement sur un deck (analyse plus fine) et de la lecture
        void trackLoaded (const Track& t);
        void markPlayed (const juce::File& f);                  // historique + compteur

        // ---- playlists ----
        juce::StringArray playlistNames() const;
        int createPlaylist (const juce::String& name);
        void renamePlaylist (int index, const juce::String& name);
        void deletePlaylist (int index);
        void addToPlaylist (int index, const juce::Array<juce::File>& files);
        void removeFromPlaylist (int index, const juce::StringArray& paths);
        void movePlaylistItems (int index, const juce::StringArray& paths, int insertBefore);
        juce::StringArray playlistPaths (int index) const;
        juce::StringArray historyPaths (int session) const;

        // ---- état de l'analyse ----
        std::atomic<int> pendingAnalysis { 0 };
        juce::String analysingName() const { const juce::ScopedLock sl (lock); return analysing; }

        static bool isAudioFile (const juce::File& f);
        void saveNow();

        // ---- Rekordbox : reprise des cues, de la grille, de la tonalité, des notes, couleurs et playlists ----
        struct RekordboxReport
        {
            juce::StringArray sources;
            int tracks = 0, matched = 0, hotCues = 0, memoryCues = 0, grids = 0, keys = 0, playlists = 0;
            juce::String summary() const;
        };
        // Export XML (Rekordbox : Fichier > Exporter la collection au format xml)
        RekordboxReport importRekordboxXml (const juce::File& xml, const juce::Array<juce::File>& searchRoots);
        // Clé USB préparée avec Rekordbox ou analyses locales : dossier PIONEER (USBANLZ/.../ANLZ0000.DAT/.EXT)
        RekordboxReport importRekordboxAnlz (const juce::File& pioneerDir, const juce::Array<juce::File>& searchRoots);
        // Cherche tout ce qui existe : rekordbox.xml dans le dossier, PIONEER/ du dossier, clés USB, ~/Library/Pioneer
        RekordboxReport importRekordboxAuto (const juce::File& folder);
        RekordboxReport lastRekordboxReport;

    private:
        struct Playlist { juce::String name; juce::StringArray paths; };
        struct HistorySession { juce::int64 start = 0; juce::StringArray paths; };

        juce::AudioFormatManager& formats;
        mutable juce::CriticalSection lock;
        std::map<juce::String, LibraryEntry> db;            // chemin -> fiche (collection + morceaux déjà analysés)
        std::vector<Playlist> playlists;
        std::vector<HistorySession> history;
        int currentSession = -1;
        juce::Array<juce::File> extraRoots;
        juce::StringArray folderPaths;                     // contenu du dossier courant
        LibrarySource source;
        juce::String search;
        bool filterKey = false, filterBpm = false;
        int filterColour = 0, filterShift = 0;
        int sortColumn = colTitle; bool sortForwards = true;
        juce::File loaded[2];
        juce::File refFile; std::atomic<int> refKey { -1 }; std::atomic<double> refBpm { 0 }; int refEnergy = 0;
        std::vector<LibraryEntry> entries;
        juce::String analysing;
        std::set<juce::String> failed;       // fichiers illisibles : pas de nouvelle tentative pendant la session
        std::set<juce::String> rbFresh;      // morceaux ajoutés par l'import en cours : seuls à recevoir toute la fiche Rekordbox
        juce::File dbFile;
        std::atomic<bool> dirty { false }, wake { false };
        juce::StringArray forceAnalyse;

        void run() override;
        void handleAsyncUpdate() override;
        void rebuildView();                                 // lock tenu
        LibraryEntry& getOrCreate (const juce::File& f);    // lock tenu
        void load();
        void loadFrom (const juce::File& f, bool mergeMissingOnly);
        void save();
        void migrateOldFiles();
        bool analyseFile (const juce::File& f, LibraryEntry& out, bool gridOnly, double& decoderShift);
        static void computeGrid (LibraryEntry& e, const OnsetEnvelope& env, double decoderShift);
        static void shiftRekordboxTimes (LibraryEntry& e, double decoderShift);
        juce::StringArray sourcePaths() const;              // lock tenu
        juce::StringArray smartGenres() const;              // lock tenu
        static bool inSmart (const LibraryEntry& e, int index, const juce::StringArray& genres);
        // applique une fiche Rekordbox à un morceau (lock tenu)
        struct RbTrack { juce::String path, title, artist, album, genre, comment; double bpm = 0, firstBeat = -1; int key = -1, rating = -1, colour = -1;
                         std::array<double, 8> hot { -1, -1, -1, -1, -1, -1, -1, -1 }; std::vector<double> mem; bool hasGrid = false; };
        bool applyRekordbox (const RbTrack& t, const std::map<juce::String, juce::String>& byName, RekordboxReport& r, juce::String* resolved = nullptr);
        void changedAsync() { triggerAsyncUpdate(); }
    };
}

# PushDJ : autotests de développement

PushDJ embarque des autotests lancés par variables d'environnement sur le binaire compilé (`build/PushDJ_artefacts/Release/PushDJ.app/Contents/MacOS/PushDJ`). Ils ne touchent jamais au vrai Push 2.

Chaque variable lance un autotest, puis l'application se ferme :

- `PUSHDJ_SNAPSHOT_DIR=<dossier>` exporte :
  - une capture PNG de chaque vue ;
  - l'écran du Push en mode DJ ;
  - un WAV du morceau.
- `PUSHDJ_DJ_TEST=<dossier>` teste le moteur DJ hors ligne. Il passe en revue les effets, la transition, la synchronisation, le slip, l'auto-gain et le limiteur, puis écrit `dj_test.wav` et affiche, pour chaque étape, le pic du signal et la charge CPU.
- `PUSHDJ_CLICK_TEST=<dossier>` vérifie l'absence de clic : une sinusoïde pure passe par PLAY, PAUSE, sauts, boucles, EQ, faders, filtre, Master Tempo et KEY. Il écrit `click_test.wav` et affiche, pour chaque manipulation, le plus grand saut entre deux échantillons.
- `PUSHDJ_PREP_TEST=<morceau>` ouvre le lecteur de l'onglet Préparation, muet, sur la vraie carte son. Il clique sur PLAY et glisse sur la forme d'onde avec de vrais événements souris, puis affiche la position, l'état de lecture et le nombre de blocs audio reçus.
- `PUSHDJ_SPLICE_TEST=1` liste les sons trouvés dans la bibliothèque Splice (type, catégorie, BPM, tonalité, pack).
- `PUSHDJ_SAMPLER_TEST=<morceau>` vérifie la lecture des noms de fichiers (BPM, tonalité, boucle / one-shot, dont les noms KSHMR), l'arborescence (KSHMR Vol. 4 à la racine, ouverture des dossiers, retour), qu'une boucle KSHMR posée est étirée au tempo sans transposition, et l'écoute étirée au BPM du MASTER. Il met ensuite le morceau en MASTER sur le deck A (muet), lance une boucle et un pattern du DAW depuis l'onglet SAMPLER & BOUCLES, et vérifie qu'elles jouent au tempo du deck.
- `PUSHDJ_PUSHMAP_TEST=<morceau>` change quelques commandes du Push (un bouton, une rangée de pads, un encodeur), envoie de faux messages MIDI et vérifie que l'action choisie a lieu. Il exporte aussi une capture de l'éditeur.
- `PUSHDJ_LEDTRAFFIC_TEST=<morceau A avec stems>` (avec `PUSHDJ_TEST_TRACK_B`) compte les messages de LED envoyés au Push par seconde sur la page DJ et dans la vue STEMS (ADD DEVICE), sans rien envoyer au vrai Push. Il vérifie aussi la page PILOTAGE (FILTRE passe-bas / passe-haut, crans, JOG bloqué au début et à la fin), MIX → MIXER → SORTIES et la page BIBLIO. `PUSHDJ_SNAPSHOT_DIR` : captures de l'écran du Push.
- `PUSHDJ_GLIDE_TEST=<morceau A>` (avec `PUSHDJ_TEST_TRACK_B`) fait glisser la barre **A → B** et vérifie que le deck A arrive exactement au BPM du deck B, puis revient à son BPM d'origine. Il vérifie aussi SYNC coupé sans saut, le deck touché en dernier (clic souris, encodeur) et la touch strip en tempo.
- `PUSHDJ_PLUGINSCAN_TEST=VST3` (ou `AudioUnit`) scanne tous les plugins installés hors processus, sans toucher aux réglages, puis affiche le nombre trouvé et les fichiers sans plugin utilisable.

Pour les tests DJ, `PUSHDJ_TEST_TRACK_A` et `PUSHDJ_TEST_TRACK_B` chargent des morceaux sur les decks.

- `PUSHDJ_LIVEKIT_TEST=<morceau>` prépare un kit LIVE (stems RoFormer, sinon demucs, + analyse), affiche la grille, la tonalité, les accords et les chops de la voix, puis teste hors ligne le lancement à la mesure, le calage, l'étirement, l'arrêt, les chops (départ sur la double-croche, TENU, une seule voix, transposition) et l'absence de clic. Avec `PUSHDJ_SNAPSHOT_DIR`, il écrit aussi `voix_phrases.wav` et `voix_mots.wav` (tous les chops à la suite, pour les écouter). `PUSHDJ_LIVEKIT_REUSE=1` garde les stems déjà séparés, `PUSHDJ_LIVE_DIR=<dossier>` range les kits ailleurs, `PUSHDJ_LIVEKIT_DEBUG=1` détaille les blocs de 8 mesures. Avec `PUSHDJ_SNAPSHOT_DIR`, il écrit `live_test.wav`. Il teste aussi les stems sur un deck :
  - tous ON = l'original bit pour bit ;
  - DRUMS OFF = original − stem de batterie ;
  - coupure en lecture sans clic ;
  - Master Tempo et boucle ;
  - stems refusés si le deck a changé de morceau.
- `PUSHDJ_LIVEKIT_BATCH=<dossier>` prépare en lot, sans interface, le kit LIVE de chaque morceau du dossier (sous-dossiers compris). Les kits vont dans `~/Library/PushDJ/Live` et servent à tous les projets.
  - On peut l'interrompre et le relancer : les morceaux déjà prêts sont sautés.
  - La grille (BPM, premier temps) vient de la collection, sinon d'une analyse.
  - `PUSHDJ_LIVEKIT_BATCH_REDO=1` refait aussi les kits faits avec demucs.
  - Exemple, en tâche de fond : `PUSHDJ_LIVEKIT_BATCH=~/Music/MesMorceaux nohup …/PushDJ > ~/Library/PushDJ/Live/preparation.log 2>&1 &`
- `PUSHDJ_LIVEPANEL_TEST=<morceau déjà préparé>` affiche la fiche LIVE de l'onglet Préparation, charge le kit, passe le Push en mode LIVE, lance une section, passe en page VOIX et joue un chop, puis charge le morceau sur le deck A et teste la page STEMS : PLAY, OFF, SOLO, tous, saut de bloc. Avec `PUSHDJ_SNAPSHOT_DIR`, il exporte les captures de la fiche et de l'écran du Push.
- `PUSHDJ_LIVE_TEST=1` teste le deck LIVE hors ligne : lecture derrière un enregistrement qui grandit, attente à la tête d'enregistrement, BPM détecté après 10 s. Avec `PUSHDJ_LIVE_CAPTURE=<application>` (ex. `afplay`, `Spotify`), il fait aussi une vraie capture de 4 s de cette application.

# TornaDAW

DAW autonome pour macOS : l'ergonomie de FL Studio, le lancement de clips d'Ableton Live et une section DJ façon Rekordbox. Il se pilote entièrement avec un **Ableton Push 2**, y compris un set DJ complet à deux decks. Un **OP-1** peut ajouter des commandes, un son en direct et une horloge MIDI. Le Pioneer DDJ-400 reste pris en charge, mais il est facultatif.

## Compiler et lancer

Prérequis : Xcode (outils en ligne de commande), CMake, `brew install libusb` (écran du Push 2).

```sh
git clone https://github.com/juce-framework/JUCE.git external/JUCE   # JUCE 8
cmake -S . -B build
make -C build -j10 TornaDAW
./install-app.sh                 # installe / met à jour /Applications/TornaDAW.app
open /Applications/TornaDAW.app
```

**L'application à utiliser est `/Applications/TornaDAW.app`** (icône noire au tourbillon blanc), à accrocher au Dock. Après chaque build, `./install-app.sh` la met à jour ; il refuse si elle est ouverte (Cmd+Q d'abord). Les copies de `build/` et `build-live/` sont exclues de Spotlight pour qu'on ne lance pas une ancienne version par erreur. L'icône est `resources/TornaDAW-icon.png`, générée par `resources/make-icon.swift`.

Avant de lancer TornaDAW, **fermez Ableton Live** : il bloque l'accès au Push 2. Si vous utilisez un DDJ-400, fermez aussi Rekordbox.

## Interface

| Vue | Touche | Rôle |
|---|---|---|
| Préparation | F4 | Collection, analyse, notes, couleurs, playlists, compatibilités entre morceaux |
| Playlist | F5 | Arrangement : peindre des patterns ou des clips audio, mode SONG |
| Channel Rack | F6 | Pas à pas, volume / pan / insert par canal (sampler, synthé, plugin) |
| Piano Roll | F7 | Notes, vélocités, quantification, notes fantômes des autres canaux |
| Navigateur | F8 | Fichiers (clic = pré-écoute), plugins VST3 / AU, batterie intégrée |
| Mixer | F9 | Master et 32 inserts, 10 effets par insert, limiteur sur le master |
| Réglages | F10 | Carte son, scan des plugins, options DJ et contrôleurs |
| Session | F11 | Lanceur de clips (canaux × scènes), enregistrement de clips, capture MIDI |
| DJ | F12 | Deux decks façon Rekordbox, mixer, Beat FX, bibliothèque |

**Raccourcis généraux :**
- `Espace` lecture / pause ;
- `L` bascule PAT / SONG ;
- `R` enregistrement ;
- `M` métronome ;
- `⌘Z` / `⇧⌘Z` annuler / rétablir ;
- `⌘S` / `⇧⌘S` enregistrer / enregistrer sous ;
- `⌘O` ouvrir ;
- `⌘N` nouveau projet ;
- `⌘E` export WAV.

Glisser-déposer :
- vers le Channel Rack : sons, instruments et plugins ;
- vers le Mixer : effets ;
- vers les decks DJ : morceaux ;
- depuis le Finder : fichiers audio vers la Playlist, le Channel Rack ou un deck.

Les projets sont des fichiers `.tdaw`, enregistrés par défaut dans `~/Music/TornaDAW Projects`.

### Plugins

Ouvrez *Réglages → Plugins VST3 / AU → Options → Rechercher* pour scanner les plugins. Ils apparaissent ensuite dans le navigateur, l'onglet Plugins et le menu *Ajouter*.

Chaque plugin est ouvert pour le scan par une copie de TornaDAW lancée en arrière-plan, sans fenêtre. Si un plugin plante, seule cette copie se ferme : le plugin passe sur liste noire et le scan continue. Un plugin qui ne contient rien d'utilisable, comme une ancienne version Intel seule sur un Mac Apple Silicon, est signalé à la fin du scan.

Seuls les formats VST3 et AU sont pris en charge. Le VST2 n'est pas supporté, car il demande le SDK Steinberg, qui n'est plus distribué.

## Section DJ (Rekordbox)

### Formes d'onde

Les formes d'onde ont trois bandes de couleur, comme dans Rekordbox :
- graves en bleu ;
- médiums en orange ;
- aigus en blanc.

Deux autres palettes sont disponibles dans les réglages : RGB et bleu.

La forme d'onde zoomée défile sous une tête de lecture centrale. Elle affiche :
- la grille de temps, avec des repères rouges sur les mesures ;
- les hot cues A à H ;
- les memory cues (repères rouges) ;
- le point de CUE ;
- la boucle en cours.

Pour naviguer dans un morceau :
- **forme d'onde zoomée** : la molette zoome, glisser déplace la lecture comme si l'on touchait le disque ;
- **vue d'ensemble** : la partie déjà jouée est assombrie, un clic place la lecture.

### Préparer un set (onglet Préparation, F4)

1. Glissez des dossiers ou des fichiers audio dans la liste, ou cliquez sur *Importer*.
2. Chaque morceau est analysé en arrière-plan :
   - BPM et grille ;
   - tonalité, en notation Camelot ;
   - loudness, utilisée par l'auto-gain pour que tous les morceaux sonnent au même volume ;
   - énergie, de 1 à 10.
3. Dans la fiche de droite, notez le morceau, donnez-lui une couleur, écrivez un commentaire et ajoutez-le à un dossier.
4. La section *Enchaînement* indique si le morceau passe bien après celui de chaque deck (écart de tempo, tonalité compatible ou non). Si les tonalités ne s'accordent pas, elle propose un réglage KEY SYNC.

**Sources :** Collection, Suggestions, Historique, vos dossiers (playlists), dossiers du Mac.

Un morceau joué est **grisé** dans la liste (et marqué « joué » sur le Push) jusqu'à la fermeture de TornaDAW. Au lancement suivant, tout repart en clair. Le compteur *Lectures* et l'historique, eux, sont gardés.

**Lecteur de préparation** : *Ecouter* (ou un double-clic) ouvre un lecteur en bas de l'onglet. Il joue au casque, sans toucher aux decks A et B, et sur les enceintes s'il n'y a pas de sortie casque.
- **Lecture et navigation** : PLAY/PAUSE ; cliquez ou faites glisser la vue d'ensemble pour vous déplacer ; *<< 4 T* et *4 T >>* sautent de 4 temps.
- **Cues** :
  - *CUE* pose le point de départ ;
  - les pads **A à H** posent un hot cue s'il est vide, ou y vont s'il existe (clic droit ou Maj + clic l'efface) ;
  - *MEMORY* ajoute une memory cue (clic droit : efface la plus proche).
- **Grille** :
  - *TEMPS 1 ICI* recale toute la grille sur le curseur blanc ;
  - *Grille <* / *Grille >* la décalent de 2 ms (Maj : 0,5 ms).
- **Envoi aux decks** : *-> Deck A* / *-> Deck B* chargent le morceau, prêt à jouer.

Tout est enregistré au fur et à mesure dans la collection.

**Enchaînements prévus** : pour chaque morceau, vous pouvez noter ceux que vous comptez jouer après lui (autant que vous voulez, dans l'ordre).
- **En préparation** : ouvrez le morceau dans le lecteur, sélectionnez dans la liste les morceaux qui suivront, puis **+ Enchainer la selection**. Vous pouvez aussi les glisser sur le lecteur, ou faire un clic droit sur un morceau puis *Enchainer apres "…"*.
- Les morceaux prévus s'affichent dans la ligne **ENCHAINEMENTS** du lecteur :
  - un clic en ouvre un dans le lecteur, pour préparer la suite de proche en proche ;
  - **x** le retire ;
  - un clic droit permet de le déplacer.
- Dans la liste, un badge **→1**, **→2**… marque les morceaux prévus après celui du lecteur.
- **En live**, quand un morceau prévu est chargé sur un deck :
  - la ligne **ENSUITE** sous son titre affiche les morceaux à enchaîner ;
  - le message de chargement les rappelle ;
  - le Push 2 les annonce à l'écran ;
  - dans la liste de la bibliothèque, ses enchaînements prévus sont **rangés juste sous lui**, avec un badge **↳1**, **↳2**… à la couleur du deck. Ils retrouvent leur place normale dès qu'il quitte le deck. Un enchaînement déjà chargé sur l'autre deck n'est pas répété ;
  - dans la liste (ordinateur et Push), le badge →n marque les morceaux prévus après le deck MASTER ;
  - ils passent en tête des **Suggestions**, même si le tempo ou la tonalité les en écarteraient.

**Dossiers (playlists) :**
- **Créer** : cliquez sur **+ Nouveau dossier** en bas de la colonne de gauche et donnez-lui un nom. Le nombre de morceaux s'affiche à côté de chaque dossier.
- **Ajouter des morceaux** : sélectionnez-les dans la liste (Cmd ou Maj + clic pour plusieurs), puis **+ Dossier** dans la barre du haut. Vous pouvez aussi les faire glisser sur un dossier de la colonne de gauche, ou sur **+ Nouveau dossier** pour en créer un avec eux.
- **Retirer des morceaux** : ouvrez le dossier, sélectionnez les morceaux, puis **Retirer du dossier** ou la touche Suppr. Ils restent dans la collection.
- **Renommer / supprimer** : clic droit sur le dossier.

**Accord de tonalité avec le deck MASTER** : la colonne *Accord* de la liste donne, pour chaque morceau :

| Code | Sens |
|---|---|
| **=** (vert) | même tonalité, ou sa relative : se superpose tel quel |
| **H** (bleu) | harmonique : voisin sur la roue Camelot (±1), se superpose tel quel |
| **+1**, **−2**… (jaune) | demi-tons à appliquer (KEY ± ou SYNC + TON) pour être dans la même tonalité, à ±1 ton au plus |
| **±3**, **±4** (orange) | idem, à ±2 tons : la musique change davantage |
| gris | trop loin |

Le bouton **Accord** filtre la liste : 1er clic = harmoniques + transposables à ±1 ton, 2e clic = jusqu'à ±2 tons, 3e clic = tous. La liste est alors triée du plus proche au plus loin. Sur le Push, le bouton COMPATIBLES passe de *Compatibles* à *H + 1 ton*, *H + 2 tons*, puis *tous*, et le code s'affiche à côté de la tonalité.

**Suggestions** liste les morceaux qui s'enchaînent avec le deck MASTER : tempo proche, tonalité compatible, énergie voisine. La colonne *Affinité* les classe.

Un morceau qui n'a pas encore été préparé reçoit des cues automatiques :
- le CUE est posé sur le premier temps audible ;
- les hot cues sont posés sur les changements de phrase (intro, drop, break…).

Les cues, la grille corrigée et les notes sont enregistrés dans `~/Library/TornaDAW/collection.xml`, avec une copie de secours `collection.backup.xml`.

### BPM et grille : analysés à l'avance

La grille de chaque morceau est calculée **à l'avance**, en arrière-plan, dès qu'il entre dans la collection. Charger un deck ne lance aucune détection : le deck reprend la grille enregistrée. Si un morceau n'a pas encore été analysé, il l'est au chargement, avec le même algorithme, puis la grille est enregistrée.

L'analyse porte sur le morceau entier, pas sur un extrait :
- **Tempo** : la régularité des attaques sur tout le morceau donne le tempo au centième de BPM. Un tempo rond (128,00, 124,50) est gardé s'il colle aussi bien, car c'est le cas de presque tous les morceaux produits dans un DAW.
- **Temps** : chaque ligne de la grille est posée sur le début de l'attaque de la grosse caisse, à quelques millisecondes près.
- **Temps ou contretemps** : sur le temps, la grosse caisse fait peser les graves juste après l'attaque. Un charley ouvert ou une basse sur le contretemps, même plus nets, ne déplacent donc pas la grille d'un demi-temps.
- **Temps 1** : là où le morceau change (un élément arrive ou part) et là où il commence vraiment.

**Avec une grille Rekordbox**, TornaDAW garde le BPM et le temps 1 de Rekordbox, avec ces corrections :
- **Décalage MP3** : sur un MP3, la grille de Rekordbox tombe en moyenne 26 ms trop tard par rapport au son décodé par le Mac, mais l'écart varie d'un morceau à l'autre (de 0 à plus de 50 ms). La grille est donc posée sur le début de la grosse caisse mesuré dans chaque morceau, cherché à ±75 ms autour de la grille de Rekordbox. Sans grosse caisse nette, c'est notre propre grille qui sert si elle tombe à moins de 50 ms de celle de Rekordbox ; sinon, l'attaque la plus proche à ±30 ms. Les cues sont recalées du décalage moyen.
- **Contretemps** : certaines grilles Rekordbox sont posées sur le contretemps. Quand notre analyse place les temps à un demi-temps de Rekordbox et que la grosse caisse y pèse nettement plus, la grille est déplacée d'un demi-temps. Un écart d'un quart de temps (rythmes syncopés) ne suffit pas : la grille de Rekordbox est gardée.
- **BPM** : celui de Rekordbox est gardé, sauf s'il colle nettement moins bien au morceau que le tempo mesuré, et seulement pour un tempo voisin. Une autre octave (moitié, double) n'est jamais remplacée.

**Mixes continus** : un mix DJ enregistré d'un seul tenant (au-delà de 30 minutes) change de tempo d'un morceau à l'autre. Une grille à tempo fixe ne peut pas tomber juste sur toute sa durée : ces fichiers ne sont pas analysés et gardent la grille importée.

**Recaler la grille soi-même :** sur la forme d'onde zoomée d'un deck, faites glisser le morceau de gauche à droite pour amener le curseur blanc sur le temps 1 d'une mesure, puis cliquez sur **TEMPS 1 ICI** (en haut à droite de la forme d'onde). Toute la grille est recalée sur ce point, qui devient le temps 1, en gardant le BPM. La grille est aussitôt enregistrée dans la collection.

Une grille corrigée à la main (bouton TEMPS 1 ICI ou page GRILLE) n'est jamais remplacée par l'analyse. Pour la refaire, utilisez *Réanalyser*.

**Corriger le BPM à l'oreille** (lecteur de préparation, en bas de l'onglet) :
1. Faites glisser la forme d'onde pour amener le curseur blanc sur le temps 1 d'une mesure, puis **TEMPS 1 ICI**.
2. Amenez le curseur sur le temps 1 de la mesure **suivante**, puis **FIN MESURE ICI** : le BPM devient 4 temps entre les deux repères. C'est assez pour corriger une erreur d'octave ou de ternaire, mais une erreur de 10 ms sur une seule mesure fait encore ±0,4 BPM.
3. Pour la précision, amenez le curseur sur un temps 1 **bien plus loin** (16, 32 mesures… plus c'est loin, mieux c'est), puis **AFFINER ICI**. La grille est étirée pour tomber juste à cet endroit : sur 32 mesures, une erreur de placement de 10 ms ne fait plus que 0,01 BPM. On peut affiner plusieurs fois, de plus en plus loin.

Le TEMPS 1 posé ne bouge jamais, la grille s'étire autour de lui. Sans TEMPS 1 posé, AFFINER ICI part du premier temps de la grille. Le résultat est enregistré dans la collection comme une grille corrigée à la main.

**BPM à la main** : clic droit sur un morceau de la liste, puis *BPM*. On peut le saisir (« Saisir le BPM… ») ou corriger d'un coup une erreur d'analyse : ×2, ÷2, ×2/3 (morceau ternaire compté trop vite, par exemple 145,5 au lieu de 97) ou ×3/2. Les raccourcis s'appliquent à toute la sélection. Le temps 1 de la grille ne bouge pas, et les decks où le morceau est chargé (A, B, lecteur de préparation) prennent le nouveau BPM tout de suite. Ce BPM n'est plus remplacé par l'analyse ; *Réanalyser* le refait.

**BPM DE JEU** (fiche du morceau, onglet Préparation) : le tempo auquel on veut **jouer** le morceau, par exemple 140 pour un morceau à 150.
- **- 1** et **+ 1** (Maj : 0,1), un clic sur **JOUER A …** pour le saisir, **ORIGINE** pour revenir au BPM du morceau.
- Le morceau **se charge directement à ce tempo** sur les decks A et B, en Master Tempo : la hauteur ne change pas, comme si on bougeait le fader de tempo. Le lecteur de préparation le joue aussi à ce tempo.
- La grille et le BPM d'origine ne changent pas. Dans les listes (écran et Push), le BPM affiché devient le BPM de jeu, avec une étoile (`140.00*`). Le tri, les filtres de BPM et la compatibilité s'en servent aussi.
- Un deck qui joue ne change jamais de tempo quand on modifie le BPM de jeu ; seul le prochain chargement en tient compte. Un deck en SYNC suit le MASTER, pas son BPM de jeu.

Au premier lancement de cette version, toute la collection est réanalysée en arrière-plan. Cela prend environ 5 minutes pour 400 morceaux ; la liste affiche « analyse : … » pendant ce temps.

**Tri et classement :** la liste se trie sur chaque colonne, en ordre croissant ou décroissant (BPM, tonalité, énergie, note…). Des sources automatiques classent la collection :
- par tranche de tempo (< 100, 100-115, 115-122, 122-126, 126-130, 130-140, > 140 BPM), triées par tonalité ;
- par tonalité Camelot (1A à 12B), triées par BPM ;
- par énergie (calme, moyenne, forte) ;
- par genre.

### Qualité sonore

Le son des decks est traité pour ne jamais produire de clic, quoi que vous manipuliez :
- **Lecture** : interpolation par sinc fenêtré (48 points), de qualité studio. À tempo 0 et à la fréquence de la carte son, les échantillons sont lus tels quels.
- **Fondus de 4,5 ms** au PLAY, à la PAUSE, aux sauts (CUE, hot cue, saut de temps), à chaque retour de boucle et au passage Master Tempo ↔ lecture directe.
- **Réglages lissés** : faders, crossfader, TRIM, EQ (y compris les boutons OFF), filtre, CASQUE SEUL, envois casque et volumes du DAW glissent au lieu de sauter.
- **Pas de coupure quand on manipule le logiciel** : si l'interface est occupée (édition du DAW, lecture du morceau), les decks continuent de jouer. Le traitement audio ne peut ni attendre l'interface, ni ralentir sur les queues de réverbe ou de filtre.
- L'**aperçu au casque** bénéficie de la même lecture et des mêmes fondus.

Un test automatique le vérifie sur une sinusoïde pure : `TORNA_CLICK_TEST=<dossier>` enchaîne une trentaine de manipulations et signale tout clic.

### Reprendre une bibliothèque Rekordbox

À l'import d'un dossier, TornaDAW cherche aussi les données Rekordbox et les applique aux morceaux qu'il retrouve :
- hot cues (A à H) et memory cues ;
- grille et BPM, recalées sur l'audio (voir *BPM et grille*) ;
- tonalité, note, couleur, genre, commentaire ;
- playlists, recréées sous le nom « RB … ».

Données reconnues :
1. Un export XML (Rekordbox : *Fichier → Exporter la collection au format xml*), placé dans le dossier importé ou dans `~/Library/TornaDAW/Rekordbox…/`.
2. Une clé USB préparée par Rekordbox (dossier `PIONEER`).
3. Les analyses de Rekordbox sur ce Mac.

Le XML est la source la plus complète : c'est la seule qui contient les cues de Rekordbox 5 et 6.

**Enregistrements :**
- **Mix** (bouton REC du mixer, ou Record sur le Push) : `~/Music/TornaDAW Recordings`, avec la liste des morceaux joués (`.txt` et `.cue`).
- **Captures de l'entrée OP-1** : dossier `Captures`, dans le même répertoire.

### Pré-écoute au casque

Le bouton **CASQUE** d'un deck (voir *Bouton CASQUE A / B*) envoie le deck au casque seulement : il quitte le master. Choisissez la sortie casque dans *Réglages → DJ*, ou sur le Push (page RÉGLAGES, encodeur 8).

| Matériel | Réglage |
|---|---|
| Carte son à 4 sorties (ou DDJ-400) | Master sur 1/2, casque sur 3/4 |
| Sortie stéréo seule (Mac, casque) | **Split** : oreille gauche = master, oreille droite = pré-écoute |

En mode Split, les deux signaux sont en mono. Ce mode sert à préparer et à s'entraîner au casque.

**Automatique, comme une DDJ-400 :** branchez la Scarlett (enceintes) et un casque sur la prise du Mac. En moins de 2 secondes, TornaDAW envoie le master à la Scarlett et la pré-écoute au casque :
- CUE, ÉCOUTER, CASQUE ;
- mix CUE / MASTER et volume casque (page FILTRE/TON et BEAT FX du Push).

Débranchez le casque : les enceintes continuent seules sur la Scarlett. Rebranchez-le : la pré-écoute revient. Ce mode se désactive dans *Réglages → DJ*.

**Deux cartes son, réglage manuel (par exemple une Scarlett 2i2 pour les enceintes et la prise casque du Mac) :** dans *Réglages → DJ*, choisissez la *carte des ENCEINTES* et la *carte du CASQUE*, puis cliquez sur *Configurer enceintes + casque*. Le bouton *Auto* fait ce choix tout seul : la Scarlett pour les enceintes, la prise casque du Mac pour le casque.
- Branchez le casque **avant** de cliquer : sur les Mac récents, la prise casque apparaît comme une carte à part.
- TornaDAW crée une carte « agrégée » macOS, **TornaDAW DJ** : sorties 1/2 = enceintes, 3/4 = casque, avec correction de dérive entre les deux horloges.
- Elle se supprime dans *Configuration audio et MIDI* si besoin.

### Synchronisation avec le DAW

Les decks et le DAW partagent la même horloge :
- **SYNC** cale le deck sur le tempo et la phase du DAW ;
- **MASTER** (ou un appui long sur BEAT SYNC) fait l'inverse : le DAW suit le deck.

Le deck MASTER donne le BPM. Un deck en SYNC qu'on lance (PLAY, CUE tenu, hot cue, activation du SYNC) se cale sur le deck qui joue déjà, ou sur l'horloge si rien ne joue, qu'il soit master ou non. Lancé depuis l'arrêt un peu avant le temps, il attend ce temps en silence puis part pile de son cue (voir *Une transition type*). Le calage se fait **au temps** en lecture normale, **à la mesure** quand il est en boucle (ou à la longueur de la boucle si elle est plus courte qu'une mesure ; il reste dans sa boucle). Un master lancé pendant que l'autre deck joue se cale donc sur lui, et c'est l'horloge qui suit, sans faire bouger le deck à l'antenne. Un deck en SYNC qui devient MASTER garde le BPM qu'il jouait.

**MASTER automatique = le deck à l'antenne.** Au premier PLAY, le deck qui joue devient master. Ensuite, dès qu'un deck est le seul à s'entendre en salle pendant 0,3 s (l'autre arrêté, son fader baissé ou le crossfader de son côté fermé), il devient master. À ce moment, **SYNC est coupé sur les deux decks** sans changer leur BPM. Pour caler le morceau suivant, il faut appuyer de nouveau sur SYNC : le tempo ne change jamais tout seul en plein live. Exemple : A master, B préparé au casque en SYNC, puis mix, puis fader de A baissé. B devient master au même BPM, et SYNC est coupé. On charge le morceau suivant sur A et on appuie sur SYNC. Un deck seulement au casque ne prend jamais la main. Le Push affiche « MASTER -> deck B ».

**Charger un morceau ne fait jamais changer le tempo de celui qui joue.**
- Charger un morceau sur un deck **coupe son SYNC**. Si SYNC était allumé, son fader de tempo revient aussi à 0 % : le morceau part à son BPM d'origine, et on rappuie sur SYNC pour le caler. Exception : **PRÉPARER** remet SYNC tout seul, puisque c'est son rôle.
- Si on charge sur le deck **MASTER** pendant que l'autre deck joue, le MASTER passe d'abord à **celui qui joue**, dont le SYNC est coupé sans changer son BPM. Sinon, au lancement du nouveau morceau, son BPM deviendrait celui du set et le morceau qui joue (s'il était en SYNC) changerait de tempo d'un coup. L'écran et le Push affichent « MASTER -> deck … (il joue) » et « SYNC … coupe (nouveau morceau) ».

Le crossfader peut aussi recevoir la sortie du DAW : réglage *DAW : THRU / A / B*.

### Sampler et boucles (onglet SAMPLER & BOUCLES de la vue DJ)

Sous les decks, l'onglet **SAMPLER & BOUCLES** remplace la bibliothèque (l'onglet **BIBLIOTHEQUE** la ramène).

- **16 pads one-shot** : ce sont les canaux 1 à 16 du Channel Rack (kick, clap, hat, snare…), les mêmes que les deux rangées du bas du Push 2 en mode DJ.
  - Un clic joue le son.
  - Un clic droit permet de le changer (son de la liste, kit intégré) ou de régler le one-shot.
  - On peut aussi glisser un son de la liste sur un pad.
- **8 boucles**, superposables, qui partent à la prochaine mesure. Un clic lance ou arrête une boucle sans toucher aux autres. Chaque boucle peut contenir :
  - **un pattern du DAW** : créez-le dans le Channel Rack, comme dans FL Studio, puis faites un clic droit sur une boucle et choisissez *Pattern du DAW*. Toutes ses pistes partent ensemble ;
  - **une boucle audio** (Splice, KSHMR, dossier du Mac) : glissez-la sur une boucle, ou double-cliquez-la dans la liste.
- **Calage** : tout est calé sur le **deck MASTER**. Le DAW suit son tempo et ses mesures, et les boucles audio sont **toujours étirées à son BPM** (une boucle à 90 BPM joue à 128 si le morceau est à 128). La **hauteur ne change pas** : une boucle posée depuis cet onglet garde sa tonalité d'origine (pas de transposition vers celle du set).
- **Liste des sons**, en **arborescence** :
  - à la racine, un dossier par source : **KSHMR Vol. 4** (le pack livré avec FL Studio, ajouté d'office : environ 6 900 sons, dont 3 500 boucles), **Splice**, et vos dossiers (**+ Dossier**) ;
  - un clic sur un dossier l'ouvre ; la ligne **< RETOUR** (ou le chemin cliquable au-dessus de la liste) remonte. Chaque dossier indique son nombre de sons et de boucles ;
  - chaque son montre le type, la catégorie (kick, clap, drums, top, fx…), le BPM, la tonalité et le pack ;
  - un clic écoute le son au casque. **Une boucle s'écoute déjà au BPM du MASTER**, sans changer la hauteur, comme elle jouera une fois lancée ;
  - la recherche (« kick », « 125 », « Am »…) porte sur le dossier ouvert et tous ses sous-dossiers ; à la racine, sur tout ;
  - clic droit sur un son : *Ouvrir son dossier ici* (pratique après une recherche).

**Connecteur Splice** : TornaDAW lit la bibliothèque locale de l'application Splice, c'est-à-dire sa base `sounds.db` (en lecture seule, sur une copie) et le dossier `~/Splice/sounds`. Il y prend le BPM, la tonalité, le type (boucle ou one-shot), les tags et le pack.
- Splice n'a pas d'API publique : seuls les sons **téléchargés** dans l'application Splice sont disponibles. Pour en ajouter un, téléchargez-le dans Splice, puis cliquez sur **Rescanner**.
- Un son sans infos Splice est décrit d'après son nom de fichier : `drum_loop_127_Am`, ou les noms des packs FL Studio comme `KSHMR Synth Bass Loop 35 (130, E)`, `Drum Loop 01 - 80BPM` ou `Zedd - 126 BPM - …`. Dans un nom avec des espaces, un simple numéro (« Kick 82 ») n'est pas pris pour un tempo.

**Enchaînements en s'entraînant** : le bouton **APRES A** / **APRES B** dans l'en-tête d'un deck note que son morceau peut suivre celui de l'autre deck. C'est le même enchaînement prévu qu'en Préparation ; un second clic le retire. Le clic droit sur un morceau de la liste propose aussi *Enchainer apres "…"* (le morceau du deck MASTER).

### Un morceau pas préparé (bouton STREAM)

Le bouton **STREAM** de la bibliothèque (vue DJ) ouvre une fenêtre à deux onglets.

**À la demande** : recherche sur YouTube ou SoundCloud, puis téléchargement dans `Musique/TornaDAW Streams`. Le morceau est ensuite chargé et analysé comme un fichier ordinaire (environ 5 à 15 s en tout).
- Double-clic sur un résultat : charge le morceau sur le deck libre.
- Il faut installer `yt-dlp`, et `ffmpeg` pour les formats que macOS ne lit pas : `brew install yt-dlp ffmpeg`.
- Les morceaux protégés (DRM), comme beaucoup de titres de majors sur SoundCloud, ne se téléchargent pas.

**Capture live** (macOS 14.2 ou plus récent) : le son d'une application (Spotify, Chrome, Safari…) est enregistré en direct dans un **deck LIVE**.
- Pendant la capture, l'application est coupée sur les enceintes. On ne l'entend qu'à travers le deck, qui démarre à l'arrêt, au casque, volume à 0.
- Le deck lit **derrière** l'enregistrement. L'en-tête affiche l'**avance** (+12,3 s) et, si le deck joue plus vite que l'original, le temps avant qu'elle soit épuisée. Plus on attend avant PLAY, plus on a de marge. Si la lecture rattrape l'enregistrement, le deck affiche ATTENTE et reprend dès que le son arrive.
- BPM, grille, tonalité et auto-gain arrivent après environ 6 s et s'affinent tant que le deck n'est pas à l'antenne. SYNC, cues, boucles et Beat FX marchent sur ce qui est déjà capturé.
- **Spotify** : choisissez le morceau dans Spotify. TornaDAW le remet au début, le lance, reprend titre, artiste et durée, puis arrête la capture à la fin du morceau et met Spotify en pause.
- Arrêter la capture laisse l'application **coupée**, pour éviter que la suite parte sur la sono. *Rendre le son à…* la libère.
- La première fois, macOS demande l'autorisation d'enregistrer l'audio (*Réglages Système → Confidentialité et sécurité*), et pour Spotify, celle de le piloter.
- Le morceau capturé reste en mémoire (12 min maximum) et n'est pas enregistré sur le disque.

Les deux options servent un usage personnel : les conditions de Spotify et de YouTube interdisent la capture ou le téléchargement, et un abonnement perso ne couvre pas la diffusion en public. Pour un set en public, préférez un fichier acheté (Beatport, Bandcamp…).

## Set DJ sur le Push 2 (sans contrôleur DJ)

Appuyez sur **User**, ou ouvrez l'onglet DJ (F12) : le Push devient un contrôleur DJ à deux decks. Maintenez **Shift** une demi-seconde pour voir l'aide de toutes les commandes sur l'écran du Push.
- Les colonnes 1 à 4 des pads pilotent le deck A, les colonnes 5 à 8 le deck B.
- L'écran affiche les deux formes d'onde défilantes, avec la grille, les cues et les phrases, ainsi que le BPM, la tonalité et la phase.

### Pads (de haut en bas)

| Rangée | Deck A (colonnes 1-4) / Deck B (colonnes 5-8) | Avec Shift |
|---|---|---|
| 1-2 | 8 pads de performance du mode choisi | Variante du mode (effacer le cue, boucles courtes…) |
| 3 | Modes : HOT CUE \| KEYBOARD, PAD FX1 \| FX2, BEAT JUMP \| BEAT LOOP, SAMPLER \| KEY SHIFT. Appuyer une deuxième fois choisit le second mode. | Second mode |
| 4 | **LOOP IN** (vert), **LOOP OUT** (vert ; clignote après IN), **LOOP OFF** (rouge quand la boucle joue ; nouvel appui = RELOOP), BOUCLE 4 temps (ambre). Boucle en cours : IN / OUT = réglage aux flèches | ½, ×2, CAPTURE (la boucle devient un sample), LOOP SYNC |
| 5 | SLIP, MASTER TEMPO, **SYNC + TON**, MASTER | Vinyl, —, tonalité 0, QUANTIZE |
| 6 | CUE (maintenir = pré-écoute), PLAY, SYNC, CASQUE | Retour au début, CENSOR (lecture à l'envers tant que le pad est maintenu, puis reprise là où le morceau en serait), tempo 0, — |
| 7-8 | 16 pads de samples (canaux 1 à 16 : voix, drums, one-shots). **Rangée du bas : les 4 stems du deck** (DRUMS, BASSE, VOIX, AUTRES ; A = colonnes 1-4, B = 5-8) dès que le deck a ses stems ; sinon, les samples 9 à 16 | Sélectionner le canal ; sur un pad de stem : **ce stem seul** (re-Shift = tous) |

**Stems sur la rangée du bas :** un appui allume ou coupe la couche (pad à la couleur du stem = joue, rouge sombre = coupé), sans passer par la vue STEMS. Un deck sans stems garde ses 4 pads de samples.

Avec **Layout**, les rangées 7-8 jouent les 16 slices du canal sélectionné. Pour découper un sample, choisissez dans le Sampler *Slices : Grille* ou *Slices : Transitoires*.

Les modes de performance :
- **HOT CUE** : 8 cues. Un hot cue joué à l'arrêt sonne tant que le pad est maintenu.
- **KEYBOARD** : le hot cue sélectionné, joué sur 8 demi-tons.
- **BEAT LOOP** : boucles de ¼ à 32 temps.
- **BEAT JUMP** : sauts de 1 à 8 temps, avant ou arrière. Octave ▲▼ multiplie la taille du saut.
- **PAD FX 1** : roll (de 1/16 à 1/2 temps), écho, reverb. **PAD FX 2** : trans, filtres passe-bas et passe-haut, crush, noise, brake, backspin. L'effet dure tant que le pad est maintenu. **BACKSPIN** façon platine : la main attrape le disque, le lance en arrière (jusqu'à 3,5× la vitesse), puis il ralentit par frottement jusqu'à l'arrêt, en 1 mesure (**SHIFT** + pad : 2 mesures) ; le son s'éteint avec le disque. Au relâchement, le morceau repart là où il serait (sur la grille).
- **SAMPLER** : 8 samples par deck.
- **KEY SHIFT** : de −3 à +3 demi-tons, plus KEY SYNC.

### Encodeurs

Les **boutons du haut** choisissent ce que font les 8 encodeurs.

- **Même ordre pour A et B**, de gauche à droite, sans miroir : encodeurs 1-4 = deck A, 5-8 = deck B, et le n-ième réglage de A est au même endroit que celui de B.
- **Cran logiciel :** en passant par la valeur par défaut, l'encodeur s'y arrête et y reste quelques crans. On remet facilement à zéro :
  - EQ, filtres, gain, COLOR à 0 ;
  - tempo à 0 % (aussi pour l'encodeur Tempo) ;
  - crossfader au centre ;
  - NIVEAU FX à 50 % ;
  - volumes à leur niveau de départ ;
  - panoramique au centre ;
  - paramètres des plug-ins à leur valeur par défaut.

| Page | Encodeurs 1 → 8 |
|---|---|
| **PILOTAGE** (bouton du haut 1) | A FILTRE, A JOG, A TEMPO, A VOLUME, B FILTRE, B JOG, B TEMPO, B VOLUME (voir *Page PILOTAGE*). |
| **FILTRE/TON** | A FILTRE (passe-bas ← → passe-haut), A GAIN, A TONALITÉ, **NIVEAU FX** (dosage du Beat FX), B FILTRE, B GAIN, B TONALITÉ, COLOR FX |
| **SAMPLES** (bouton du haut 3) | Les boucles et samples du DAW (onglet SAMPLER & BOUCLES) et les réglages de mix qui vont avec : **SAMPLES VOL** (volume des boucles, pads et patterns, cran à 80 %), **SAMPLES SALLE** et **SAMPLES CASQUE** (on / off), **SAMPLES X-FADER** (thru, côté A, côté B), **FILTRE MASTER** (passe-bas à gauche, passe-haut à droite, sur tout ce que la salle entend), **CASQUE CUE/MST**, **CASQUE VOL**, **TEMPO BOUCLES** (BPM des boucles = celui du deck MASTER ; réglable seulement s'il n'y a pas de MASTER). **Boutons du bas = les 8 boucles** : un appui lance ou arrête la boucle à la mesure (vert = joue, clignote = en attente de la mesure, vert pâle = prête, éteint = vide). **Shift + un bouton du bas = STOP de toutes les boucles.** |
| **FX** | Effet, temps, niveau, cible (A, B, A + B, master), COLOR FX (voir *Effets*) |
| **MIXER** (bouton du haut 5) | A LOW, A MID, A HIGH, A VOLUME, B LOW, B MID, B HIGH, B VOLUME. Chaque EQ va de −40 dB (coupé) à +12 dB. **Deuxième appui : SORTIES** (qui part au casque et aux enceintes, voir *Qui entend quoi*) ; Shift = page OP-1 |
| **OP-1 / AUX** (Shift + MIXER) | Entrée off / on / casque, paire d'entrées, gain, filtre, volume, côté au crossfader, latence, horloge MIDI |
| **LOOP** | Longueur, déplacer, IN, OUT, pour chaque deck, toujours sur la grille (voir *Boucles*) |
| **GRILLE** (Shift + LOOP) | Décalage et BPM de la grille, multiplicateur de saut, quantize, pour chaque deck |
| **BIBLIO** | Défilement, source, tri, note, couleur, filtre couleur, plage de BPM, ÉCOUTE. Le tri propose chaque colonne en croissant (^) puis en décroissant (v). ÉCOUTE avance ou recule dans le morceau écouté au casque. En haut à droite de la liste : **BPM et tonalité qu'on entend en ce moment** sur chaque deck (le deck MASTER en clair), pour comparer avec les morceaux de la liste. |
| **RÉGLAGES** | Auto-gain, limiteur, DAW suit le master, hot cues automatiques, Master Tempo A et B, **SEUIL PADS** (Shift = métronome), sortie casque |

**Passer au BPM de l'autre deck** (barre **A → B** / **B → A** sous l'en-tête de chaque deck, à l'écran) :
- Tout à gauche, le deck joue à son BPM d'origine. Tout à droite, il joue exactement au BPM de l'autre deck.
- Exemple : A à 100, B à 110. En tournant **A → B**, A accélère progressivement jusqu'à 110 et s'arrête pile dessus, sans dépasser. À l'écran : `100.0 > 110.0`, puis `= B 110.0`.
- La plage de tempo s'élargit toute seule si l'écart dépasse ±8 %.
- Master Tempo actif : seule la vitesse change, pas la tonalité.
**Page PILOTAGE** (même ordre pour A et B) :
- **FILTRE** : filtre de table de mixage, indépendant du COLOR FX. Au centre (cran : une dizaine de crans pour en sortir) = aucun filtre ; vers la gauche = **passe-bas** (jusqu'à ~30 Hz) ; vers la droite = **passe-haut** (jusqu'à ~14 kHz). L'écran affiche LPF ou HPF et la fréquence de coupure. Les remises à zéro de l'EQ le remettent au centre.
- **JOG** : comme le disque de la page JOG. En pause, il déplace le curseur ; en lecture, il accélère ou freine (nudge) ; Shift + encodeur touché en lecture = scratch. Il s'arrête **au début et à la fin du morceau** : on ne peut plus dépasser les bords (pareil pour le disque de la page JOG, la recherche et les sauts).
- **TEMPO** : tempo du deck, avec un **cran à 0 %** (il faut tourner une dizaine de crans pour en sortir). Un deck en SYNC est découplé sans saut.
- **VOLUME** : volume du deck.
- **Boutons du bas**, même ordre pour A et B : **A CASQUE**, **RESET FILTRE A**, COMPATIBLES, BPM +/- puis **B CASQUE**, **RESET FILTRE B**, DOUBLE, + A SUIVRE. RESET FILTRE remet à zéro **tous les filtres du deck** : le FILTRE de PILOTAGE, le FILTER / COLOR FX, et l'EQ LOW, MID, HIGH du MIXER (bandes coupées rallumées). Le TRIM et le volume ne bougent pas. Le bouton reste orange tant qu'un de ces réglages n'est pas à zéro. ECOUTER et PREPARER restent sur les autres pages (BIBLIO…) et sur les raccourcis New / Add Track.

**Sensibilité des pads (SEUIL PADS) :** en mode DJ, un pad ne déclenche que si on le frappe assez fort. Une main posée sur les pads ou un appui léger ne fait rien : ni à l'appui, ni au relâchement (un CUE ou un hot cue maintenu ne part pas non plus). Le seuil se règle sur la page RÉGLAGES, encodeur 7 : c'est la force de frappe minimale, de 1 (tout passe) à 127, **70 par défaut**. L'écran affiche à côté la force de votre dernière frappe : frappez un pad, regardez ce chiffre et placez le seuil entre vos appuis légers et vos vraies frappes. Le réglage est gardé d'une session à l'autre. Shift + encodeur 7 règle le métronome. En mode DAW (notes), les pads restent sensibles à la vélocité comme avant.

**Sensibilité des encodeurs :** tous les réglages continus (volumes, EQ, filtres, tempo, crossfader, paramètres de plug-ins…) sont 3 fois plus fins qu'avant : on tourne plus, on gagne en précision. Les sélecteurs à crans (effet, plage, tri…) et les JOG gardent leur vitesse.

- Deck en SYNC : la barre part de son BPM actuel. La bouger coupe SYNC **sans saut de tempo** et le BPM glisse depuis là. Seul cas bloqué : l'autre deck suit celui-ci en SYNC (il bougerait avec lui) ; la barre affiche alors « B suit A en SYNC ».
- Couper SYNC, n'importe où (bouton, pad, Push, DDJ), garde le BPM qu'on entend, comme sur une platine Pioneer. Le deck ne repart plus à la position de son fader de tempo.

Dans la vue DJ, la même commande est la barre **A → B** (ou **B → A**) au-dessus de SYNC, dans chaque deck. On y voit le BPM actuel, le pourcentage du chemin et le BPM visé, qui passe au vert une fois atteint. Glisser pour bouger (Shift ou molette = fin), double-clic = BPM de l'autre deck tout de suite, clic droit = retour au BPM d'origine.

Les encodeurs et la touch strip de gauche :
- **Deck choisi = deck touché en dernier.** Le deck devient « choisi » dès qu'on y touche :
  - à la souris, n'importe où dans la vue DJ : deck, forme d'onde, tranche du mixer, effet réglé sur ce deck ;
  - sur le Push : encodeur d'une page de deck (1-4 = A, 5-8 = B), pad, PLAY / CUE / SYNC, effet ciblé sur A ou B.
  
  **Mute / Solo** (à gauche des pads) choisissent A ou B directement. Le bouton du deck choisi est allumé et, à l'écran du Push, son badge **STRIP TEMPO** est plein, dans sa couleur.
- **Touch strip** : **tempo du deck choisi**, comme un fader de pitch.
  - Elle marche en relatif : poser le doigt ne change rien. Le glisser vers le haut accélère, vers le bas ralentit.
  - Toute la longueur fait la moitié de la plage, par exemple ±4 % avec la plage ±8 %. Pour aller plus loin, relevez le doigt et recommencez.
  - Avec Shift, c'est 4 fois plus fin.
  - Un deck en SYNC est découplé sans saut de tempo.
  - Le point lumineux montre la position du tempo : au milieu = BPM d'origine.
- **Tempo** (en haut à gauche) : **BPM du deck choisi**. 0,05 BPM par cran, 0,2 en tournant vite, 0,01 avec Shift. Il y a un cran au BPM d'origine. La plage s'élargit seule au besoin (±6, 10, 16, 25, 50, 100 %), donc on peut balayer tout le tempo. Avec Master Tempo (activé par défaut), le morceau accélère ou ralentit **sans changer de hauteur**. Si le deck est synchronisé sur l'autre, c'est le deck MASTER qui change de tempo, et les deux suivent.
- **Master** : crossfader (Shift = réglage fin) ;
- **Swing** : niveau du Beat FX.

**SYNC + TON** (pad rangée 5, 3e colonne de chaque deck), comme sur Rekordbox, en un appui :
- le deck prend le tempo de l'autre deck et se cale sur ses temps (SYNC) ;
- Master Tempo s'active ;
- la tonalité est transposée pour tomber dans celle de l'autre deck, ou dans sa relative, par le plus court chemin, octaves repliées : de −5 à +6 demi-tons.

Le message affiche le résultat, par exemple « ton 5B → 7B (+2 demi-tons) ». Au-delà de ±4 demi-tons, il prévient que le son sera nettement modifié. Shift + ce pad remet la tonalité d'origine.

**Écart de tonalité :** à côté de la tonalité de chaque deck, l'écran affiche en demi-tons ce qui le sépare de l'autre deck (`=`, `+1`, `−2`…), avec une pastille verte, jaune ou rouge selon la compatibilité.

### Raccourcis : un bouton = une page

| Bouton du Push | Page |
|---|---|
| **Mix** | MIXER (nouvel appui : SORTIES) |
| **Device** | **EQ / FILTRES** (nouvel appui : EQ DECKS ↔ EQ MASTER) |
| **Clip** | **JOG** (les deux disques) |
| **Scale** | FILTRE/TON |
| **Accent** | FX |
| **Master** | MIXER (nouvel appui : SORTIES ; Shift = OP-1) |
| **Repeat** | LOOP (Shift = GRILLE) |
| **Setup** | RÉGLAGES (Shift + Setup = réglages du Push) |
| **Browse** | BIBLIO |
| **Add Device** | **Vue STEMS** du deck (stems ON / OFF, matrice des blocs) ; nouvel appui = retour aux pads DJ |
| **Add Track** | + À SUIVRE (le morceau sous le curseur) |
| **New** | PRÉPARER (Shift = sur l'autre deck) |

**Alimentation du Push.** Le Push 2 redémarre s'il demande trop de courant (LED nombreuses et fortes, hub USB, bloc secteur faible). TornaDAW le ménage :
- les LED ne sont renvoyées au Push que quand elles changent (quelques messages par seconde au lieu de plusieurs centaines) ;
- un **limiteur** estime la lumière demandée par toutes les LED et baisse d'autant la luminosité globale quand elle dépasse un seuil. La page DJ reste presque à pleine luminosité ; la vue STEMS, plus chargée, est un peu atténuée ;
- TornaDAW **détecte un redémarrage du Push** : il lui renvoie sa palette de couleurs et la touch strip, puis baisse le seuil de 25 % (message à l'écran). Le seuil revient à sa valeur normale au prochain lancement de TornaDAW.
- Les instances de test ne se connectent jamais au vrai Push.

Le bouton de la page ouverte est allumé. Le nom des pages EQ et JOG s'affiche en haut à droite de l'écran.

### EQ / FILTRES (bouton Device)

L'EQ de chaque source : **MASTER** (tout ce que la salle entend : decks, DAW, OP-1), **DECK A** et **DECK B**. L'écran montre les trois en tableau : LOW, MID, HIGH, FILTRE, avec ON / OFF et le niveau.

| Page | Encodeurs | Boutons du bas |
|---|---|---|
| **EQ DECKS** | A LOW, A MID, A HIGH, A FILTRE, B LOW, B MID, B HIGH, B FILTRE | ON / OFF de chaque bande et de chaque filtre |
| **EQ MASTER** | LOW, MID, HIGH, FILTRE du master | ON / OFF des bandes et du filtre ; EQ A à zéro, EQ B à zéro, MASTER à zéro ; retour EQ DECKS |

- Plage : **−40 dB (coupé) à +12 dB**, cran à 0 dB.
- **OFF** coupe complètement la bande (comme un isolateur) : vert = ON, rouge = OFF. La valeur réglée est gardée pour le retour à ON.
- **FILTRE** : un seul bouton, à gauche passe-bas, à droite passe-haut. OFF l'ignore sans perdre son réglage.

### JOG : les disques (bouton Clip)

Encodeurs 1-4 = deck A, 5-8 = deck B, dans le même ordre :

| Encodeur | Action |
|---|---|
| **JOG** | Le disque. **Toucher l'encodeur = poser la main dessus.** À l'arrêt : déplace le curseur dans le morceau (on entend le son en VINYL). En lecture : accélère / freine pour caler (nudge). En lecture avec Shift : scratch. |
| **RECHERCHE** | Avance / recule rapidement (Shift = plus lent) |
| **POSITION** | Se placer n'importe où : 1 % du morceau par cran (Shift = 0,1 %) |
| **SAUT** | Saute d'un temps sur la grille (× multiplicateur de saut ; Shift = ×4) |

Boutons du bas : CASQUE, CUE (tenir = écouter depuis le cue), PLAY / PAUSE, VINYL pour chaque deck.

### Boutons

| Bouton | Action |
|---|---|
| Boutons du bas | **A CASQUE** (Shift = CHARGER A), ÉCOUTER (au casque ; nouvel appui = stop), COMPATIBLES, BPM ±, + À SUIVRE (Shift = vider la liste), PRÉPARER (Shift = sur l'autre deck), DOUBLE A>B (Shift = B>A), **B CASQUE** (Shift = CHARGER B) |
| Boutons de scène (droite) | Beat FX ON, effet ◀ ▶, temps − +, cible, COLOR FX, capture de l'entrée OP-1 (4 mesures, Shift = 8) |
| Haut / Bas | Naviguer dans la bibliothèque (Shift = page entière) |
| Gauche / Droite | Charger le morceau sur A / B (Shift = copie instantanée de l'autre deck) |
| Browse | Page bibliothèque, avec une liste de 4 morceaux |
| Page ◀ ▶ | Page d'encodeurs précédente / suivante |
| Play (bouton rond) | Lance le deck à l'arrêt : si un deck joue, lance l'autre (calé s'il est en SYNC). Shift + Play = pause du deck le plus bas. |
| Record | Enregistrer le mix |
| Quantize | Quantize des deux decks |
| Tap Tempo | Recaler le DAW sur le deck MASTER |
| Convert | Démarrer / arrêter l'horloge MIDI (départ sur la mesure suivante) |
| User | Quitter le mode DJ |
| Session | Mode LIVE : rejouer un morceau découpé en stems × sections, chops de la voix, puis page STEMS : le morceau d'un deck avec ses stems ON / OFF (voir *Mode LIVE*) |

### Bouton CASQUE A / B

Le bouton **CASQUE** d'un deck l'envoie dans votre casque **seulement** : il quitte la salle. Un nouvel appui le **renvoie en salle** (sur le master).

- Le bouton est partout :
  - boutons du bas **1** (A) et **8** (B) sur toutes les pages, sauf LOOP ;
  - pad CASQUE (rangée 6) de chaque deck ;
  - bouton CASQUE des voies sur l'ordinateur.
- **Jaune** = au casque. Le bouton du Push **clignote** quand le deck est hors de la salle (CASQUE SEUL).
- Sécurité : si c'est le **seul deck qu'on entend en salle**, il y reste et part aussi au casque (CASQUE+SALLE). La musique ne se coupe jamais par erreur.
- CASQUE, CASQUE SEUL et le retour en salle **ne touchent jamais au volume du deck** : il garde celui qu'on a réglé (PILOTAGE, MIXER, écran), avant comme pendant le CASQUE SEUL. Au retour en salle, l'écran prévient si le volume est à 0 ou si le crossfader est de l'autre côté.
- **PRÉPARER** met le morceau suivant en CASQUE SEUL : écoutez-le, calez-le, lancez-le, puis appuyez sur CASQUE pour le faire entrer en salle.

### Qui entend quoi : page SORTIES

La page **SORTIES** (deuxième appui sur le bouton du haut 5 ou sur Mix / Master ; Shift = page OP-1) montre, pour chaque source (deck A, deck B, DAW / session, OP-1, ÉCOUTE) :
- **SALLE** (vert) : la source part aux enceintes ;
- **CASQUE** (jaune) : la source part au casque ;
- pourquoi, quand elle ne part pas aux enceintes : « à l'arrêt », « volume à 0 », « crossfader de l'autre côté »…

La ligne du haut indique la carte des enceintes et la sortie casque (avec son retard éventuel).

**Boutons du bas :** A CASQUE, DAW CASQUE, DAW SALLE (sortir la session des enceintes), OP-1 CASQUE, OP-1 ON, CASQUE OFF (plus rien en pré-écoute, les decks reviennent en salle), CASQUE = CUE / MASTER, B CASQUE.

**Encodeurs :** mix casque CUE / MASTER, volume casque, volume DAW, DAW au crossfader, volume OP-1, sortie casque, crossfader, **DÉCALAGE CASQUE**.

Sur toutes les pages, chaque deck affiche **EN SALLE** (rouge) quand le public l'entend, **CASQUE** ou **CASQUE SEUL** quand il est au casque et **FX** quand un effet s'y applique.

### Effets : page FX

| Où | Commande |
|---|---|
| Encodeurs | Effet, temps, **NIVEAU FX** (dosage de l'effet, aussi sur la page FILTRE/TON et sur l'encodeur Swing), FX SUR (A, B, A + B, MASTER), type de COLOR FX, COLOR de A, COLOR de B, BPM |
| Boutons du bas | A CASQUE, FX ON/OFF, **FX > A**, **FX > B**, **FX > A+B** (les deux decks, sans le DAW), **FX > MASTER** (tout ce que la salle entend), **FX TENU** (l'effet joue tant que le bouton est maintenu), B CASQUE |

La barre d'état affiche toujours l'effet et sa cible : en gris quand il est prêt, en rouge quand il joue.

### Enceinte Bluetooth + casque sur le Mac

Dans *Réglages → DJ* :
1. Choisissez l'enceinte Bluetooth comme *carte des ENCEINTES* (marquée [Bluetooth]) et la prise casque du Mac comme *carte du CASQUE*.
2. Cliquez sur *Configurer enceintes + casque*.

Les deux cartes choisies (enceintes **et** casque) sont retenues : en mode automatique, elles sont remises en place à chaque branchement. Le casque peut être sur n'importe quelle carte, par exemple l'enceinte Bluetooth pour la salle et la sortie casque de la Scarlett pour vous.

Le Bluetooth ajoute 150 à 250 ms de retard. TornaDAW retarde donc le casque d'autant, pour que la pré-écoute reste calée sur ce que la salle entend. Ajustez ce retard à l'oreille avec **DÉCALAGE CASQUE** (page SORTIES, encodeur 8 ; Shift = plus fin).

L'horloge de la carte agrégée est celle du Mac ; l'enceinte Bluetooth est corrigée en dérive.

**Carte son bloquée** : si l'entrée est réglée sur une autre carte que la sortie (par exemple sortie AirPods, entrée micro du MacBook), macOS doit combiner les deux. Ce mélange peut ne jamais démarrer : plus rien ne joue et les formes d'onde restent figées. TornaDAW retire alors l'entrée, sauf si elle sert vraiment et qu'aucune des deux cartes n'est en Bluetooth. Et si la carte ne fournit plus aucun son pendant 4 secondes, il la relance et l'indique en bas de l'écran.

**Écouteurs Bluetooth (AirPods…)** : TornaDAW n'ouvre jamais leur micro. S'il le faisait, macOS les passerait en mode « téléphone », en 16 à 24 kHz, et le son deviendrait étouffé. Si la carte prévue est débranchée et que macOS retombe sur les AirPods, TornaDAW coupe l'entrée et l'indique en bas de l'écran.

### Boucles (loops)

Chaque deck a ses propres commandes : on peut boucler A et B en même temps.

| Où | Commande |
|---|---|
| Pads, rangée 4 | **LOOP IN** pose le début, **LOOP OUT** pose la fin et lance la boucle. **RELOOP/EXIT** sort de la boucle ou y revient. **BOUCLE 4** fait une boucle de 4 temps. Avec Shift : ½, ×2, CAPTURE (la boucle devient un sample), **LOOP SYNC**. |
| Réglage aux flèches | Boucle en cours : **LOOP IN** (ou **LOOP OUT**) passe en réglage du début (ou de la fin), le pad clignote en blanc. |
| Page **LOOP** (bouton du haut 6) | Par deck (B en miroir) : LONGUEUR (×2 / ÷2, crée une boucle si besoin), DÉPLACER, IN et OUT (par temps, Shift = par ¼ de temps), même ordre pour A et B. Boutons du bas : RELOOP, LOOP SYNC, LOOP IN, LOOP OUT de chaque deck, sous leurs encodeurs. |

**Toujours sur la grille, même QUANTIZE coupé :** LOOP IN, LOOP OUT, les boucles automatiques (BOUCLE 4, pads LOOP), le réglage des points et le déplacement de la boucle se calent tous sur les temps du morceau. Un LOOP OUT trop proche du IN fait une boucle d'un temps. Une boucle hors grille est recalée au premier réglage.

Flèches pendant le réglage :
- **◀ ▶** : déplace le point d'un temps ;
- **▲ ▼** : double ou divise par deux la longueur ;
- **Shift + ◀ ▶** : déplace toute la boucle ;
- si les deux decks sont en réglage, les flèches agissent sur les deux.

Le réglage se termine en appuyant de nouveau sur le pad, avec RELOOP, ou après 15 s sans réglage.

**LOOP SYNC** donne au deck une boucle de la même longueur que celle de l'autre deck (ou d'une mesure si l'autre ne boucle pas), calée sur sa phase. Les deux boucles tournent ensemble. LOOP SYNC active aussi la SYNC du deck : sans elle, la boucle dériverait.

La page **GRILLE** s'ouvre avec Shift + bouton LOOP.

### Préparer la suite

- **+ À SUIVRE** ajoute le morceau sous le curseur à la liste des prochains morceaux.
  - Son numéro (#1, #2…) s'affiche dans la bibliothèque.
  - La barre d'état montre le **SUIVANT** : sa tonalité et une pastille de compatibilité avec le set (vert = compatible, jaune = acceptable, rouge = dissonant).
- **ÉCOUTER** fait entendre le morceau au casque, sans toucher aux decks. L'encodeur **ÉCOUTE** (page BIBLIO) avance ou recule dans le morceau.
- **PRÉPARER** charge le suivant sur le deck libre, déjà prêt :
  - au casque seulement (CASQUE SEUL), sans toucher au volume du deck ;
  - SYNC sur le deck MASTER ;
  - calé sur son point de CUE.

  L'écran indique si les tonalités vont ensemble ; sinon, utilisez KEY SYNC.
- **Écouter les cues à l'avance :** deck à l'arrêt et au casque, maintenez un hot cue (ou CUE). Le morceau joue depuis ce cue tant que le pad est maintenu, puis y revient. Tous les cues sont visibles sur la vue d'ensemble du morceau :
  - hot cues dans leur couleur ;
  - memory cues en rouge ;
  - point de CUE en orange.

### Une transition type

1. **Browse**, puis Haut / Bas jusqu'au morceau. **COMPATIBLES** ne garde que les tonalités compatibles avec le deck MASTER ; appuyez encore pour ajouter ceux qu'un petit changement de tonalité accorde (*H + 1 ton*, *H + 2 tons*).
2. **PRÉPARER**, ou chargez-le avec **Droite** sur le deck B et appuyez sur **B CASQUE** : il n'est plus que dans votre casque.
3. **SYNC** cale le tempo et la phase sur le deck MASTER. Vous pouvez aussi caler à l'oreille avec le JOG de la page PILOTAGE (nudge).
4. Lancez B avec **PLAY**, avec **CUE** tenu ou sur un hot cue. En SYNC, B ne joue jamais ce qui précède son cue, et son cue tombe pile sur un temps de A (n'importe quel temps de la mesure) :
   - **appui un peu avant le temps** (même de loin) : B attend en silence et part pile de son cue sur ce temps ;
   - **appui juste après le temps** (jusqu'à un quart de temps) : B entre dans ce temps ;
   - plus tard encore : B attend le temps suivant.

   Pour poser le 1er temps de B sur le 1er temps de A, appuyez pendant le temps 4 de A, ou pile sur le 1. QUANTIZE ne joue pas sur le lancement : il cale seulement les points posés (CUE, hot cues, memory cues) sur le temps le plus proche de la grille. Chaque lancement en SYNC est noté dans `~/Library/Logs/TornaDAW/sync.log` (position de A, attente, temps où tombe le cue).
5. Page **MIXER** (bouton du haut 5) : baissez le LOW de B, appuyez sur **B CASQUE** pour le faire entrer en salle, faites glisser le crossfader, puis échangez les basses (LOW de A en bas, LOW de B au centre).
6. En option : un Beat FX (ECHO sur A) avec les boutons de scène, et un filtre sur la page FILTRE/TON.
7. Quand A s'arrête, B devient automatiquement le deck MASTER.

## OP-1 (facultatif)

Branchez l'OP-1 en USB et passez-le en mode **CTRL** (touche COM). TornaDAW le reconnaît automatiquement.

| Commande OP-1 | Action | Avec Shift |
|---|---|---|
| Encodeur bleu | Filtre du deck A | LOW de A |
| Encodeur vert | Filtre du deck B | LOW de B |
| Encodeur blanc | Crossfader | Niveau du Beat FX |
| Encodeur orange | Volume de l'entrée OP-1 | Type de Beat FX |
| T1 / T4 | PLAY du deck A / du deck B | |
| T2 / T3 | SYNC du deck A / du deck B | |
| ◀ / ▶ | Beat FX ON / cible du Beat FX | |
| REC | Capture des 4 dernières mesures de l'OP-1 dans un sample, calée sur la grille | |
| PLAY / STOP | Démarre (à la mesure suivante) / arrête l'horloge MIDI | |
| Clavier | Joue le canal sélectionné du Channel Rack | |

**Horloge MIDI :** TornaDAW envoie le tempo du set à l'OP-1 (ainsi qu'à l'OP-Z et l'OP-XY), à 24 impulsions par noire. Les séquenceurs de l'OP-1 suivent donc le mix, même quand le tempo change. Pour ajouter une autre sortie MIDI, passez par *Réglages → DJ → Sorties de l'horloge MIDI*.

**Son de l'OP-1 :**
- **OP-1 Field** : c'est une carte son USB. TornaDAW route automatiquement son audio dans la voie AUX du mix.
- **OP-1 original** : reliez sa sortie jack à une entrée de votre carte son, puis choisissez la paire d'entrées dans *Réglages → DJ*.

La voie AUX passe par le crossfader et les Beat FX, et peut être pré-écoutée au casque. Si les captures sont décalées, compensez avec *Latence de capture*.

Les numéros de CC utilisés sont ceux du mode CTRL de l'OP-1. Ils n'ont pas encore été vérifiés sur l'appareil.

## Pioneer DDJ-400 (facultatif)

| Commande | Action |
|---|---|
| PLAY/PAUSE, CUE | Lecture, CUE façon Pioneer (pause : pose le cue ; maintenu : pré-écoute) |
| BEAT SYNC | Synchronisation ; appui long = le DAW suit ce deck ; Shift = plage de tempo (±6/10/16/25 %) |
| Jog | Dessus = scratch (mode vinyl), côté = pitch bend, Shift = recherche rapide |
| TEMPO | Vitesse du deck (sens inversable dans les réglages) |
| LOOP IN / OUT / RELOOP-EXIT | Boucles manuelles |
| CUE/LOOP CALL ◀ ▶ | Va au memory cue précédent / suivant ; boucle active : ÷2 / ×2 |
| Shift + CALL ▶ / ◀ | MEMORY (ajoute un memory cue) / DELETE |
| Shift + CUE casque | Quantize |
| Pads HOT CUE | Pose / rappelle A à H (Shift = effacer) |
| Pads BEAT JUMP | Sauts de temps |
| Pads BEAT LOOP | Boucles de 1/4 à 16 temps |
| Pads SAMPLER | Jouent les 16 premiers canaux du Channel Rack (Shift = sélectionner le canal) |
| TRIM, EQ, CFX, faders, crossfader | Mixer DJ |
| Casque | Niveau et mix casque CUE / MASTER |
| BEAT FX | Echo, Reverb, Roll, Trans, Flanger, Filter ; temps, canal, niveau, ON |
| BROWSE | Tourner = naviguer, appuyer = pré-écoute, Shift = changer de dossier source |
| LOAD | Charge le morceau sélectionné sur le deck |

## Ableton Push 2

Le Push 2 fonctionne sans Ableton Live. TornaDAW pilote son écran couleur par USB, ses pads RGB et tous ses boutons. L'écran du Push est aussi recopié dans la vue Session.

### Modes des pads

| Bouton | Mode |
|---|---|
| **Session** | Grille de clips 8×8. Boutons de droite = scènes. Stop Clip + pad = stop. Pad vide + Record = enregistre un nouveau clip. Voir *Session live par-dessus un set DJ*. |
| **Note** (canal batterie) | 32 pas + 16 pads de canaux + sélecteur de mesure. Layout = 64 pads de canaux. |
| **Note** (canal mélodique) | Clavier en quartes, dans la gamme ou chromatique (Scale). Layout = séquenceur de 32 pas + clavier. |
| **User** | Mode DJ complet (voir *Set DJ sur le Push 2*). |

### Écrans

| Écran | Contenu |
|---|---|
| Device | Paramètres de l'instrument et des effets. Boutons du haut = banques, du bas = chaîne. |
| Mix | Volumes, pans, inserts |
| Clip | Longueur, transposition, vélocité, pattern, swing |
| Browse | Instruments, effets, samples, batterie, morceaux DJ, projets |
| Scale | Tonalité et gamme |
| Setup | Luminosité des LED et de l'écran, courbe de vélocité, quantification du lancement, métronome, plage de tempo DJ, sortie casque, affectation du DAW au crossfader |

### Boutons

Les boutons suivants se comportent comme dans Live :
- transport et édition : Play, Record, Undo, Delete, Duplicate, Quantize, Double Loop, New ;
- tempo : Metronome, Tap Tempo ;
- enregistrement : Fixed Length, Capture MIDI, Repeat (note repeat), Accent ;
- navigation : Octave, Page, Shift.

Automate bascule entre PAT et SONG.

### Encodeurs et touch strip

- Encodeur Tempo : BPM.
- Encodeur Swing : swing.
- Encodeur Master : volume master.
- Touch strip : pitch bend, ou en mode DJ tempo du deck touché en dernier (Mute = A, Solo = B).

## Push 2 : éditeur visuel (onglet Push 2)

L'onglet **Push 2** dessine le Push vu de dessus. Chaque commande affiche ce qu'elle fait ; celles que vous avez modifiées sont en turquoise.

**Choisir une commande :**
- Cliquez dessus à l'écran.
- Ou cochez **Suivre le Push** puis touchez-la sur le Push : elle est sélectionnée et la page DJ affichée suit celle du Push.

**Le sélecteur de page** (en haut à droite) montre les noms des 8 encodeurs pour chaque page DJ (PILOTAGE, MIXER, EQ DECKS, SAMPLES, FX…).

**Ce qu'on peut changer :**

| Commande | Choix |
|---|---|
| Bouton | Ouvrir une page DJ, lancer la boucle 1–8 ou le one-shot 1–16 du sampler, APRES A / B, PLAY / CUE / SYNC / MASTER / charger un deck, faire la fonction d'un autre bouton, ou rien |
| Encodeur | N'importe quel paramètre de n'importe quelle page, pour la page affichée |
| Rangée de pads | La fonction de la rangée (transport, hot cues, boucles, sampler…) |

- Shift, User, Note et Session ne se changent pas : ils servent à changer de mode.
- **Retablir cette commande** remet la commande sélectionnée par défaut. **Tout retablir** remet tout le Push par défaut, après confirmation.
- Les changements sont enregistrés aussitôt dans les réglages et s'appliquent en mode DJ du Push.

## Session live par-dessus un set DJ

La session se cale sur le deck MASTER : même tempo et mêmes mesures. Les clips se superposent donc à la musique qui passe (kick, percussions, boucles, voix).
- Lancer un clip ne joue **que ce clip**, pas tout le pattern.
- Le bouton Play du DAW joue à nouveau le pattern ou la playlist.

**Modes de lancement**, par canal. Shift + pad sur le Push, Shift + clic, ou le menu du clip ; le badge B / M s'affiche dans l'en-tête du canal.

| Mode | Appui | Nouvel appui / relâchement |
|---|---|---|
| **BASCULE** (B) | Lance à la mesure suivante (le pad clignote en attendant) | Nouvel appui : arrêt à la mesure (le pad clignote) |
| **MAINTIEN** (M) | Joue dès la double-croche suivante | Relâchement : arrêt immédiat |

**Ajouter ses sons :**
- Glissez un fichier sur une case de la vue Session.
- Ou, sur le Push : Browse → Samples / Bibliothèque → **-> SESSION**.

Chaque son est analysé (BPM, nombre de temps, tonalité) :
- **Une boucle** est étirée sur le tempo du set (*Boucle synchro*) et transposée dans la tonalité du set (*Suivre tonalité*). Elle suit les changements de BPM et de KEY SHIFT.
- **Un one-shot de batterie** (kick, snare, hat…) reçoit un rythme de départ.

**Écouter un clip avant de l'envoyer :**
- Shift + bouton du bas du canal (Push, mode Session), ou *CASQUE* dans le menu du clip.
- Le canal ne part plus qu'au casque : le bouton clignote en orange et le badge **C** s'affiche.
- Recommencez pour le renvoyer aux enceintes.

**Jouer en direct (mode Note) :**
- **Gamme AUTO** (Scale, bouton 5) suit la tonalité du deck MASTER, KEY SHIFT compris. Le clavier est toujours dans la bonne gamme.
- Sur un canal Sampler, **Layout** passe aux 16 slices du sample.
- Shift + Layout choisit entre *one shot* (le son va jusqu'au bout) et *maintien* (il s'arrête au relâchement).

**Stop** coupe toutes les notes, y compris celles tenues sur le Push.

## Mode LIVE : rejouer un morceau découpé (stems × sections)

Le mode LIVE sert à jouer un morceau en direct, comme Fred again.. ou Madeon : chaque pad du Push lance une partie du morceau (drums, basse, voix ou synthés) dans une section (intro, couplet, montée, drop…). Il se joue **dans le mode DJ**, par-dessus le set : même tempo, mêmes mesures que le deck MASTER, et dans sa tonalité.

### Installer le séparateur de stems (une seule fois)

La séparation utilise **BS-RoFormer** (modèle « BS-Roformer-SW », via `audio-separator`) : gratuit, en local, environ 1 min 30 par morceau sur un Mac Apple Silicon. C'est un modèle de la génération actuelle, en tête des classements de séparation : très peu de « fuites » d'un stem à l'autre (plus de charleston dans la voix, plus de voix dans les synthés). Le modèle (700 Mo) est téléchargé au premier usage dans `~/Library/TornaDAW/Models/`.

```
brew install uv
uv tool install --python 3.12 "audio-separator[cpu]" --with audioread --with imageio-ffmpeg
```

S'il n'est pas installé, TornaDAW se rabat sur demucs (`uv tool install demucs --python 3.12 --with numpy`), plus rapide (~10 s) mais nettement moins propre.

### Préparer un morceau (onglet Préparation, F4)

Sélectionnez un morceau ; le cadre **LIVE** de la fiche (à droite) propose :
- **Préparer LIVE** : tout est automatique, en tâche de fond (~1 min 30) :
  - séparation en 4 stems : DRUMS, BASSE, VOIX, SYNTHES (guitare et piano rejoignent les SYNTHES) ;
  - découpage en sections de 8 mesures, calées sur la grille du morceau ; les passages qui se répètent (refrain 1 et 2) ne font qu'une section, 8 au plus ;
  - pour chaque stem et chaque section, le passage où le stem sonne le mieux ;
  - tonalité et gamme mesurées **sans la batterie**, accords mesure par mesure ;
  - les chops de la voix pour le mode VOIX : 32 phrases et 32 mots (voir plus bas).
- **Charger en LIVE** : charge le kit (le prépare d'abord si besoin).
- **Synthé…** : l'instrument de surcouche, synthé TornaDAW ou VST / AU instrument. Le choix est gardé avec le kit.
- **Refaire…** : refaire l'analyse seule, ou tout refaire. Un kit préparé avec l'ancien moteur (demucs) l'indique : *Tout refaire* le sépare en haute qualité.

La grille 4 × 8 montre la mesure de départ de chaque case (le trait = la longueur de la boucle). Un clic sur une case permet de la retoucher : début ± 1 / 4 / 8 mesures, longueur 1 à 16 mesures, caler sur un autre stem, vider. Un clic sur un nom de section la renomme. Tout est enregistré tout de suite.

Les kits sont rangés dans `~/Library/TornaDAW/Live/`.

### Jouer sur le Push

En mode DJ, **Session** fait le tour : **DJ → LIVE** (sections des stems) **→ VOIX** (chops de la voix) **→ STEMS** (le morceau d'un deck, stems ON / OFF) **→ DJ**. Shift + Session revient directement au DJ. **New** charge en LIVE le morceau sous le curseur de la bibliothèque (Shift + New : le morceau du deck MASTER).

| Pads | Rôle |
|---|---|
| Rangées 1 à 4 | Une rangée par stem (DRUMS, BASSE, VOIX, SYNTHES), une colonne par section. Un pad lance la section **à la mesure suivante**, calée sur le deck MASTER (il clignote en attendant). Le même pad l'arrête à la mesure. Shift + pad = tout de suite. |
| Rangées 5 à 8 | Selon **Layout** : **CLAVIER** (synthé de surcouche, uniquement les notes de la gamme du morceau ; la fondamentale est colorée, les notes de l'accord en cours en blanc), **MOTS** (les 32 mots de la voix, comme sur la page VOIX), **CHOP AU CLAVIER** (le dernier chop joué, transposé dans la gamme : en bas à gauche, sa hauteur d'origine), **ACCORDS** (degrés I à VII : triades, 7e, octave, basse + quinte). **Octave** ± change la hauteur. |

| Bouton | Action |
|---|---|
| Boutons du bas (page LIVE) | Lancer toute une section (tous les stems de la colonne) |
| Scènes 1 à 4 | Arrêter un stem à la mesure (Shift = tout de suite) |
| Scène 5 | Tout arrêter à la mesure (Shift = tout de suite) |
| Scène 6 | LIVE au casque seul (pré-écoute) ; Shift = casque + salle |
| Scène 7 | Beat FX ON / OFF |
| Scène 8 | Suivi de tonalité ON / OFF |

**Encodeurs (page LIVE) :** volumes DRUMS, BASSE, VOIX, SYNTHES, volume LIVE, filtre LIVE, volume du synthé, choix du synthé.

### Page VOIX : jouer la voix en chops

À la préparation, la voix séparée est découpée en **phrases** (de 1 temps à 2 mesures, coupées dans les silences) et en **mots / syllabes** (de l'attaque au creux avant le mot suivant, 1 temps au plus). Les doublons (un refrain qui revient) sont écartés : on garde 32 phrases et 32 mots, de préférence ceux qui partent et finissent nettement, rangés dans l'ordre du morceau.

| Pads | Rôle |
|---|---|
| Rangées 1 à 4 | 32 phrases (jaune ; une section sur deux plus sombre) |
| Rangées 5 à 8 | 32 mots (orange) |

- Un chop part **sur la grille** (1/16 par défaut) : même tapé un peu tôt ou tard, il tombe en rythme. Shift + pad = tout de suite.
- **Une seule voix**, comme un chanteur : un nouveau chop coupe le précédent, en fondu.
- Les chops suivent le tempo du set (sans changer de hauteur) et sa tonalité, comme les stems.
- Le dernier chop joué devient celui du **CHOP AU CLAVIER** (page LIVE, Layout) : on le rejoue à n'importe quelle hauteur de la gamme.

| Bouton (page VOIX) | Action |
|---|---|
| Scène 1 | Grille : 1/16, 1/8, 1 temps, LIBRE |
| Scène 2 | **TENU** (le chop s'arrête quand on lâche le pad) / **ENTIER** (il va jusqu'au bout) |
| Scène 3 | Arrêter le chop en cours |
| Scènes 4 à 8 | Comme la page LIVE |

### Page STEMS : le morceau entier, stems ON / OFF

Un morceau préparé en LIVE et chargé sur le deck A ou B arrive avec ses 4 stems : la barre d'état affiche *STEMS prêts sur le deck A*. Le morceau joue normalement, du début à la fin, avec tout le DJ habituel : cues, boucles, SYNC, jog, Master Tempo, et recalage depuis la vue DJ. On coupe et on remet chaque stem en direct.

- **Tous les stems ON = le morceau d'origine, à l'identique.** Couper un stem le retire du morceau, avec un fondu de 12 ms, sans clic.
- Ça marche aussi en Master Tempo, en KEY SHIFT, dans une boucle et en SYNC.
- Un morceau pas encore préparé joue normalement, sans stems. **New** (page STEMS) le prépare : environ 1 min 30, et les stems arrivent pendant qu'il joue.

| Pads (page STEMS) | Rôle |
|---|---|
| Rangées 1 à 4 | **Matrice qui suit la musique** : une rangée par stem (DRUMS, BASSE, VOIX, SYNTHES), une colonne par bloc du morceau (~8 mesures, découpé à la préparation). La colonne claire est le bloc qui joue, et la page de 8 blocs avance toute seule. Pad éteint = le stem ne joue pas dans ce bloc ; rouge = stem coupé. **Appui = aller à ce bloc** ; en lecture, le saut est de mesures entières, donc le mix reste calé. Shift + pad = couper / remettre ce stem. |
| Rangée 5 | Pads 1 à 4 : **DRUMS, BASSE, VOIX, SYNTHES ON / OFF**. Pads 5 à 8 : **SOLO** de ce stem (nouvel appui = tous). |
| Rangée 6 | Hot cues 1 à 8 (Shift = effacer) |
| Rangée 7 | LOOP IN, LOOP OUT, RELOOP, AUTO 4 temps, sauts de −8, −1, +1, +8 mesures |
| Rangée 8 | CUE (tenu = pré-écoute), PLAY, SYNC (Shift = tempo 0), CASQUE, DÉBUT, MASTER, QUANTIZE, SLIP |

| Bouton (page STEMS) | Action |
|---|---|
| Scènes 1 à 4 | Couper un stem **tant que le bouton est tenu** |
| Scène 5 | Tous les stems |
| Scènes 6 / 7 | Page STEMS sur le deck A / B (au départ : le deck MASTER s'il a ses stems) |
| Scène 8 | Beat FX ON / OFF |
| Boutons du bas | Le bloc de la colonne (nom de sa section) : y aller |
| New | Préparer les stems du morceau du deck |

**Encodeurs (page STEMS) :** niveau de DRUMS, BASSE, VOIX, SYNTHES (100 % = d'origine), volume du deck, filtre du deck, SAUT (1 mesure par cran, Shift = 1 temps), JOG (en lecture : recaler à l'oreille ; à l'arrêt : déplacer le curseur).

**À l'écran :**
- l'écran du Push montre les 8 blocs de la page, alignés sur les pads et les boutons du bas, avec le niveau de chaque stem mesure par mesure, la tête de lecture et la frise du morceau entier ;
- l'onglet **Push 2** recopie la page : bouton *Page STEMS* en haut à gauche ;
- dans la vue **DJ**, chaque deck a une rangée **DRUMS, BASSE, VOIX, SYNTHES, TOUS**, avec le même état que le Push (clic droit = SOLO).

Les kits préparés avant cette version n'ont pas le découpage en blocs : la page utilise alors des blocs de 8 mesures depuis le premier temps. *Refaire… → Refaire l'analyse* (onglet Préparation) donne les vrais blocs, en quelques secondes.

**Voir la matrice :** l'onglet **Push 2** passe tout seul en vue LIVE quand le Push est en mode LIVE (ou avec le bouton *Passer en LIVE* en haut à gauche). Chaque pad, bouton et encodeur y montre ce qu'il fait, en direct : sections en cours (couleur vive), en attente (pulse), notes du clavier (tonique en couleur, accord en cours en blanc), chops ou accords, écran du Push. Un clic joue comme sur le Push, la molette tourne les encodeurs ; à droite, l'aide de la commande choisie.

**Tonalité :** les stems et les chops suivent la tonalité du deck MASTER (KEY SHIFT compris), sans changer de tempo. Le clavier et les accords du Push restent dans la gamme entendue. Si aucun deck ne joue, le kit LIVE donne la tonalité du set.

Le LIVE a sa propre tranche dans le mixage DJ : crossfader, pré-écoute, Beat FX (cible MASTER) et limiteur.

## Développement

Deux variables d'environnement lancent un auto-test, puis l'application se ferme :

- `TORNA_SNAPSHOT_DIR=<dossier>` exporte :
  - une capture PNG de chaque vue ;
  - l'écran du Push en mode DJ ;
  - un WAV du morceau.
- `TORNA_DJ_TEST=<dossier>` teste le moteur DJ hors ligne. Il passe en revue les effets, la transition, la synchronisation, le slip, l'auto-gain et le limiteur, puis écrit `dj_test.wav` et affiche, pour chaque étape, le pic du signal et la charge CPU.
- `TORNA_CLICK_TEST=<dossier>` vérifie l'absence de clic : une sinusoïde pure passe par PLAY, PAUSE, sauts, boucles, EQ, faders, filtre, Master Tempo et KEY. Il écrit `click_test.wav` et affiche, pour chaque manipulation, le plus grand saut entre deux échantillons.
- `TORNA_PREP_TEST=<morceau>` ouvre le lecteur de l'onglet Préparation, muet, sur la vraie carte son. Il clique sur PLAY et glisse sur la forme d'onde avec de vrais événements souris, puis affiche la position, l'état de lecture et le nombre de blocs audio reçus.
- `TORNA_SPLICE_TEST=1` liste les sons trouvés dans la bibliothèque Splice (type, catégorie, BPM, tonalité, pack).
- `TORNA_SAMPLER_TEST=<morceau>` vérifie la lecture des noms de fichiers (BPM, tonalité, boucle / one-shot, dont les noms KSHMR), l'arborescence (KSHMR Vol. 4 à la racine, ouverture des dossiers, retour), qu'une boucle KSHMR posée est étirée au tempo sans transposition, et l'écoute étirée au BPM du MASTER. Il met ensuite le morceau en MASTER sur le deck A (muet), lance une boucle et un pattern du DAW depuis l'onglet SAMPLER & BOUCLES, et vérifie qu'elles jouent au tempo du deck.
- `TORNA_PUSHMAP_TEST=<morceau>` change quelques commandes du Push (un bouton, une rangée de pads, un encodeur), envoie de faux messages MIDI et vérifie que l'action choisie a lieu. Il exporte aussi une capture de l'éditeur.
- `TORNA_LEDTRAFFIC_TEST=<morceau A avec stems>` (avec `TORNA_TEST_TRACK_B`) compte les messages de LED envoyés au Push par seconde sur la page DJ et dans la vue STEMS (ADD DEVICE), sans rien envoyer au vrai Push. Il vérifie aussi la page PILOTAGE (FILTRE passe-bas / passe-haut, crans, JOG bloqué au début et à la fin), MIX → MIXER → SORTIES et la page BIBLIO. `TORNA_SNAPSHOT_DIR` : captures de l'écran du Push.
- `TORNA_GLIDE_TEST=<morceau A>` (avec `TORNA_TEST_TRACK_B`) fait glisser la barre **A → B** et vérifie que le deck A arrive exactement au BPM du deck B, puis revient à son BPM d'origine. Il vérifie aussi SYNC coupé sans saut, le deck touché en dernier (clic souris, encodeur) et la touch strip en tempo.
- `TORNA_PLUGINSCAN_TEST=VST3` (ou `AudioUnit`) scanne tous les plugins installés hors processus, sans toucher aux réglages, puis affiche le nombre trouvé et les fichiers sans plugin utilisable.

Pour ces deux tests, `TORNA_TEST_TRACK_A` et `TORNA_TEST_TRACK_B` chargent des morceaux sur les decks.

- `TORNA_LIVEKIT_TEST=<morceau>` prépare un kit LIVE (stems RoFormer, sinon demucs, + analyse), affiche la grille, la tonalité, les accords et les chops de la voix, puis teste hors ligne le lancement à la mesure, le calage, l'étirement, l'arrêt, les chops (départ sur la double-croche, TENU, une seule voix, transposition) et l'absence de clic. Avec `TORNA_SNAPSHOT_DIR`, il écrit aussi `voix_phrases.wav` et `voix_mots.wav` (tous les chops à la suite, pour les écouter). `TORNA_LIVEKIT_REUSE=1` garde les stems déjà séparés, `TORNA_LIVE_DIR=<dossier>` range les kits ailleurs, `TORNA_LIVEKIT_DEBUG=1` détaille les blocs de 8 mesures. Avec `TORNA_SNAPSHOT_DIR`, il écrit `live_test.wav`. Il teste aussi les stems sur un deck :
  - tous ON = l'original bit pour bit ;
  - DRUMS OFF = original − stem de batterie ;
  - coupure en lecture sans clic ;
  - Master Tempo et boucle ;
  - stems refusés si le deck a changé de morceau.
- `TORNA_LIVEKIT_BATCH=<dossier>` prépare en lot, sans interface, le kit LIVE de chaque morceau du dossier (sous-dossiers compris). Les kits vont dans `~/Library/TornaDAW/Live` et servent à tous les projets.
  - On peut l'interrompre et le relancer : les morceaux déjà prêts sont sautés.
  - La grille (BPM, premier temps) vient de la collection, sinon d'une analyse.
  - `TORNA_LIVEKIT_BATCH_REDO=1` refait aussi les kits faits avec demucs.
  - Exemple, en tâche de fond : `TORNA_LIVEKIT_BATCH=~/Music/JEANNOT nohup …/TornaDAW > ~/Library/TornaDAW/Live/preparation_JEANNOT.log 2>&1 &`
- `TORNA_LIVEPANEL_TEST=<morceau déjà préparé>` affiche la fiche LIVE de l'onglet Préparation, charge le kit, passe le Push en mode LIVE, lance une section, passe en page VOIX et joue un chop, puis charge le morceau sur le deck A et teste la page STEMS : PLAY, OFF, SOLO, tous, saut de bloc. Avec `TORNA_SNAPSHOT_DIR`, il exporte les captures de la fiche et de l'écran du Push.
- `TORNA_LIVE_TEST=1` teste le deck LIVE hors ligne : lecture derrière un enregistrement qui grandit, attente à la tête d'enregistrement, BPM détecté après 10 s. Avec `TORNA_LIVE_CAPTURE=<application>` (ex. `afplay`, `Spotify`), il fait aussi une vraie capture de 4 s de cette application.

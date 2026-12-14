# PushDJ

**Un DAW pour macOS fait pour l'Ableton Push 2, sans Ableton Live.**

Branchez un Push 2 : PushDJ pilote son écran couleur, ses pads RGB, ses encodeurs et tous ses boutons. Depuis le Push, vous pouvez composer, lancer des clips, mixer comme un DJ sur deux decks et remixer un morceau découpé en stems, sans toucher à l'ordinateur.

> **In English:** PushDJ is a standalone macOS DAW built around the Ableton Push 2, with no Ableton Live needed. It drives the Push's color display, RGB pads and every control, so you can sequence, launch clips, DJ on two decks and remix stems from the Push alone. The UI and docs are in French.

## Ce que fait le Push 2 avec PushDJ

| Mode du Push | Bouton | Ce que vous faites |
|---|---|---|
| **Session** | Session | Lancer des clips (grille 8×8, scènes), enregistrer de nouveaux clips. Les clips se calent sur le tempo et les mesures du morceau qui passe. |
| **Note** | Note | Programmer la batterie en pas à pas, jouer un instrument dans la gamme, avec note repeat, accent et capture MIDI. |
| **DJ** | User | Contrôleur DJ complet à deux decks : hot cues, boucles, beat jump, SYNC, EQ, filtres, Beat FX, pré-écoute au casque, bibliothèque. Les formes d'onde s'affichent sur l'écran du Push. |
| **LIVE** | Session (en mode DJ) | Rejouer un morceau découpé en 4 stems (batterie, basse, voix, synthés) × 8 sections, chopper la voix, couper / remettre chaque stem en direct. |

Les commandes du mode DJ se réaffectent dans un **éditeur visuel** : le Push vu de dessus, où l'on clique une commande pour choisir son rôle.

Le Push 2 n'est pas obligatoire : tout se fait aussi à la souris et au clavier.

## Ce qu'il y a aussi dans le logiciel

- **Studio façon FL Studio** : Channel Rack, Piano Roll, Playlist, Mixer à 32 inserts, plugins VST3 / AU (scannés à part : un plugin qui plante ne fait pas tomber l'application), sampler, synthé et effets intégrés.
- **DJ façon Rekordbox** : analyse BPM / grille / tonalité (Camelot) / loudness, formes d'onde 3 bandes, Master Tempo, KEY SYNC, préparation des sets, reprise des cues et grilles d'une bibliothèque Rekordbox.
- **Stems** : séparation en local avec BS-RoFormer (ou demucs), puis analyse des sections, de la tonalité, des accords et des mots de la voix.
- **Autres appareils (facultatifs)** : Teenage Engineering OP-1 (commandes, son en direct, horloge MIDI) et Pioneer DDJ-400.

## Démarrage rapide

**Il vous faut :**
- un Mac (macOS 12 ou plus récent ; 14.2 pour capturer le son d'une autre application) ;
- les outils en ligne de commande Xcode, CMake 3.22 ou plus récent ;
- `brew install libusb` (pour l'écran du Push 2) ;
- un Ableton Push 2 (conseillé).

**Compiler et installer :**

```sh
git clone https://github.com/SachaCutillas/PushDJ.git && cd PushDJ
git clone --depth 1 --branch 8.0.10 https://github.com/juce-framework/JUCE.git external/JUCE
cmake -S . -B build
make -C build -j10 PushDJ
./install-app.sh          # installe ou met à jour /Applications/PushDJ.app
open /Applications/PushDJ.app
```

**Avant de lancer PushDJ, fermez Ableton Live** : il bloque l'accès au Push 2. Ensuite, branchez le Push : PushDJ le reconnaît tout seul. Appuyez sur **User** pour passer en mode DJ, puis maintenez **Shift** une demi-seconde pour afficher l'aide de toutes les commandes sur l'écran du Push.

**Outils facultatifs :**
- séparation en stems (mode LIVE) : `brew install uv` puis `uv tool install --python 3.12 "audio-separator[cpu]" --with audioread --with imageio-ffmpeg` ;
- morceaux à la demande depuis YouTube / SoundCloud : `brew install yt-dlp ffmpeg`.

## Documentation

- [Mode d'emploi](docs/MANUEL.md) : chaque vue, chaque mode du Push 2 et chaque commande, en détail.
- [Autotests de développement](docs/DEVELOPPEMENT.md) : tests hors ligne du moteur DJ, de la session, du mode LIVE et du Push, lancés par variables d'environnement.

## Structure du code

C++20 avec [JUCE 8](https://juce.com).

| Dossier | Contenu |
|---|---|
| [`src/Controllers`](src/Controllers) | Push 2 (modes studio, DJ et LIVE, écran USB, correspondance des commandes), DDJ-400 |
| [`src/Engine`](src/Engine) | Moteur audio, séquenceur, mixer, instruments et effets intégrés, cartes son macOS |
| [`src/DJ`](src/DJ) | Decks, DSP sans clic, analyse, bibliothèque, import Rekordbox, capture et streaming |
| [`src/Live`](src/Live) | Kits de stems × sections et leur moteur de lecture |
| [`src/Core`](src/Core) | Projet, état de l'application, scan des plugins |
| [`src/UI`](src/UI) | Toutes les vues de l'interface |
| [`src/Test`](src/Test) | Autotests et outils sans interface |

## État du projet

PushDJ est un projet personnel en version 0.1. Il ne fonctionne que sur macOS. L'interface est en français. Le logiciel s'appelait auparavant **TornaDAW** : au premier lancement, PushDJ reprend ses données (collection, kits LIVE, réglages, projets `.tdaw`).

## Licence

Copyright (C) 2026 les auteurs de PushDJ.

PushDJ est un logiciel libre distribué sous la [GNU Affero General Public License v3.0](LICENSE) (AGPLv3) : vous pouvez l'utiliser, l'étudier, le modifier et le redistribuer, à condition de publier vos modifications sous la même licence, y compris quand le logiciel est utilisé à travers un réseau.

PushDJ s'appuie sur [JUCE](https://juce.com), utilisé ici sous sa licence AGPLv3.

PushDJ n'est ni affilié à Ableton, ni à Pioneer DJ, ni à Teenage Engineering. Push est une marque d'Ableton AG.

<p align="center">
  <img src="resources/PushDJ-icon.png" width="128" alt="PushDJ icon">
</p>

<h1 align="center">PushDJ</h1>

<p align="center">
  <b>Turn your Ableton Push 2 into a complete DJ and production instrument, without Ableton Live.</b><br>
  Two-deck DJ sets, clip launching, step sequencing and live stem remixing, all from the Push.
</p>

<p align="center">
  <a href="https://github.com/SachaCutillas/PushDJ/releases/latest"><img src="https://img.shields.io/github/v/release/SachaCutillas/PushDJ?style=for-the-badge&color=f7931e&label=download" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/macOS-12%2B-111111?style=for-the-badge&logo=apple&logoColor=white" alt="macOS 12+">
  <img src="https://img.shields.io/badge/Apple%20Silicon-native-111111?style=for-the-badge" alt="Apple Silicon">
  <img src="https://img.shields.io/badge/Ableton-Push%202-111111?style=for-the-badge" alt="Ableton Push 2">
  <br>
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&logo=cplusplus&logoColor=white" alt="C++20">
  <img src="https://img.shields.io/badge/JUCE-8-8dc63f?style=for-the-badge" alt="JUCE 8">
  <a href="LICENSE"><img src="https://img.shields.io/github/license/SachaCutillas/PushDJ?style=for-the-badge&color=blue" alt="License: AGPL-3.0"></a>
  <img src="https://img.shields.io/badge/UI-English%20%7C%20Fran%C3%A7ais-555555?style=for-the-badge" alt="English and French">
  <a href="CONTRIBUTING.md"><img src="https://img.shields.io/badge/PRs-welcome-2ea44f?style=for-the-badge" alt="PRs welcome"></a>
</p>

<p align="center">
  <a href="https://github.com/SachaCutillas/PushDJ/releases/latest"><b>Download</b></a> ·
  <a href="#features">Features</a> ·
  <a href="#screenshots">Screenshots</a> ·
  <a href="#getting-started">Getting started</a> ·
  <a href="docs/MANUAL.md">Manual</a> ·
  <a href="#contributing">Contributing</a>
</p>

<p align="center">
  <img src="docs/images/dj-view.png" alt="PushDJ DJ view: two decks with three-band waveforms, mixer and library" width="100%">
</p>

<p align="center">
  <img src="docs/images/push-display-control.png" alt="The Push 2 display in DJ mode: encoder page, both decks and their waveforms" width="100%">
  <br><sub><i>The Push 2's own screen, driven by PushDJ over USB: encoder page, both decks, waveforms, beat grid and cues.</i></sub>
</p>

---

## Why PushDJ?

The Push 2 is one of the best controllers ever made, but it only works with Ableton Live and it can't DJ. **PushDJ is a standalone macOS app built around the Push 2.** It drives the Push's color display, RGB pads, encoders and every button, so you can play a whole set from the Push and leave the laptop closed:

- 🎧 **DJ like on a Pioneer setup.** Two decks with hot cues, loops, beat jump, sync, EQ, filters, Beat FX and headphone cueing, all on the pads and encoders.
- 🎛️ **Produce and jam.** Step-sequence drums, play instruments in key, and launch clips that lock to the track that's playing.
- 🧩 **Remix live with stems.** Split any track into drums, bass, vocals and synths, then play its sections from the pads, on top of your DJ set.
- 🎚️ **Make the Push yours.** Remap any DJ control in a visual editor that shows the Push from above.

## Features

| | |
|---|---|
| **🎧 DJ mode** (button *User*) | Two decks · hot cues A–H, memory cues · beat loops and beat jump · SYNC with phase lock, Master Tempo, key shift and KEY SYNC · 3-band EQ with kills, filter, Beat FX, Color FX, pad FX (roll, echo, backspin…) · headphone cue with split or dual sound cards · library browsing, "up next" queue and harmonic suggestions on the Push |
| **🎛️ Session mode** (button *Session*) | 8×8 clip grid and scenes · clips launch on the bar of the deck that's playing, stretched to its tempo and transposed to its key · record new clips, toggle or gate launch modes |
| **🎹 Note mode** (button *Note*) | 32-step drum sequencer · melodic keyboard in key (auto-follows the master deck) · note repeat, accent, capture MIDI · 16-slice sampler on the pads |
| **🧩 LIVE mode** (*Session* inside DJ mode) | Track split into 4 stems × 8 sections, launched on the bar, in sync and in key · vocal chops on a grid · stems on/off on any deck, live |
| **💿 Rekordbox-style prep** | BPM, beat grid, key (Camelot), loudness and energy analysis · 3-band waveforms · collection, playlists, history · imports your Rekordbox cues, grids and playlists (XML + ANLZ) |
| **🎼 FL Studio-style studio** | Channel Rack, Piano Roll, Playlist, Mixer with 32 inserts · VST3 and AU plugins, scanned out of process so a crashing plugin can't take the app down · built-in sampler, synth and effects |
| **🔌 Extras** | Teenage Engineering OP-1 (controls, live audio, MIDI clock) · Pioneer DDJ-400 support · play a track you haven't prepared (YouTube/SoundCloud via yt-dlp, or live capture from Spotify or a browser) |

## Screenshots

<table>
  <tr>
    <td width="50%"><img src="docs/images/prep-view.png" alt="Prep tab"><br><b>Prep tab</b>: analyse your collection, rate, color and queue tracks, fix the beat grid in the headphone player.</td>
    <td width="50%"><img src="docs/images/push-editor.png" alt="Push 2 editor"><br><b>Push 2 editor</b>: the Push seen from above. Click any control to see or change what it does.</td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/images/session-mixer.png" alt="Session and mixer"><br><b>Session and mixer</b>: Ableton-style clip launcher over FL Studio-style mixer inserts.</td>
    <td width="50%"><img src="docs/images/push-display-eq.png" alt="EQ page on the Push 2 display"><br><b>EQ page on the Push</b>: master and deck EQs with kills, at a glance.<br><br><img src="docs/images/push-display-help.png" alt="Help screen on the Push 2 display"><br><b>Hold SHIFT</b>: every control explained on the Push's screen.</td>
  </tr>
</table>

## Getting started

### Download

1. Get **PushDJ.zip** from the [latest release](https://github.com/SachaCutillas/PushDJ/releases/latest), unzip it and move **PushDJ.app** to Applications.
2. The app isn't notarized yet, so the first time, right-click it and choose **Open** (or run `xattr -dr com.apple.quarantine /Applications/PushDJ.app`).
3. **Quit Ableton Live** (it locks the Push), plug in your Push 2 and launch PushDJ.
4. Press **User** on the Push for DJ mode, and **hold SHIFT** to see what every control does.

You'll need a Mac with Apple Silicon running macOS 12 or later (macOS 14.2 to capture audio from another app). The interface follows your macOS language (English or French) and can be changed in *Settings*.

### Build from source

You'll need the Xcode command line tools, CMake 3.22+ and `brew install libusb` (for the Push 2 display).

```sh
git clone https://github.com/SachaCutillas/PushDJ.git && cd PushDJ
git clone --depth 1 --branch 8.0.10 https://github.com/juce-framework/JUCE.git external/JUCE
cmake -S . -B build
make -C build -j10 PushDJ
./install-app.sh          # installs or updates /Applications/PushDJ.app
```

### Optional tools

| For | Install |
|---|---|
| Stem separation (LIVE mode) | `brew install uv` then `uv tool install --python 3.12 "audio-separator[cpu]" --with audioread --with imageio-ffmpeg` |
| Tracks on demand (YouTube / SoundCloud) | `brew install yt-dlp ffmpeg` |

## Documentation

- 📘 **[User manual](docs/MANUAL.md)**: every view, every Push mode and every control.
- 🧪 **[Development and self-tests](docs/DEVELOPMENT.md)**: offline tests of the DJ engine, session, LIVE mode and Push, driven by environment variables.

## Contributing

PushDJ is young and there's a lot of fun work left. Contributions of any size are welcome: bug reports, Push mappings, translations, DSP, UI polish. See **[CONTRIBUTING.md](CONTRIBUTING.md)** to get set up.

Ideas where help would make a big difference:

- **Push 3** support (standalone and controller mode)
- **Intel / universal** builds, and a signed, notarized release
- **More languages**: every UI string is written once as `L ("français", "English")`, so adding a language is straightforward
- **More controllers**: mappings beyond Push 2, OP-1 and DDJ-400
- **Continuous integration**: build and run the offline self-tests on every pull request

## How it's built

C++20 on [JUCE 8](https://juce.com), with libusb for the Push 2 display. About 35,000 lines, organised like this:

| Folder | What's inside |
|---|---|
| [`src/Controllers`](src/Controllers) | Push 2 (studio, DJ and LIVE modes, USB display, control mapping), DDJ-400 |
| [`src/Engine`](src/Engine) | Audio engine, sequencer, mixer, built-in instruments and effects, macOS sound cards |
| [`src/DJ`](src/DJ) | Decks, click-free DSP, analysis, library, Rekordbox import, capture and streaming |
| [`src/Live`](src/Live) | Stem × section kits and their playback engine |
| [`src/Core`](src/Core) | Project, app state, plugin scanning, language |
| [`src/UI`](src/UI) | Every view of the interface |
| [`src/Test`](src/Test) | Offline self-tests and headless tools |

## License

PushDJ is free software under the **[GNU Affero General Public License v3.0](LICENSE)**: you can use, study, modify and share it, as long as your changes stay under the same license, including when the software is used over a network.

Copyright (C) 2026 the PushDJ authors.

## Acknowledgements

- [JUCE](https://juce.com) (used under the AGPLv3) and [libusb](https://libusb.info).
- Ableton's public [Push 2 interface documentation](https://github.com/Ableton/push-interface).
- [Deep Symmetry](https://github.com/Deep-Symmetry/crate-digger) for documenting Rekordbox's ANLZ format.
- [audio-separator](https://github.com/nomadkaraoke/python-audio-separator) (BS-RoFormer) and [Demucs](https://github.com/facebookresearch/demucs) for stem separation.

<sub>PushDJ is an independent project, not affiliated with Ableton, Pioneer DJ, AlphaTheta or Teenage Engineering. Push and Live are trademarks of Ableton AG; Rekordbox is a trademark of AlphaTheta Corporation.</sub>

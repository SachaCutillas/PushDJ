# PushDJ: development self-tests

PushDJ ships with self-tests, started through environment variables on the compiled binary (`build/PushDJ_artefacts/Release/PushDJ.app/Contents/MacOS/PushDJ`). They never touch the real Push 2.

Each variable runs one self-test, then the app quits:

- `PUSHDJ_SNAPSHOT_DIR=<folder>` exports:
  - a PNG screenshot of each view;
  - the Push display in DJ mode;
  - a WAV of the song.
- `PUSHDJ_DJ_TEST=<folder>` tests the DJ engine offline. It goes through the effects, the transition, sync, slip, auto-gain and the limiter, then writes `dj_test.wav` and prints, for each step, the signal peak and the CPU load.
- `PUSHDJ_CLICK_TEST=<folder>` checks that nothing clicks: a pure sine wave goes through PLAY, PAUSE, jumps, loops, EQ, faders, filter, Master Tempo and KEY. It writes `click_test.wav` and prints, for each action, the largest jump between two samples.
- `PUSHDJ_PREP_TEST=<track>` opens the Prep tab player, muted, on the real audio interface. It clicks PLAY and drags across the waveform with real mouse events, then prints the position, the playback state and the number of audio blocks received.
- `PUSHDJ_SPLICE_TEST=1` lists the sounds found in the Splice library (type, category, BPM, key, pack).
- `PUSHDJ_SAMPLER_TEST=<track>` checks file name parsing (BPM, key, loop / one-shot, including KSHMR names), the folder tree (KSHMR Vol. 4 at the root, opening folders, going back), that a KSHMR loop placed on a slot is stretched to the tempo without transposition, and that preview is stretched to the MASTER's BPM. It then puts the track as MASTER on deck A (muted), launches a loop and a DAW pattern from the SAMPLER & LOOPS tab, and checks that they play at the deck's tempo.
- `PUSHDJ_PUSHMAP_TEST=<track>` reassigns a few Push controls (a button, a pad row, an encoder), sends fake MIDI messages and checks that the chosen action happens. It also exports a screenshot of the editor.
- `PUSHDJ_LEDTRAFFIC_TEST=<track A with stems>` (with `PUSHDJ_TEST_TRACK_B`) counts the LED messages sent to the Push per second on the DJ page and in the STEMS view (ADD DEVICE), without sending anything to the real Push. It also checks the CONTROL page (FILTER low-pass / high-pass, detents, JOG stopped at the start and end), MIX → MIXER → OUTPUTS and the LIBRARY page. `PUSHDJ_SNAPSHOT_DIR`: screenshots of the Push display.
- `PUSHDJ_GLIDE_TEST=<track A>` (with `PUSHDJ_TEST_TRACK_B`) drags the **A → B** bar and checks that deck A lands exactly on deck B's BPM, then goes back to its original BPM. It also checks SYNC turned off without a jump, the last touched deck (mouse click, encoder) and the touch strip in tempo mode.
- `PUSHDJ_PLUGINSCAN_TEST=VST3` (or `AudioUnit`) scans all installed plugins out of process, without touching the settings, then prints the number found and the files with no usable plugin.

For the DJ tests, `PUSHDJ_TEST_TRACK_A` and `PUSHDJ_TEST_TRACK_B` load tracks on the decks.

- `PUSHDJ_LIVEKIT_TEST=<track>` prepares a LIVE kit (RoFormer stems, otherwise demucs, + analysis), prints the grid, the key, the chords and the vocal chops, then tests offline: launching on the bar, alignment, time-stretching, stopping, the chops (start on the sixteenth note, GATE, single voice, transposition) and the absence of clicks. With `PUSHDJ_SNAPSHOT_DIR`, it also writes `voix_phrases.wav` and `voix_mots.wav` (all the chops in a row, to listen to them). `PUSHDJ_LIVEKIT_REUSE=1` keeps the stems already separated, `PUSHDJ_LIVE_DIR=<folder>` stores the kits elsewhere, `PUSHDJ_LIVEKIT_DEBUG=1` details the 8-bar blocks. With `PUSHDJ_SNAPSHOT_DIR`, it writes `live_test.wav`. It also tests stems on a deck:
  - all ON = the original, bit for bit;
  - DRUMS OFF = original − drum stem;
  - muting during playback without clicks;
  - Master Tempo and loop;
  - stems refused if the deck has changed track.
- `PUSHDJ_LIVEKIT_BATCH=<folder>` batch-prepares, with no interface, the LIVE kit of every track in the folder (subfolders included). The kits go to `~/Library/PushDJ/Live` and are shared by all projects.
  - You can stop it and start it again: tracks that are already done are skipped.
  - The grid (BPM, first beat) comes from the collection, otherwise from an analysis.
  - `PUSHDJ_LIVEKIT_BATCH_REDO=1` also redoes the kits made with demucs.
  - Example, in the background: `PUSHDJ_LIVEKIT_BATCH=~/Music/MyTracks nohup …/PushDJ > ~/Library/PushDJ/Live/preparation.log 2>&1 &`
- `PUSHDJ_LIVEPANEL_TEST=<track already prepared>` shows the LIVE box of the Prep tab, loads the kit, switches the Push to LIVE mode, launches a section, goes to the VOCALS page and plays a chop, then loads the track on deck A and tests the STEMS page: PLAY, OFF, SOLO, all, block jump. With `PUSHDJ_SNAPSHOT_DIR`, it exports screenshots of the box and of the Push display.
- `PUSHDJ_LIVE_TEST=1` tests the LIVE deck offline: playback behind a growing recording, waiting at the record head, BPM detected after 10 s. With `PUSHDJ_LIVE_CAPTURE=<app>` (e.g. `afplay`, `Spotify`), it also makes a real 4 s capture of that app.

These variables change the environment of any run, test or not:

- `PUSHDJ_LANG=en|fr` forces the interface language. Without it, self-tests always run in French, because some of them compare displayed texts.
- `PUSHDJ_SETTINGS_FILE=<file>` uses another settings file (clean settings for screenshots or tests).
- `PUSHDJ_LIBRARY_DIR=<folder>` uses another collection folder (tests on a copy).

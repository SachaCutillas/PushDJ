# PushDJ: user manual

Every view and every control in detail. For a quick overview, installation and building, see the [README](../README.md).

The interface is available in English and French. To switch, open *Settings → DJ & controllers* and pick **Langue / Language**. The change applies after you restart PushDJ. By default, PushDJ uses the macOS language.

## Contents

- [Interface](#interface)
- [Ableton Push 2](#ableton-push-2)
- [DJ set on the Push 2 (no DJ controller)](#dj-set-on-the-push-2-no-dj-controller)
- [Live session on top of a DJ set](#live-session-on-top-of-a-dj-set)
- [LIVE mode: replay a sliced track (stems × sections)](#live-mode-replay-a-sliced-track-stems--sections)
- [Push 2: visual editor (Push 2 tab)](#push-2-visual-editor-push-2-tab)
- [DJ section (Rekordbox)](#dj-section-rekordbox)
- [OP-1 (optional)](#op-1-optional)
- [Pioneer DDJ-400 (optional)](#pioneer-ddj-400-optional)

## Interface

| View | Key | Purpose |
|---|---|---|
| Prep | F4 | Collection, analysis, ratings, colors, playlists, track compatibility |
| Playlist | F5 | Arrangement: paint patterns or audio clips, SONG mode |
| Channel Rack | F6 | Step sequencer, volume / pan / insert per channel (sampler, synth, plugin) |
| Piano Roll | F7 | Notes, velocities, quantize, ghost notes from other channels |
| Browser | F8 | Files (click = preview), VST3 / AU plugins, built-in drums |
| Mixer | F9 | Master and 32 inserts, 10 effects per insert, limiter on the master |
| Settings | F10 | Audio interface, plugin scan, DJ and controller options |
| Session | F11 | Clip launcher (channels × scenes), clip recording, MIDI capture |
| DJ | F12 | Two Rekordbox-style decks, mixer, Beat FX, library |

**General shortcuts:**
- `Space` play / pause;
- `L` toggle PAT / SONG;
- `R` record;
- `M` metronome;
- `⌘Z` / `⇧⌘Z` undo / redo;
- `⌘S` / `⇧⌘S` save / save as;
- `⌘O` open;
- `⌘N` new project;
- `⌘E` export WAV.

Drag and drop:
- to the Channel Rack: sounds, instruments and plugins;
- to the Mixer: effects;
- to the DJ decks: tracks;
- from the Finder: audio files to the Playlist, the Channel Rack or a deck.

Projects are `.pushdj` files, saved by default in `~/Music/PushDJ Projects`. TornaDAW `.tdaw` projects (the software's former name) open too.

### Plugins

Open *Settings → VST3 / AU plugins → Options → Scan for new or updated … plug-ins* to scan your plugins. They then show up in the browser, the Plugins tab and the *Add* menu.

For the scan, each plugin is opened by a copy of PushDJ running in the background, with no window. If a plugin crashes, only that copy closes: the plugin is blacklisted and the scan goes on. A plugin with nothing usable inside, such as an old Intel-only version on an Apple Silicon Mac, is reported at the end of the scan.

Only VST3 and AU are supported. VST2 is not supported, because it requires the Steinberg SDK, which is no longer distributed.

## Ableton Push 2

The Push 2 works without Ableton Live. PushDJ drives its color display over USB, its RGB pads and all its buttons. The Push display is also mirrored in the Session view.

### Pad modes

| Button | Mode |
|---|---|
| **Session** | 8×8 clip grid. Right-hand buttons = scenes. Stop Clip + pad = stop. Empty pad + Record = record a new clip. See *Live session on top of a DJ set*. |
| **Note** (drum channel) | 32 steps + 16 channel pads + bar selector. Layout = 64 channel pads. |
| **Note** (melodic channel) | Keyboard in fourths, in key or chromatic (Scale). Layout = 32-step sequencer + keyboard. |
| **User** | Full DJ mode (see *DJ set on the Push 2*). |

### Screens

| Screen | Content |
|---|---|
| Device | Instrument and effect parameters. Upper buttons = banks, lower buttons = chain. |
| Mix | Volumes, pans, inserts |
| Clip | Length, transpose, velocity, pattern, swing |
| Browse | Instruments, effects, samples, drums, DJ tracks, projects |
| Scale | Key and scale |
| Setup | LED and display brightness, velocity curve, launch quantization, metronome, DJ tempo range, headphone output, DAW crossfader assign |

### Buttons

These buttons behave as in Live:
- transport and editing: Play, Record, Undo, Delete, Duplicate, Quantize, Double Loop, New;
- tempo: Metronome, Tap Tempo;
- recording: Fixed Length, Capture MIDI, Repeat (note repeat), Accent;
- navigation: Octave, Page, Shift.

Automate toggles between PAT and SONG.

### Encoders and touch strip

- Tempo encoder: BPM.
- Swing encoder: swing.
- Master encoder: master volume.
- Touch strip: pitch bend, or in DJ mode the tempo of the last touched deck (Mute = A, Solo = B).

## DJ set on the Push 2 (no DJ controller)

Press **User**, or open the DJ tab (F12): the Push becomes a two-deck DJ controller. Hold **Shift** for half a second to see help for every control on the Push display.
- Pad columns 1 to 4 control deck A, columns 5 to 8 deck B.
- The display shows both scrolling waveforms, with the grid, cues and phrases, plus BPM, key and phase.

### Pads (top to bottom)

| Row | Deck A (columns 1-4) / Deck B (columns 5-8) | With Shift |
|---|---|---|
| 1-2 | 8 performance pads for the selected mode | Mode variant (delete cue, short loops…) |
| 3 | Modes: HOT CUE \| KEYBOARD, PAD FX1 \| FX2, BEAT JUMP \| BEAT LOOP, SAMPLER \| KEY SHIFT. A second press selects the second mode. | Second mode |
| 4 | **LOOP IN** (green), **LOOP OUT** (green; blinks after IN), **LOOP OFF** (red while the loop plays; press again = RELOOP), LOOP 4 (4 beats, amber). Active loop: IN / OUT = adjust with the arrows | ½, ×2, CAPTURE (the loop becomes a sample), LOOP SYNC |
| 5 | SLIP, MASTER TEMPO, **SYNC + KEY**, MASTER | Vinyl, —, key 0, QUANTIZE |
| 6 | CUE (hold = preview), PLAY, SYNC, PHONES | Back to start, CENSOR (plays backwards while the pad is held, then resumes where the track would be), tempo 0, — |
| 7-8 | 16 sample pads (channels 1 to 16: vocals, drums, one-shots). **Bottom row: the deck's 4 stems** (DRUMS, BASS, VOCALS, SYNTHS; A = columns 1-4, B = 5-8) once the deck has stems; otherwise samples 9 to 16 | Select the channel; on a stem pad: **solo this stem** (Shift again = all) |

**Stems on the bottom row:** a press turns the layer on or off (pad in the stem's color = playing, dark red = muted), without going through the STEMS view. A deck without stems keeps its 4 sample pads.

With **Layout**, rows 7-8 play the 16 slices of the selected channel. To slice a sample, choose *Slices: Grid* or *Slices: Transients* in the Sampler.

Performance modes:
- **HOT CUE**: 8 cues. A hot cue triggered while stopped plays as long as the pad is held.
- **KEYBOARD**: the selected hot cue, played over 8 semitones.
- **BEAT LOOP**: loops from ¼ to 32 beats.
- **BEAT JUMP**: jumps of 1 to 8 beats, forward or back. Octave ▲▼ multiplies the jump size.
- **PAD FX 1**: roll (1/16 to 1/2 beat), echo, reverb. **PAD FX 2**: trans, low-pass and high-pass filters, crush, noise, brake, backspin. The effect lasts as long as the pad is held. **BACKSPIN** works like a turntable: the hand grabs the record, throws it backwards (up to 3.5× speed), then friction slows it down to a stop over 1 bar (**SHIFT** + pad: 2 bars); the sound dies with the record. On release, the track resumes where it would be (on the grid).
- **SAMPLER**: 8 samples per deck.
- **KEY SHIFT**: −3 to +3 semitones, plus KEY SYNC.

### Encoders

The **upper buttons** choose what the 8 encoders do.

- **Same order for A and B**, left to right, not mirrored: encoders 1-4 = deck A, 5-8 = deck B, and the n-th control of A sits in the same place as B's.
- **Software detent:** when you pass the default value, the encoder stops there and stays for a few steps. Resetting is easy:
  - EQ, filters, gain, COLOR to 0;
  - tempo to 0 % (also for the Tempo encoder);
  - crossfader to center;
  - FX LEVEL to 50 %;
  - volumes to their starting level;
  - pan to center;
  - plugin parameters to their default value.

| Page | Encoders 1 → 8 |
|---|---|
| **CONTROL** (upper button 1) | A FILTER, A JOG, A TEMPO, A VOLUME, B FILTER, B JOG, B TEMPO, B VOLUME (see *CONTROL page*). |
| **FILTER/KEY** | A FILTER (low-pass ← → high-pass), A GAIN, A KEY, **FX LEVEL** (Beat FX dry / wet), B FILTER, B GAIN, B KEY, COLOR FX |
| **SAMPLES** (upper button 3) | The DAW loops and samples (SAMPLER & LOOPS tab) and the mix controls that go with them: **SAMPLES VOL** (volume of loops, pads and patterns, detent at 80 %), **SAMPLES MAIN** and **SAMPLES PHONES** (on / off), **SAMPLES X-FADER** (thru, side A, side B), **MASTER FILTER** (low-pass to the left, high-pass to the right, on everything the room hears), **PHONES CUE/MST**, **PHONES VOL**, **LOOPS TEMPO** (loop BPM = the MASTER deck's; adjustable only when there is no MASTER). **Lower buttons = the 8 loops**: a press starts or stops the loop on the bar (green = playing, blinking = waiting for the bar, pale green = ready, off = empty). **Shift + a lower button = STOP all loops.** |
| **FX** | Effect, beats, level, target (A, B, A + B, master), COLOR FX (see *Effects*) |
| **MIXER** (upper button 5) | A LOW, A MID, A HIGH, A VOLUME, B LOW, B MID, B HIGH, B VOLUME. Each EQ goes from −40 dB (kill) to +12 dB. **Second press: OUTPUTS** (what goes to the headphones and the speakers, see *Who hears what*); Shift = OP-1 page |
| **OP-1 / AUX** (Shift + MIXER) | Input off / on / phones, input pair, gain, filter, volume, crossfader side, latency, MIDI clock |
| **LOOP** | Length, move, IN, OUT, for each deck, always on the grid (see *Loops*) |
| **GRID** (Shift + LOOP) | Grid offset and BPM, jump multiplier, quantize, for each deck |
| **LIBRARY** | Scroll, source, sort, rating, color, color filter, BPM range, PREVIEW. Sort offers each column ascending (^) then descending (v). PREVIEW seeks forward or back in the track playing in the headphones. Top right of the list: **the BPM and key you are hearing right now** on each deck (the MASTER deck highlighted), to compare with the tracks in the list. |
| **SETTINGS** | Auto-gain, limiter, DAW follows master, auto hot cues, Master Tempo A and B, **PAD THRESHOLD** (Shift = metronome), headphone output |

**Matching the other deck's BPM** (bar **A → B** / **B → A** under each deck header, on the display):
- All the way left, the deck plays at its original BPM. All the way right, it plays exactly at the other deck's BPM.
- Example: A at 100, B at 110. Turning **A → B**, A speeds up gradually to 110 and stops right there, without overshooting. On the display: `100.0 > 110.0`, then `= B 110.0`.
- The tempo range widens on its own if the gap is larger than ±8 %.
- With Master Tempo on, only the speed changes, not the key.

**CONTROL page** (same order for A and B):
- **FILTER**: a mixer-style filter, independent of COLOR FX. Center (detent: about ten steps to leave it) = no filter; to the left = **low-pass** (down to ~30 Hz); to the right = **high-pass** (up to ~14 kHz). The display shows LPF or HPF and the cutoff frequency. EQ resets put it back to center.
- **JOG**: like the platter on the JOG page. Paused, it moves the playhead; playing, it speeds up or slows down (nudge); Shift + touched encoder while playing = scratch. It stops **at the start and the end of the track**: you can no longer go past the edges (same for the JOG page platter, search and jumps).
- **TEMPO**: deck tempo, with a **detent at 0 %** (about ten steps to leave it). A deck in SYNC is released without a jump.
- **VOLUME**: deck volume.
- **Lower buttons**, same order for A and B: **A PHONES**, **RESET FILTER A**, COMPATIBLE, BPM +/- then **B PHONES**, **RESET FILTER B**, DOUBLE, + UP NEXT. RESET FILTER resets **all of the deck's filters**: the CONTROL FILTER, the FILTER / COLOR FX, and the MIXER's LOW, MID, HIGH EQ (killed bands turned back on). TRIM and volume don't move. The button stays orange as long as one of these controls isn't at zero. PREVIEW and PREPARE stay on the other pages (LIBRARY…) and on the New / Add Track shortcuts.

**Pad sensitivity (PAD THRESHOLD):** in DJ mode, a pad only triggers if you hit it hard enough. A hand resting on the pads or a light touch does nothing, neither on press nor on release (a held CUE or hot cue doesn't fire either). Set the threshold on the SETTINGS page, encoder 7: it is the minimum hit strength, from 1 (everything goes through) to 127, **70 by default**. Next to it, the display shows how hard you last hit: hit a pad, read that number, and set the threshold between your light touches and your real hits. The setting is kept between sessions. Shift + encoder 7 sets the metronome. In DAW mode (notes), the pads stay velocity-sensitive as before.

**Encoder sensitivity:** all continuous controls (volumes, EQ, filters, tempo, crossfader, plugin parameters…) are 3 times finer than before: you turn more and gain precision. Stepped selectors (effect, range, sort…) and the JOGs keep their speed.

- Deck in SYNC: the bar starts from its current BPM. Moving it turns SYNC off **without a tempo jump** and the BPM glides from there. The only blocked case: the other deck follows this one in SYNC (it would move with it); the bar then shows "B follows A in SYNC".
- Turning SYNC off, anywhere (button, pad, Push, DDJ), keeps the BPM you hear, as on a Pioneer deck. The deck no longer jumps back to the position of its tempo fader.

In the DJ view, the same control is the **A → B** (or **B → A**) bar above SYNC, in each deck. It shows the current BPM, the percentage of the way, and the target BPM, which turns green once reached. Drag to move (Shift or mouse wheel = fine), double-click = the other deck's BPM right away, right-click = back to the original BPM.

The left-hand encoders and the touch strip:
- **Selected deck = last touched deck.** A deck becomes "selected" as soon as you touch it:
  - with the mouse, anywhere in the DJ view: deck, waveform, mixer channel, effect set on that deck;
  - on the Push: encoder of a deck page (1-4 = A, 5-8 = B), pad, PLAY / CUE / SYNC, effect targeted at A or B.

  **Mute / Solo** (left of the pads) select A or B directly. The selected deck's button is lit and, on the Push display, its **STRIP TEMPO** badge is filled in its color.
- **Touch strip**: **tempo of the selected deck**, like a pitch fader.
  - It works in relative mode: putting your finger down changes nothing. Sliding up speeds up, sliding down slows down.
  - The full length covers half the range, for example ±4 % with the ±8 % range. To go further, lift your finger and start again.
  - With Shift, it is 4 times finer.
  - A deck in SYNC is released without a tempo jump.
  - The light dot shows the tempo position: middle = original BPM.
- **Tempo** (top left): **BPM of the selected deck**. 0.05 BPM per step, 0.2 when turning fast, 0.01 with Shift. There is a detent at the original BPM. The range widens on its own when needed (±6, 10, 16, 25, 50, 100 %), so you can sweep the whole tempo. With Master Tempo (on by default), the track speeds up or slows down **without changing pitch**. If the deck is synced to the other one, the MASTER deck changes tempo and both follow.
- **Master**: crossfader (Shift = fine adjustment);
- **Swing**: Beat FX level.

**SYNC + KEY** (pad row 5, 3rd column of each deck), as in Rekordbox, in one press:
- the deck takes the other deck's tempo and locks to its beats (SYNC);
- Master Tempo turns on;
- the key is shifted to land in the other deck's key, or its relative, by the shortest path, octaves folded: −5 to +6 semitones.

The message shows the result, for example "key 5B -> 7B (+2 semitones)". Beyond ±4 semitones, it warns that the sound will be clearly altered. Shift + this pad restores the original key.

**Key distance:** next to each deck's key, the display shows in semitones how far it is from the other deck (`=`, `+1`, `−2`…), with a green, yellow or red dot depending on compatibility.

### Shortcuts: one button = one page

| Push button | Page |
|---|---|
| **Mix** | MIXER (press again: OUTPUTS) |
| **Device** | **EQ / FILTERS** (press again: EQ DECKS ↔ EQ MASTER) |
| **Clip** | **JOG** (both platters) |
| **Scale** | FILTER/KEY |
| **Accent** | FX |
| **Master** | MIXER (press again: OUTPUTS; Shift = OP-1) |
| **Repeat** | LOOP (Shift = GRID) |
| **Setup** | SETTINGS (Shift + Setup = Push settings) |
| **Browse** | LIBRARY |
| **Add Device** | Deck **STEMS view** (stems ON / OFF, block matrix); press again = back to the DJ pads |
| **Add Track** | + UP NEXT (the track under the cursor) |
| **New** | PREPARE (Shift = on the other deck) |

**Push power.** The Push 2 restarts if it draws too much current (many bright LEDs, USB hub, weak power supply). PushDJ goes easy on it:
- LEDs are only sent to the Push when they change (a few messages per second instead of several hundred);
- a **limiter** estimates the light requested by all the LEDs and lowers the overall brightness accordingly when it goes over a threshold. The DJ page stays at almost full brightness; the busier STEMS view is dimmed a little;
- PushDJ **detects a Push restart**: it sends the color palette and the touch strip again, then lowers the threshold by 25 % (message on the display). The threshold returns to its normal value the next time PushDJ starts.
- Test instances never connect to the real Push.

The button of the open page is lit. The name of the EQ and JOG pages shows at the top right of the display.

### EQ / FILTERS (Device button)

The EQ of each source: **MASTER** (everything the room hears: decks, DAW, OP-1), **DECK A** and **DECK B**. The display shows all three as a table: LOW, MID, HIGH, FILTER, with ON / OFF and the level.

| Page | Encoders | Lower buttons |
|---|---|---|
| **EQ DECKS** | A LOW, A MID, A HIGH, A FILTER, B LOW, B MID, B HIGH, B FILTER | ON / OFF for each band and each filter |
| **EQ MASTER** | Master LOW, MID, HIGH, FILTER | ON / OFF for the bands and the filter; EQ A RESET, EQ B RESET, MASTER RESET; back to EQ DECKS |

- Range: **−40 dB (kill) to +12 dB**, detent at 0 dB.
- **OFF** kills the band completely (like an isolator): green = ON, red = OFF. The value you set is kept for when you switch back to ON.
- **FILTER**: a single knob, low-pass to the left, high-pass to the right. OFF bypasses it without losing its setting.

### JOG: the platters (Clip button)

Encoders 1-4 = deck A, 5-8 = deck B, in the same order:

| Encoder | Action |
|---|---|
| **JOG** | The platter. **Touching the encoder = putting your hand on it.** Stopped: moves the playhead through the track (you hear the sound in VINYL). Playing: speeds up / slows down to beatmatch (nudge). Playing with Shift: scratch. |
| **SEARCH** | Fast forward / rewind (Shift = slower) |
| **POSITION** | Jump anywhere: 1 % of the track per step (Shift = 0.1 %) |
| **JUMP** | Jumps one beat on the grid (× jump multiplier; Shift = ×4) |

Lower buttons: PHONES, CUE (hold = listen from the cue), PLAY / PAUSE, VINYL for each deck.

### Buttons

| Button | Action |
|---|---|
| Lower buttons | **A PHONES** (Shift = LOAD A), PREVIEW (in the headphones; press again = stop), COMPATIBLE, BPM ±, + UP NEXT (Shift = clear the list), PREPARE (Shift = on the other deck), DOUBLE A>B (Shift = B>A), **B PHONES** (Shift = LOAD B) |
| Scene buttons (right) | Beat FX ON, effect ◀ ▶, beats − +, target, COLOR FX, OP-1 input capture (4 bars, Shift = 8) |
| Up / Down | Browse the library (Shift = full page) |
| Left / Right | Load the track on A / B (Shift = instant double of the other deck) |
| Browse | Library page, with a list of 4 tracks |
| Page ◀ ▶ | Previous / next encoder page |
| Play (round button) | Starts the stopped deck: if one deck is playing, starts the other one (locked if it is in SYNC). Shift + Play = pauses the quieter deck. |
| Record | Record the mix |
| Quantize | Quantize for both decks |
| Tap Tempo | Re-sync the DAW to the MASTER deck |
| Convert | Start / stop the MIDI clock (starts on the next bar) |
| User | Leave DJ mode |
| Session | LIVE mode: replay a track sliced into stems × sections, vocal chops, then the STEMS page: a deck's track with its stems ON / OFF (see *LIVE mode*) |

### PHONES button A / B

A deck's **PHONES** button sends it to your headphones **only**: it leaves the main output. Press again to **send it back to the main** (the master).

- The button is everywhere:
  - lower buttons **1** (A) and **8** (B) on every page except LOOP;
  - PHONES pad (row 6) of each deck;
  - the **CUE** button of each channel in the DJ view on the computer.
- **Yellow** = in the headphones. The Push button **blinks** when the deck is off the main (PHONES ONLY).
- Safety: if it is the **only deck heard on the main**, it stays there and also goes to the headphones (PHONES+MAIN). The music never cuts out by mistake.
- PHONES, PHONES ONLY and going back to the main **never touch the deck volume**: it keeps the volume you set (CONTROL, MIXER, screen), before and during PHONES ONLY. When it goes back to the main, the display warns you if the volume is at 0 or if the crossfader is on the other side.
- **PREPARE** puts the next track in PHONES ONLY: listen to it, beatmatch it, start it, then press PHONES to bring it onto the main.

### Who hears what: OUTPUTS page

The **OUTPUTS** page (second press on upper button 5 or on Mix / Master; Shift = OP-1 page) shows, for each source (deck A, deck B, DAW / session, OP-1, PREVIEW):
- **MAIN** (green): the source goes to the speakers;
- **PHONES** (yellow): the source goes to the headphones;
- why, when it doesn't go to the speakers: "stopped", "volume at 0", "crossfader on the other side"…

The top line shows the speakers' audio interface and the headphone output (with its delay, if any).

**Lower buttons:** A PHONES, DAW PHONES, DAW MAIN (take the session off the speakers), OP-1 PHONES, OP-1 ON, PHONES OFF (nothing left in cue, decks go back to the main), PHONES = CUE / MST, B PHONES.

**Encoders:** headphone CUE / MASTER mix, headphone volume, DAW volume, DAW on the crossfader, OP-1 volume, headphone output, crossfader, **PHONES DELAY**.

On every page, each deck shows **ON AIR** (red) when the audience hears it, **PHONES** or **PHONES ONLY** when it is in the headphones, and **FX** when an effect applies to it.

### Effects: FX page

| Where | Control |
|---|---|
| Encoders | Effect, beats, **FX LEVEL** (effect dry / wet, also on the FILTER/KEY page and on the Swing encoder), FX TARGET (A, B, A + B, MASTER), COLOR FX type, COLOR of A, COLOR of B, BPM |
| Lower buttons | A PHONES, FX ON/OFF, **FX > A**, **FX > B**, **FX > A+B** (both decks, without the DAW), **FX > MASTER** (everything the room hears), **FX HOLD** (the effect plays while the button is held), B PHONES |

The status bar always shows the effect and its target: gray when it is ready, red when it is playing.

### Bluetooth speaker + headphones on the Mac

In *Settings → DJ & controllers*:
1. Choose the Bluetooth speaker as the *SPEAKERS interface* (marked [Bluetooth]) and the Mac's headphone jack as the *PHONES interface*.
2. Click *Set up speakers + phones*.

Both chosen devices (speakers **and** headphones) are remembered: in automatic mode, they are set up again every time you plug them in. The headphones can be on any audio device, for example the Bluetooth speaker for the room and the Scarlett's headphone output for you.

Bluetooth adds 150 to 250 ms of delay. PushDJ delays the headphones by the same amount, so the cue stays in time with what the room hears. Fine-tune this delay by ear with **PHONES DELAY** (OUTPUTS page, encoder 8; Shift = finer).

The aggregate device's clock is the Mac's; the Bluetooth speaker gets drift correction.

**Stuck audio interface**: if the input is set to a different device from the output (for example AirPods output, MacBook microphone input), macOS has to combine the two. That combination may never start: nothing plays any more and the waveforms freeze. PushDJ then removes the input, unless it is really in use and neither device is Bluetooth. And if the device produces no audio for 4 seconds, PushDJ restarts it and says so at the bottom of the screen.

**Bluetooth earphones (AirPods…)**: PushDJ never opens their microphone. If it did, macOS would switch them to "phone" mode, at 16 to 24 kHz, and the sound would become muffled. If the intended device is unplugged and macOS falls back to the AirPods, PushDJ turns the input off and says so at the bottom of the screen.

### Loops

Each deck has its own controls: you can loop A and B at the same time.

| Where | Control |
|---|---|
| Pads, row 4 | **LOOP IN** sets the start, **LOOP OUT** sets the end and starts the loop. **RELOOP/EXIT** leaves the loop or goes back into it. **LOOP 4** makes a 4-beat loop. With Shift: ½, ×2, CAPTURE (the loop becomes a sample), **LOOP SYNC**. |
| Arrow adjustment | Active loop: **LOOP IN** (or **LOOP OUT**) switches to adjusting the start (or the end), and the pad blinks white. |
| **LOOP** page (upper button 6) | Per deck: LENGTH (×2 / ÷2, creates a loop if needed), MOVE, IN and OUT (by beat, Shift = by ¼ beat), same order for A and B. Lower buttons: RELOOP, LOOP SYNC, LOOP IN, LOOP OUT for each deck, under their encoders. |

**Always on the grid, even with QUANTIZE off:** LOOP IN, LOOP OUT, auto loops (LOOP 4, LOOP pads), point adjustment and loop moves all snap to the track's beats. A LOOP OUT too close to the IN makes a one-beat loop. An off-grid loop is snapped back on the first adjustment.

Arrows while adjusting:
- **◀ ▶**: move the point by one beat;
- **▲ ▼**: double or halve the length;
- **Shift + ◀ ▶**: move the whole loop;
- if both decks are being adjusted, the arrows act on both.

Adjustment ends when you press the pad again, with RELOOP, or after 15 s without adjustment.

**LOOP SYNC** gives the deck a loop of the same length as the other deck's (or one bar if the other one isn't looping), locked to its phase. Both loops cycle together. LOOP SYNC also turns on the deck's SYNC: without it, the loop would drift.

The **GRID** page opens with Shift + LOOP button.

### Preparing the next track

- **+ UP NEXT** adds the track under the cursor to the list of upcoming tracks.
  - Its number (#1, #2…) shows in the library.
  - The status bar shows the **NEXT** track: its key and a compatibility dot with the set (green = compatible, yellow = acceptable, red = clashing).
- **PREVIEW** plays the track in the headphones, without touching the decks. The **PREVIEW** encoder (LIBRARY page) seeks forward or back in the track.
- **PREPARE** loads the next track on the free deck, ready to go:
  - in the headphones only (PHONES ONLY), without touching the deck volume;
  - SYNC to the MASTER deck;
  - parked on its CUE point.

  The display shows whether the keys work together; if not, use KEY SYNC.
- **Listening to cues in advance:** with the deck stopped and in the headphones, hold a hot cue (or CUE). The track plays from that cue as long as the pad is held, then goes back to it. All cues are visible on the track overview:
  - hot cues in their color;
  - memory cues in red;
  - CUE point in orange.

### A typical transition

1. **Browse**, then Up / Down to the track. **COMPATIBLE** keeps only keys compatible with the MASTER deck; press again to add the ones a small key shift brings into tune (*H + 1 TONE*, *H + 2 TONES*).
2. **PREPARE**, or load it on deck B with **Right** and press **B PHONES**: it is now only in your headphones.
3. **SYNC** locks tempo and phase to the MASTER deck. You can also beatmatch by ear with the JOG on the CONTROL page (nudge).
4. Start B with **PLAY**, with **CUE** held or from a hot cue. In SYNC, B never plays what comes before its cue, and its cue lands exactly on a beat of A (any beat of the bar):
   - **press a little before the beat** (even well before): B waits silently and starts exactly from its cue on that beat;
   - **press just after the beat** (up to a quarter beat): B comes in on that beat;
   - later still: B waits for the next beat.

   To put B's beat 1 on A's beat 1, press during A's beat 4, or right on the 1. QUANTIZE has no effect on the launch: it only snaps the points you set (CUE, hot cues, memory cues) to the nearest grid beat. Each SYNC launch is logged in `~/Library/Logs/PushDJ/sync.log` (position of A, wait, beat the cue lands on).
5. **MIXER** page (upper button 5): lower B's LOW, press **B PHONES** to bring it onto the main, move the crossfader, then swap the bass (A's LOW down, B's LOW to center).
6. Optional: a Beat FX (ECHO on A) with the scene buttons, and a filter on the FILTER/KEY page.
7. When A stops, B automatically becomes the MASTER deck.

## Live session on top of a DJ set

The session locks to the MASTER deck: same tempo and same bars. Clips layer over the music that is playing (kick, percussion, loops, vocals).
- Launching a clip plays **only that clip**, not the whole pattern.
- The DAW's Play button plays the pattern or the playlist again.

**Launch modes**, per channel. Shift + pad on the Push, Shift + click, or the clip menu; the T / G badge shows in the channel header.

| Mode | Press | Press again / release |
|---|---|---|
| **Toggle** (T) | Starts on the next bar (the pad blinks while waiting) | Press again: stops on the bar (the pad blinks) |
| **Gate** (G) | Plays from the next sixteenth note | Release: stops immediately |

**Adding your own sounds:**
- Drag a file onto a slot in the Session view.
- Or, on the Push: Browse → SAMPLES or DJ TRACKS → **-> SESSION**.

Each sound is analyzed (BPM, number of beats, key):
- **A loop** is stretched to the set tempo (*Loop sync*) and transposed into the set's key (*Follow key*). It follows BPM and KEY SHIFT changes.
- **A drum one-shot** (kick, snare, hat…) gets a starter rhythm.

**Previewing a clip before sending it out:**
- Shift + the channel's lower button (Push, Session mode), or *CUE* in the clip menu.
- The channel then goes to the headphones only: the button blinks orange and the **C** badge shows.
- Do it again to send it back to the speakers.

**Playing live (Note mode):**
- **AUTO scale** (Scale, button 5) follows the MASTER deck's key, KEY SHIFT included. The keyboard is always in the right scale.
- On a Sampler channel, **Layout** switches to the sample's 16 slices.
- Shift + Layout chooses between *one shot* (the sound plays to the end) and *gate* (it stops on release).

**Stop** cuts all notes, including those held on the Push.

## LIVE mode: replay a sliced track (stems × sections)

LIVE mode lets you play a track live, like Fred again.. or Madeon: each Push pad launches a part of the track (drums, bass, vocals or synths) in a section (intro, verse, build, drop…). It is played **inside DJ mode**, on top of the set: same tempo, same bars as the MASTER deck, and in its key.

### Installing the stem separator (once)

Separation uses **BS-RoFormer** (the "BS-Roformer-SW" model, via `audio-separator`): free, local, about 1 min 30 per track on an Apple Silicon Mac. It is a current-generation model, at the top of the separation rankings: very little "bleed" from one stem to another (no more hi-hats in the vocals, no more vocals in the synths). The model (700 MB) is downloaded on first use to `~/Library/PushDJ/Models/`.

```
brew install uv
uv tool install --python 3.12 "audio-separator[cpu]" --with audioread --with imageio-ffmpeg
```

If it isn't installed, PushDJ falls back to demucs (`uv tool install demucs --python 3.12 --with numpy`), faster (~10 s) but much less clean.

### Preparing a track (Prep tab, F4)

Select a track; the **LIVE** box in the track info (on the right) offers:
- **Prepare LIVE**: fully automatic, in the background (~1 min 30):
  - separation into 4 stems: DRUMS, BASS, VOCALS, SYNTHS (guitar and piano go into SYNTHS);
  - slicing into 8-bar sections, locked to the track's grid; repeated passages (chorus 1 and 2) make a single section, 8 at most;
  - for each stem and each section, the passage where the stem sounds best;
  - key and scale measured **without the drums**, chords bar by bar;
  - the vocal chops for VOCALS mode: 32 phrases and 32 words (see below).
- **Load in LIVE**: loads the kit (prepares it first if needed).
- **Synth...**: the layer instrument, PushDJ synth or VST / AU instrument. The choice is saved with the kit.
- **Redo...**: redo the analysis only, or redo everything. A kit prepared with the old engine (demucs) says so: *Redo everything* separates it in high quality.

The 4 × 8 grid shows each cell's start bar (the line = loop length). Click a cell to edit it: start ± 1 / 4 / 8 bars, length 1 to 16 bars, align to another stem, clear. Click a section name to rename it. Everything is saved immediately.

Kits are stored in `~/Library/PushDJ/Live/`.

### Playing on the Push

In DJ mode, **Session** cycles: **DJ → LIVE** (stem sections) **→ VOCALS** (vocal chops) **→ STEMS** (a deck's track, stems ON / OFF) **→ DJ**. Shift + Session goes straight back to DJ. **New** loads the track under the library cursor in LIVE (Shift + New: the MASTER deck's track).

| Pads | Role |
|---|---|
| Rows 1 to 4 | One row per stem (DRUMS, BASS, VOCALS, SYNTHS), one column per section. A pad launches the section **on the next bar**, locked to the MASTER deck (it blinks while waiting). The same pad stops it on the bar. Shift + pad = right away. |
| Rows 5 to 8 | Depending on **Layout**: **KEYS** (layer synth, only the notes of the track's scale; the root is colored, the notes of the current chord in white), **WORDS** (the 32 vocal words, as on the VOCALS page), **KEYS CHOP** (the last chop played, transposed within the scale: bottom left, its original pitch), **CHORDS** (degrees I to VII: triads, 7th, octave, bass + fifth). **Octave** ± changes the pitch. |

| Button | Action |
|---|---|
| Lower buttons (LIVE page) | Launch a whole section (all the stems in the column) |
| Scenes 1 to 4 | Stop a stem on the bar (Shift = right away) |
| Scene 5 | Stop everything on the bar (Shift = right away) |
| Scene 6 | LIVE in headphones only (cue); Shift = phones + main |
| Scene 7 | Beat FX ON / OFF |
| Scene 8 | Key follow ON / OFF |

**Encoders (LIVE page):** DRUMS, BASS, VOCALS, SYNTHS volumes, LIVE volume, LIVE filter, synth volume, synth choice.

### VOCALS page: playing the vocals as chops

During preparation, the separated vocals are cut into **phrases** (1 beat to 2 bars, cut at the silences) and **words / syllables** (from the attack to the dip before the next word, 1 beat at most). Duplicates (a returning chorus) are dropped: 32 phrases and 32 words are kept, preferably those that start and end cleanly, in track order.

| Pads | Role |
|---|---|
| Rows 1 to 4 | 32 phrases (yellow; every other section darker) |
| Rows 5 to 8 | 32 words (orange) |

- A chop starts **on the grid** (1/16 by default): even if you hit it a little early or late, it lands in time. Shift + pad = right away.
- **One voice**, like a singer: a new chop cuts the previous one, with a fade.
- Chops follow the set's tempo (without changing pitch) and its key, like the stems.
- The last chop played becomes the **KEYS CHOP** one (LIVE page, Layout): you can replay it at any pitch in the scale.

| Button (VOCALS page) | Action |
|---|---|
| Scene 1 | Grid: 1/16, 1/8, 1 beat, FREE |
| Scene 2 | **GATE** (the chop stops when you release the pad) / **FULL** (it plays to the end) |
| Scene 3 | Stop the current chop |
| Scenes 4 to 8 | Same as the LIVE page |

### STEMS page: the whole track, stems ON / OFF

A track prepared in LIVE and loaded on deck A or B comes with its 4 stems: the status bar shows *STEMS ready on deck A*. The track plays normally, from start to finish, with all the usual DJ features: cues, loops, SYNC, jog, Master Tempo, and grid realignment from the DJ view. You mute and unmute each stem live.

- **All stems ON = the original track, identical.** Muting a stem removes it from the track, with a 12 ms fade, without clicks.
- It also works with Master Tempo, KEY SHIFT, inside a loop and in SYNC.
- A track that isn't prepared yet plays normally, without stems. **New** (STEMS page) prepares it: about 1 min 30, and the stems arrive while it plays.

| Pads (STEMS page) | Role |
|---|---|
| Rows 1 to 4 | **Matrix that follows the music**: one row per stem (DRUMS, BASS, VOCALS, SYNTHS), one column per block of the track (~8 bars, cut during preparation). The bright column is the block playing, and the page of 8 blocks moves on by itself. Unlit pad = the stem doesn't play in that block; red = stem muted. **Press = go to that block**; while playing, the jump is by whole bars, so the mix stays in time. Shift + pad = mute / unmute that stem. |
| Row 5 | Pads 1 to 4: **DRUMS, BASS, VOCALS, SYNTHS ON / OFF**. Pads 5 to 8: **SOLO** that stem (press again = all). |
| Row 6 | Hot cues 1 to 8 (Shift = delete) |
| Row 7 | LOOP IN, LOOP OUT, RELOOP, AUTO 4 beats, jumps of −8, −1, +1, +8 bars |
| Row 8 | CUE (held = preview), PLAY, SYNC (Shift = tempo 0), PHONES, START, MASTER, QUANTIZE, SLIP |

| Button (STEMS page) | Action |
|---|---|
| Scenes 1 to 4 | Mute a stem **while the button is held** |
| Scene 5 | All stems |
| Scenes 6 / 7 | STEMS page on deck A / B (at first: the MASTER deck if it has stems) |
| Scene 8 | Beat FX ON / OFF |
| Lower buttons | The column's block (its section name): go there |
| New | Prepare the stems of the deck's track |

**Encoders (STEMS page):** DRUMS, BASS, VOCALS, SYNTHS level (100 % = original), deck volume, deck filter, JUMP (1 bar per step, Shift = 1 beat), JOG (playing: nudge by ear; stopped: move the playhead).

**On screen:**
- the Push display shows the page's 8 blocks, lined up with the pads and the lower buttons, with each stem's level bar by bar, the playhead and a strip of the whole track;
- the **Push 2** tab mirrors the page: *STEMS page* button at the top left;
- in the **DJ** view, each deck has a row **DRUMS, BASS, VOCALS, SYNTHS, ALL**, in the same state as the Push (right-click = SOLO).

Kits prepared before this version don't have the block slicing: the page then uses 8-bar blocks from the first beat. *Redo... → Redo the analysis* (Prep tab) gives the real blocks, in a few seconds.

**Seeing the matrix:** the **Push 2** tab switches to the LIVE view on its own when the Push is in LIVE mode (or with the *Switch to LIVE* button at the top left). Every pad, button and encoder shows what it does, live: playing sections (bright color), waiting ones (pulsing), keyboard notes (root in color, current chord in white), chops or chords, Push display. A click plays as on the Push, the mouse wheel turns the encoders; on the right, help for the selected control.

**Key:** stems and chops follow the MASTER deck's key (KEY SHIFT included), without changing tempo. The Push keyboard and chords stay in the scale you hear. If no deck is playing, the LIVE kit sets the key of the set.

LIVE has its own channel in the DJ mix: crossfader, cue, Beat FX (MASTER target) and limiter.

## Push 2: visual editor (Push 2 tab)

The **Push 2** tab draws the Push seen from above. Each control shows what it does; the ones you have changed are in teal.

**Selecting a control:**
- Click it on screen.
- Or tick **Follow the Push** and touch it on the Push: it gets selected, and the DJ page shown follows the Push's.

**The page selector** (top right) shows the names of the 8 encoders for each DJ page (CONTROL, MIXER, EQ DECKS, SAMPLES, FX…).

**What you can change:**

| Control | Choices |
|---|---|
| Button | Open a DJ page, launch sampler loop 1–8 or one-shot 1–16, AFTER A / B, PLAY / CUE / SYNC / MASTER / load a deck, do another button's function, or nothing |
| Encoder | Any parameter from any page, for the page shown |
| Pad row | The row's function (transport, hot cues, loops, sampler…) |

- Shift, User, Note and Session can't be changed: they are used to switch modes.
- **Reset this control** restores the selected control's default. **Reset all** restores the whole Push to defaults, after confirmation.
- Changes are saved to the settings right away and apply in the Push's DJ mode.

## DJ section (Rekordbox)

### Waveforms

The waveforms have three color bands, as in Rekordbox:
- lows in blue;
- mids in orange;
- highs in white.

Two other palettes are available in the settings: RGB and blue.

The zoomed waveform scrolls under a central playhead. It shows:
- the beat grid, with red markers on the bars;
- hot cues A to H;
- memory cues (red markers);
- the CUE point;
- the active loop.

To move around a track:
- **zoomed waveform**: the mouse wheel zooms, dragging moves the playback as if you were touching the record;
- **overview**: the part already played is darkened, a click sets the playback position.

### Preparing a set (Prep tab, F4)

1. Drag folders or audio files into the list, or click *Import*.
2. Each track is analyzed in the background:
   - BPM and beat grid;
   - key, in Camelot notation;
   - loudness, used by auto-gain so all tracks play at the same volume;
   - energy, from 1 to 10.
3. In the track info on the right, rate the track, give it a color, write a comment and add it to a playlist.
4. The *TRANSITION* section shows whether the track works after the one on each deck (tempo gap, compatible key or not). If the keys don't match, it suggests a KEY SYNC setting.

**Sources:** Collection, Suggestions, History, your playlists, Mac folders.

A track that has been played is **grayed out** in the list (and marked "played" on the Push) until PushDJ quits. At the next launch, everything is back to normal. The *Played* counter and the history are kept.

**Prep player**: *Listen* (or a double-click) opens a player at the bottom of the tab. It plays in the headphones, without touching decks A and B, and on the speakers if there is no headphone output.
- **Playback and navigation**: PLAY/PAUSE; click or drag the overview to move around; *<< 4 BT* and *4 BT >>* jump 4 beats.
- **Cues**:
  - *CUE* sets the start point;
  - pads **A to H** set a hot cue if it is empty, or jump to it if it exists (right-click or Shift + click deletes it);
  - *MEMORY* adds a memory cue (right-click: deletes the nearest one).
- **Grid**:
  - *BEAT 1 HERE* realigns the whole grid on the white cursor;
  - *Grid <* / *Grid >* shift it by 2 ms (Shift: 0.5 ms).
- **Sending to the decks**: *-> Deck A* / *-> Deck B* load the track, ready to play.

Everything is saved to the collection as you go.

**Planned next tracks**: for each track, you can note the ones you plan to play after it (as many as you like, in order).
- **In Prep**: open the track in the player, select the tracks that will follow in the list, then **+ Play selection after**. You can also drag them onto the player, or right-click a track and choose *Play after "…"*.
- Planned tracks show in the player's **NEXT TRACKS** line:
  - a click opens one in the player, so you can prepare the rest step by step;
  - **x** removes it;
  - a right-click lets you move it.
- In the list, a **→1**, **→2**… badge marks the tracks planned after the one in the player.
- **Live**, when a planned track is loaded on a deck:
  - the **NEXT** line under its title shows the tracks to play next;
  - the loading message lists them;
  - the Push 2 shows them on its display;
  - in the library list, its planned next tracks are **sorted right under it**, with a **↳1**, **↳2**… badge in the deck's color. They go back to their normal place as soon as it leaves the deck. A planned track already loaded on the other deck isn't repeated;
  - in the list (computer and Push), the →n badge marks the tracks planned after the MASTER deck;
  - they move to the top of **Suggestions**, even if tempo or key would keep them out.

**Playlists:**
- **Create**: click **+ New playlist** at the bottom of the left column and give it a name. The number of tracks shows next to each playlist.
- **Add tracks**: select them in the list (Cmd or Shift + click for several), then **+ Playlist** in the top bar. You can also drag them onto a playlist in the left column, or onto **+ New playlist** to create one with them.
- **Remove tracks**: open the playlist, select the tracks, then **Remove from playlist** or the Delete key. They stay in the collection.
- **Rename / delete**: right-click the playlist.

**Key match with the MASTER deck**: the list's *Shift* column gives, for each track:

| Code | Meaning |
|---|---|
| **=** (green) | same key, or its relative: layers as is |
| **H** (blue) | harmonic: neighbor on the Camelot wheel (±1), layers as is |
| **+1**, **−2**… (yellow) | semitones to apply (KEY ± or SYNC + KEY) to be in the same key, within ±1 tone |
| **±3**, **±4** (orange) | same, within ±2 tones: the music changes more |
| gray | too far |

The **Key Shift** button filters the list: 1st click = harmonic + shiftable within ±1 tone, 2nd click = up to ±2 tones, 3rd click = all. The list is then sorted from closest to furthest. On the Push, the COMPATIBLE button cycles from *COMPATIBLE* to *H + 1 TONE*, *H + 2 TONES*, then *all*, and the code shows next to the key.

**Suggestions** lists the tracks that mix well with the MASTER deck: close tempo, compatible key, similar energy. The *Match* column ranks them.

A track that hasn't been prepared yet gets automatic cues:
- the CUE is set on the first audible beat;
- hot cues are set on phrase changes (intro, drop, break…).

Cues, the corrected grid and ratings are saved in `~/Library/PushDJ/collection.xml`, with a backup copy `collection.backup.xml`.

### BPM and grid: analyzed in advance

Each track's grid is computed **in advance**, in the background, as soon as it enters the collection. Loading a deck doesn't run any detection: the deck uses the saved grid. If a track hasn't been analyzed yet, it is analyzed on load, with the same algorithm, and the grid is then saved.

The analysis covers the whole track, not an excerpt:
- **Tempo**: how regular the attacks are across the whole track gives the tempo to a hundredth of a BPM. A round tempo (128.00, 124.50) is kept if it fits just as well, since that is the case for almost every track produced in a DAW.
- **Beats**: each grid line is placed on the start of the kick drum's attack, to within a few milliseconds.
- **Beat or offbeat**: on the beat, the kick adds weight to the lows right after the attack. An open hi-hat or a bass on the offbeat, even if sharper, therefore doesn't shift the grid by half a beat.
- **Beat 1**: where the track changes (an element comes in or drops out) and where it really starts.

**With a Rekordbox grid**, PushDJ keeps Rekordbox's BPM and beat 1, with these corrections:
- **MP3 offset**: on an MP3, Rekordbox's grid falls on average 26 ms too late compared with the audio decoded by the Mac, but the gap varies from one track to another (from 0 to more than 50 ms). The grid is therefore placed on the start of the kick measured in each track, searched within ±75 ms around Rekordbox's grid. Without a clear kick, our own grid is used if it falls within 50 ms of Rekordbox's; otherwise, the nearest attack within ±30 ms. Cues are shifted by the average offset.
- **Offbeat**: some Rekordbox grids sit on the offbeat. When our analysis places the beats half a beat away from Rekordbox's and the kick is clearly heavier there, the grid is moved by half a beat. A quarter-beat gap (syncopated rhythms) isn't enough: Rekordbox's grid is kept.
- **BPM**: Rekordbox's is kept, unless it fits the track clearly worse than the measured tempo, and only for a nearby tempo. A different octave (half, double) is never replaced.

**Continuous mixes**: a DJ mix recorded in one take (over 30 minutes) changes tempo from one track to the next. A fixed-tempo grid can't be right over its whole length: these files aren't analyzed and keep the imported grid.

**Realigning the grid yourself:** on a deck's zoomed waveform, drag the track left or right to bring the white cursor onto beat 1 of a bar, then click **BEAT 1 HERE** (top right of the waveform). The whole grid is realigned on that point, which becomes beat 1, keeping the BPM. The grid is saved to the collection right away.

A grid corrected by hand (BEAT 1 HERE button or GRID page) is never replaced by the analysis. To redo it, use *Reanalyse*.

**Correcting the BPM by ear** (prep player, at the bottom of the tab):
1. Drag the waveform to bring the white cursor onto beat 1 of a bar, then **BEAT 1 HERE**.
2. Bring the cursor onto beat 1 of the **next** bar, then **BAR END HERE**: the BPM becomes 4 beats between the two markers. That's enough to fix an octave or triplet error, but a 10 ms error over a single bar still means ±0.4 BPM.
3. For precision, bring the cursor onto a beat 1 **much further on** (16, 32 bars… the further the better), then **REFINE HERE**. The grid is stretched to land exactly there: over 32 bars, a 10 ms placement error only means 0.01 BPM. You can refine several times, further and further.

The BEAT 1 you set never moves; the grid stretches around it. Without a BEAT 1 set, REFINE HERE starts from the grid's first beat. The result is saved to the collection as a grid corrected by hand.

**BPM by hand**: right-click a track in the list, then *BPM*. You can type it in (*Enter BPM...*) or fix an analysis error in one go: ×2, ÷2, ×2/3 (triplet track counted too fast, for example 145.5 instead of 97) or ×3/2. The shortcuts apply to the whole selection. The grid's beat 1 doesn't move, and the decks where the track is loaded (A, B, prep player) take the new BPM right away. This BPM is no longer replaced by the analysis; *Reanalyse* redoes it.

**PLAY BPM** (track info, Prep tab): the tempo at which you want to **play** the track, for example 140 for a track at 150.
- **- 1** and **+ 1** (Shift: 0.1), click **PLAY AT …** to type it in, **ORIGINAL** to go back to the track's BPM.
- The track **loads straight at this tempo** on decks A and B, in Master Tempo: the pitch doesn't change, as if you had moved the tempo fader. The prep player plays it at this tempo too.
- The grid and the original BPM don't change. In the lists (screen and Push), the BPM shown becomes the play BPM, with an asterisk (`140.00*`). Sorting, BPM filters and compatibility use it too.
- A playing deck never changes tempo when you change the play BPM; only the next load takes it into account. A deck in SYNC follows the MASTER, not its play BPM.

The first time this version starts, the whole collection is reanalyzed in the background. That takes about 5 minutes for 400 tracks; the list shows "analyzing: …" in the meantime.

**Sorting and organizing:** the list sorts on every column, ascending or descending (BPM, key, energy, rating…). Automatic sources organize the collection:
- by tempo range (< 100, 100-115, 115-122, 122-126, 126-130, 130-140, > 140 BPM), sorted by key;
- by Camelot key (1A to 12B), sorted by BPM;
- by energy (low, medium, high);
- by genre.

### Sound quality

Deck audio is processed so it never clicks, whatever you do:
- **Playback**: windowed sinc interpolation (48 points), studio quality. At tempo 0 and at the audio interface's sample rate, samples are played as is.
- **4.5 ms fades** on PLAY, PAUSE, jumps (CUE, hot cue, beat jump), every loop restart and when switching between Master Tempo and direct playback.
- **Smoothed controls**: faders, crossfader, TRIM, EQ (including the OFF buttons), filter, PHONES ONLY, headphone sends and DAW volumes glide instead of jumping.
- **No dropouts while you work in the software**: if the interface is busy (DAW editing, reading a track), the decks keep playing. Audio processing can neither wait for the interface nor slow down on reverb or filter tails.
- The **headphone preview** gets the same playback and the same fades.

An automatic test checks this on a pure sine wave: `PUSHDJ_CLICK_TEST=<folder>` runs about thirty actions in a row and reports any click.

### Importing a Rekordbox library

When you import a folder, PushDJ also looks for Rekordbox data and applies it to the tracks it finds:
- hot cues (A to H) and memory cues;
- grid and BPM, realigned on the audio (see *BPM and grid*);
- key, rating, color, genre, comment;
- playlists, recreated under the name "RB …".

Recognized data:
1. An XML export (Rekordbox: *File → Export Collection in xml format*), placed in the imported folder or in `~/Library/PushDJ/Rekordbox…/`.
2. A USB stick prepared by Rekordbox (`PIONEER` folder).
3. Rekordbox's analysis files on this Mac.

The XML is the most complete source: it is the only one that contains Rekordbox 5 and 6 cues.

**Recordings:**
- **Mix** (REC button on the mixer, or Record on the Push): `~/Music/PushDJ Recordings`, with the list of tracks played (`.txt` and `.cue`).
- **OP-1 input captures**: `Captures` folder, in the same directory.

### Headphone cueing

A deck's **PHONES** button (see *PHONES button A / B*) sends the deck to the headphones only: it leaves the master. Choose the headphone output in *Settings → DJ & controllers*, or on the Push (SETTINGS page, encoder 8).

| Hardware | Setting |
|---|---|
| 4-output audio interface (or DDJ-400) | Master on 1/2, headphones on 3/4 |
| Stereo output only (Mac, headphones) | **Split**: left ear = master, right ear = cue |

In Split mode, both signals are mono. This mode is for preparing and practicing on headphones.

**Automatic, like a DDJ-400:** plug in the Scarlett (speakers) and headphones into the Mac's jack. Within 2 seconds, PushDJ sends the master to the Scarlett and the cue to the headphones:
- CUE, PREVIEW, PHONES;
- CUE / MASTER mix and headphone volume (FILTER/KEY page and BEAT FX on the Push).

Unplug the headphones: the speakers carry on alone on the Scarlett. Plug them back in: the cue comes back. This mode can be turned off in *Settings → DJ & controllers*.

**Two audio interfaces, manual setup (for example a Scarlett 2i2 for the speakers and the Mac's headphone jack):** in *Settings → DJ & controllers*, choose the *SPEAKERS interface* and the *PHONES interface*, then click *Set up speakers + phones*. The *Auto* button makes this choice for you: the Scarlett for the speakers, the Mac's headphone jack for the headphones.
- Plug in the headphones **before** clicking: on recent Macs, the headphone jack shows up as a separate audio device.
- PushDJ creates a macOS "aggregate" device, **PushDJ DJ**: outputs 1/2 = speakers, 3/4 = headphones, with drift correction between the two clocks.
- You can delete it in *Audio MIDI Setup* if needed.

### Sync with the DAW

The decks and the DAW share the same clock:
- **SYNC** locks the deck to the DAW's tempo and phase;
- **MASTER** (or a long press on BEAT SYNC) does the opposite: the DAW follows the deck.

The MASTER deck sets the BPM. A deck in SYNC that you start (PLAY, CUE held, hot cue, turning SYNC on) locks to the deck that is already playing, or to the clock if nothing is playing, whether it is master or not. Started from a stop a little before the beat, it waits silently for that beat and then starts exactly from its cue (see *A typical transition*). Locking happens **on the beat** in normal playback, **on the bar** when it is looping (or on the loop length if it is shorter than a bar; it stays in its loop). So a master started while the other deck is playing locks to it, and the clock follows, without moving the deck that is on air. A deck in SYNC that becomes MASTER keeps the BPM it was playing.

**Automatic MASTER = the deck on air.** On the first PLAY, the deck that plays becomes master. After that, as soon as a deck is the only one heard on the main for 0.3 s (the other one stopped, its fader down, or the crossfader closed on its side), it becomes master. At that moment, **SYNC is turned off on both decks** without changing their BPM. To lock the next track, press SYNC again: the tempo never changes on its own in the middle of a live set. Example: A is master, B is prepared in the headphones in SYNC, then the mix, then A's fader down. B becomes master at the same BPM, and SYNC is turned off. Load the next track on A and press SYNC. A deck that is only in the headphones never takes over. The Push shows "MASTER -> deck B".

**Loading a track never changes the tempo of the one playing.**
- Loading a track on a deck **turns its SYNC off**. If SYNC was on, its tempo fader also goes back to 0 %: the track starts at its original BPM, and you press SYNC again to lock it. Exception: **PREPARE** turns SYNC back on by itself, since that's its job.
- If you load onto the **MASTER** deck while the other deck is playing, MASTER first moves to **the one playing**, whose SYNC is turned off without changing its BPM. Otherwise, when the new track starts, its BPM would become the set's, and the playing track (if it was in SYNC) would change tempo abruptly. The screen and the Push show "MASTER -> deck … (it is playing)" and "SYNC … off (new track)".

The crossfader can also take the DAW output: *DAW: THRU / A / B* setting.

### Sampler and loops (SAMPLER & LOOPS tab of the DJ view)

Below the decks, the **SAMPLER & LOOPS** tab replaces the library (the **LIBRARY** tab brings it back).

- **16 one-shot pads**: these are channels 1 to 16 of the Channel Rack (kick, clap, hat, snare…), the same as the two bottom rows of the Push 2 in DJ mode.
  - A click plays the sound.
  - A right-click lets you change it (sound from the list, built-in kit) or set up the one-shot.
  - You can also drag a sound from the list onto a pad.
- **8 loops** that can be layered and start on the next bar. A click starts or stops a loop without touching the others. Each loop can hold:
  - **a DAW pattern**: create it in the Channel Rack, as in FL Studio, then right-click a loop and choose *DAW pattern*. All its tracks start together;
  - **an audio loop** (Splice, KSHMR, Mac folder): drag it onto a loop, or double-click it in the list.
- **Sync**: everything locks to the **MASTER deck**. The DAW follows its tempo and bars, and audio loops are **always stretched to its BPM** (a 90 BPM loop plays at 128 if the track is at 128). **Pitch doesn't change**: a loop placed from this tab keeps its original key (no transposition to the set's key).
- **Sound list**, as a **tree**:
  - at the root, one folder per source: **KSHMR Vol. 4** (the pack bundled with FL Studio, added automatically: about 6,900 sounds, including 3,500 loops), **Splice**, and your folders (**+ Folder**);
  - a click on a folder opens it; the **< BACK** line (or the clickable path above the list) goes up. Each folder shows its number of sounds and loops;
  - each sound shows the type, the category (kick, clap, drums, top, fx…), the BPM, the key and the pack;
  - a click previews the sound in the headphones. **A loop already previews at the MASTER's BPM**, without changing pitch, as it will play once launched;
  - search ("kick", "125", "Am"…) covers the open folder and all its subfolders; at the root, everything;
  - right-click a sound: *Open its folder here* (handy after a search).

**Splice connector**: PushDJ reads the local library of the Splice app, that is, its `sounds.db` database (read-only, on a copy) and the `~/Splice/sounds` folder. It takes the BPM, key, type (loop or one-shot), tags and pack from there.
- Splice has no public API: only sounds **downloaded** in the Splice app are available. To add one, download it in Splice, then click **Rescan**.
- A sound without Splice info is described from its file name: `drum_loop_127_Am`, or FL Studio pack names such as `KSHMR Synth Bass Loop 35 (130, E)`, `Drum Loop 01 - 80BPM` or `Zedd - 126 BPM - …`. In a name with spaces, a plain number ("Kick 82") isn't taken for a tempo.

**Planning transitions while practicing**: the **AFTER A** / **AFTER B** button in a deck header notes that its track can follow the one on the other deck. It is the same planned next track as in Prep; a second click removes it. Right-clicking a track in the list also offers *Play after "…"* (the MASTER deck's track).

### A track you haven't prepared (STREAM button)

The library's **STREAM** button (DJ view) opens a window with two tabs.

**On demand**: search YouTube or SoundCloud, then download to `Music/PushDJ Streams`. The track is then loaded and analyzed like a regular file (about 5 to 15 s in total).
- Double-click a result: loads the track on the free deck.
- You need to install `yt-dlp`, plus `ffmpeg` for formats macOS can't read: `brew install yt-dlp ffmpeg`.
- Protected tracks (DRM), like many major-label titles on SoundCloud, can't be downloaded.

**Live capture** (macOS 14.2 or later): the audio of an app (Spotify, Chrome, Safari…) is recorded live into a **LIVE deck**.
- During capture, the app is muted on the speakers. You only hear it through the deck, which starts stopped, in the headphones, with the volume at 0.
- The deck plays **behind** the recording. The header shows the **lead** (+12.3 s) and, if the deck plays faster than the original, the time before it runs out. The longer you wait before PLAY, the more margin you have. If playback catches up with the recording, the deck shows WAITING and resumes as soon as audio arrives.
- BPM, grid, key and auto-gain arrive after about 6 s and keep refining as long as the deck isn't on air. SYNC, cues, loops and Beat FX work on what has already been captured.
- **Spotify**: choose the track in Spotify. PushDJ takes it back to the start, plays it, picks up the title, artist and duration, then stops the capture at the end of the track and pauses Spotify.
- Stopping the capture leaves the app **muted**, so what comes next doesn't go out on the sound system. *Release sound to…* frees it.
- The first time, macOS asks for permission to record audio (*System Settings → Privacy & Security*), and for Spotify, permission to control it.
- The captured track stays in memory (12 min maximum) and isn't saved to disk.

Both options are for personal use: Spotify's and YouTube's terms forbid capturing or downloading, and a personal subscription doesn't cover public playback. For a public set, use a purchased file (Beatport, Bandcamp…).

## OP-1 (optional)

Plug the OP-1 in over USB and switch it to **CTRL** mode (COM key). PushDJ recognizes it automatically.

| OP-1 control | Action | With Shift |
|---|---|---|
| Blue encoder | Deck A filter | A's LOW |
| Green encoder | Deck B filter | B's LOW |
| White encoder | Crossfader | Beat FX level |
| Orange encoder | OP-1 input volume | Beat FX type |
| T1 / T4 | PLAY deck A / deck B | |
| T2 / T3 | SYNC deck A / deck B | |
| ◀ / ▶ | Beat FX ON / Beat FX target | |
| REC | Captures the OP-1's last 4 bars into a sample, locked to the grid | |
| PLAY / STOP | Starts (on the next bar) / stops the MIDI clock | |
| Keyboard | Plays the selected Channel Rack channel | |

**MIDI clock:** PushDJ sends the set's tempo to the OP-1 (and to the OP-Z and OP-XY), at 24 pulses per quarter note. The OP-1's sequencers therefore follow the mix, even when the tempo changes. To add another MIDI output, go to *Settings → DJ & controllers → MIDI clock outputs...*.

**OP-1 audio:**
- **OP-1 Field**: it is a USB audio interface. PushDJ automatically routes its audio into the AUX channel of the mix.
- **Original OP-1**: connect its jack output to an input on your audio interface, then choose the input pair in *Settings → DJ & controllers*.

The AUX channel goes through the crossfader and the Beat FX, and can be cued in the headphones. If captures are late or early, compensate with *Capture latency*.

The CC numbers used are those of the OP-1's CTRL mode. They haven't been checked on the device yet.

## Pioneer DDJ-400 (optional)

| Control | Action |
|---|---|
| PLAY/PAUSE, CUE | Playback, Pioneer-style CUE (paused: sets the cue; held: preview) |
| BEAT SYNC | Sync; long press = the DAW follows this deck; Shift = tempo range (±6/10/16/25 %) |
| Jog | Top = scratch (vinyl mode), side = pitch bend, Shift = fast search |
| TEMPO | Deck speed (direction can be inverted in the settings) |
| LOOP IN / OUT / RELOOP-EXIT | Manual loops |
| CUE/LOOP CALL ◀ ▶ | Goes to the previous / next memory cue; active loop: ÷2 / ×2 |
| Shift + CALL ▶ / ◀ | MEMORY (adds a memory cue) / DELETE |
| Shift + headphone CUE | Quantize |
| HOT CUE pads | Set / recall A to H (Shift = delete) |
| BEAT JUMP pads | Beat jumps |
| BEAT LOOP pads | Loops from 1/4 to 16 beats |
| SAMPLER pads | Play the first 16 Channel Rack channels (Shift = select the channel) |
| TRIM, EQ, CFX, faders, crossfader | DJ mixer |
| Headphones | Headphone level and CUE / MASTER mix |
| BEAT FX | Echo, Reverb, Roll, Trans, Flanger, Filter; beats, channel, level, ON |
| BROWSE | Turn = browse, press = preview, Shift = change source folder |
| LOAD | Loads the selected track on the deck |

<p align="center">
  <a href="assets/logo.svg"><img src="assets/logo.svg" alt="ModFM2" width="560"></a>
</p>

<p align="center"><b>A deep, moving-texture synthesizer firmware for the M-VAVE FM-1: one voice you can open all the way up.</b></p>

<p align="center">GPL-3.0 · built on <a href="https://github.com/charlesvestal/fm1-base">fm1-base</a> and Felucca by Leo Kuroshita / Hügelton Instruments · sound modules from Émilie Gillet's open-source Mutable Instruments code</p>

<p align="center">
  <a href="https://joshcowley.github.io/FM1-Phase-2/install/"><b>Install from your browser</b></a> ·
  <a href="https://joshcowley.github.io/FM1-Phase-2/">Project page</a> ·
  <a href="https://joshcowley.github.io/FM1-Phase-2/manual/fm1.html">Manual</a> ·
  <a href="prebuilt/modfm2-2.52/">Firmware files</a> ·
  <a href="firmware/fm1/rack/README.md">Developer log</a> ·
  <a href="https://github.com/JoshCowley/FM1-Phase-2/issues">Report a bug</a>
</p>

FM1 Phase 2 turns the FM-1 into **a polyphonic synth voice built for sound design and movement**: up to six voices across both of the FM-1's processor cores, a source → shaper → filter → amp chain built from **Braids, Rings and Plaits' wavetable engine**, two modulator slots (**Peaks, Tides, Grids** and a Maths-style **FUNC**), three LFOs, a four-lane **modulation sequencer**, a Euclidean **GATE PATTERN** generator, a **12-route modulation matrix** with a "via" on every route, and two effect slots (delay, reverb, chorus) into a master EQ, compressor and limiter. Every one of the **45 factory presets** puts a **macro on each of the four knobs** that drives four to eight parameters at once, from gentle movement at the bottom of its travel to glitch or wash at the top. On top of that: **JAM**, a perform mode that turns the upper keys into twelve playable effects moves; **scale chords, STYLE and RHYTHM**, which can play chords, a bass line and an arpeggio on three MIDI channels at once; a 64-step note sequencer with banks and a song; a **six-lane drum track** whose kick can **pump the synth like a sidechain compressor**; **USB audio in and out**; and full **MIDI in and out** with clock.

> **ModFM2** is the new name for FM1 Phase 2. **2.50 works on newer FM-1s too** (the UC25HQ80 flash, `0xB36014`): the same sound as 2.49, rebuilt on an fm1-base that accepts both flash chips and sets up the newer screen.
>
> **Status: 2.52, pre-release.** Every build passes fm1-base's build checks and the project's computer tests (sound renders, timing, the simulator's page scripts). Hardware testing so far is on the author's own FM-1; 2.49's preset changes respond to the author's on-device listening notes; 2.49 itself has been tested on a computer only. If you try it, please [open an issue](https://github.com/JoshCowley/FM1-Phase-2/issues) with what you heard and saw: crackles, the CPU figure in the top strip, any page that misbehaves. Your saved user presets are kept across updates.

## Contents

1. [Why FM1 Phase 2: a synth, not a groovebox](#why-fm1-phase-2-a-synth-not-a-groovebox)
2. [What's new in 2.52](#whats-new-in-252)
3. [Screenshots](#screenshots)
4. [Features](#features)
5. [Install](#install)
6. [Your first sound in 60 seconds](#your-first-sound-in-60-seconds)
7. [The controls](#the-controls)
8. [MIDI and USB audio](#midi-and-usb-audio)
9. [Compatibility](#compatibility)
10. [Troubleshooting](#troubleshooting)
11. [Specifications](#specifications)
12. [Building](#building)
13. [Contributing](#contributing)
14. [Credits and thanks](#credits-and-thanks)
15. [Licence](#licence)

## Why FM1 Phase 2: a synth, not a groovebox

Most custom firmware for the FM-1 turns it into a **groovebox**: several tracks, a drum machine, patterns and songs (SLOOP, Clipper, Groove OS, Hortator, GR!MM, Melodee and others do this well). FM1 Phase 2 deliberately goes the other way. It spends the FM-1's processor, memory and screen on **one deep, editable instrument**: fewer tracks, much more inside the sound.

- **Everything is editable.** Every module has its own pages, every parameter is on a knob, and the module in each slot can be swapped. Nothing is a fixed "engine with four controls".
- **Modulation is the point.** Three LFOs, two modulator modules, MSEQ, two gate lanes, velocity, key, random, the envelopes, the four macros and the drums' kick can all move anything, through a 12-route matrix where each route can be scaled by a second source.
- **Sounds that move on their own.** The factory bank is built around textural movement: hold a chord with your hands off and the sound keeps evolving; turn a knob and it travels from subtle to wild.
- **Drums are there to drive the synth, not replace it.** The drum track is deliberately simple (six lanes, 16 steps, four kits), and its kick doubles as a **sidechain trigger** for a pumping synth.

## What's new in 2.52

- **A new factory bank of 50 presets,** replacing the 45: keys, plucks, bells and mallets, basses, pads, leads and textures, built around WAVE, Braids and Rings with the filter always in the chain. Each knob opens from clean: K1 tone, K2 movement, K3 space, K4 grit. Saved settings and user slots carry over.
- Same engine as 2.51 (the lower-quality, lower-CPU build), and runs on newer FM-1s too.

## In 2.51

- **Lower sound quality for less CPU,** so chords with the drum track running overload less. Voices whose oscillator shape allows it, and the tonal drums (kick, struck drum, bell), run at 24 kHz. Audio is processed in 96-frame blocks. On a computer this is 21 to 26% less DSP work across the 45 presets with 4 to 6-note chords and drums; it has not yet been measured on an FM-1. Presets that can't run at half rate (vowels, Rings, SAW SWARM) save less.
- **The sound:** levels match within about 0.5 dB in nearly all cases, the top end rolls off a little earlier, and a little more high-frequency grit (from the half-rate voices) sits above 16 kHz.
- Built on the same fm1-base as 2.50, so it runs on newer FM-1s too.

## In 2.49

- **19 factory presets revised from on-device listening.** Many sounds were too bright, harsh or boxy, and some too loud.
  - **Tweaked**: WARM PAD, SILK STRINGS, WAVE PAD, VOX PAD, VOWEL PAD, TIDE PAD, HORN SECT, SHIMMER PAD, ROTARY ORGAN, SANSULA, MOOG BASS and WAVE BASS: darker and less harsh, WAVE BASS with more low end and fewer boxy mids, WARM PAD, VOX PAD and TIDE PAD quieter, and knob ranges widened or narrowed where they did too much or too little.
  - **Redone**: TINE EP (soft tine), E PIANO (glassy DX-style), SOFT PIANO (felt upright on Rings' strings), TONEWHEEL (drawbar organ), KALIMBA (damped metal tine), MBIRA (buzzing ring-modulated tine) and FLUTE (near-pure tone with breath and a late vibrato).
  - **Unchanged**: the other 26 presets render sample for sample as in 2.48, and no changed preset is louder than before.

## In 2.48

- **WAVE, a new sound source**: Plaits' wavetable engine (MIT), four banks of 8 × 8 waves, scanned by SCAN X, MORPH Y and BANK, with its own AD envelope routable to X, Y, pitch and level, bit and rate reduction, and its own page picture and HOME icon.
- **Six new wavetable presets**: WAVE PAD, WAVE KEYS, WAVE LEAD, WAVE BASS, WAVE DRONE, WAVE TEXTURE (the bank stays at 45 plus INIT).
- **Clouds removed.** It overloaded the FM-1 in real use, so its pages and settings are gone; a saved sound that used it loads with that effect slot empty. JAM's twelve moves are rebuilt on the delay, reverb, chorus and filter.
- **Lighter**: the firmware image is 530 KB (from 566 KB) and static RAM use 89.7 KB of 98.3 KB (from 93.3 KB).

<details>
<summary><b>2.40 to 2.47</b></summary>

| Version | What changed |
| --- | --- |
| **2.47** | The two cores' split set back to 2.42's arrangement, which measured best on the FM-1 bench. |
| **2.43–2.46** | Core-balancing experiments, a quarter less working memory, Clouds lighter in several steps (later removed in 2.48). |
| **2.42** | Space-saving pass: 24 KB smaller and 6 KB more RAM, with every preset sample-for-sample unchanged. |
| **2.41** | The synth about 10 % lighter; HOME's sliders in two rows with bigger icons. |
| **2.40** | **KICK PUMP** (the kick ducks the synth) and the matrix source **PUMP**; deeper kicks and hats with sizzle; live chord changes that only retrigger the notes that changed; HOME icons that move with their modules; chord name and notes on HOME; sequencer recording that lands on the right step. |

The full, dated record of every change is in [`firmware/fm1/rack/README.md`](firmware/fm1/rack/README.md) and each `prebuilt/phase2-X.YY/README.md`.
</details>

## Screenshots

Screens from the FM-1's own display code, captured in the computer simulator (240 × 240, shown at 1:1).

| | | |
| :---: | :---: | :---: |
| <img src="web/manual/img/fm1-matrix.png" width="240" alt="The modulation matrix"><br>**MATRIX**: 12 routes, each with a via | <img src="web/manual/img/fm1-style.png" width="240" alt="STYLE"><br>**STYLE**: chords, bass and arpeggio on three channels | <img src="web/manual/img/fm1-rhythm.png" width="240" alt="RHYTHM"><br>**RHYTHM**: Euclidean rings for bass, chord and arp |
| <img src="web/manual/img/fm1-mseq.png" width="240" alt="MSEQ"><br>**MSEQ**: four modulation lanes | <img src="web/manual/img/fm1-func.png" width="240" alt="FUNC"><br>**FUNC**: Maths-style slopes and a mixer | <img src="web/manual/img/fm1-lfotgt.png" width="240" alt="LFO targets"><br>**LFO targets**: two direct targets per LFO |

## Features

### The sound chain

| Slot | Choices |
| --- | --- |
| **Source** | **Braids** (33 shapes: saws, triple and swarm oscillators, sync, vowels and formants, FM, wavetables, crushed and noisy shapes), **WAVE** (Plaits' wavetable engine) or **Rings** |
| **Shaper** | **Rings** (STRING, FM VOICE, STR+VERB) or empty |
| **Filter** (always there) | One state-variable filter per voice: LP, BP, HP, LP24, notch, peak; drive, saturation, audio-rate FM, its own ADSR, key and velocity tracking. **Hold ENV and turn K1 on any page to sweep it** |
| **MOD A, MOD B** | **Peaks** (envelope or LFO), **Tides** (slope generator), **Grids** (pattern-map triggers), **FUNC** (two slopes, two inputs and a mixer, after Make Noise's Maths), or empty |
| **FX 1, FX 2** | **Delay** (ping-pong, mono, tape, tempo-synced), **reverb** (plate, hall, shimmer), **chorus** (chorus, flanger, vibrato) |
| **AMP** | Envelopes, voice mode, up to 6 voices |
| **Master** | EQ, compressor and limiter |

### Modulation

- **12-route matrix**, each route with an amount and a **via** (a second source that scales it: "harder notes modulate more"). View it by route or **by target** ("what moves the cutoff?").
- **Sources**: the four macros, velocity, key, random, two envelopes, MOD A and MOD B's outputs, **three LFOs** (six shapes, tempo sync, fade, phase, one-shot, two direct targets each), **MSEQ** (four 16-step modulation lanes), **GATE PATTERN** (two Euclidean gate lanes that can also retrigger the LFOs and modulators) and **PUMP** (the kick's sidechain curve).
- **LEARN**: hold SEL and EDIT, then turn any parameter's knob to link it to a macro or any other source; how far you turn sets the amount.
- **The knob layer**: each preset's K1–K4 are macros that each move several parameters, beyond the 12 matrix routes.
- **UNDO**: hold EDIT to step back through your last 16 changes.

### JAM: a perform mode

Tap **FX** twice and the upper 12 keys become **moves** while the lower keys keep playing notes: GRAIN DELAY, STUTTER 1/8, 1/16 and 1/32, REVERSE SCRUB, TAPE STOP, WASH, FREEZE PAD, GLITCH, FILTER DIVE, FILTER RISE and CRUSH. Each move holds or latches, follows velocity, stacks with the others and follows the tempo or MIDI clock. When you let go, the sound is exactly its own again; nothing is written into the preset.

### The drum track and KICK PUMP

The FM-1 is played as a synth first, but it **does have a drum sequencer** for rudimentary drums alongside it:

- **Six lanes** (kick, snare, closed hat, open hat, clap, perc), **16 steps**, per-step force, ratchet, chance and nudge; each lane its own length and division for polymeter.
- **Four kits** (909 ISH, 808 ISH, LO-FI, SPARSE) from trimmed Braids drum voices, with tone, pitch, decay, level, pan and FX send per lane.
- **Patterns A–H** that switch at the bar line, swing, and generators (Euclid, four-on-the-floor, backbeat, offbeat, 16ths, random, break).
- **MIDI per lane**: send each lane as a General MIDI drum note, play the lanes from channel 10, or both.
- **KICK PUMP, the drums as a sidechain**: every kick ducks the synth, sidechain-compressor style, locked to the kick whatever the tempo. DEPTH, RELEASE (in ms, or 1/16, 1/8, 1/4 of the tempo or MIDI clock), SHAPE, and TARGET (the dry synth so effect tails ring on, the synth after its effects, or both). The same curve is the matrix source **PUMP**, so the kick can also open a filter, push a reverb or move anything else in the patch.

### Chords, bass and arpeggio, for the FM-1 and for your other synths

- **Scale chords**: scale, root, chord type and voicing on one page, strum and humanise, a seven-key chord zone and a bass zone.
- **STYLE**: hold a chord and the FM-1 plays **chord voicings on one MIDI channel, a bass line on a second and an arpeggio on a third**, with style-based preset rhythms. Each layer can play the FM-1's own sound, send to an external synth, or both (two taps on SEL or ARP switch the internal sound, three taps the send).
- **RHYTHM**: Euclidean ring generators for the bass, chord and arp layers (hits, steps, rotate, chance, mutate).
- **Arpeggiator** with a Turing-machine mode.
- **13 tunings**.

### The sequencer

Eight banks (A–H) of up to 64 steps, each step holding up to six notes with their own length, dynamics and articulation, plus ratchet, nudge, slide and chance. A piano roll, step entry and live recording with count-in and click, spice and pattern generators, a 16-row song with transpose, and a lasso for editing notes as a group.

### The screen

HOME shows the sound as its **signal path**: a tile for every stage in use, in order, with a row of modulation tiles above and lines and pulses running to whatever they move. Every module has its own colour, shared by its tile, its page and its lines. Each module page has a live picture of what it is doing (the filter's spectrum, the delay's echoes, the wavetable's scan position). **DAYLIGHT** mode (two taps on GLO) gives a high-contrast screen for playing outdoors.

### Memory and safety

50 factory presets plus INIT and **15 user slots** with names and categories, a library to browse, copy and rename them, and saved drum kits and sequencer banks. An optional **VOICE GUARD** drops a voice instead of glitching when the processor is overloaded (off by default, so every preset plays its full voices).

## Install

> Custom firmware is installed **at your own risk**. FM1 Phase 2 is not affiliated with or endorsed by M-VAVE, Mutable Instruments or Hügelton Instruments. You can always go back to the official firmware (below).

### From the browser (recommended, Mac, Windows, Linux or ChromeOS)

1. Connect the FM-1 **directly** to your computer with a **USB data cable** (no hub), and switch it on. Close any DAW or browser tab that uses MIDI.
2. Open **[joshcowley.github.io/FM1-Phase-2/install](https://joshcowley.github.io/FM1-Phase-2/install/)** in **Chrome or Edge** and allow MIDI when asked.
3. Press **Install** and keep the cable in until it says it's done. The FM-1 restarts into FM1 Phase 2.

The installer is fm1-base's open-source web installer. It checks the package's identity before writing, and the same page has a **Back to the stock firmware** section.

### Other ways

- **Mac script**: [`prebuilt/modfm2-2.52/install_modfm2-2.52.sh`](prebuilt/modfm2-2.52/install_modfm2-2.52.sh) checks the package's SHA-256, fetches fm1-base's installer at a fixed version and installs over USB MIDI. Put the script and `fm1ph2-2.50.fwsc` in the same folder, then run `sh install_modfm2-2.50.sh`.
- **By hand, any computer with Python**: `python3 fm1-base/tools/fm1_install.py fm1ph2-2.49.fwsc` (needs `pip install mido python-rtmidi`).
- **Any other FM-1 installer** that accepts a `.fwsc` package: the file is [`prebuilt/modfm2-2.52/fm1ph2-2.52.fwsc`](prebuilt/modfm2-2.52/fm1ph2-2.52.fwsc), SHA-256 in `fm1ph2-2.50.fwsc.sha256`.

### Going back

- **To the official firmware**: the installer page's *Back to the stock firmware* section (download M-VAVE's `FM-1.fwsc`, choose it, install), or M-VAVE's own updater, **M-UPGRADE** (m-vave.com → Downloads → PC Software).
- **To an earlier FM1 Phase 2**: every release's package is kept in [`prebuilt/`](prebuilt/); install it with the Mac script or `fm1_install.py`.

### Rescue

- **It doesn't start after an install**: switch it off and on. After two failed starts the FM-1 comes up in a safe mode (USB on, no audio) that accepts an install; run the installer again.
- **Still nothing**: after four failed starts the chip's own update mode takes over, and M-UPGRADE can restore the official firmware.
- **An install was interrupted**: plug straight in (no hub), close other MIDI apps, and install again.

## Your first sound in 60 seconds

1. Turn **PRESET** to choose a sound; **ALGORITHM** jumps a whole category (pads, keys, thumb pianos, leads, basses, textures).
2. **Hold a chord** and leave it: most presets keep moving on their own.
3. Turn **K1** slowly from one end to the other, then K2, K3 and K4. Each is a macro: gentle low down, glitch or wash near the top.
4. Tap **FX twice** for JAM and press the upper keys while you hold notes with your other hand.
5. Tap **SEQ twice** for the drum grid, hold **SEL** and turn **ALGORITHM** left to load a beat, and press **PLAY**.
6. On the drum pages, find **KICK PUMP** (hold SEL and turn SELECT) and raise **DEPTH**: the synth now pumps with the kick.
7. Press **SAVE** twice to keep your version in a user slot.

## The controls

| Control | What it does |
| --- | --- |
| **PRESET** | Presets: factory, then yours (loads when you stop turning) |
| **ALGORITHM** | Jump a category on HOME; open the module picker on a module page |
| **SELECT** | Voices (1–6) on HOME; the page within a module; the row in the matrix |
| **K1–K4** | The four macros on HOME; the page's four parameters elsewhere |
| **HOME** | HOME; tap again for RACK, an overview of every slot |
| **EDIT** | The source; hold for **UNDO**; with SEL held, **LEARN** |
| **ENV** | AMP, then the FILTER, then the shaper; hold and turn K1 for the filter sweep |
| **LFO** | LFOs, GATE PATTERN, MOD A, MOD B, MSEQ; two quick taps for the **MATRIX** |
| **FX** | FX 1, FX 2, JAM; two quick taps for **JAM** on or off |
| **SEL** | Scale and chords; two taps: chords on/off; three taps: chord send on/off |
| **ARP** | The arpeggiator; two taps: its internal sound on/off; three taps: its send on/off |
| **SEQ** | The sequencer; tap again for the drum pages; hold for the step layer |
| **GLO** | Global settings; two taps for DAYLIGHT |
| **SAVE**, **PLAY**, **REC**, **OCT− / OCT+** | Save, transport, recording, octave |

The [manual](https://joshcowley.github.io/FM1-Phase-2/manual/fm1.html) covers every page.

## MIDI and USB audio

- **MIDI in and out** over USB: notes with velocity, the four macros on **CC 20–23**, the filter sweep on **CC 74**, program change (optional), sustain and pitch bend, and MIDI clock in.
- **Chords, bass and arpeggio out** on three channels you choose (GLOBAL › LAYER MIDI CH); drum lanes out as General MIDI drum notes on channel 10.
- **USB audio**: the FM-1 shows up as an audio device ("FM1 PHASE 2"). Record it straight into your computer or phone, and play the computer's audio through the FM-1, with no driver.

## Compatibility

| | |
| --- | --- |
| **Device** | M-VAVE FM-1, original and newer units |
| **Flash chip** | Both: the original Puya P25Q80 (`0x856014`) and the UC25HQ80 (`0xB36014`) in FM-1s sold since autumn 2026. Builds before 2.50 only knew the first: on a newer FM-1 their saves stayed in RAM and they refused updates |
| **Installer browser** | Chrome or Edge (desktop) on macOS, Windows, Linux or ChromeOS: anything with Web MIDI and SysEx |
| **Not supported** | Safari and Firefox (no Web MIDI SysEx), USB hubs during an install, charge-only cables |
| **Cable** | A USB data cable, plugged straight in |
| **Other installers** | Any tool that writes a standard FM-1 `.fwsc` package |

## Troubleshooting

**The installer doesn't find the FM-1.** Use a data cable, plug straight in, close DAWs and other MIDI tabs, allow MIDI in the browser, and reload the page. If the FM-1 is running another custom firmware under another name, the installer's "Is the FM-1 under another name?" list lets you pick it.

**Crackles or glitches on a heavy preset.** Lower the voices with SELECT on HOME, or turn on VOICE GUARD in GLOBAL › CPU + MEMORY. The CPU figure in the top strip shows the load.

**A knob seems to do nothing.** On HOME the knobs are macros: each moves its own set of parameters, and some act mainly at one end of their travel. The name under each slider says what it moves.

**The drums don't play.** A fresh grid is empty: hold SEL and turn ALGORITHM left on the drum grid to load a beat, then press PLAY.

**No pump.** KICK PUMP is off by default (DEPTH 0) and needs the kick lane to play.

## Specifications

| | |
| --- | --- |
| **Voices** | Up to 6, rendered across both processor cores |
| **Sources** | Braids (33 shapes), WAVE (Plaits wavetables, 4 banks of 64), Rings |
| **Shaper and filter** | Rings; a multimode filter per voice, always in the chain |
| **Modulators** | Peaks, Tides, Grids, FUNC; 3 LFOs; MSEQ (4 × 16 steps); GATE PATTERN (2 Euclid lanes); 2 envelopes; PUMP |
| **Matrix** | 12 routes with amount and via, plus the knob layer and two direct targets per LFO |
| **Effects** | Two slots of delay, reverb or chorus; master EQ, compressor and limiter |
| **Presets** | 50 factory + INIT, 15 user slots |
| **Performance** | JAM (12 moves), scale chords, STYLE, RHYTHM, arpeggiator with Turing mode, 13 tunings |
| **Sequencer** | 8 banks of up to 64 steps (6 notes a step), 16-row song, live and step recording |
| **Drums** | 6 lanes × 16 steps, 4 kits, patterns A–H, generators, KICK PUMP |
| **MIDI** | USB MIDI in and out, clock in, three layer channels out, GM drums on channel 10 |
| **USB audio** | In and out |
| **Firmware** | 529,540 B image; package `fm1ph2-2.52.fwsc`, identity FM-1_79025200 |

## Building

The firmware is an [fm1-base](https://github.com/charlesvestal/fm1-base) app in [`firmware/fm1/rack/`](firmware/fm1/rack/) (configuration in `fm1.toml`). It needs a checkout of [pichenettes/eurorack](https://github.com/pichenettes/eurorack) beside this repo and JieLi's toolchain (Linux x86-64, or Docker on a Mac); `sh firmware/tools/build_packages.sh` fetches everything at fixed, hash-checked versions and builds the packages. The engine also builds for the computer (`build_host.sh`) for the sound and timing checks in `rack_host`, and fm1-base's host simulator runs the page scripts (`sim_*.txt`). The project page and installer are built by [`site/make_pages.py`](site/make_pages.py) into the `gh-pages` branch.

## Contributing

- **Issues**: bugs, crashes (a photo of the screen helps), crackles, CPU readings and sound feedback are all welcome.
- **Pull requests**: welcome; please describe how you tested.
- Contributions are accepted under GPL-3.0.

## Credits and thanks

- **Émilie Gillet**: the Mutable Instruments module code (Braids, Rings, Plaits' wavetable engine, Peaks, Tides, Grids) and stmlib. This project is not affiliated with or endorsed by Mutable Instruments.
- **Charles Vestal**: fm1-base, the FM-1 platform, its installer and its host simulator.
- **Leo Kuroshita / Hügelton Instruments**: Felucca and felucca-bsp, the board layer everything here stands on.
- **isod89**: SLOOP and Clipper, whose ideas shaped the sequencer workflow (rebuilt from their descriptions; no code used) and whose README this one follows.
- **IBM Plex Sans Condensed** (SIL Open Font License) for the screen's type.
- Every FM-1 custom-firmware developer who showed what this little synth can do.

## Licence

**GPL-3.0** (see [`LICENSE`](LICENSE)). The Mutable Instruments module code and stmlib are MIT ([`LICENSE-MUTABLE-MIT.txt`](LICENSE-MUTABLE-MIT.txt)); Grids and the Felucca platform are GPL-3.0; fm1-base's app template is MPL-2.0. Each body of code and its licence is listed in [`NOTICE.md`](NOTICE.md). No warranty.

"Mutable Instruments" is a registered trademark of its owner; module names are used only to say where the code comes from. M-VAVE and FM-1 are trademarks of their respective owners.

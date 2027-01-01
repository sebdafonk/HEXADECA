# Akai Fire

The standalone HEXADECA can drive an Akai Fire in both directions: its pads do what the keys and pads of the panel do and show their colours, its knobs turn the encoders, and its screen shows the track, the page and the six settings. Nothing changes on the Fire itself (no firmware). The VST3 leaves the Fire to the DAW.

**Only tested without the device** (simulated presses, computed colours and screen). The pictures are what HEXADECA sends; real LEDs will look a little different.

## Turning it on

1. Plug the Fire in and close any program that uses it (FL Studio, a DAW).
2. In the standalone HEXADECA: right-click **PROJECT**, then tick **Akai Fire** (under Interface).

The choice is remembered. HEXADECA opens the Fire on its own: if the Fire is also ticked in the audio/MIDI settings, HEXADECA unticks it.

## Layout

Right-click on PROJECT > **AKAI FIRE HELP** shows every control of the Fire and what it does.

![AKAI FIRE HELP](akai-fire/fire-help.png)

| Fire | HEXADECA |
|---|---|
| Left, rows 1 and 2 | Tracks T1 to T16: press selects (and plays, as on screen), SHIFT mutes, ALT solos |
| Left, rows 3 and 4 | The 16 pads of the hardware panel |
| Right, row 1 | NO, YES, -, MIX, SKIN, SAVE, RELOAD, PRESET |
| Right, row 2 | SRC, AMP, LFO, FX1, FX2, -, TAP, CLICK |
| Right, row 3 | BANK, PTN, PART, CHAIN, -, REC1, REC2, REC3 |
| Right, row 4 | A, B, FREEZE, FILL, -, MODE (pad mode), CHROM, PAGE |

A press on the Fire is a click on the same key, so SHIFT does what it does on screen. The keys take the accent colour chosen in the SKIN menu. Menus that open on screen (SKIN, PART, PRESET) are then used with the mouse.

| Control of the Fire | Does |
|---|---|
| PLAY, STOP | Transport (with SHIFT: clear, paste) |
| REC (round) | Grid rec (with SHIFT: copy; with ALT: live rec) |
| ALT + pad | Right click: selects the step, for parameter locks |
| 4 knobs | Encoders A to D (SHIFT: fine) |
| MODE, or ALT held | The knobs turn E, F, track level and master |
| SELECT | Tempo |
| NOTE, DRUM, PERFORM | CHROM, TRACKS, FILL |
| GRID left and right | Previous or next track page: SRC, AMP, LFO, FX1, FX2. With ALT: the PAGE key (next 16 steps) |
| MUTE/SOLO, the four buttons left of the pads | Mute the four tracks around the selected one (ALT: the other four of its eight); SHIFT + button: solo. The bar beside each is dim green when the track plays, red when muted, bright green in solo |
| PATTERN/SONG | PTN; SHIFT + PATTERN/SONG: METRONOME |
| Lamps | PLAY, STOP, REC, SHIFT and PATTERN/SONG light with the state of HEXADECA |

## The screen of the Fire

Track and pattern on top, then the page and the tempo, the six settings with their names (a locked value when a step is selected), the messages of HEXADECA, and the 16 steps of the page with the playhead at the bottom.

### SRC page

![Screen: SRC page](akai-fire/fire-screen-tracks.png)

### AMP page

![Screen: AMP page](akai-fire/fire-screen-amp.png)

### A knob turned on a selected step

![Screen: A knob turned on a selected step](akai-fire/fire-screen-step-lock.png)

### Playing

![Screen: Playing](akai-fire/fire-screen-playing.png)

## The modes

### TRACKS

![TRACKS on the Fire](akai-fire/fire-tracks.png)

### Grid rec: the steps

![Grid rec: the steps on the Fire](akai-fire/fire-steps.png)

### CHROM

![CHROM on the Fire](akai-fire/fire-chrom.png)

### SLICE (a track without slices: dark)

![SLICE (a track without slices: dark) on the Fire](akai-fire/fire-slice.png)

### SLOT

![SLOT on the Fire](akai-fire/fire-slot.png)

### FREEZE

![FREEZE on the Fire](akai-fire/fire-freeze.png)

### Scenes (A)

![Scenes (A) on the Fire](akai-fire/fire-scenes.png)

### PTN

![PTN on the Fire](akai-fire/fire-patterns.png)

### BANK

![BANK on the Fire](akai-fire/fire-banks.png)

### CHAIN

![CHAIN on the Fire](akai-fire/fire-chain.png)

## Checking without the device

`-DDECATRACK_BUILD_FIRE_CHECK=ON` builds `decatrack_fire_check`, which drives the real editor with Fire messages and writes these pictures (see `tools/fire`).

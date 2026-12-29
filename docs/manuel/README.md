# HEXADECA: user manual

HEXADECA is a sampler and sequencer with **16 audio tracks** (T1 to T16), available as a **VST3** plugin and a **Standalone** application for 64-bit Windows.

This manual describes the version of 21 December 2026 (16 tracks, MIDI machine), with the panel layout of 22 December 2026 and the Octatrack behaviour option and Set export of 29 December 2026. The screenshots show the demo project.

## Contents

1. Installation
2. Getting started
3. The window
4. Samples and slots
5. Sequencer
6. Sound settings
7. P-locks, conditions and micro-timing
8. Slices and time-stretch
9. Filter and EQ
10. LFO
11. Effects and Freeze
12. Scenes and crossfader
13. Playing: CHROM, SLICE, Fill
14. Thru, Neighbor, Pickup and MIDI machines
15. Live sampling: the recorders
16. Mixer, outputs and MIDI
17. Banks, patterns, parts and chains
18. Projects and saving
19. MIDI export
20. Shortcuts
21. What is not available yet
22. Troubleshooting
23. The hardware panel (second interface)
24. Octatrack behaviour (8 audio and 8 MIDI tracks)

## 1. Installation

If you build HEXADECA yourself, a Release build puts both formats in `build/plugin/DecaTrack_artefacts/Release/`.

- **VST3**: copy the whole `HEXADECA.vst3` folder to `C:\Program Files\Common Files\VST3\` (administrator rights needed), then run your DAW's plugin scan again. HEXADECA appears among the **instruments**.
- **Standalone**: run `HEXADECA.exe`. The **Options** button of the window opens the audio and MIDI settings (ASIO, WASAPI or DirectSound).

Resize the window from its bottom right corner; it keeps its proportions.

**This manual is inside the application**: **right-click the project name** (PROJECT screen) > **Help** > `User manual (PDF)`. The PDF is built into the plugin; it is copied to the settings folder (`%APPDATA%\DecaTrack\HEXADECA-manual.pdf`) and opened with the Windows PDF reader. It has **bookmarks** (left pane of the reader) and clickable contents. The same file is in `docs/manuel/manuel.pdf`.

## 2. Getting started

When HEXADECA opens, a demo project is loaded with a synthetic kit.

1. Start playback: **Play** in the DAW, or the **PLAY** ▷ key (or Space) in Standalone.
2. Turn on **REC** (○ key or **Shift + R**), then click the **cells** of a row to add or remove trigs. **Ctrl + right-click** selects several steps of a track: p-locks (sample and slice included) go to all of them; condition, micro-timing and copy only affect the last one selected.
3. Click a track's name, then turn its encoders (drag vertically) to change the sound.
4. **Double-click** a track's name to load your own sample.

![Playback running](images/03-lecture.png)

During playback, the step being played has a white outline and the meters move. With REC off, when the pads play tracks, slices or slots, a white line shows instead under the pad of the step being played on the selected track. The **PROJECT** screen shows the tempo, the state (`>` playing, `||` stopped) and the clock (`HOST`: the DAW's; `INT`: HEXADECA's own).

- **In a DAW**, HEXADECA follows the DAW's tempo, Play and Stop. The tempo can be detached: see **Sync** (chapter 17).
- **In Standalone**, **TAP** sets the tempo (or drag the tempo line at the bottom of the PROJECT screen), **PLAY** ▷ starts, **STOP** □ stops.

## 3. The window

HEXADECA has two views that share the same panel: the **grid**, where the bottom right shows the steps of 8 tracks at a time, and the **hardware panel** (section 23), which has 16 pads there. **Shift + X** switches between them, and so does right-clicking **PROJECT**, **Interface** section. Everything else is in the same place in both.

![Overview with numbered areas](images/01-fenetre.png)

| No. | Area | Role |
|---|---|---|
| 1 | NO, YES | Undo, redo |
| 2 | PATTERN, PROJECT | Pattern being played (click: choose); project menu and tempo |
| 3 | MASTER | Volume of the main mix |
| 4 | MIDI, MIX, SKIN, SAVE, RELOAD, LEVEL | MIDI export, mixer, colour, part memory, level of the selected track |
| 5 | SRC, AMP, LFO, FX1, FX2 | Setting pages of the selected track; press again for the next sub-page |
| 6 | Screen | The 16 tracks, the waveform or curve, the six settings, the message and the help |
| 7 | BANK, PTN, PART, CHAIN, PRESET / KIT, REC1..3, Donate | Pattern, part, chain, presets, recorders and looper; the heart opens the donation page |
| 8 | Encoders A to F | Each one below its setting |
| 9 | A, crossfader, B, FREEZE, FILL | Scenes and performance |
| 10 | TAP, CLICK | Tempo and metronome |
| 11 | ○, ▷, □ | REC, play, stop |
| 12 | PAD MODE, keyboard | What the pads play; CHROM |
| 13 | PAGE | The next 16 steps |
| 14 | **T1-T8** / **T9-T16** and the rows | The group of 8 tracks shown; on each row: track, sample, mute, solo, level |
| 15 | Cells | The 16 steps shown for each track, and the keyboard letter of each column |

The second to last line of the screen shows the result of your last action (at rest: the track, its sample, the pattern, the part); the last line says what the item under the mouse does.

### The performance keys

Several keys have their **Shift** function written below them.

| Key | Click | Shift + click |
|---|---|---|
| ○ (Rec / Copy) | **REC**: the key lights up red; cells and letters enter trigs | Copy the step, pattern or scene |
| PLAY ▷ | Start playback (internal clock) | Clear |
| STOP □ | Stop | Paste |
| TAP | Tap the tempo | |
| CLICK | Metronome | Count-in: none, 1 or 2 bars |
| FILL | Fill mode while held | Latch it |
| A, B | Scenes for that side | Mute that side |
| FREEZE | Loop the delay; press again to release | |
| PAD MODE | **TRIG MODE** menu: TRACKS, VELOCITIES, RETRIGS, SLICE, SLOT | |
| Keyboard (CHROM) | 16 pads in semitones; right-click: scale | |
| REC1, REC2, REC3 | The track's recorder or looper | Settings (Setup 1, Setup 2); Double (Pickup) |
| PAGE | Next 16 steps | Add a page |

**In CHROM, SLICE and SLOT, the grid stays on screen: the selected track's row becomes the 16 pads** (outlined, with what each cell plays written on it: semitones, slice or slot). The cells of the other rows still show their trigs; clicking one selects its track without playing it, as **F1** to **F12** do. You can record track after track this way and see everything being written. With REC on (but not while recording live), the grid keeps its role as long as no step is selected: right-clicking a step turns the row into the pads, which then lock that step; right-clicking a pad leaves it.

VELOCITIES and RETRIGS are played on the row in the same way. In FREEZE, scene mode, chain mode, BANK, PTN and the preset browser, the grid gives way to the **16 pads**; it comes back when you leave the mode (**Esc**, or **TRIG MODE > TRACKS**).

### Common gestures

- **Encoder**: drag up or down. **Shift** while dragging: fine adjustment. **Double-click**: default value.
- **Type a value**: double-click the value's box on the screen, type, then **Enter** (**Esc** or a click elsewhere cancels). Write it as the screen does: `120ms`, `1.5s`, `1.2k`, `L50`, `-3`, `LP`. A value out of range is brought back to the limit.
- **Shift + click**: a button's secondary function.
- **Right-click** a cell: select the step. On an encoder or the crossfader: MIDI learn.
- A **small coloured corner** on the PROJECT screen means there is a right-click menu.
- In a row, the letter to the right of the name is the machine (**F** Flex, **S** Static, **T** Thru, **N** Neighbor, **P** Pickup, **M** MIDI); a dot shows that the track is sounding, recording (red) or overdubbing (white). A track that is muted, or silenced by a solo, is greyed out. A light on the T key means a separate output is active.

### The 16 tracks, in groups of 8

The grid shows **8 tracks at a time**: **T1-T8** and **T9-T16**, above the rows, switch groups (the selected track does not change). Selecting a track (F key, box on the screen) shows its group. The mixer has the same two keys (**1-8**, **9-16**). The screen always shows all 16 tracks.

With REC off, the letters **A** to **K** play tracks T1 to T16.

![The grid on T9-T16](images/31-tracks.png)

### Colour (SKIN)

![SKIN menu](images/23-menu-skin.png)

**SKIN**, at the top, changes the accent colour (trigs, lights, scales, markers): **Violet**, **Amber** (the default), **Blue**, **Green**, **Pink**, **Yellow**, **White**, or **Custom colour...** to pick it from a palette (or type its code). A colour that is too dark is lightened. Red and the DAFONK logo do not change.

**Light aluminium**, at the bottom of the menu, turns the brushed metal of the panel, the keys, the pads and the encoders light grey, with black labels. The screens stay dark. Choose it again to go back to the dark metal.

![Light aluminium](images/40-light-aluminium.png)

These are settings of the computer, shared by all instances and both views, not of the project.

### Support HEXADECA (Donate)

HEXADECA is free. The **heart** key (**Donate**), below the recorders, opens <https://ko-fi.com/dafonk> in your web browser. The large screen (mixer, slots, sample editor) covers it.

## 4. Samples and slots

Supported formats: **WAV**, **AIFF / AIFF-C** and **REX2** loops. To load:

- **double-click** a track's name, or use **LOAD** (on the screen, SRC page, or in the slot list): the browser opens;
- **drag and drop** a file onto a row;
- drag several files: they fill the tracks one after another.

A project holds **128 Flex slots** (in memory, 1 GiB in total) and **128 Static slots** (read from disk). HEXADECA does not copy the files: it remembers where they are.

### The slot list

**SLOTS** button, on the screen in the SRC page:

![Slot list](images/15-slots.png)

- Click a cell to give that slot to the track and hear it for as long as you hold the button.
- **LOAD** loads a file into the selected slot; you can also drop files onto a cell. **CLEAR** (or Delete) empties the slot.
- ▷ shows the next 16 slots; the last page of the Flex list holds the recorders **R1** to **R16**.
- **One sample per step**: select a step (right-click), open SLOTS and click another slot: that step plays that sample.

### Sample browser

It opens in the large screen and lets you **hear** files before loading them.

![Sample browser](images/33-navigateur.png)

- **On the left**, your sample folders, then Desktop, Music, Documents, Downloads and the drives. **On the right**, the contents of the folder; `..` goes up.
- **Click** a file to play it. **Up / down arrows**: previous or next file. **Left / right**: parent folder / enter. **Enter** or **LOAD**: load. **Esc** or **CLOSE**: close.
- **LOAD TO** shows the target: the selected track, or the slot if you opened the browser from the slot list. You can also **drag** a file onto a track.
- **AUTO**: play on click. **PLAY**, **STOP**. **VOL**: drag (double-click: -6 dB). **TO MAIN / TO CUE**: the preview output; TO CUE needs the Cue output to be enabled and routed.
- **+ FOLDER** adds the current folder to your sample folders. **SYSTEM...** opens the Windows file picker.

The preview does not go through the tracks or their effects, is never recorded, and plays the file at its original speed (the first 60 seconds at most).

## 5. Sequencer

- **REC** (○ key, red when on; **Shift + R**): without it, **nothing creates or locks a step**. Cells add nothing, letters and pads only play; right-click and Shift + click still work.
- **Click** a cell (REC on): adds a trig (accent colour) or removes it, along with its p-locks. **Drag** to continue along the row.
- **Shift + click** a cell or a step number: the pattern ends on that step (1 to 64).
- **Shift + PAGE**: adds a page of 16 steps. **PAGE**: changes the page shown.
- Cells are **grouped in fours**, with a gap: at 1/16, each group is one beat.
- **A track's own length** (polymeter), **swing** and **speed** (pattern or track), pattern **scale**, **chaining** and **infinite length**: in the mixer (chapter 16).

How to read a cell: accent colour = trig; turquoise = Lock trig; green with "~" = trigless trig; yellow with "1" = one-shot trig (pale with a red edge: disarmed); dot = p-locks; red dot = recording trig (yellow: one-shot; ring: disarmed); text = condition; shifted cell = micro-timing.

### Metronome and count-in

- **CLICK** turns on the metronome: one click per beat, higher on the first beat of the bar. It follows HEXADECA's clock or the DAW.
- **Shift + CLICK** sets the **count-in**: none (`No count`), 1 or 2 bars of 4/4, on every start. You hear it even when the metronome is off, and the sequencer starts when it ends. The **PATTERN** screen shows `-2`, `-1` in large type; **STOP** (or Space) cancels it. It only works with the internal clock: in a DAW, the DAW does the counting.
- Both can also be set by **right-clicking the project name** (PROJECT screen).

The click goes to the main mix, after the effects and MASTER: the recorders do not capture it, and it is never part of an offline DAW export. These are settings of the computer, not of the project; the click has no volume or output of its own.

## 6. Sound settings

Select the track (click T or its name, or **F1 to F12** for T1 to T12), then the page, to the left of the screen. The screen shows **six settings at a time**, each above its encoder; encoders A to F of a MIDI controller follow them. Press the page key again for the next sub-page.

### SRC: the sample

![SRC page](images/02-src.png)

| Name | Setting |
|---|---|
| PTCH | Pitch, in semitones |
| STRT, LEN | Start and length of the area played |
| RATE | Playback speed, from -1.0 to +1.0 in tenths (1.0 = normal): 0.0 plays nothing, a negative number plays the sample backwards |
| GATE | Note length, in steps |
| SLIC | Slice played |
| TSTR | Time-stretch: speed and pitch become independent |
| RMOD | What RATE does (SETUP sub-page): **PTCH** (pitch follows speed; with TSTR, pitch only, while the length stays locked to the tempo) or **TIME** (length only: time-stretch, pitch unchanged) |
| SLEN | Number of slices played in a row starting from SLIC (TRIG sub-page of the AMP page, 1 by default); the note stops at the end of the sample's last slice |
| SLCS | Cuts the sample into 2 to 64 equal parts |
| BPM | Original tempo of the sample |
| MACH | The track's machine (click the value for the list) |
| TRES | Slices on transients: OFF, then a threshold from 1 to 24 dB |

### AMP: envelope and volume

![AMP page](images/04-amp.png)

| Name | Setting |
|---|---|
| ATK, DEC, SUS, REL | Amplitude envelope |
| VOL | Note volume (also sets the MIDI velocity) |
| PAN | Panning |

The **TRIG** sub-page (press AMP again) holds the **retrig** (bursts after the trig) and the **number of starts** of the trig.

| Name | Setting |
|---|---|
| RTRG | Number of note repeats (OFF by default, 64 at most) |
| RTIM | Time between two repeats, in steps (1 stp by default) |
| TCNT | Number of starts of the trig, from x1 (default) to x8, spread evenly up to the next step |

All three can be locked on a step, for a burst at a precise point. The track's next trig cuts any remaining repeats and starts. With both in use, each start fires the retrig again.

A track is monophonic: a new trig cuts the previous note without a click.

## 7. P-locks, conditions and micro-timing

These settings apply to **a single step**: select it with a **right-click**. It gets a white outline, and the bottom of the screen shows its line (`STEP n`: condition, micro-timing, TRIGLESS, 1SHOT, SLIDE, CLEAR).

![Selected step](images/05-plock.png)

![Several steps selected](images/21-multi.png)

- Turn an encoder: the value is locked on that step (outlined on the screen). **Double-click**: removes that p-lock.
- **CLEAR**, **Delete** or **Shift + right-click**: removes all the step's p-locks. **Esc** or a second right-click: leaves the step.
- A p-lock placed on an empty step creates a **Lock trig**: it changes the current note without replaying it. With REC off, an encoder only affects steps that already have a trig.
- **Letter + Shift + encoder** (REC on): hold a step's letter and **Shift**, then turn an encoder. The p-lock goes to that step, with no right-click; hold several letters for several steps. When you let go, the earlier selection comes back. (**Shift + R** released without turning an encoder toggles REC.)
- **SLIDE** (step with a trig): the values locked on this step, or on the track's next trig, **glide** from one to the other until that trig. The cell shows a slanted line. Choices (filter or effect type, LFO destination...) do not glide.

### Trigless trig

**TRIGLESS** (step with a trig): the step does not replay the sample, but **restarts the LFOs and the filter envelope**, with its p-locks. The current note goes on, and the amplitude envelope is not restarted. The cell turns green, with "~". Press again to go back to a normal trig; Shift + click: Lock trig (if it has p-locks).

### One-shot

**1SHOT**: the trig plays **only once**, then waits to be rearmed. As soon as one of a track's one-shots has played, **all of that track's one-shots** are disarmed, in every pattern. This is useful for starting a long sample that should not start again on every pass.

A **recording trig** can also be one-shot (recording trigs, Shift + REC1, or a step with no playback trig); it is disarmed separately.

To rearm:

- **STOP** when playback is already stopped: all one-shots;
- **Enter**: those of the selected track (REC on) or of all tracks (REC off); **Shift + Enter** disarms them;
- **right-click STOP**: menu (rearm or disarm, selected track or all);
- loading a project also rearms them.

Before a bounce, if you have been listening: rearm.

### Conditions

Use the **<** and **>** keys at the bottom of the screen, the up and down arrows, or click the condition for the list.

| Condition | The trig plays... |
|---|---|
| FILL / !FILL | in Fill mode / outside Fill mode |
| PRE / !PRE | if the track's previous condition was true / false |
| NEI / !NEI | the same, with the previous track |
| 1ST / !1ST | on the first pass only / on all the others |
| 1% to 99% | at random (the result stays identical from one bounce to the next) |
| a:b | on pass a of every cycle of b passes |

### Micro-timing

Use the **<** and **>** micro-timing keys, or the left and right arrows: the trig moves earlier or later by 1/24 of a step. **Shift**: back on time.

![Condition and micro-timing](images/06-condition.png)

## 8. Sample editor, slices and time-stretch

- **TRES** puts a slice on each attack; **SLCS** cuts into equal parts. SLCS, BPM and TRES belong to the sample: all the tracks that use it share them.
- Choose the slice with **SLIC**; lock it step by step to rearrange a loop.
- With **TSTR** on and **BPM** filled in, the loop follows the tempo.

### The sample editor

**EDIT** on the screen, or **double-click** the waveform in the SRC page; **DONE** closes it. It opens on TRIM, or on SLICE if the sample has slices (only that page shows them). There are five pages:

| Page | Contents |
|---|---|
| TRIM | Start, end and loop point of the sample |
| SLICE | Create, delete, reverse and normalize slices; grids; automatic SLIC locks |
| EDIT | Crop, delete, reverse, fades, normalize: the result is a **new** WAV |
| ATTR | Gain, loop, stretch, tempo, lengths, TRIG QUANT (quantizes notes played by hand to the grid) |
| FILE | Load, save the settings (`.ot`) or a copy, empty the slot |

In the middle is the page's list of actions: a click selects the line, a **double-click** runs it; when the list is too long, **▲ ▼** or the wheel scrolls it. Encoders A to F move the page's markers and set the **ZOOM** (also: the wheel over the waveform, or hold the right button and drag).

**Loop point** (TRIM and SLICE, with the loop on): the note plays from start to end, then loops from the loop point to the end. Backwards (negative RATE, reversed slice), it plays from the end to the loop point, then starts again from the end. **PINGPONG** goes back and forth between the point and the end. All this works in Flex and in Static. In Static, a note that starts neither at the very beginning nor at the very end of the file (about 0.7 s on each side) may begin with a very short silence while the disk is read.

**Playhead.** While the sample plays, a white line follows the position, with a tip pointing in the direction of playback (to the left when backwards). It also appears on the waveform of the SRC page.

## 9. Filter and EQ

They are in the **FX1** page: press the FX1 key again to open the effect list, then choose **FILTER** or **EQ**. The FX1 encoders then control the filter or the EQ, and FX2 stays free for an effect.

![Filter in FX1](images/20-filtre.png)

The filter has a seventh setting, **HCUT**: a second low-pass (OFF by default). With an **HP** filter, the two form a band.

FX1 does **one thing at a time**: choosing FILTER, EQ or an effect in the list turns off the filter and the EQ that were not chosen (**NO** undoes it). FILTER starts in LP. In an old or imported project where the filter or EQ is active on top of what FX1 shows, the title says so (`+ FILTER LP`, `+ EQ`) until the next choice in the list.

| Name | Setting |
|---|---|
| TYPE | OFF, LP, BP, HP, NTCH |
| FREQ, RESO | Cutoff and resonance (you can drag the curve with the mouse) |
| ENV | Envelope depth, -8 to +8 octaves |
| FATK, FDEC | Envelope attack and decay |
| LOWF, LOWG, MIDF, MIDG, HIF, HIG | Three-band EQ, gains from -18 to +18 dB |

## 10. LFO

Each track has **three LFOs**.

![LFO page](images/07-lfo.png)

The LFO page has five sub-pages: **LFO** (speeds **SPD1..3** and depths **DEP1..3**), **LFO1**, **LFO2**, **LFO3** (the settings of one LFO) and **DESIGN**.

| Name | Setting |
|---|---|
| DST | What the LFO modulates |
| WAV | TRI, SINE, SQR, SAW, EXP, RAMP, RND, DSGN |
| MUL | Multiplier, synced to the tempo (`BPM`) or fixed (`FIX`) |
| TRG | FREE, TRIG, HOLD, ONE, HALF |
| PHS | Start phase |

Destinations: PTCH, VOL, PAN, FREQ, RESO, FENV, LOWG, MIDG, HIG, STRT, LEN, RATE and the six settings of each effect. A destination set to `OFF` or a depth of 0 turns the LFO off.

**DESIGN** sub-page: the 16 steps of a shape you draw with the mouse, shared by the three LFOs (WAV = DSGN).

## 11. Effects and Freeze

There are two effects in series, FX1 then FX2 (the filter and EQ come first). Press **FX1** or **FX2** again to open the effect list; FX1 also offers **FILTER** and **EQ** (chapter 9). The effects greyed out in the list are not available: SPRING and DARK are still to come, and FILTER and EQ cannot be used in FX2.

![FX page](images/08-fx.png)

| Type | Effect | Settings A to F |
|---|---|---|
| PHS | Phaser | DEPT, SPD, FREQ, FB, WDTH, MIX |
| FLG | Flanger | DEPT, SPD, DLY, FB, WDTH, MIX |
| CHO | Chorus | DEPT, SPD, DLY, FB, WDTH, MIX |
| SPAT | Spatializer | WDTH, HAAS, MONO, GAIN |
| CMP | Compressor | THR, RAT, ATK, REL, GAIN, MIX |
| LOFI | Lo-fi | BITS, SRAT, DRIV, TONE, -, MIX |
| DJEQ | DJ equalizer: each band goes from a full cut (`KILL`) to +12 dB | LSF, -, HSF, LOWG, MIDG, HIG |
| COMB | Resonant comb filter tuned to a note | PTCH, TUNE (± 2 semitones), LP, FB, -, MIX |
| DLY | Delay | TIME, FB, TONE, SYNC, PING, MIX, **SEND** (how much of the sound enters the delay; echoes already there continue) |
| REV | Reverb | DCAY, PRE, DAMP, LOWC, WDTH, MIX, **SEND** (how much of the sound enters the reverb; the tail already there continues) |

### FREEZE: looping the delay

**FREEZE** loops what the delay has just heard; press again to release. Holding the **M** key does the same for as long as you hold it (**Shift + M**: latched).

![Freeze: the pads choose the loop speed](images/11-freeze.png)

- the **pads** choose the loop speed (1/1 to 1/80 of a whole note); the same one a second time goes back to the delay's `TIME`;
- the **track boxes on the screen** add or remove tracks (those that have a delay). FREEZE first freezes the selected track; if it has no delay, the screen shows `CHOOSE T`.

With a step selected, FREEZE locks the freeze on that step; in scene mode, in the scene.

## 12. Scenes and crossfader

A **scene** is a set of values that the crossfader brings in. Each part has **16 scenes**; two of them sit on the crossfader, on side **A** and side **B**.

![Editing a scene](images/09-scene.png)

1. Click **A** or **B**: the 16 pads show the 16 scenes.
2. Click a scene to put it on that side.
3. Turn encoders: the value is locked in the scene (outlined). Double-click removes it; **DEL LOCKS** (or Delete) removes all of the track's values.
4. Press A or B again (or **Esc**) to go back.

- The crossfader goes from scene A to scene B; a setting that only one of them locks goes from that value to the part's value.
- **Shift + click** A or B mutes that side. **Shift + ○ / ▷ / □** in scene mode: copy, clear, paste the scene.
- PTCH, VOL, PAN, filter, EQ, effects and LFOs follow the crossfader during the note; STRT, LEN, LOOP, GATE, SLIC, TSTR, RATE and the envelopes take their value on the next trig. A p-lock takes priority over scenes.
- In a DAW, **Crossfader** is a parameter you can automate.

## 13. Playing: CHROM, SLICE, Fill

- **CHROM** (keyboard key): the 16 pads play semitones; **PAGE** changes octave. With a scale (see "Scale" below), the pads only play its notes. **SLICE** (TRIG MODE menu): the pads play the slices; **PAGE** shows the next ones. **Esc** goes back.
- **SLOT**: the pads play the slots of the track's machine (FLEX or STATIC), with the track's sound, without changing its slot. **PAGE** shows the next 16.
- **Grid view**: the pads of these modes are the 16 cells of the selected track (section 3). To record several tracks: start live recording (**Shift + R**, or **Ctrl + click** ○), play, then change track with **F1** to **F12** or by clicking its row.
- The keys **A Z E R T Y U I** and **Q S D F G H J K** (AZERTY keyboard) play the pads in every mode; the letter is written on each key. With REC off, in TRIG MODE TRACKS, they play tracks T1 to T16; with REC on, they add trigs to the selected track (on an occupied step, the trig goes away when you release the key).
- **With a step selected** (right-click its cell) and REC on, the pad locks what it plays on that step: **PTCH** in CHROM, **SLIC** in SLICE, the sample in SLOT. An empty step gets a trig. The step stays selected when you go from CHROM to SLICE or SLOT; the locked pad is lit.
- The notes you play go through the track's whole signal chain. They are only written to steps with REC on, during playback; they are not sent as MIDI.

### MIDI keyboard

A MIDI keyboard plays like the pads, on top of the sequencer. The setting is the **KEYS** button at the top of the mixer (**MIX**); it belongs to the computer, not to the project.

| KEYS | What plays |
|---|---|
| OFF (default) | Nothing |
| TRACK CH | Each track, on its own **CH** channel in the mixer |
| CH 1 to 16 | The selected track, on that channel only |

The keyboard follows the pads on screen:

| Pads | Note |
|---|---|
| CHROM, and TRIG or another mode | 60 = the part's pitch, one semitone per key |
| SLICE | 36 = slice 1, 37 = slice 2... |
| SLOT | 36 = slot 1, 37 = slot 2... (up to slot 92) |

**Scale** (**right-click CHROM**): SCAL and ROOT of the selected track, stored in the part (they are the same ones the MIDI machine's arpeggiator uses). Scales: MAJ, MIN, DOR, PHRY, LYD, MIXO, HMIN, MPEN, mPEN, BLUE, WHOL; OFF by default. The CHROM pads are then **folded**: the first plays the root, the next ones play the notes of the scale in order, without gaps; the octaves of the root are lit. On the MIDI keyboard, a key outside the scale plays the scale note just below. C = the sample's original pitch. Trigs already written do not change.

Velocity sets the volume; the note lasts until you release it. With a step selected and the CHROM, SLICE or SLOT pads on screen, the note is locked on the step, like a pad. A track set to **IN** keeps its own behaviour (see chapter 16).

In Standalone, first enable the keyboard: **Options** > **Audio/MIDI Settings** > **Active MIDI inputs**. In a DAW, route the keyboard to the HEXADECA track.

![CHROM mode](images/10-chrom.png)

![SLOT mode](images/18-slot.png)

**FILL** turns on Fill mode for as long as it is held; **Shift + click** or the **W** key latches it.

## 14. Thru, Neighbor, Pickup and MIDI machines

Choose the machine with **MACH** (SETUP sub-page of the SRC page). It is part of the part; the track's sample is kept. **VOL** and **PAN** set the level.

**Audio input.** Stereo, A (left) and B (right). In a DAW: the plugin's **sidechain** input. In Standalone, it is **muted at first**: Options > Audio/MIDI Settings, untick **Mute audio input** (beware of feedback).

- **Thru**: the input goes through the track (`IN`: A B, A, B, A+B, or C D, C, D, C+D, with its volume `IVOL`); a second input can be added (`IN2`, `IVL2`; `-`: none). Without trigs, it is always open; with trigs, each trig opens the gate for the length of the Gate.
- **Neighbor**: takes the output of the previous track, which leaves the main mix. T1 set to Neighbor stays silent.
- **Pickup**: a looper (below).
- **MIDI**: a track with no sound of its own that plays an external instrument or the DAW's MIDI (further down).

### The Pickup looper

![Track set to Pickup](images/19-pickup.png)

| Key | Effect |
|---|---|
| REC1 | Record; after that, alternate between overdub and **REPLACE** (the input replaces the loop). Loop stopped: new recording |
| REC2 | End the recording or overdub and keep playing; otherwise stop or restart |
| REC3 | Clear |
| Shift + REC3 | Double the loop |

The source, length, key mode, fades and quantization come from the track's **recording settings** (chapter 15). When RLEN is reached, overdub follows on, unless you pressed REC2 first.

| Name (SRC page) | Setting |
|---|---|
| DIR | Direction: FWD, REV, PING |
| LEN | Length of a slave loop: X1 to X64 times the master loop |
| GAIN | How much of the loop is kept on each overdub pass |
| OP | **DUB**: overdub; **GAIN**: only the volume changes |
| MON | Input monitoring: AUTO, ON, OFF |
| PTCH | -12 to +12 semitones (changes the speed); no overdub unless it is 0 |

**Live waveform**: the track's screen shows the loop. While recording, it is red, stretches as you record, and a white line marks the end. During playback, a white line follows the playhead; its tip and the chevrons at the bottom right (`>>>` or `<<<`) show the direction (DIR: REV, or the way back in PING). Below the title are the MON state and the direction.

**MON ON / OFF**: a button at the top right of the screen (SRC page of a Pickup) turns input monitoring off or back on during recording (OFF <-> AUTO).

The first Pickup to record is the **master**; the following ones last LEN times its loop and start in phase. A loop lasts 60 seconds at most and is not saved.

### The MIDI machine

With **MACH = MIDI** (SETUP sub-page of the SRC page), the track no longer makes sound: its trigs go out as **MIDI** (chord, velocity, length, arpeggio, controllers). The mixer, filter and audio effects no longer apply to it. The pages change name: **SRC becomes NOTE, AMP becomes ARP, FX1 and FX2 become CTRL1 and CTRL2** (LFO stays LFO, with MIDI destinations). The settings of a trig can be locked like any others (p-locks), but **not in scenes**.

![MIDI machine: NOTE](images/34-midi-note.png)

**NOTE** (NOTE page): the chord each trig plays.

| Name | Setting |
|---|---|
| NOTE | Root note (60 = C3) |
| VEL | Velocity, 0 to 127 (0: no note) |
| LEN | Length, in steps; **INF**: the note lasts until the next trig or until playback stops |
| NOT2, NOT3, NOT4 | Added notes, offset from the root in semitones (`-`: none): a chord of up to 4 notes |

**NOTE SETUP** (part settings, never locked): **CHAN** (MIDI channel: **TRK** uses the track's channel in the mixer, 1 to 16, or OFF: nothing is sent), **BANK**, **SBNK** and **PROG** (bank, sub-bank and program, sent when the pattern moves to another part, on loading and on stop; OFF: nothing).

**ARP** (ARP page): the arpeggiator.

![MIDI machine: ARP](images/35-midi-arp.png)

| Name | Setting |
|---|---|
| TRAN | Transpose, in semitones; also applies without the arpeggiator |
| LEG | Legato: ON, the next note starts before the previous one ends; OFF, the previous one is cut first |
| MODE | OFF, TRUE (order of the chord), UP, DOWN, CYCL (up then down), SHFL (order shuffled on each cycle), RAND (random) |
| SPD | Speed in 1/24 of a quarter note: 6 = sixteenth note, 12 = eighth note |
| RNGE | 1 to 4 octaves; after each cycle, +1 octave, then back |
| NLEN | Length of the arpeggiated notes, same units as SPD |

The arpeggio lasts for **LEN** (NOTE page) or until the next trig. **ARP SETUP** sets **ALEN** (1 to 16 steps), the scale **SCAL** (OFF, MAJ, MIN, DOR, PHRY, LYD, MIXO, HMIN, MPEN, mPEN, BLUE, WHOL) and its root **ROOT**; the scale also corrects notes played without the arpeggiator. In the window, **click a step** to turn it on or off (a step that is off is a rest) and **drag vertically** to set its offset in semitones (± 24). The window is the **SETUP** sub-page of the ARP page.

![ARP SETUP](images/37-facade-midi-pas.png)

**CTRL1 and CTRL2**: pitch bend, aftertouch and 10 controllers.

![MIDI machine: CTRL1](images/36-midi-ctrl.png)

| Page | Settings |
|---|---|
| CTRL1 | PB (pitch bend), AT (aftertouch), CC1 to CC4 |
| CTRL2 | CC5 to CC10 |

Each setting is **OFF** by default: nothing is sent. As soon as you turn the encoder, the value goes out, then again whenever it changes (a p-lock on a step, an LFO). The **CC numbers** are set in **CTRL SETUP**: press CTRL1 / CTRL2 again; they are 16 to 25 by default.

An LFO of a MIDI track can target **PB, AT, CC1 to CC10** or **VEL** (the velocity of the notes); a depth of 100% equals ± 64.

When playback stops, the current notes are cut. Not there yet: recording notes and CCs, arpeggiating incoming notes, MIDI learn for the CC numbers, MIDI export of the chord and arpeggio.

## 15. Live sampling: the recorders

Each track has a **recorder** (R1 to R16). A FLEX track plays it back like a sample: choose **R1..R16** in the last page of the slots.

- **REC1**: record from the next boundary; **REC2**: finish; **REC3**: clear.
- The **REC1** key is **red only while recording**. With the default settings (QREC = PTN, RLEN = 16), during playback it stays half lit until the start of the pattern, then turns red for 16 steps.
- **Shift + REC1** / **Shift + REC2**: the track's cells add **recording trigs** (red dot, REC on), and the screen shows the two setting pages. Press a page key to leave.

![Recording trigs](images/13-rec.png)

| Name | Setting |
|---|---|
| IN | Input: A B (stereo), A, B, A+B, or `-` |
| RLEN | Length in steps, 1 to 64, or `MAX` |
| TRIG | **ONE**: each press of REC1 starts again; **ONE2**: a second press ends it; **HOLD**: for as long as REC1 is held |
| SRC3 | Added internal source: `-`, MAIN, T1 to T16 (recorders only) |
| LOOP | Slot Ri loops when played |
| QREC | Recording quantization: OFF, 1/16, 1/4, BAR, PTN |
| FIN, FOUT | Fade in and fade out, in steps; FOUT is added after the length |
| AB | Monitoring level of a Pickup's input |
| QPL | Play and stop quantization of a Pickup |

A recording trig restarts the recorder from the beginning, before the trigs of the same step; it follows the condition and micro-timing. Playback must be running. Recordings are not saved.

## 16. Mixer, outputs and MIDI

On each row: **M**, **S** and the track's level; at the top, **MASTER**. **MIX** opens the mixer:

![Mixer](images/16-mixer.png)

| Control | Role |
|---|---|
| Encoder | Balance (double-click: centre) |
| AUTO / MAIN / SEP / BOTH | Routing to the main mix or the separate output |
| POST / PRE | Where the separate output is taken from |
| CH | The track's MIDI channel, for output and input (drag; double-click: the track's number) |
| IN | The track plays incoming MIDI notes (**Shift + click**: all tracks) |
| LEN | The track's own length (drag; `=`: the pattern's; double-click: back to it) |
| SWING, SCALE | The pattern's swing (50 to 75%) and scale |
| CHAIN, INF | Pattern chaining: `CHAIN END` (at the end) or after N steps (drag; double-click: end); **INF**: infinite master length (the pattern loops; a requested change applies at the end of its length, or after N steps if chaining is set) |
| Right-hand box of a column | The track's own speed (1/8x to 2x); `=`: the pattern's. Drag, double-click to go back to the pattern |
| GAIN AB / CD | Volume of inputs A B and C D (from -inf to +12 dB), before the machines, the recorders and direct monitoring |
| DIR AB / CD | Direct monitoring of the input into the main mix (0 to 127, before the master track and the master level) |
| SW | The track's own swing; `SW =`: the pattern's. Drag (below 50: `=`), double-click to go back to the pattern |
| KEYS | MIDI keyboard that plays like the pads (chapter 13) |

The mixer shows **8 tracks at a time**: **1-8** and **9-16**, at the top, switch groups.

**Separate outputs**: one main stereo output, one per track (16), then the **Cue** output (the 18th; it was the 12th before the 16-track version: a DAW project that used it must be rewired). When the DAW enables a track's output, the track leaves the mix (AUTO routing). Mute and solo cut the sound, not the MIDI notes.

**Master track**: **right-click the project name** > `T16 master track` (an option, off by default: T16 is otherwise an ordinary track). T16 no longer plays a sample: the main mix of the other tracks goes through its filter, EQ, two effects, level and balance, then through MASTER. Its trigs only control this processing (p-locks, scenes, LFOs) and still go out as MIDI; CHROM and SLICE do not play it. Tracks routed only to their separate output do not go through it. A project made before the 16-track version, with T10 as master, opens with that processing on T16.

**MIDI output**: each trig sends a note on its track's channel (note 60 + PTCH, velocity from VOL).

**MIDI learn**: right-click the crossfader, MASTER, a small level encoder or an encoder A to F, then **MIDI learn**, and move a control. **Esc** cancels, **Forget** removes it. Encoders A to F follow the page shown.

**MIDI IN** (**IN** box in the mixer): the track plays the notes received on its CH channel, and its trigs are ignored (dimmed cells, **MIDI** label). Note 60: original pitch; sliced track: note 36 = slice 1. Velocity sets the volume, and the note lasts until it is released. An exported clip (chapter 19) can be played back this way; p-locks other than pitch, volume and slice do not follow. In the DAW, send the MIDI track to the HEXADECA track and keep the channels. Notes received by the other tracks are ignored, unless **KEYS** is set (chapter 13).

## 17. Banks, patterns, parts and chains

There are **16 banks** (A to P) of **16 patterns** and **4 parts**. A pattern holds the trigs and its length; a part holds the sounds of the 16 tracks and the 16 scenes.

- **PATTERN screen**: menu of banks and patterns (`*`: contains trigs). **BANK** and **PTN** make the same choice with the pads (section 23). During playback, the change waits for the end of the pattern.
- **PART key**: the pattern's part (`*`: changed since its last Save). **Click** (or **P + 1..4**): choose part 1 to 4. **Right-click**: menu to store it (**Save**), recall it (**Reload**), copy, paste or clear it. **SAVE** and **RELOAD**, at the top, do the first two.

![Part menu](images/22-menu-part.png)

- **Shift + ○ / ▷ / □**: copy, clear, paste the pattern.
- **A single step**: select it (right-click), then **Ctrl+C** or **Shift + ○** to copy, **Ctrl+V** or **Shift + □** to paste onto another selected step, even on another track; **Shift + ▷** clears it. The whole step is copied: trig, p-locks, condition, micro-timing.

### Tempo

By default, the project has a single tempo. **Right-click the project name** > `One tempo per pattern` gives each pattern its own: TAP and the PROJECT box then set the pattern shown, and the tempo changes at the end of the pattern. In a DAW with **Sync**, the DAW's tempo is used.

**Sync tempo with DAW** (same menu, ticked by default, saved with the project): when unticked, HEXADECA plays in the DAW at the tempo of the project or pattern, which you can set as in Standalone, and the PROJECT screen shows `INT`. The DAW still starts and stops playback, but its position is ignored: each Play starts from the first step, and looping or moving the cursor during playback changes nothing. In Standalone, the line is greyed out.

### Chains

**CHAIN**, then click the pads of the patterns in order (**PAGE** changes bank), and **YES** to confirm. **NO** removes the last one. **Shift + click** CHAIN stops the chain.

![Entering a chain](images/12-chaine.png)

## 18. Projects and saving

In a DAW, the song keeps everything. **Click the project name** (top of the PROJECT screen) to open the project menu:

![Project menu](images/17-menu-projet.png)

- **New project (empty)**, **New project (demo)**, **Open...**, **Save**, **Save as...**: a project is a `.dtpj` file, which you can use in any DAW and in Standalone. **Shift + click** the name: save right away.
- **Right-click the name**: master track, Sync with the DAW, tempo per pattern, metronome and count-in, sample search folders.
- **Octatrack behaviour** (project menu): a project setting that splits the tracks into 8 audio and 8 MIDI tracks (section 24).
- **Missing sample**: project menu > Locate missing samples, then choose the folder to search.

Tip: keep the samples in a subfolder next to the `.dtpj`.

### Importing a project from an external sampler

**Project menu > Import external Set project...**, then choose the project folder (the one that contains `project.work`). If the Set's `AUDIO` folder is not next to it, HEXADECA asks for it (**Cancel**: import without the samples). The original files are not changed.

- **Imported**: tempo, banks, patterns and lengths; trigs, **recording trigs** included; locks for pitch, RATE, sample, slice (with the tracks' SLICE mode), balance, filter, reverb and LFO; **AMP page** and **track volumes** (approximate values: check by ear); delay with its SEND and p-locks; trig **conditions** and **micro-timing**; machines and slots; samples with their tempo, gain, loop, stretch, trim and slices; the part's RATE; scenes (pitch, RATE, Lo-Fi); effect types, and the Lo-Fi settings with their p-locks; **swing** (the pattern's, and that of tracks with a different one; 75% at most); **retrig**, **trig repeats** (TRIG COUNT) and **slide**; **trigless trigs** and **one-shots** (assumed reading: never seen in the test projects); **filter** (BASE: high-pass, WIDTH: low-pass through HCUT); **reverb** (time, tone, mix or send); **LFOs** (speed, depth, destination, shape, mode); master track. Filter, reverb and LFOs are **approximate**: check by ear.
- **Recording trigs**: REC1 (inputs A/B), REC2 (C/D, imported on A/B), REC3 (internal source, imported on the main mix). A "once" trig becomes a **one-shot** recording trig. The recorder settings stay at their defaults. The mapping is deduced from the files: check it after importing.
- **Level**: **MASTER** is lowered by 6 dB on import (headroom against clipping); raise it if the project is too quiet.
- **Samples not in the Set**: searched for by name in the search folders (right-click the project name) during the import. Add these folders **before** importing, to keep the samples' tempo, trim and slices.
- **Not imported**: settings of the other effects, the other p-locks, swing trigs chosen step by step, the filter's 24 dB slope and distortion, drawn LFO shapes, recorder settings, arrangements, MIDI tracks.

A report appears at the end and counts what was left out. The imported project is not saved yet.

## 19. MIDI export

The **MIDI** key outputs the pattern's notes: **drag** it to a DAW track or a folder, or **click** it for the menu (Export .mid file..., all tracks or the selected one, whole chain, number of passes). **Shift** while dragging: the selected track only.

The file contains one note per trig, per TCNT start and per retrig repeat (swing, micro-timing, conditions, Gate), pitch and velocity with p-locks and scenes, and slices from C1 up. Lock trigs and recording trigs are not exported.

## 20. Shortcuts

The letters are those of an AZERTY keyboard.

| Action | Shortcut |
|---|---|
| Play / stop (internal clock); cancel the count-in | Space |
| Select track T1 to T12 (with Shift: mute; with Ctrl: solo) | F1 to F12 |
| Play tracks T1 to T16 (REC off) | A to I, Q to K |
| Type the tempo (outside a DAW) | double-click the tempo line |
| Undo / redo | Ctrl+Z / Ctrl+Y |
| Copy / paste the selected step | Ctrl+C / Ctrl+V |
| Steps or pads 1 to 8 | A Z E R T Y U I |
| Steps or pads 9 to 16 | Q S D F G H J K |
| Next / previous mode (grid view): TRIG, CHROM, SLICE, SLOT, FREEZE | Shift + → / Shift + ← |
| TRIG MODE menu | Shift + ↑ / Shift + ↓ |
| Grid <-> hardware panel | Shift + X |
| Choose part 1 to 4 | P + 1 to 4 |
| PRESET / KIT | L |
| Condition of the selected step | Up / down arrows |
| Rearm the one-shots (with Shift: disarm) | Enter |
| Micro-timing of the selected step | Left / right arrows |
| Clear the step's p-locks | Delete or Backspace |
| Leave a selection or a mode | Esc |
| Latched Fill mode | W |
| Freeze (held; with Shift: latched) | M |
| New, open, save, save as (Standalone) | Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S |

Each step's letter is shown next to its number; it acts on the selected track and the step page shown. In REAPER, if the keys trigger REAPER commands, tick **Send all keyboard input to plug-in** (right-click the title bar of the FX window).

The shortcuts need the HEXADECA window to have the focus; some DAWs keep the keyboard (F keys included) for themselves.

## 21. What is not available yet

- Saving and editing recordings and loops.
- On a Pickup: time-stretch (TSTR), an internal source, and setting the sequencer's tempo from the master loop.
- Looper keys that can be controlled from a MIDI controller.
- On the MIDI machine: recording notes and CCs, arpeggiating incoming notes, MIDI learn for the CC numbers, and importing the MIDI tracks of an external project.
- The SPRING REVERB and DARK REVERB effects (greyed out in the list).
- Volume and output of the metronome.
- In the Octatrack Set export (section 24): arrangements, MIDI track LFOs and the arpeggiator key scale are not written.

## 22. Troubleshooting

| Symptom | What to check |
|---|---|
| No sound | Is playback running? Are MASTER and the levels up? Is the track muted, or another one soloed? In Standalone, is an audio output selected? |
| A track is silent | Is a sample loaded, without an error? Are there trigs? Is a condition blocking them? |
| A track has disappeared from the mix | Is its separate output enabled in the DAW? Is the next track set to Neighbor? Is the routing SEP? |
| Nothing on a Thru or Pickup track, or an empty recorder | Is the input connected (sidechain) or unmuted (Mute audio input)? |
| The plugin does not appear | Is the file in the VST3 folder? Did you run the plugin scan again? |
| `sample(s) missing` | Project menu > Locate missing samples. |
| The DAW refuses the dragged MIDI file | Click MIDI > Export .mid file..., then import it. |

## 23. The hardware panel (second interface)

![The hardware panel](images/24-facade.png)

Each setting box on the screen, above its encoder, shows the **letter** (A to F), the setting's **full name**, its value and a **bar** that gives its position (locked value: outlined box; the bar starts from the middle for signed settings such as PITCH or PAN). SEND and HCUT, which have no encoder, have no letter.

The hardware panel is the same panel with **16 pads** in **two rows of 8** in place of the grid, like the rows A to I and Q to K of the keyboard. **Right-click PROJECT > Interface > Hardware panel** (or **Grid** to go back), or **Shift + X**. The switch needs no restart, even during playback; the choice is remembered on the computer.

The functions in the previous sections stay the same; this section only covers what changes.

### Tracks, pages and encoders

- **The 16 boxes on the screen** (with their meters): click to select the track, Shift + click to mute, Ctrl + click to solo, right-click for Cue. The box shows **M**, **S**, **C** or **MST**.
- **TRACKS** (**PAD MODE** menu, to the left of the pads): the 16 pads become **T1 to T16**, with the same gestures; a click selects and plays the track.

![TRACKS on the hardware panel, T16 as master track](images/32-facade-tracks.png)

- **Page keys** (to the left of the screen): SRC, AMP, LFO, FX1, FX2. Press again for the next sub-page (SETUP, TRIG, LFO1 to 3, DESIGN). On **FX1** and **FX2**, pressing again opens the **effect list**; the filter and EQ are chosen in the FX1 list.
- **LEVEL** (top right): the level of the selected track (drag, Shift: fine, double-click: 0 dB, right-click: MIDI learn).
- **Encoders**: drag (Shift: fine), double-click for the default value or to remove a lock, right-click for MIDI learn. The same gestures work on the six settings on the screen, except double-click: there, it lets you type a value.

### Changing pattern: PTN and BANK

To the right of the screen, **PTN** turns the pads into patterns **1 to 16** and **BANK** into banks **A to P**. For a pattern in the same bank: **PTN**, then a pad. For another bank: **BANK**, the bank's pad, **PTN**, then the pattern's pad. During playback, the chosen pattern starts at the end of the one playing: the **PATTERN** screen (at the top) keeps the current pattern and flashes **NEXT** followed by the next one. Fully lit: the bank or pattern chosen; pale: those that have trigs; outline: what is playing. **Esc**, or pressing the key again, cancels.

![NEXT: the pattern waiting](images/30-facade-next.png)

### The pads and the ○ key (REC)

**With ○ off, the pads play:**

- in **TRACKS**, the pads play tracks T1 to T16;
- in **CHROM**, **SLICE** and **SLOT**, they play the selected track (semitones, slices, samples).

There are only **16 pads**. **PAGE** goes to the next 16 slices or slots; in CHROM, it changes octave.

![CHROM: 16 semitones](images/26-facade-chrom.png)

**With ○ on ("Grid rec"), the key lights up red and the pads are the 16 steps** of the selected track, or its recording trigs after Shift + REC1:

![REC on: the pads are steps](images/25-facade-pas.png)

- click or drag: add or remove trigs; Shift + click: the pattern ends on that step; **PAGE**: the next 16 steps;
- right-click: select the step (p-locks, condition, micro-timing); Ctrl + right-click: several steps;
- with a step selected, then **CHROM**, **SLICE** or **SLOT**: the pads play, and lock what they play on the step; right-clicking a pad leaves the step.

**Live recording** (notes written to the steps during playback): Ctrl + click ○, or **Shift + R**, or right-click ○ > **Live recording**. The light flashes; click ○ to stop. Shift + click ○ copies the pattern, Shift + click ▷ clears it, Shift + click □ pastes it.

The keyboard keys (A to I, Q to K) do the same as the pads, in every mode; the letter is written on each pad.

**On the keyboard** (the letter is written on the key):

| Key | Effect | With Shift |
|---|---|---|
| C | ○: Grid rec | |
| V | REC1: record (held in HOLD mode) | REC 1 settings |
| B | REC2: stop | REC 2 settings |
| N | REC3: clear | looper: doubles the loop |

**Shift + R** is still live recording.

**REC on** ("Grid rec" or live recording): hold a step's letter with **Shift** and turn an encoder to place a p-lock on that step. **REC off**: nothing creates or locks a step.

### The screen

From top to bottom: the **memory meter** (RAM used by Flex samples and recordings, and what is left of the 1 GiB budget), the track, the sub-page, the pattern and tempo, the 16 tracks, the waveform or LFO, the page's six settings, then:

- with a step selected: its condition (click for the list, or **<** and **>**), micro-timing, **TRIGLESS**, **1SHOT**, **SLIDE** and **CLEAR**;
- otherwise: the messages (at rest, the track, its sample, the pattern, the part and what the pads do). In scene mode, **DEL LOCKS** removes the track's locks in the scene.

At the very bottom of the screen is the help for whatever the mouse is over (with a step selected, the messages take its place).

The **TRIG MODE**, **PART** and **PRESET / KIT** menus and the preset browser fit in the screen. In **PRESET / KIT**, presets are on the left and kits on the right; **↑** and **↓** move through the list, **←** and **→** change column.

### Mixer, slots and sample editor

These three views open large, over the screen, the encoders and the right-hand column. **MIX** (or **DONE**, or a page key) closes them. The crossfader, the transport and the bottom section stay available.

**MIX**: the mixer of section 16, with the level, mute (**M**) and solo (**S**) of the 8 tracks shown below it (**1-8** / **9-16**).

![Mixer](images/27-facade-mixer.png)

**SLOTS**, **LOAD** and **EDIT**, above the waveform in the SRC pages, open the slot list, load a file and open the sample editor. Double-clicking the waveform also opens the editor. To lock a sample on a step: ○, right-click the step, **SLOTS**, then click the slot. While the list or the editor is open, the pads play, even with ○ on.

![Slot list](images/28-facade-slots.png)

![Sample editor](images/29-facade-editeur.png)

### Differences from the grid

The grid shows the steps of 8 tracks at a time, with the level, mute and solo of each row; the hardware panel shows the steps of the selected track on its 16 pads. Everything else is identical.

## 24. Octatrack behaviour (8 audio and 8 MIDI tracks)

**Project menu > Octatrack behaviour** is a setting of the project, **off** by default. Turned on, the project follows the track layout of an Elektron Octatrack:

- **T1 to T8** are **audio** tracks (FLEX, STAT, THRU, NBR, PICK);
- **T9 to T16** are **MIDI** tracks (MIDI machine): MIDI 1 to MIDI 8;
- **T8** is the **master track**.

If the project used **T16 master track**, what T16 holds (sounds, scenes, trigs and mixer settings) moves to T8 and T16 becomes a MIDI track, provided T8 is still empty; turning the setting off moves it back. If T8 is already in use, nothing moves: T8 is the master track with its own settings. If you have set up or programmed T16 in the meantime, it stays as it is when you turn the setting off, the master processing stays on T8 and **T16 master track** is left off.

A red **OCTATRACK MODE** light in the left column and a red frame around the screen show that it is on; they keep their colour whatever the SKIN. The pads read AUDIO, MASTER or MIDI 1 to 8, the boxes on the screen 1 to 7, MST and M1 to M8, the groups of the grid and of the mixer AUDIO 1-8 and MIDI 1-8, and the MIDI rows show their channel.

![Octatrack behaviour](images/41-octatrack.png)

### Locked machines

T1 to T8 cannot take the MIDI machine, and T9 to T16 cannot take an audio machine. Changing **MACH** (encoder E, SETUP sub-page) shows the six machines, the forbidden ones struck through; click a machine to choose it, **Esc** to close.

The same rule applies to loading a sample (refused on a MIDI track), to a preset or a kit, to pasting a part or a pattern and to RELOAD Part: what would put a forbidden machine on a track is refused as a whole, with a message that names the track. A project imported from an external sampler while the setting is on keeps it: the Set's track 8 stays on T8.

![The machines of a MIDI track](images/43-octatrack-machine.png)

### Tracks to fix

Turning the setting on changes **nothing that you set**. Only the tracks T9 to T16 that were never touched (default sound, no scene lock, no trig) become MIDI tracks. Every other track with a forbidden machine is listed, with its bank, part, track, machine and the machine expected. The list opens when you turn the setting on and when you open such a project; the **n TO FIX** badge on the red light opens it again.

![The tracks to fix](images/42-octatrack-list.png)

Click a line, then **GO TO TRACK** (or double-click the line, or **Return**): HEXADECA selects a pattern of that bank which plays the part, then the track, and shows its machines. **DONE** closes the list. A track that is not compliant still plays; it is marked **NOT OK** on its pad and in red on the screen.

Turning the setting off gives back FLEX to the MIDI tracks that are still empty; the others keep their machine. While it is on, the T16 master track option has no effect.

### Exporting a Set for the machine

**Project menu > Export Octatrack Set...** appears while the setting is on. It stays greyed out, with the number of tracks **to fix**, as long as a track is not compliant: nothing is exported until all of them are. Choose a folder; HEXADECA creates a Set folder inside, named after the project (16 characters at most), with:

- **AUDIO/**: the samples of the Flex and Static slots, each with its **.ot** file (trim, loop point, slices, tempo, gain). The machine reads 44.1 kHz WAV or AIFF, 16 or 24 bit, mono or stereo: these files are copied as they are, the others are converted;
- a project folder with **project**, **markers**, **bank01** to **bank16** and **arr01** to **arr08**, each as **.work** and **.strd**.

Copy the Set folder to the card of the machine. Your project is not changed, and an existing folder is never overwritten.

The screen then shows what was **written**, what was **approximated** and what was **left behind** (mouse wheel for the rest), with **OPEN FOLDER** and **DONE**.

![Set export](images/44-octatrack-export.png)

- **Format**: OS 1.30D, which later versions of the machine also open. With **tempo per pattern** on, OS 1.40 is used, the first one able to store it.
- **Carried over**: machines, sample slots, pattern lengths and scales, per-track lengths and swing, trigs (sample, trigless, lock, record, one-shot, slide), parameter locks, conditions, micro-timing, trig counts, parts and their saved copy, scenes, AMP, filter, EQ, effects, LFOs, mixer levels, mutes, solos and cues, MIDI notes, arpeggiator and CCs.
- **Approximated**: the curves of the machine are not published, so filter, effect, LFO, level and time settings are close but not identical: check them by ear. The MAIN level is written 6 dB above MASTER (the import lowers it by as much).
- **Left behind**, when the project uses them: separate track outputs, MIDI IN and KEYS settings, MIDI learn, the pattern chain, the preset pool, envelope decay and sustain, a third EQ band, more than two effects per track (the filter and the EQ each take one), MIDI track LFOs, the arpeggiator key scale, reversed slices and slice gain.
- **Flex memory**: the machine has about 80 MB of it; the report warns when the Flex samples are larger.

The export has been checked by reading the Set back into HEXADECA, by comparing its files with those of the machine and by opening an exported project in an independent third-party project reader, **not on a machine**. Keep a copy of your card before loading an exported Set.

*Octatrack is a trademark of Elektron. HEXADECA is an independent project, not affiliated with or endorsed by Elektron.*

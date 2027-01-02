# Novation SL MkIII

The standalone HEXADECA can drive a Novation SL MkIII in both directions: its pads, buttons, knobs and faders control HEXADECA, and its LEDs and five screens show what HEXADECA is doing. Nothing changes on the SL (no firmware, no template to load). The VST3 leaves the SL to the DAW.

**This has only been tested without the device** (simulated presses, computed messages). The protocol comes from two public drivers ([GP-SL-MK3](https://github.com/WidnerM/GP-SL-MK3) and the SL MkIII script of Ableton Live), not from Novation's guide.

![SL MK3 help](sl-mk3/sl-help.png)

## Turning it on

1. Plug the SL in and close any program that uses it (a DAW, Novation Components).
2. In the standalone HEXADECA: right-click **PROJECT**, then tick **MAPPING > SL MK3**.
3. On the SL, press **InControl**.

The same submenu has **SL MK3 HELP**, the picture above with the colours of the moment.

## Layout

| SL MkIII | HEXADECA |
|---|---|
| 16 pads | The 16 pads of the panel (steps with REC on, otherwise the tracks or keys of the mode) |
| 8 buttons above the pads | Tracks 1-8 or 9-16. SHIFT: mute. ALT: solo |
| Arrows beside the 16 buttons | Tracks 1-8, tracks 9-16 |
| 16 buttons, first row | SRC, AMP, LFO, FX1, FX2, MIX, TRIG MODE, CHROM |
| 16 buttons, second row | PTN, BANK, PART, CHAIN, REC1, REC2, REC3, FREEZE |
| 8 knobs | A to F, LEVEL, MASTER. SHIFT: fine; knob 1: tempo; knob 7: SEND or HCUT; knob 8: crossfader |
| 8 faders | Level of the 8 tracks shown |
| GRID, OPTIONS | PRESET / KIT, SAVE (SHIFT: RELOAD) |
| Arrows left of the screens | Scene keys A and B |
| Arrows left of the pads | Step page |
| Round buttons right of the pads | ALT (hold), FILL (hold) |
| DUPLICATE, CLEAR | Copy (SHIFT: paste), clear |
| TRACK < > | Previous, next track (SHIFT: by 8) |
| PLAY, STOP, REC | As on the panel (ALT + REC: live recording) |
| LOOP | Metronome (SHIFT: TAP) |
| Rewind, forward | Undo, redo |

**Faders.** They are not motorised: a fader does nothing until it reaches the level shown. Until then its LED is pale white.

**Keyboard.** HEXADECA already plays from a MIDI keyboard: set **KEYS** (top of the mixer, **MIX**) to **CH 1** to play the selected track with the keys of the SL.

## To check on the device

LEDs and colours (the 8 track buttons, PLAY and LOOP use the SL's colour palette), text on the screens, direction and speed of the knobs, faders, ports found on Windows.

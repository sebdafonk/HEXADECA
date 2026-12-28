# HEXADECA for macOS (beta)

This build has passed automated tests only, on an Intel Mac. They have not yet run on Apple Silicon (M1 and later),
and nobody has yet tried its interface or played it in a DAW on a Mac.

Requires macOS 11 or later (Apple Silicon or Intel).

## Install

1. Copy `HEXADECA.vst3` to `~/Library/Audio/Plug-Ins/VST3/` (in Finder: Go > Go to Folder).
2. Copy `HEXADECA.app` (standalone) to `/Applications`.
3. The beta is not signed by Apple, so macOS blocks it. Allow it in Terminal:

```
xattr -cr ~/Library/Audio/Plug-Ins/VST3/HEXADECA.vst3
xattr -cr /Applications/HEXADECA.app
```

Only do this for a copy you downloaded from the official HEXADECA repository.

4. Rescan the plug-ins in your DAW. Logic Pro and GarageBand are not supported (they do not load VST3).

## Differences from the manual

- Where the manual says Ctrl, use Cmd. Control+click is a right-click.
- F1 to F12 may need the Fn key.
- The standalone asks for microphone access the first time. It is needed for the audio inputs.

## What to check

- The plug-in loads, and its window draws correctly (also on a Retina display).
- Mouse gestures: right-click, Cmd+click, Shift+click, double-click, dragging encoders.
- Keyboard: letters play the pads (tell us your keyboard layout), Space, Cmd+Z, F1 to F12.
- Loading samples, the sample browser (external drives included), dropping a file on a track.
- Saving a project, closing and reopening it in your DAW. A project made on Windows.
- Audio inputs and recording, MIDI out, dragging the MIDI export into the DAW.

Please report problems in the issues of the GitHub repository, with your macOS version, your Mac and your DAW.

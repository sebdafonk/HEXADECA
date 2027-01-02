# HEXADECA

A 16-track performance sampler and step sequencer for 64-bit Windows and macOS (beta), as a VST3 plugin and a standalone application.

- Website and download: https://sebdafonk.github.io/HEXADECA/
- Manual: [docs/manuel/manuel.pdf](docs/manuel/manuel.pdf)
- Akai Fire (standalone): [docs/akai-fire.md](docs/akai-fire.md)
- Novation SL MK3 (standalone): [docs/sl-mk3.md](docs/sl-mk3.md)
- macOS beta (macOS 11 or later, Apple Silicon and Intel): [installation and limits](docs/macos-beta.md)

![HEXADECA](docs/manuel/images/03-lecture.png)

## Building

On Windows, you need Visual Studio 2022 with the C++ workload, CMake and Git.

```
git clone --recurse-submodules https://github.com/sebdafonk/HEXADECA.git
cd HEXADECA
cmake --preset vs2022
cmake --build --preset release --parallel
ctest --preset release
```

On macOS, with Xcode, use `cmake --preset macos`, `cmake --build --preset macos-release` and `ctest --preset macos-release`.

The plugin and the application are written to `build/plugin/DecaTrack_artefacts/Release/`. The internal name of the project is DecaTrack, which is why it appears in the code and the build targets. Code comments are in French.

## Licence

HEXADECA is released under the GNU Affero General Public License, version 3: see [LICENSE](LICENSE). It uses [JUCE](https://juce.com) under the same licence. The REX2 decoder is adapted from [VelociLoops](https://github.com/kunitoki/VelociLoops) (public domain).

Made by DAFONK. VST is a trademark of Steinberg Media Technologies GmbH.

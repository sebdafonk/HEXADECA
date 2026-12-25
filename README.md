# HEXADECA

A 16-track performance sampler and step sequencer for 64-bit Windows, as a VST3 plugin and a standalone application.

- Website and download: https://sebdafonk.github.io/HEXADECA/
- Manual: [docs/manuel/manuel.pdf](docs/manuel/manuel.pdf)

![HEXADECA](docs/manuel/images/03-lecture.png)

## Building

You need Visual Studio 2022 with the C++ workload, CMake and Git.

```
git clone --recurse-submodules https://github.com/sebdafonk/HEXADECA.git
cd HEXADECA
cmake --preset vs2022
cmake --build --preset release --parallel
ctest --preset release
```

The plugin and the application are written to `build/plugin/DecaTrack_artefacts/Release/`. The internal name of the project is DecaTrack, which is why it appears in the code and the build targets. Code comments are in French.

## Licence

HEXADECA is released under the GNU Affero General Public License, version 3: see [LICENSE](LICENSE). It uses [JUCE](https://juce.com) under the same licence. The REX2 decoder is adapted from [VelociLoops](https://github.com/kunitoki/VelociLoops) (public domain).

Made by DAFONK. VST is a trademark of Steinberg Media Technologies GmbH.

# MORPHIX 0.1 (Phase 1)

Curve-driven multi-effect plugin in C++17 on JUCE 9.0.7. Targets: VST3 and Standalone (Windows, macOS, Linux) and AU (macOS).
So far only the Linux build has been compiled and tested.

## Build

You need CMake 3.22+ and a C++17 compiler (Visual Studio 2022 on Windows, Xcode on macOS).

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

JUCE is downloaded automatically. To use a local copy add `-DJUCE_PATH=/path/to/JUCE`.

Results are in `build/Morphix_artefacts/Release/`. Copy them to your plugin folder:

| Format | Windows | macOS |
|---|---|---|
| VST3 | `C:\Program Files\Common Files\VST3` | `~/Library/Audio/Plug-Ins/VST3` |
| AU | | `~/Library/Audio/Plug-Ins/Components` |

No toolchain? Push this folder to a GitHub repository. `.github/workflows/build.yml` builds all three
platforms and offers the plugins as downloads on the run page. (That workflow has not been run yet.)

Locally built macOS plugins run on your machine. Distributing them needs Apple code signing and notarisation.

## Test

    ctest --test-dir build -C Release --output-on-failure     # Linux without a display: prefix xvfb-run -a

## Using it

Turn a module on in the signal-flow row and draw its curve. Reorder modules with the arrows.
Set Trigger to Audio or MIDI to restart the curve on hits or notes. MIDI and sidechain routing depend on your DAW.

| Module | What the curve does |
|---|---|
| Volume Morph | gain |
| Filter Morph | sweeps the cutoff (LP, HP, BP, notch, comb) |
| Time Warp | how far back in the cycle to play from (stutter, half speed, tape stop, reverse) |
| Drive Morph | drive amount (tube, soft, hard, wavefold, asymmetric) |
| Pan Morph | pan position, centre line = middle |
| Width Morph | width around the Width knob |

## Before you sell it
- **JUCE** is AGPLv3 or a paid JUCE licence. Closed-source sales need the paid licence (check the current terms).
- **VST3 SDK** (bundled with this JUCE version) is MIT licensed. The VST name and logo have separate usage rules.
- Change `COMPANY_NAME`, `BUNDLE_ID` and the two 4-character codes in `CMakeLists.txt` before the first release.
- Check that the MORPHIX name is free to use (trademark search).

See `docs/ARCHITECTURE.md` and `docs/STATUS.md`.

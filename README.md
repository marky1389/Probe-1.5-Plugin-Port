# Probe-1.5-Plugin-Port
This is a port of the softsynth Probe 1.5, to a plugin for modern daws.

PROBE 1.5 (Synoptic, 1998) as a VST3 / VST2 / CLAP instrument for Windows and Linux, and as a VST3 / VST2
instrument for macOS (Apple Silicon), built with [DPF](https://github.com/DISTRHO/DPF).

## Mac build

Every push to `main` runs the workflow **Mac build (Apple Silicon)** (`.github/workflows/mac.yml`) on a
GitHub-hosted Apple Silicon Mac. It builds `PROBE.vst3` and `PROBE.vst` (and a `PROBE.clap` for the
checks), signs them ad hoc, checks the VST3 with pluginval and Steinberg's validator, the VST2 with test
hosts (sound, state, the editor in a window), and compares the sound with the Linux x86-64 build.
The results also go to the branch `mac-build`. Open the run under **Actions**:

- artifact **PROBE-mac**: the Mac package (`PROBE.vst3`, `PROBE.vst`, `Install PROBE.pkg` and the texts)
- artifact **PROBE-mac-checks**: the build log, `summary.txt` and the logs of every check

On a Mac with the Xcode command line tools, `tools/mac/build.sh` builds the same plug-ins into `bin/`.

## Other systems

- Linux: `make -C plugin` (needs the X11 and OpenGL development packages)
- Windows: a MinGW-w64 cross build of the same makefile (see `docs/README-PORTING.md`)

## Contents

| Folder | |
| :- | :- |
| `src/engine` | the sound engine, ported from the original program |
| `src/gui` | the panel and its windows, drawn from the original bitmaps |
| `plugin` | the DPF plug-in (parameters, state, settings, editor host) |
| `dpf` | DISTRHO Plugin Framework |
| `tools`, `tests` | data embedding scripts and test programs; `tools/mac` holds the Mac build and checks |
| `docs` | the manual (`README.txt`), `CHANGELOG.md` and the porting notes |

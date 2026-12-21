# Probe-1.5-Plugin-Port
This is a port of the softsynth Probe 1.5, to a plugin for modern daws.

PROBE 1.5 (Synoptic, 1998) as a VST3 / VST2 / CLAP instrument for Windows and Linux, and as a VST3 / VST2
instrument for macOS (Apple Silicon), built with [DPF](https://github.com/DISTRHO/DPF).

## PROBE 1.5 CLv10 (1.5.10)

Click the **percentage at the bottom right** and try **150%**. With **Smart pixel scaling** on,
the editor draws controls, lettering, menus and the sequencer at the window resolution.
100% keeps the original grid. Switch the option off for the old square pixels at any size.

Menus unfold and tool windows open and close with a quick Windows 95-style title bar.
You can click through the animation immediately. The sound engine, automation and song formats
are unchanged. See the [manual](docs/README.txt) and [changelog](docs/CHANGELOG.md).

## PROBE 1.5 CLv9 (1.5.9)

CLv9 introduced **125%, 150% and 175%**, the Smart pixel scaling preference and an edge filter for fractional zooms. CLv10 replaces that filter with the vector renderer.

## PROBE 1.5 CLv8 (1.5.8)

This update fixes sequencer recall, MIDI releases under heavy traffic, pitch bend, automation and
routing edits. The engine, factory data and parameter IDs are unchanged. The plug-in now caps
over-range output at ±1 even when you disable the original ±0.99 clip. Full-scale audio can still
be loud. See the [manual](docs/README.txt) and [changes](docs/CHANGELOG.md).

## Mac build

Every push to `main` runs the workflow **Mac build (Apple Silicon)** (`.github/workflows/mac.yml`) on a
GitHub-hosted Apple Silicon Mac. It builds `PROBE.vst3` and `PROBE.vst` (and a `PROBE.clap` for the
checks), signs them ad hoc, checks the VST3 with pluginval and Steinberg's validator, the VST2 with test
hosts (sound, state, the editor in a window), and compares the sound with the Linux x86-64 build.
A successful build publishes the package and validation results to [mac-build](https://github.com/marky1389/Probe-1.5-Plugin-Port/tree/mac-build).
**Actions** retains the diagnostic logs even when a check fails.

- artifact **PROBE-mac**: the Mac package (`PROBE.vst3`, `PROBE.vst`, `Install PROBE.pkg` and the texts)
- artifact **PROBE-mac-checks**: the build log, `summary.txt` and the logs of every check

On a Mac with the Xcode command line tools, `tools/mac/build.sh` builds the same plug-ins into `bin/`.
On Apple Silicon, run `bash tests/mac/run.sh` after building to check the sound against the five
CLv7 Mac references and exercise project recall, MIDI, automation, the effects and the Matrix.
The tests use private settings and save reports in `out/logs/`. The full `tools/mac/ci.sh` check
also opens temporary editor windows and runs the format validators.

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

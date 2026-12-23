# PROBE 1.5 — The Virtual Analog Studio

**Laurent Lecatelier-Dudec** wrote the original PROBE synthesizer, published by **Synoptic**.
Read [his account of developing PROBE](https://bricosique.blogspot.com/p/probe-virtual-analog-studio.html)
or see the [original credit in the About window](docs/probe-about.png).

This independent plug-in port brings the 1998 Windows instrument to modern DAWs with its
step sequencer, 72 factory sounds, drum kits and 13 demo songs.

**[Download PROBE 1.5.10 for Mac (ZIP)](https://raw.githubusercontent.com/marky1389/Probe-1.5-Plugin-Port/mac-build/package/PROBE-1.5-CLv10-Mac.zip)**
· Apple Silicon · macOS 11 or later · VST3 and VST2

[Manual](docs/README.txt) · [Changelog](docs/CHANGELOG.md) · [Porting notes](docs/README-PORTING.md) · [Mac test results](https://github.com/marky1389/Probe-1.5-Plugin-Port/blob/mac-build/summary.txt)

![PROBE 1.5.10 with Smart pixel scaling at 150%](docs/probe-150.png)

## The vector editor in 1.5.10 (CLv10)

Click the **percentage in the lower-right corner** and try **125%, 150% or 175%**.
With **Smart pixel scaling** on, PROBE draws the controls, lettering, menus and sequencer
at the window resolution. At 100% it keeps the original pixel grid. Turn the option off
for square pixels at every size. The setting stays on your computer.

Menus unfold and tool windows open with a short title-bar animation. You can click through
the animation immediately. The vector update leaves the DSP, automation and song formats unchanged.

## Install or update on Mac

1. Quit your DAW and unzip the download.
2. Run **Install PROBE.pkg** to install or replace both formats for all users.
   For a manual install, copy only the bundles you need into the user folders below.
   The plug-ins are signed ad hoc and the package is unnotarized. See
   [Read me first](tools/mac/README-Mac.txt) for macOS approval steps.
3. Keep **one copy of each format** in the folders your DAW scans. If you switched
   installation methods, move older copies out of the previous folders.
4. Reopen your DAW, rescan plug-ins and load **PROBE 1.5**. Start with low monitoring
   volume. The plug-in caps output at full scale, which can still be loud.

| Format | Installer location | Manual location |
| --- | --- | --- |
| VST3 | `/Library/Audio/Plug-Ins/VST3/PROBE.vst3` | `~/Library/Audio/Plug-Ins/VST3/PROBE.vst3` |
| VST2 | `/Library/Audio/Plug-Ins/VST/PROBE.vst` | `~/Library/Audio/Plug-Ins/VST/PROBE.vst` |

Use **VST3** for new projects. Keep **VST2** for sessions that already use it.
Both formats can coexist. The Mac download requires a native Apple Silicon host.
Logic Pro and GarageBand require an Audio Unit, which this port does not provide.

## Build and test

The port uses [DPF](https://github.com/DISTRHO/DPF). The sound engine lives in
`src/engine`, the editor in `src/gui` and the plug-in wrapper in `plugin`.

| Platform | Formats | Build |
| --- | --- | --- |
| macOS (Apple Silicon) | VST3, VST2 | Install the Xcode command line tools and run `bash tools/mac/build.sh`. |
| Linux | VST3, VST2, CLAP | Install the X11 and OpenGL development packages and run `make -C plugin`. |
| Windows | VST3, VST2, CLAP | Cross-compile the same makefile with MinGW-w64. See the [porting notes](docs/README-PORTING.md). |

After building on Apple Silicon, run `bash tests/mac/run.sh` to compare audio with five
CLv7 references and test project recall, MIDI, automation, effects and the Matrix.
The tests use private settings and save reports in `out/logs/`.

The [Mac workflow](.github/workflows/mac.yml) runs on each push to `main`. It checks the
VST3 with pluginval and Steinberg’s validator, exercises the VST2 in test hosts, checks
a separate CLAP test build, compares audio with Linux and tests the installer.
Successful builds publish the ZIP and logs to [mac-build](https://github.com/marky1389/Probe-1.5-Plugin-Port/tree/mac-build).
The Actions artifacts are `PROBE-mac` and `PROBE-mac-checks`.

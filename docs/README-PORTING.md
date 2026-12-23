# Porting PROBE 1.5 to a plugin — how it was done

**Laurent Lecatelier-Dudec** wrote *PROBE — The Virtual Analog Studio*. Synoptic published
the original Windows program. See the [original author credit](probe-about.png) and
[his account of the project](https://bricosique.blogspot.com/p/probe-virtual-analog-studio.html).

These notes describe how the 1998 release of PROBE 1.5 (`ptvas-15.exe`) became a VST3, VST2 and CLAP instrument for Windows and Linux and a VST3 and VST2 instrument for macOS (Apple Silicon). They cover the original archive, analysis, build process, comparisons with the original and deliberate differences. See the [changelog](CHANGELOG.md) for the history of the port through CLv10 (1.5.10).

The goal throughout was the same program with the same sound, running inside a DAW. The engine follows the original code function by function. The editor builds vector geometry from the original panel artwork, drawing rules and measurements.

---

## 1. The original program and its files

| Item | What it is | Used by the port |
|---|---|---|
| `ptvas-15.exe` | PROBE 1.5. Win32, Microsoft Visual C++ 6 with statically linked MFC 4.2, x87 floating point, DirectSound output, MIDI input via `winmm` | Reverse engineered (engine, panel, file formats) |
| `ptvas-12.exe` | PROBE 1.2 | Reference only |
| `Ptvas.hlp`, `ptvas.cnt` | WinHelp manual | Decompiled for control names and behaviour |
| `sys/onde44.dat`, `sys/onde22.dat` | Wavetables: 5 waveforms × 11 octave bands × 2048 little-endian doubles (901,120 bytes). Table index = `wave × 11 + band` | 44.1 kHz file embedded unchanged; generator reproduced for other rates |
| `sys/f44_*.flt`, `sys/f22_*.flt` | Filter coefficient tables: 2060 records per file, each `(2N+3)` doubles `[G, x0..xN, y0..yN]` (N = order 1–4, LP and HP), cutoff `8.17579891 Hz × 2^(i/200)` | 44.1 kHz files embedded unchanged; designer reproduced for other rates |
| `Sound/*.psf` (72) | Factory sounds. MFC `CArchive` files, signature `SYNLLD1.6`–`1.9` | Embedded as the plugin's programs; loader/saver reimplemented |
| `Morphing/*.pmf` (3) | Additive harmonic sets, signature `MWA1.0` | Embedded; loader/saver reimplemented |
| `BackGround/*.bmp` (18) | Panel backgrounds | Embedded (compressed BMP) |
| `Sequence/*.psq` (13) | Demo songs of the built-in sequencer | Embedded unchanged (CLv5); the `.psq` format is read and written |
| `Wave/**/*.wav` (85) | Samples of the sequencer: `gm-set`, `tr909-set` and others | Embedded unchanged (CLv5), decoded at run time like any `.wav` |
| Resources inside the exe | Panel sections, control bitmaps, LCD/LED digits, keyboard, LEDs | Extracted and embedded as PNG |

### Sound file (`.psf`)

A PSF file is an MFC `CArchive` stream: a class-name/version header (`SYNLLDx.y`), then the 0xd28-byte sound structure written field by field in a fixed order that changed between versions 1.6 and 2.0. The structure holds the panel values (VCOs, VCFs, LFOs, ADSRs, noise, effects, general section), the four modulation links (source / MIDI modifier / destinations / amount), the four additive blocks (40 harmonic amplitudes, morph source, current slot, level) and the arpeggiator memory (100 note offsets). A sound's name is its file name. The port reads every version found in the archive and writes the newest one (`SYNLLD2.0`), like PROBE 1.5 itself. For the same sound, the file the port writes is identical to the one the original writes except for one byte: the original also stores a scratch value of the modulation-link computation (whatever it last held when the file was saved), which has no effect when the file is loaded.

### Harmonic set (`.pmf`)

`"MWA1.0"`, morph source (int), current slot (int), level (double), then 20 pairs of doubles (slot 1 / slot 2 amplitude of harmonics 1–20).

### Song file (`.psq`)

An MFC archive with the signature `SEQ1.1` … `SEQ1.6`: tempo, loop, WAVE and SYNTH levels (1.3+), the INT / MIDI clock switch (1.6), then 17 tracks (type: 0 none, 1 sample, *k* ≥ 2 synth tab *k* − 1; file name; level; pan; mute / solo flags from 1.4), 16 patterns (length; per track the controller number and root note from 1.3, and 24 steps of controller value, velocity, transpose, note flag and — from 1.5 — duration index), and the 100-step song list (repetitions, pattern; pattern 0 ends the song and its repetition value is the loop target). The port reads all five versions (1.1 velocities are converted the way the original does) and writes 1.6, which PROBE 1.5 reads. Every value is range-checked on load, because the file decides indices into the engine's tables.

---

## 2. Method

1. **Static analysis.** The executable was decompiled with Ghidra. The application code (0x401000–0x43b000, about 700 functions) was mapped: audio thread, voice processing, oscillators, filter, envelopes, LFOs, modulation links, arpeggiator, MIDI manager, effects, table generators, file I/O, and every window class of the panel. The port keeps the original function addresses in comments (`FUN_00402a30` = voice block, `FUN_0041b9e0` = delay setup, …) so each piece of the port can be traced back to the code it reproduces.

2. **Dynamic analysis.** The original routines were executed in an x86 emulator (Unicorn) with the original machine code, fed with the same inputs as the port: the voice block (`FUN_00402a30` + VCA `FUN_00402260`), the effects (`FUN_0041b770` … `FUN_0041bc10`), the FFT analysis (`FUN_00409ee0`), the table generators and the random number generator. Their outputs were compared sample by sample with the port. Wherever they differed, the port was corrected until they matched.

3. **Numerics.** The original runs the x87 FPU at 53-bit precision (MSVC default), so ordinary `double` arithmetic reproduces it. The port is compiled with `-ffp-contract=off -fno-fast-math` (no fused multiply-add, no reassociation), uses truncating float→int conversion where the original calls `_ftol`, and reproduces MSVC's `rand()` (one stream per thread, seed 1) for the noise tables (main thread) and the sample-and-hold LFO (audio thread).

4. **Panel.** The panel bitmaps were extracted from the exe's resources. The drawing code was ported rather than imitated: the colour scheme computed from the background (`FUN_0040eb60`), `CreateMappedBitmap` colour mapping, compositing of controls onto the background with the key colour and emboss filter (`FUN_0040f1d0`), the LCD/LED digit rendering, slider, button and LED painting, and the exact control layout of the main view (`CSyntheView`) and the additive window. The result was compared pixel by pixel with the original program running under Wine.

---

## 3. Structure of the port

```
src/engine/   the synthesizer (no plugin or GUI dependencies)
  tables.*        wavetables, filter tables, LFO tables, noise, additive sine table
  OrigTables44.*  the original sys/onde44.dat and sys/f44_*.flt, embedded
  dsp.*           oscillators (plain, PWM, ring, additive), filter, distortion, delay, reverb
  synth.*         voices, LFOs, ADSRs, links, portamento, arpeggiator, MIDI manager,
                  control-block scheduler, effects chain, output stage, host transport
  seqplay.cpp     sequencer playback (the original's sequencer thread on the sample clock)
  sequence.*      sequencer data, .psq format, controller and duration tables, WAV decoder
  SampleKit.cpp   the 85 samples of the Wave folder, embedded
  patch.*         sound structure, PSF and PMF formats
  fftin.*         FFT IN analysis
src/gui/      the panel (software renderer, independent of any GUI toolkit)
  Graphics.*      bitmap decoding, colour mapping, compositing, text metrics
  Vector.*        component geometry, glyphs and scan conversion
  WindowMotion.*  menu wipes and title-bar transitions
  Controls.*      LCD/LED displays, sliders, buttons, LED matrices
  Gui.*           main panel, keyboard, LEDs, meter, mouse handling
  Dialogs.*       additive (AS) window, PARM and message dialogs, sound lists
  ToolWindows.*   theme editor, routing matrix, pop-up menus
  SeqWindow.*     the sequencer window and its edit window
plugin/       DPF wrapper (VST3, VST2, CLAP from one code base)
  ProbePlugin.*   parameters, programs, state, MIDI, thread hand-off, WAVE capture
  ProbeUI.*       window: OpenGL presentation, input mapping, file dialogs
  Params.*        the parameter table (panel control ↔ sound field)
  FactoryData.*   embedded factory sounds and harmonic sets
  SeqDoc.*        the sequencer document (song, tab sounds, samples) and its project state
  DemoSongs.cpp   the 13 demo songs, embedded
  Settings.*      the user settings file (PARM settings, panel look, window size)
```

### Engine timing

The original computed sound in control blocks of 512 samples at 44.1 kHz (256 at 22.05 kHz): envelopes, LFOs, modulation, portamento, filter cutoff and effect settings are evaluated once per block and ramped across it, and its clock was `GetTickCount()` milliseconds. The port keeps that structure exactly: the block length is `512 × fs / 44100`, and the millisecond clock is derived from the sample position, so LFO phases, envelope times and arpeggiator steps land on the same blocks as in the original but are now deterministic and locked to the DAW.

DAW MIDI arrives with sample offsets, and a block is split at each event so notes start on their exact sample. From CLv6 every voice keeps the original's 512-sample control grid of its own, restarted at its note on and note off: the VCA and filter-cutoff ramps run across that grid however the host's buffers or the events split the blocks, while modulation and effects can still depend on those boundaries (sections 9 and 11). By default (*Follow host buffer*) the engine runs in step with the host and adds no latency. With the option off it runs one control block behind the host on the original's fixed block grid and reports that block as latency.

### Threads

The engine is owned by the audio thread. The panel never touches it directly: parameter changes are atomics, whole-sound loads (programs, LOAD, project state) and additive-window edits go through a mutex that the audio thread only *tries* to take, so the audio thread never waits. Values that the engine changes itself (arpeggiator buttons, CC10 pan) are reported back to the host as parameter changes. The panel reads meters, LEDs and held keys from atomics on its idle timer.

### Parameters

Every control on the panel is a host parameter (135 in total, with the PARM settings), including the four modulation links (source, MIDI modifier, the six destination switches, the four pan destinations and the amount). The sound's non-parameter data (additive harmonics, arpeggiator memory, name) travels in the plugin state as a complete PSF file, so a DAW project restores the exact sound. The sequence is a second state entry (section 8). New parameters are appended, so projects saved with earlier releases keep their automation.

### Window

The editor keeps the 789 × 466 design coordinates for layout, hit testing and clipping. In CLv10, `Canvas` records fills, strokes, glyphs, masks and symbols for each control. After colour mapping, theming and embossing, `VectorArt` traces the original sprites, panel labels, keyboard and display strips into adjacent coloured trapezoids. Matching diagonal edges meet halfway. Fine texture and dot patterns retain the original grid.

At 100% the renderer uses the hinted letter shapes and integer pen rules. Above 100%, **Smart pixel scaling** draws at the backing resolution. Regular and bold text use outlines from Liberation Sans 2.1.5 with the existing advances. The font subset is embedded. To regenerate it, install fontTools and run `python3 tools/mkoutlines.py /path/to/liberation2 > src/gui/OutlineData.h` with the regular and bold TTF files in that directory. See [the font license](FONT-LICENSE.txt).

The scan converter resolves one row at a time using 4 × 4 samples below 300% and 2 × 2 from 300% up. Unchanged rows are reused. OpenGL presents the result at 1:1 up to the texture limit and an 8× cap. Turning the option off draws at native size with nearest-neighbour enlargement. The green LED marks whole zooms. The local `smartpixels` setting defaults to on and stays out of host state.

The idle timer advances the title bars and menu clips over 112 ms on open and 80 ms on close. Hit testing uses the actual destination from the first click. A new click finishes any remaining motion. Native system file pickers stay under OS control.

After the Mac build, run `bash tests/mac/vector.sh` for the windowless interaction tests and 43 native screen comparisons against CLv9. The three changing release labels are masked at the digits. The Mac workflow also compares host OpenGL captures against the expected frames.

The size menu includes 125%, 150% and 175% alongside whole zooms. The grip allows any size. Requests go through the host (VST3 `IPlugFrame::resizeView`, CLAP `request_resize`, VST2 `audioMasterSizeWindow`). The editor restores the saved zoom once it opens and tolerates one pixel of aspect rounding at fractional sizes.

---

## 4. Verification

| Check | Result |
|---|---|
| Wavetables and filter tables at 44.1 kHz | identical to `sys/onde44.dat` and `sys/f44_*.flt` (the files are embedded) |
| Generated tables (22.05 kHz, compared with `onde22.dat` / `f22_*.flt`) | wavetables within 2.5 × 10⁻¹⁴; filter coefficients mostly bit-identical, worst 5 × 10⁻⁷ relative (24 dB low-pass gain at the lowest cutoffs) |
| Voice output, all 72 factory sounds (note, modulation wheel, pitch bend, release) vs the original code under emulation | ≤ 1.2 × 10⁻¹⁰ for 67 sounds; one ("lazer") drifts to 7 × 10⁻⁸ through rounding in a resonant filter; four sounds differ once the pitch wheel is moved, because they use portamento and the port fixes the original's doubled bend (section 5) |
| Sample-and-hold LFO with the panel LEDs active | identical (the original draws one random number per LED change; reproduced) |
| Top-octave band at 44.1 kHz (pitches 11.0–11.4) | identical for sine, triangle and both saws |
| Distortion, delay and reverb, including the delay time changed every block | bit-identical to the original routines |
| FFT IN on five test signals | bit-identical |
| PSF written by the port vs the same sound saved by the original | identical except the one scratch byte described in section 1 |
| Windows build vs Linux build (72 sounds rendered) | within 2 × 10⁻⁹ |
| Sample rates 22.05 – 192 kHz | pitch exact at every rate |
| Steinberg VST3 validator | 47/47 passed (Windows and Linux); CLv6: 537/537 in the extended mode (`-e`) |
| AddressSanitizer / UndefinedBehaviorSanitizer / LeakSanitizer | clean: engine fuzzing (6 seeds, ~9 M frames each), panel and file fuzzing, full plugin sessions in a test host with audio on its own thread (presets, bank list, LOAD file dialog, project save/load during playback, delay automation, panel drags) |
| ThreadSanitizer | no data races in the same threaded session |
| MIDI through a VST3 host | note-off release follows the ADSR release; CC64 sustain holds released keys until the pedal comes up |
| CLv5: factory sounds with the new options off, and with VCO panning on and the VCOs centred | bit-identical to CLv4 (the four sounds that start with the arpeggiator on are excluded: its behaviour changed on purpose) |
| CLv5: sequencer, arpeggiator, panning, DC protection | see section 8 |
| CLv6: per-voice control grid, POLY, pan destinations, panel changes | see section 9 |
| CLv7: macOS (Apple Silicon) build: sound against the x86-64 builds, state, editor, pluginval, validator | see section 10 |

---

## 5. Deliberate differences

**Bugs of the original that were fixed** (they produced stuck or wrong notes, not part of the sound): pitch bend applied twice while portamento is on; notes hanging after fast repeated keys; sustain pedal and HOLD release bookkeeping; VCF II's MODUL display showing VCF I; pitch bend fully down ignored; channel pressure reaching only one voice.

**Reads outside the original's tables.** In three places the 1998 code reads memory that does not belong to the table it addresses. The port keeps the original result wherever it is defined and substitutes a safe value only where the original read unrelated memory:
- the pulse-width modulator's edge counter can run past the wavetables under extreme modulation (the port plays silence beyond the table block);
- the distortion shaper is indexed beyond its 12 entries for inputs above 1.1 (the port returns 0, as the bytes there were nearly zero);
- the square wave in the top octave band at 44.1 kHz addresses a table past the end of the wavetables; in the original this produced invalid numbers that silenced the whole output until the program was restarted. The port uses a band-limited table there. (For the other four waveforms the original's "next waveform" table is reproduced exactly.)

**Delay time smoothing** (PARM option, on by default). A change of TIME moves the read head during the next processing segment. Smoothing limits a change to four Long units or forty Short units per full control block, both 4 ms. In shorter segments the engine scales this limit by segment length and rounds down to whole units with a minimum of one. This makes the total glide depend on the host buffer and event splits. Disabling smoothing retains the original ramp.

**Not ported:** the multi-monophonic mode with SPLIT, and audio-device / MIDI-device setup (the DAW provides these). The sequencer is ported since CLv5 (section 8). The audio-input features are reproduced exactly as PROBE 1.5 ships them, which is inactive: the program never allocates its input buffers, so the VCO "input" waveform is silent, the LFO "input" waveform is a constant level and CV IN has no effect.

**Additions for DAW use:** host automation of every control, programs, project state, sample-accurate MIDI, latency reporting, resizable window, native file dialogs, CC5/CC7/CC10/RPN 0 handling, and the panel conveniences described in README.txt (drag on displays, slider grab anywhere, drawing harmonics). From CLv3 the editor also has a theme editor (per-part hue / saturation / brightness / contrast applied to the original bitmaps when they are built, so the default look stays pixel-identical), optional right-click menus and a routing-matrix view of the four links; CLv4 adds a MATRIX button (built from the panel's own LED-button bitmap and label glyphs) and the window-size readout and grip. These are drawn in the same Windows-98 style as the original's own windows and only change the editor, never the sound. CLv5 adds the sequencer, the arpeggiator clock, VCO panning and DC protection (section 8). With VCO panning and DC protection off and the arpeggiator clock on *Panel TEMPO*, the sound engine is the 1998 one, except that an arpeggio now stops when its keys are released unless HOLD or the sustain pedal is down.

---

## 6. Fixes in the plugin framework

The port uses DPF (DISTRHO Plugin Framework). Testing under sanitizers found two defects in the framework's host-interface code, which were fixed in the copy built here:
- `String::asBase64` wrote one byte past its buffer on every project save (state serialisation);
- the CLAP wrapper freed its UI event queue with `delete[]` although it was allocated with `malloc`/`realloc`, and did not check `realloc` failure.

In addition, the editor ends a drag when the mouse button is released outside the plugin window (focus taken by the DAW), so a control can no longer stay attached to the pointer.

CLv5, found with ThreadSanitizer and by review:
- the CLAP, VST2 and VST3 wrappers hand parameter values from the audio thread to the editor through a value array and a "changed" flag per parameter, written and read without synchronisation. They are now accessed atomically (value stored before its flag; the flag taken and cleared in one step), so the editor cannot pick up a flag before its value or lose an update;
- the VST2 / VST3 wrappers convert the host position to bar / beat with `numerator × 4 / denominator` quarter notes per bar in integer arithmetic, which is 0 for time signatures such as 1/8 or 3/16 and was then divided by. Such signatures (and a 0 from a faulty host) are now handled; the plugin undoes the wrappers' conversion with the same integer bar length, so the quarter-note position it uses is exact for every signature (checked for numerators 1–16 and denominators 1–32).

Parameter values (CLv5 / CLv6):
- the VST3 wrapper applied only the *first* value a host queued for the start of a block, so after a fast drag between two process calls the plugin could stay on an old value while the editor showed the new one; it now applies the last of them (CLv5);
- the CLAP wrapper's `requestParameterValueChange` returned without doing anything, so values the plugin changes itself (the arpeggiator's START / MEM interlock, CC10 pan, the sequencer's controller lane on tab 1, the PARM preferences a host may not change) never reached the host or the editor in CLAP; they are now sent as parameter events and to the editor (CLv6).

CLv7, found with pluginval and clap-validator:
- after a state load the VST3 wrapper restored the program but left its "Current Program" parameter on the value before, so the host showed the wrong program (pluginval's state test);
- the CLAP and VST3 wrappers read a saved state correctly only when the host hands it over in large pieces: with small pieces (clap-validator reads 17 bytes at a time) a byte left over from the previous piece could end a name or value early, and part of the state was lost. A string now only ends inside the bytes just read.

Window scaling (CLv4): DPF creates the editor window at the screen's scale factor, and its "automatically scale" option then scaled it a second time, so a 150 % screen opened the panel at 225 %. The editor now takes the window as created and sets its own size constraints (aspect ratio, 1:1 minimum). DPF also answers a CLAP host's early size query with the unscaled default; the editor sends one size request when it starts, so the host's window matches. Both are handled in the plugin's editor wrapper; the framework itself is unchanged.

Testing note: Steinberg's sample `editorhost` does not apply resize requests made by DPF plugins (it compares the request with the size the plugin reports, and DPF already reports the pending size), so the size grip and size menu cannot be exercised there; they were tested through CLAP with a host that resizes its window.

---

## 7. Building from source

Requirements: a C++17 compiler (GCC 9+ or Clang), GNU make, and for Linux the X11 and OpenGL development headers. Windows binaries are cross-compiled with MinGW-w64 (posix thread model).

```
# Linux
make -C plugin

# Windows (cross-compile)
make -C plugin WINDOWS=true CC=x86_64-w64-mingw32-gcc-posix CXX=x86_64-w64-mingw32-g++-posix

# macOS (Xcode command line tools): VST3 and VST2 for Apple Silicon (and the CLAP the checks use), ad-hoc signed
tools/mac/build.sh
```

The binaries are written to `bin/`. The GitHub workflow `.github/workflows/mac.yml` builds the macOS version on an Apple Silicon runner and checks it (section 10). `tools/embed.py` and `tools/embed_tables.py` regenerate the embedded data from an original PROBE 1.5 installation; `tools/embed_songs.py <ProbeDir>/Sequence plugin/DemoSongs.cpp` and `tools/embed_samples.py <ProbeDir>/Wave src/engine/SampleKit.cpp` regenerate the demo songs and samples (run them with `python3 -I`).

---

## 8. CLv5: sequencer, arpeggiator clock, VCO panning, DC protection

### Sequencer

The original's sequencer is a document (`CSequenceDoc`, `.psq`), a window (`LLDSequence`, `FUN_00420080` … `FUN_00424fb0`) with a parameter edit window (`LLDParcan`, `FUN_0041e400` … `FUN_0041f680`), and a player thread driven by a Windows timer (`FUN_004255f0`). The window was ported like the main panel: its bitmaps (175–178, 201, 206, 209, 240), layout and hit areas come from the executable, and the only visual change is the clock switch's label, which reads HOST instead of MIDI. The player runs on the audio thread's sample clock instead of a timer, in the same control-block scheduler as the voices: a step ends the current block early, so it starts on its exact sample.

- **Clock.** INT mode reproduces the original's timer: one step every `15000 / TEMPO` ms from the moment PLAY is pressed. HOST mode locates the step under the host's position: sixteenth `g = floor(4 × quarter-note position)` from the start of the timeline; consecutive sixteenths advance the pattern / song as the original does (pattern length, song repetitions, end marker and loop target), and any other change (start, jump, loop, relocation) recomputes the song position from the beginning, so the sequence always plays what belongs to the host's bar. A step is only played on its boundary (not when the host starts in the middle of a sixteenth).
- **Look-ahead and transport.** The engine renders one control block ahead of the host. It therefore keeps a short history of the host's transport (one entry per host buffer) and evaluates the transport at the position it is rendering, and a block never runs across a host start, stop, jump or tempo change that is already known. PLAY / SONG PLAY (or a project restore) takes effect from the host's position at which it arrived, never from the transport history before it.
- **Instruments.** Tab 1 is the panel's sound: its notes use the polyphonic voices (one note at a time per track, as in the original's tab voices), its controller lane changes the panel's parameters through the same path as MIDI CCs, so the host and editor see them. Tabs 2–8 each own a voice and an effects chain with their own sound (in the original, synth tracks required the multi-mono mode, whose voices these are). Samples play with linear interpolation at the file's rate × 2^(transpose / 12), with the original's DirectSound volume (`(log10(9x + 1) − 1) × 6000` hundredths of a dB) and pan (`pan × 10000 / 40`); a sample cut off by its next hit fades out in 1.5 ms instead of clicking.
- **Threads.** The editor edits its own copy of the document and sends it to the plugin, which hands the audio thread a plain copy (song, tab sounds, sample pointers) through a mailbox that the audio thread only tries to lock. Samples are reference-counted: the plugin keeps every sample of a snapshot alive until the audio thread has installed a later one, and the audio thread stops a sample whose pointer changed, so a sample is never freed while it plays.
- **State.** The sequence is the plugin state entry `sequence`: the song as a `.psq`, the selected pattern and song step, the tab sounds as PSF data, per sample track either the built-in sample's name, the file's data (up to 48 MB per project) or its path, and the armed play mode (HOST mode). Paths taken from songs or projects that point to another computer (`\\server\...`) are never opened.

### Arpeggiator

The original's arpeggiator (`FUN_00402380` and the timer part of the audio thread) is a pattern recorder: MEM records note offsets, START arms it, the first key starts the pattern and later keys transpose it, and steps fall every two `ftol(30000 / TEMPO)` ms ticks. That timing and the pattern logic are unchanged (including the LED's random-number draw, which the sample-and-hold LFO depends on). Added: with nothing recorded, START arpeggiates the held keys; the arpeggio is gated by the keys unless HOLD or the sustain pedal latch it; and the step clock can be a division of the host tempo, locked to the host's beat grid while the transport runs (a chord struck just before a grid line counts as that line, so it does not step twice).

### VCO panning

With the option on, each voice renders its two buses in stereo: every source (VCO I, II and III, and the noise, which stays centred) is rendered on its own, in the same accumulate state the mono path uses (the pulse wave depends on it), and added to the left and right buses with linear gains ramped across the block; the filters and the VCA run once per side, and the effects chain gets a second instance for the right channel that continues the mono state when panning is switched on. A link's PAN destination adds `0.4 ×` the link's modulation value to the pan position (so an LFO at amount 100 sweeps it from side to side). A centred source gets gains of exactly 1, so the stereo path then produces the mono path's samples bit for bit; with the option off the mono path is used unchanged.

### DC protection

A one-pole high-pass at 5 Hz (`y = x − x₋₁ + R·y₋₁`, `R = 1 − 2π·5 / fs`) on both outputs, after the effects, the sequencer's instruments and samples, and before the final clip. Its state is kept out of the denormal range.

### Verification of the CLv5 additions

| Check | Result |
|---|---|
| Factory sounds, options off / VCO panning on with centred VCOs | bit-identical to CLv4 (68 sounds; the four that start with the arpeggiator on are excluded) |
| VCO pan −100, PAN link with LFO I | left only; balance sweeps from side to side |
| Chord arpeggio at host tempo 1/8, 120 BPM | steps on the 11025-sample grid; stops on release; HOLD latches |
| MEM pattern at panel TEMPO 240 | 250 ms steps, transposed by the key |
| Sequencer HOST mode (demo song "drum1") | first step at beat 1 after latency compensation; follows the host for 16 steps; stops with the host; restart at beat 2 plays step 5 |
| Sequencer INT mode, TEMPO 100 | a step every 150 ms |
| Song mode with synth tabs ("Squark") | plays through its song list, finite output |
| Project save / restore in a CLAP host with transport | sequence and armed mode restored; silent until the host starts; INT-mode songs are not started by a restore |
| Settings file | a setting changed in PARM is the default of the next instance |
| NEW in the editor (real plugin, Xvfb) | engine state identical to a fresh instance; effect tails cut |
| Sequencer window | every button, display, slider, menu and the edit window driven by script; SEQ → LOAD → PLAY → host transport and project reload in the real plugin |
| Mutated songs, samples, sounds (with the plugin trailer) and project states | 40,000–60,000 each, ASan / UBSan clean; 300 corrupted songs played with random transport jumps |
| Random editor events (sequencer included) | 980,000, ASan / UBSan clean |
| ThreadSanitizer (scripted plugin session with GUI and audio threads) | no data races in PROBE or DPF (the only reports were inside the software OpenGL driver of the test machine) |
| VST3 validator | 47/47 on Linux and on Windows (Wine) |

---

## 9. CLv6: control grid, POLY, pan destinations, panel and host fixes

### Clicks: the voices' own control grid

The original evaluates envelopes and modulation once per 512-sample block and ramps the VCA gain (`FUN_00402260`) and the filter cutoff across the block: a rise of more than 0.25 (or any change right after a note on) over the first quarter of the block, other changes over the whole block, and a cutoff jump of more than an octave over a quarter block. The port computed those ramps per *rendered* block. A rendered block is shorter whenever the host's buffer or an event ends it early, so in low-latency mode with small host buffers, or with notes a few samples apart, a ramp meant to last 128 or 512 samples was squeezed into a few samples - a click. Each voice now keeps the control grid of the original: a control point every 512 samples counted from its last note on or note off. The ramp toward the new target starts at a control point and continues across as many rendered blocks as it takes, and a value read between two control points waits for the next one. On the original's own block timing (every block 512 samples, events on block boundaries) this is the same computation, sample for sample: all 68 factory sounds without the arpeggiator render bit-identical to CLv5. The earlier buffer comparison covered a limited set of inputs. The wider CLv8 checks in section 11 found differences across buffer sizes.

What remains is the original's own sound: an envelope with attack 0 rises in the first quarter block (2.9 ms), as in 1998. The built-in samples of the sequencer end at silence, and the oscillators run freely (they are not restarted at a note on), so neither starts or ends a note with a jump.

### POLY

The button that was CV IN (the original's audio-input tracker, which PROBE 1.5 never runs) switches the voice allocation. Off, the original's (`FUN_00417aa0` manager): the oldest slot over the PARM polyphony, with released slots counted as free - so a new key takes the first released voice even while its release still sounds. On, all 16 voices of the engine are used, and a key takes, in this order, a released voice whose VCA is silent, the voice released longest ago, the oldest held key. The arpeggio keeps voice 0 as before. With POLY off the engine is unchanged.

### Pan destinations

Each link has four pan destinations: the master pan (CLv5's PAN, moving all three VCOs) and Pan 1 / 2 / 3 for one VCO each, as twelve new sound fields after CLv5's (`0x2d8 + link × 3 + VCO`, written in the PSF trailer that PROBE 1.5 ignores). The modulation is kept per VCO (`0.4 ×` the link value, summed over the links and added to the VCO's pan). They are host parameters 123-134.

### Arpeggiator TEMPO against the host tempo

The PARM setting is now an on/off switch, and the TEMPO display picks the note value: a TEMPO of *T* stands for *T* steps per minute at 120 BPM, i.e. a step of 120 / *T* quarter notes, rounded on a logarithmic scale to the nearest of 1/1, 3/4, 1/2, 3/8, 1/3, 1/4, 3/16, 1/6, 1/8, 3/32, 1/12, 1/16, 1/24, 1/32. Each note value has the TEMPO that selects it exactly (30, 40, 60, 80, 90, 120, 160, 180, 240, 320, 360, 480, 720, 960), and the display's arrows, drag and wheel step through those, so a sound keeps an ordinary TEMPO number and plays at the original's speed when the option is off. The display draws the value with a "/" glyph added to the original digit strip (a two-pixel diagonal in the colour of a lit segment, so it gets the LCD and LED looks from the same mapping and smoothing as the digits). The arpeggiator LED - whose changes draw a random number that the sample-and-hold LFO then misses - now follows the original's free-running timing whenever no arpeggio is running on the host tempo, so a sound with a random LFO plays the original's random sequence with the option on as well.

### Panel

- **PAN rows.** With *Enable panning* the bitmaps of the three VCO panels are rebuilt before they are mapped and composited: the label pixels of RANGE, COARSE and FINE (and WAVE / S.VCO1 in VCO III) move up ten pixels (nine for VCO III's WAVE) with their displays, and "PAN" is set below them from the panel's own letters (P from the VCF panel's TYPE, A and N from RANGE), so the new row goes through the same colour mapping, emboss filter and theme as the rest of the panel. Without the option the bitmaps are untouched.
- **MATRIX** (button, matrix window and menu entries) only with *Enable matrix*; off, the NOISE panel is the original's.
- **POLY's label** is spelled from the glyphs of bitmap 158 (P, L and Y from PLAY, O from HOLD).
- **About** shows bitmap 228, the splash screen the original opens at start-up (`FUN_00428280`), in a window inside the plugin.
- **Bold captions** were drawn twice one pixel apart, which merged neighbouring letters ("Parameters"); they now use a bold text routine that also advances each letter one pixel, like GDI's synthesized bold.

### Fast knob moves

- **Sliders.** `FUN_004110d0` moves a slider's value by `dy × range / track length` from where the drag started, so a knob drawn on the bottom pixel could still be a few steps above the minimum (a VCO level "at 0" still sounded faintly). The knob now follows the pointer in whole pixels and each pixel stands for the largest value drawn there, which makes the bottom exactly the minimum and the top exactly the maximum. The wheel moves to the next even pixel, so it never stops one pixel above an end. The slider's name and value show in the tab while it moves.
- **Echoes.** Hosts pass the editor's values on to the plugin a block or more later, and the plugin then reports each one that differs from the value it already has (VST3), so during a fast movement the editor heard older values of the same movement. The knob jumped back, and the next wheel notch started from the old value and was lost. For a short time after the editor's last edit of a parameter, host values that differ from the editor's own are now treated as late echoes and not shown; a wheel movement is one gesture (one undo step in the host) that ends 350 ms after the last notch. When the movement has settled, the editor compares the value the plugin really uses with its own and sends its own once more if a host delivered an older step last; if the host then insists (automation), its value is shown.
- **CLAP.** DPF's CLAP wrapper ignored values the plugin changes itself (`requestParameterValueChange` returned without telling anyone); they are now sent to the host as parameter events and to the editor.

### Settings

*Follow host buffer*, the output clip, delay smoothing and DC protection are preferences for every PROBE: the plugin ignores values a host or a project sends for them (and tells the host the value in use), every PROBE of the process applies a change at once (a process-wide generation counter checked by the audio thread), and new instances read them from the settings file. Polyphony, panning, POLY and the arpeggiator setting stay host parameters saved with the project; the editor writes the last choice to the settings file as the default of new instances. CLv5 wrote its low-latency value with every settings change while its default was the look-ahead, so that key is not taken over (the new key is `hostbuf`); CLv5's arpeggiator division becomes the on/off switch. *Reset to defaults* restores a fresh installation's settings and panel options (theme and window size stay).

### Verification of the CLv6 changes

| Check | Result |
|---|---|
| Voice output vs the original code under emulation, all 72 factory sounds | 63 within 1.7 × 10⁻¹⁰, "lazer" 6.7 × 10⁻⁸, the four portamento sounds differ after the pitch bend as before (section 5); the four sounds stored with START on cannot be compared block by block (their arpeggio steps on the exact sample) |
| Effects vs the original code under emulation (distortion, the four delay types with a time change, reverb) | bit-identical |
| Factory sounds on the original's block timing | bit-identical to CLv5, mono and with panning on and centred VCOs; also with the arpeggiator on the host tempo and the host playing (no arpeggio running) |
| Note on / off clicks, host buffers 32-512 samples and look-ahead | identical output in every mode; high-frequency transients within 0.3 dB of the original timing |
| POLY | 16 voices: after 24 short overlapping notes all 16 voices still sound (POLY off: one, the released voice being reused each time); a new key takes the voice released longest ago, the oldest key when all are held; POLY off: the PARM count, unchanged allocation |
| Arpeggiator note values at 120 BPM | TEMPO 120 / 160 / 240 / 480 step every 22050 / 16538 / 11025 / 5512 samples; every TEMPO maps to the nearest value |
| Pan destinations | Pan 1 and the master pan move VCO I, Pan 2 and Pan 3 do not; PSF trailer round trip |
| Fast knob moves (editor with a host that echoes two notches late, and one that delivers an older value after the last) | no notch lost, panel and engine agree; the late value is corrected once; a host that insists wins |
| Sliders | every pixel maps to a value drawn on it; drag and wheel reach exactly 0 and the maximum |
| Settings (CLAP host) | defaults; host and project values for the preferences ignored and reported back; per-project values restored; CLv5 files migrated |
| Editor in the real plugin (CLAP, Xvfb) | PARM: Enable panning / matrix, Reset to defaults; wheel on a slider (one gesture, exact 0, value readout); right-click → About |
| Random editor events with late host echoes, About, matrix and pan switching | 350,000, ASan / UBSan clean |
| AddressSanitizer / UBSan, ThreadSanitizer | the scripted editor-and-audio session (PARM changes, POLY, wheel, About, arpeggio and transport) is clean |
| VST3 validator | 537/537 (extended) on Linux and on Windows (Wine) |

---

## 10. CLv7: macOS

The macOS version is the same source built with Apple's Clang for Apple Silicon (arm64, macOS 11 or newer) as VST3 and VST2 (`PROBE.vst`); a CLAP build of it is made for the checks only. `tools/mac/build.sh` builds and signs them; the workflow `.github/workflows/mac.yml` does that on a GitHub-hosted Apple Silicon Mac, runs the checks below (`tools/mac/ci.sh`), packages the result (`tools/mac/package.sh`) and pushes everything to the branch `mac-build`.

**Floating point.** The x86-64 builds compute with SSE2 doubles and never fuse a multiplication and an addition. Clang for arm64 fuses `a * b + c` into one instruction (rounded once instead of twice) unless told not to, and `-fno-fast-math` restores that default: the makefile puts `-ffp-contract=off` after it, and the check disassembles the engine's object files and finds no fused instruction. Denormals: the plugin flushes them to zero while it renders, on x86 through the SSE control register and on arm64 through FPCR.FZ. `long double` is 80-bit on x86-64 and 64-bit on arm64; it is only used to generate the wavetables, which at 44.1 kHz are the original's own files, so it matters only at other sample rates, in the last bit of some table values.

**Editor.** DPF draws through OpenGL in an `NSOpenGLView` (pugl). pugl asked only for a hardware-accelerated pixel format, and a Mac without one (the GitHub runner is a virtual machine) got no pixel format and an empty window; it now falls back to the same format from any renderer, Apple's software renderer included. On the Mac, Control + left click is the right click (DPF passes it on as a left click with Control), and Command does what Ctrl does elsewhere (the sequencer, Ctrl + wheel on the keyboard): both are mapped in the plugin's editor wrapper.

**Packaging.** The bundles are signed ad hoc (Apple Silicon runs no unsigned code; the signature seals the bundle's Info.plist); they are not notarized, which needs a paid Apple developer account, so macOS asks once before opening the installer ("Read me first.txt"). `Install PROBE.pkg` puts both bundles into /Library/Audio/Plug-Ins with a component list that never relocates them to another copy on the Mac; files an installer writes carry no download mark, so DAWs load them without a further step. DPF's generic Info.plist gives the bundles one identifier and version 1.0; each now has its own identifier and the plug-in's version. PARM settings are kept in ~/Library/Application Support/PROBE. DPF's VST2 wrapper has no host programs (on every system); `tools/mac/host_vst2.cpp` loads factory sounds through the plugin's `patch` state instead, which is the same decode-and-apply path as a program change.

**Checks** on the GitHub Apple Silicon runner (macOS 15.7), release build:

| Check | Result |
|---|---|
| Bundles | arm64, signature valid (`codesign --verify --strict`), Info.plist valid |
| Fused multiply-adds in the engine's object code | none |
| Same render through the VST2 and the CLAP build (6 factory sounds, chords, controllers, POLY; 44.1 and 48 kHz) | bit-identical |
| VST2 render against the Linux x86-64 build, 44.1 kHz | bit-identical |
| VST2 render against the Linux x86-64 build, 48 kHz (generated wavetables) | 56 of 1,048,576 samples differ, by at most 3.7 × 10⁻⁹ (166 dB below the peak) |
| Engine regression (68 factory sounds, 130,000 frames each) against the Linux x86-64 build | 65 sounds bit-identical; three differ by at most 3 × 10⁻⁸ (144 dB below their peak), from the last bit of the system's math functions |
| VST2 state: saved, another sound loaded, loaded again, saved | the same 5,552 bytes |
| Editor in a VST2 host window (`tools/mac/ui_vst2.mm`) | opens at 789 × 466; PARM opens the Parameters dialog, Control-click the panel menu, its About the splash screen; closes cleanly |
| Editor's OpenGL frame read back (test build) | the panel, 94 % of the frame drawn (Apple Software Renderer) |
| pluginval, strictness 10 with the editor tests, VST3, three rounds | passed |
| Steinberg VST3 validator, extended | 537/537 |
| clap-validator (CLAP build of the same source) | 18 passed, 3 skipped, 0 failed |
| `Install PROBE.pkg` installed on the runner | both bundles in /Library/Audio/Plug-Ins, signatures valid, no download mark |

Not covered by the runner: a 2x (Retina) screen (its virtual display has no such mode; DPF creates the window at the screen's scale and the editor draws at whatever size the window has, as on scaled Windows screens), and real DAWs.

## 11. CLv8 reliability checks on Apple Silicon

The Mac regression suite in `tests/mac/run.sh` verifies the 16 engine files against CLv7 and compares five audio files against `tools/mac/reference-mac-arm64.sha256`. The reference source is `7664f9b6455c9ed190b8e82bae357ee3c9ceec44`. The suite also tests all 72 factory programs, including the arpeggiators, and exercises VST3 streams that split a record across multiple reads and writes. The Matrix and effects tests drive the panel with scripted gestures. The grid, effects, recall and Matrix tests run under AddressSanitizer and UndefinedBehaviorSanitizer.

**Timing.** With MIDI events at frames 16,384, 32,768 and 49,152, 256- and 512-frame buffers gave different samples for 51 of 72 programs at 44.1 kHz and 68 at 48 kHz with Follow host buffer on. Both comparisons matched for all programs with the fixed-block option. The option is global and adds one control block of latency. The tests keep this difference visible.

**First repeat.** With modulation off, a fresh delay ramp from zero over N frames finishes at the nominal distance times (N−1)/N. At 48 kHz a Long TIME of 250 with a 256-frame segment produces the first differing sample after 11,953 frames. A single-frame segment at enable reads the previous circuit of the delay line, 53,000 frames. The tests preserve both results. Later TIME changes start from the previous target. The editor's tempo calculator writes the existing parameter just once.

**Project and host behaviour.** The PSEQ v1 payload can end in an optional NAME table for inactive sample assignments. The CLv7 reader stops at the arm byte. VST3 and CLAP validate the DPF stream structure before applying fields. VST2 checks each table against the supplied chunk length. PROBE reserves 256 additional MIDI slots after the normal 512-event budget for releases, followed by an emergency all-sound-off and controller reset. The VST3 reports an unlimited tail because feedback and held notes can continue indefinitely. Choose an explicit render end for those parts.

**Output.** The wrapper checks both channels after rendering and before WAVE capture. It zeroes non-finite values and clamps only samples outside ±1. This changes over-range output with the original clip disabled. The default engine clip remains ±0.99. Peak bounds alone cannot predict perceived loudness or guarantee the behaviour of downstream processing.

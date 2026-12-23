# PROBE 1.5 — plugin port changelog

**Laurent Lecatelier-Dudec** wrote the original *PROBE — The Virtual Analog Studio*, published by **Synoptic**.

This changelog covers the independent plug-in port. Each CLv number corresponds to the last part of the version shown in your DAW. For example, CLv10 is 1.5.10. The first two builds are grouped under CLv1.

---

## PROBE 1.5 CLv10 — Vector editor

- **Scaling.** Smart pixel scaling now draws at the window resolution above 100%. Controls, sprites and displays use shapes traced from the original artwork. Menu and dialog text uses font outlines at larger sizes. The 100% panel retains the original pixel grid. Turn Smart pixel scaling off in the size menu for nearest-neighbour enlargement, including the old 200% look.
- **Window motion.** Menus unfold from the invoking edge. Tool windows and dialogs use a moving Windows 95-style title bar. Clicks take effect immediately, even during a transition.
- **Compatibility.** The saved zoom, local scaling preference, control positions and hit areas carry over. No changes to synthesis, automation, project state, song data or playback.
- **Tests.** Added native-size image comparisons, offscreen opening and closing tests, rapid input and clipping checks, and host framebuffer comparisons at fractional and whole zooms.

## PROBE 1.5 CLv9 — Smart pixel scaling

- **Window size.** Click the percentage at the bottom right to select 125%, 150% or 175%. The corner grip still allows any size. The editor remembers the requested zoom when the host adjusts the window by a pixel to fit the aspect ratio.
- **Smart pixel scaling.** Fractional zooms blend just the edges of the original pixels by default. Uncheck the option for nearest-neighbour scaling. Whole zooms always keep the exact pixel grid.
- The filter choice is local to this computer. Project data, automation and audio processing are unchanged.

## PROBE 1.5 CLv8 — Project recall and live performance

- **Opening projects.** A host-synced pattern starts on the saved pattern and step. Saving again before the first audio callback keeps the armed state. A malformed sequence leaves the current song intact. Pending additive edits no longer overwrite a newer patch.
- **Samples and songs.** Switching a track between sample and synth keeps the sample identity. Missing WAV links survive a save. The editor reports missing media and asks before replacing a shared instrument. It protects adjacent patterns and the end of the song list during edits.
- **Performance.** Dense MIDI traffic reserves room for note and pedal releases. An exhausted release queue triggers a reset. The VST3 pitch wheel reaches full up, accepts parameter-only updates and reports an unlimited tail for held notes and feedback. CLAP resets clear active audio. The editor finishes gestures and releases its keyboard on focus loss or close.
- **Effects.** The panel accepts automation after a gesture. Held arrows remain visible. Delay edits show the nominal time or modulation rate. With context menus enabled, right-click TIME to set a division of the current host tempo once. Legacy Delay Mod Frequency values below 1 display as 1.
- **Matrix.** The original four links stay in place. Direct CTL1 and AFTO routes appear as MIDI. Overview protects occupied links, including hidden PAN assignments, and offers a choice for overlapping routes. Use SOURCE to clear a whole link.
- **Files and output.** The plug-in checks state boundaries and writes through temporary files. At the host and recording outputs it replaces non-finite samples with zero and caps over-range samples at ±1, even if you disable the default ±0.99 clip. This guard does not control listening volume.
- **Compatibility.** The engine, effects, factory data and parameter IDs remain unchanged. The Mac tests pin CLv7 reference audio and preserve the existing dependence of delay timing on event positions. The release checks target macOS on Apple Silicon.

---

## PROBE 1.5 CLv7 — Mac version (Apple Silicon): VST3 and VST2

**Added**
- **macOS (Apple Silicon, macOS 11 or newer):** PROBE as **VST3** (`PROBE.vst3`) and **VST2** (`PROBE.vst`), with an installer (`Install PROBE.pkg`) that puts both into /Library/Audio/Plug-Ins. The plug-ins are signed but not notarized by Apple: "Read me first.txt" shows the one-time approval in System Settings. The sound is the same as on Windows and Linux (see Verified).
- On the Mac: PARM settings are kept in ~/Library/Application Support/PROBE. Control-click (or a two-finger click on a trackpad) is the right click, and Command does what Ctrl does on Windows and Linux (the sequencer's Ctrl functions, Ctrl + wheel on the keyboard).

**Changed**
- The Mac download is one folder, *PROBE 1.5 for Mac*: the two plug-ins, the installer, "Read me first.txt" (installing, finding PROBE in the DAW, uninstalling), the manual (Manual.txt) and this list (Changes.txt).
- Plugin version 1.5.7 on all three systems; the Windows and Linux downloads keep their CLv6 layout.

**Fixed** (plugin framework, all systems)
- **VST3:** after a project or a saved preset was loaded, the host's program display ("Current Program") still showed the program chosen before.
- **CLAP / VST3:** a project state handed over by the host in small pieces could lose part of the sound.

**Verified**
- On a GitHub-hosted Apple Silicon Mac (macOS 15): see README-PORTING.md, section 10. In short: both bundles arm64 with valid signatures; the VST2 renders the same as the CLAP build of the same source, and like the Linux x86-64 build (44.1 kHz bit-identical; 48 kHz within 3.7 × 10⁻⁹, 166 dB below the peak); the VST2 state comes back byte for byte; the editor opens in a VST2 host window, draws the panel, and opens PARM, the panel menu (Control-click) and About; pluginval at strictness 10 with its editor tests passes the VST3, three rounds; Steinberg's validator 537/537; the installer puts both plug-ins in place with valid signatures.
- Windows and Linux builds of the same source: VST3 validator 537/537 (Windows under Wine); on Linux the VST2 and the CLAP render the test phrase bit-identically to the CLv6 build.

---

## PROBE 1.5 CLv6 — Clicks, knob moves, POLY, PAN rows, host-tempo arpeggio

**Fixed**
- **Clicks with small host buffers or close events.** The VCA and filter ramps of the original (over a 512-sample control block) were squeezed into whatever block the host's buffer or the next MIDI event left, a few samples in the worst case. Every voice now keeps the original's control grid of its own, counted from its note on and note off, and its ramps run across as many host buffers as they need. This preserved the CLv5 result on the original block timing. Later testing found buffer-dependent differences with Follow host buffer enabled. See section 11 of README-PORTING.md.
- **Fast knob moves.**
  - A slider at the bottom of its travel could still be a few steps above 0 (a VCO level "at 0" still sounded faintly): the knob now follows the pointer pixel by pixel, and the bottom pixel is exactly the minimum, the top exactly the maximum. The mouse wheel stops exactly at both ends too.
  - Hosts pass the editor's values on to the plugin a block or more later; during a fast movement the panel showed those older values, the knob jumped back, and wheel notches were lost. The panel now keeps its own value while it is being moved and briefly afterwards, then checks that the plugin ended on it (and sends it once more if a host delivered an older step last).
  - A wheel movement is one edit for the host (one undo step) instead of one per notch.
  - While a slider moves, its name and value are shown in the tab under the keyboard.
- **Title bars** of the windows and the bold menu headers: letters no longer run into each other ("Parameters").
- **CLAP:** values the plugin changes itself (the arpeggiator's START / MEM interlock, CC10 pan, the sequencer's controller lane on tab 1) now reach the host and the editor.
- The minus sign of the panel's small text is three pixels wide (it looked like a dot on the PARM "-" button).

**Added**
- **POLY** (the GENERAL panel's CV IN button, which had nothing to do in the plugin): true polyphony - all 16 voices, a new key takes a silent voice first, so release tails are no longer cut by the next note. Off: the original's voice sharing over the PARM polyphony.
- **PAN rows in the VCO panels** (PARM > *Enable panning*), placed as in the mockup: RANGE, COARSE and FINE move up and PAN sits at the bottom of VCO I, II and III, with its label in the panel's own letters. Without the option the panels have the original layout. The bar under the keyboard no longer has pan displays.
- **Pan link destinations:** *Master Pan (VCO Panning)*, *Pan 1*, *Pan 2*, *Pan 3* for each link (right-click the link's PAN LED, or the destination LEDs), and PAN, PAN 1, PAN 2, PAN 3 columns in the routing matrix - all only with *Enable panning*.
- **Arpeggiator TEMPO in note values of the host tempo:** with the PARM option (on by default) the TEMPO display shows and sets 1/1, 3/4, 1/2, 3/8, 1/3, 1/4, 3/16, 1/6, 1/8, 3/32, 1/12, 1/16, 1/24 or 1/32 of the host's tempo. Off: the original's TEMPO.
- **PARM:** *Enable panning*, *Enable matrix* (the MATRIX button and the routing matrix; off by default, so the NOISE panel keeps its original layout) and *Reset to defaults*. The *Routing matrix…* button left PARM (the MATRIX button opens it).
- **About PROBE…** in the right-click menu of the empty panel: the original's splash screen in the plugin window. The empty panel's menu is always available; the menus on controls stay a PARM option.

**Changed**
- **Follow host buffer** (formerly *Low latency*) is **on by default**: no plugin latency. It, the output clip, delay smoothing and DC protection are now preferences for every PROBE: projects and hosts no longer change them, and a change applies to every open PROBE. The CLv5 low-latency value in the settings file is not taken over (it was written with every settings change while its default was off).
- The arpeggiator's PARM setting is an on/off switch; the note value comes from the TEMPO display (CLv5's *Host tempo 1/8* default corresponds to TEMPO 240).
- The arpeggiator LED (whose changes feed the sample-and-hold LFO's random numbers, as in the original) keeps the original's timing unless an arpeggio is running on the host tempo.
- Plugin version 1.5.6; 135 host parameters (13 new: POLY and Link 1–4 > Pan 1 / 2 / 3).

**Verified**
- Voices of all 72 factory sounds against the original program's machine code under emulation: 63 within 1.7 × 10⁻¹⁰, as in CLv1 (the others: "lazer" 7 × 10⁻⁸, four with portamento and pitch bend that the port fixes on purpose, four that start with the arpeggiator). Effects: bit-identical to the original routines.
- Factory sounds on the original's block timing: bit-identical to CLv5, also with the arpeggiator set to the host tempo while the host plays.
- Click measurements with host buffers of 32–512 samples and the look-ahead: identical output, within 0.3 dB of the original timing.
- Editor tests with a simulated host that echoes values late: no wheel notch lost, panel and plugin agree; drag and wheel reach exactly 0.
- In the real plugin (CLAP, X11): PARM options, Reset to defaults, the wheel on a slider, right-click → About, settings file contents; settings migration from CLv5 files.
- ASan / UBSan and ThreadSanitizer clean for a scripted editor-and-audio session; 350,000 random editor events (with late host echoes) clean.
- VST3 validator, extended mode: 537/537 on Linux and on Windows (Wine).

---

## PROBE 1.5 CLv5 — Sequencer, arpeggiator clock, VCO panning, DC protection

**Added**
- **The 17-track step sequencer of PROBE 1.5** (SEQ button), in the original window: 17 tracks, 16 patterns of up to 24 steps, a 100-step song list, mute / solo, the velocity, duration and controller edit window, CLEAR / COPY / PASTE, HIDE, the track menu, and LOAD / SAVE of `.psq` songs that PROBE 1.5 reads.
  - **HOST mode** (default): press PLAY or SONG PLAY once, and the sequence starts, stops, loops and jumps with the host's transport — one step is a 16th note at the host tempo, step 1 on the first beat of bar 1. With the host stopped, PLAY previews the sequence at the host tempo. TEMPO shows the host's tempo. **INT mode** plays at the window's own TEMPO, like the original. The window's MIDI switch now reads HOST.
  - Sample tracks play the **85 samples of PROBE 1.5's Wave folder** (built in) or any `.wav` file, with the original's DirectSound volume and pan laws. Synth tracks play **tab 1 = the panel's sound**, or **tabs 2–8**: instruments with their own sound and effects (factory sounds or `.psf` files), one note at a time like the original's multi-mono voices. A synth track's controller lane automates one of 37 sound parameters.
  - The **13 demo songs** are built in (LOAD…). Loading a `.psq` finds its samples and sounds in the built-in kits and factory sounds, next to the song, and in the `Wave` / `Sound` folders of a PROBE 1.5 installation; missing files are listed.
  - The whole sequence is **saved with the project**: song, tab sounds, and samples from files (embedded up to 48 MB, beyond that re-read from their file). Whether PLAY or SONG PLAY was armed is saved too, so a reopened project starts with the host again.
- **Arpeggiator clock** (PARM, default *Host tempo 1/8*): 1/1 … 1/32, triplets and dotted values follow the host tempo, locked to the host's beat grid while it plays. *Panel TEMPO (original)* keeps the 1998 timing.
- **VCO panning** (PARM option, **off by default**, not part of the original): PAN I / PAN II / PAN III displays in the bar under the keyboard (−100…+100, the panel's own LCD displays), a **PAN destination in each LINKS row** (LED labelled PAN, between the MIDI and destination LEDs) and a PAN column in the routing matrix. The GENERAL panel's PAN stays the master pan. All are host parameters. With centred VCOs the output is bit-identical to the mono path.
- **DC offset protection** (PARM option, **on by default**): a 5 Hz high-pass on the final output, after all effects and the sequencer's instruments and samples.
- **All PARM settings are remembered** in the user settings file as soon as they are changed (polyphony, low latency, output clip, delay smoothing, VCO panning, DC protection, arpeggiator clock), and become the defaults of every new PROBE — also after the plugin was closed or removed. A project keeps the values it was saved with. The settings file is replaced in one step, so two PROBEs never read a half-written file.

**Changed**
- **Arpeggiator:** START without a recorded pattern now arpeggiates the held keys in ascending order (the original switched START off again). The arpeggio plays while keys are held; HOLD or the sustain pedal latch it, and a new chord replaces a latched one. MEM-recorded patterns work as before (first key starts, later keys transpose) and are now also gated by the keys.
- Plugin version 1.5.5; 122 host parameters (10 new: VCO I–III Pan, Link 1–4 > PAN, VCO Panning, DC Offset Protection, Arpeggiator Sync).

**Fixed**
- **Panel values vs. sound:** settings changed in PARM are now sent to the host as proper edits (begin / value / end), so hosts no longer drop them or send the old value back; NEW and LOAD report every changed control to the host; a host that sends the already selected program again (on transport start or project restore) no longer reloads it over NEW, LOAD or your edits.
- **NEW** resets the sound completely: all controls, the echoes and reverb tails, the arpeggiator and the notes still sounding. Verified: the engine state after NEW is identical to a freshly opened PROBE.
- **Plugin framework (DPF):** values and change flags that the audio thread hands to the editor are now read and written atomically (CLAP, VST2, VST3), so an update can no longer get lost on its way to the panel; a time signature such as 1/8 or 3/16 (or 0 from a faulty host) no longer divides by zero when the host position is converted.

**Verified**
- The 68 factory sounds that do not start with the arpeggiator on render bit-identical to CLv4 with the new options off, and with VCO panning on and the VCOs centred (the other four use the changed arpeggiator).
- Engine tests: VCO pan and PAN link, chord and pattern arpeggios on the host grid and at the panel TEMPO, HOLD / release gating, sequencer HOST mode (start on beat 1 after latency compensation, stop, relocate, loop), INT step timing, song mode with synth tabs, DC removal.
- Plugin tests in a CLAP host with a transport: project save / restore of the sequence including the armed state, restore with the host stopped stays silent, settings written by one instance are the defaults of the next.
- Editor tests with the real plugin (CLAP, X11): NEW, PARM settings, SEQ → LOAD → PLAY with the host transport, project reload. In a test harness every button, display, slider, menu and the edit window of the sequencer window, the VCO pan displays, the LINKS PAN LEDs and the matrix PAN column were driven by script.
- AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer: clean for the scripted plugin session and 980,000 random editor events (sequencer window included); 40,000–60,000 mutated songs, samples, sounds and project states each, and playback of 300 corrupted songs with random transport jumps. ThreadSanitizer: no data races in PROBE or the plugin framework in the scripted session (two reports came from inside the test machine's software OpenGL driver).
- VST3 validator: 47/47 on Linux and on Windows (under Wine). The Windows build was also run in Steinberg's editor host under Wine: SEQ, LOAD of a demo song and the sequencer window work as on Linux.

---

## PROBE 1.5 CLv4 — MATRIX button, window size indicator, matrix clicks

**Added**
- **MATRIX button** in the NOISE panel, to the right of the TYPE / LEVEL displays. It is built from the panel's own LED-button bitmap, with a label spelled from the original label glyphs, and scales with the panel. It opens and closes the routing matrix, and its LED is lit while the matrix is open. The matrix now first opens on the left, so it does not cover the button.
- **Window size indicator** in the bottom-right corner:
  - a recessed readout with the size in percent and a green LED that lights when the size is pixel-exact;
  - a size grip in the corner: drag for any size (fine scaling). Whole sizes catch the corner when it comes within a few pixels;
  - click the readout, or right-click the readout or the grip, for the **pixel-exact sizes 100 %, 200 %, 300 % and 400 %** (each panel pixel is exactly 1×1, 2×2, 3×3 or 4×4 screen pixels). Sizes such as 120 % or 150 % cannot keep the pixel grid, so they are left to the grip. On Windows, sizes larger than the screen are greyed out. *Window size…* is also in the right-click menu of the empty panel;
  - the size is remembered in the settings file and restored when the editor opens. Resizing the host's window frame is remembered too. It is not stored in projects.
- **Routing matrix:** a dotted focus frame on the cell under the pointer, and a status line that explains that cell.

**Changed**
- **Routing matrix colours:** positive amounts are **green** and negative amounts **red**, in the amount bars, the destination switches and the overview. A route with amount 0 is **yellow**: it is connected but has no effect yet.
- A destination switched on for a link without a source is drawn hatched; the link's SOURCE cell flashes and the status line says what is missing.
- SOURCE and VIA open as drop-down lists under their cell. Clicking the cell again closes the list.
- Overview cells toggle: a lit cell removes that source → destination route. A dark cell creates it, on the link that already uses the source or on a free link (which then routes only to that destination).
- On scaled (HiDPI) screens the panel can now be made as small as 100 %. Before, the screen-scaled size was the minimum.

**Fixed**
- **Routing matrix clicks that seemed to need a second click:**
  - the clickable areas had gaps between the cells and on their borders (2–6 pixels at 100 %, wider when zoomed). They now cover the tables without gaps, so every click lands on a cell;
  - a click while a list or menu was open only closed it. It now also acts on what it lands on (anywhere in the editor);
  - a destination switched on without a source or at amount 0 looked almost unchanged. The new hatched and yellow states show it.
- **Double scaling on HiDPI screens:** the editor opened at the screen scale squared, e.g. 225 % on a 150 % screen. It now opens at the screen scale. CLAP hosts are also told the real size, so their window matches the editor.

**Verified**
- Every pixel of the matrix tables maps to the right cell (scripted test). In the CLAP build at 127 % (Linux), single clicks on cell centres, cell borders, the gaps between cells, and right after opening a list each switched the route. The VST3 build under Wine was checked the same way for clicks on cells and the click after an open list.
- Size grip, size menu, remembered size, host-frame resizing and the start size on a simulated 150 % screen were tested in the CLAP build with a test host that resizes its window. The Windows build's screen limit was checked under Wine.
- AddressSanitizer, UndefinedBehaviorSanitizer and LeakSanitizer: a scripted session (grip, menus, matrix edits, audio running) and 420,000 random editor events were clean.
- VST3 validator: 47/47 on Windows and Linux.
- Not testable here: Steinberg's sample editor host does not apply resize requests from DPF plugins, so the grip and size menu have no effect in that host.

---

## PROBE 1.5 CLv3 — Theme editor, right-click menus, routing matrix

**Added**
- **Theme editor** (PARM → *Theme editor…*, or the right-click menu of the empty panel). Adjust hue (−180…+180°), saturation (0…300 %), brightness and contrast (−100…+100) separately for each part of the interface: All, Panels, Controls, Displays, LEDs, Keyboard and Windows.
  - The panel updates live while you drag. The swatches show each part before and after the change.
  - Right-click a slider to reset it; the mouse wheel steps it (Shift = fine).
  - Ten presets: Original (1998), Midnight, Graphite, Ocean, Forest, Amber, Crimson Night, Lavender, High Contrast, Faded Print. *Reset all* returns to the original pixels exactly.
- **Right-click menus** (PARM option, off by default). Right-click a control to pick its choices directly:
  - list displays (waveforms, ranges, filter types and slopes, noise, delay and distortion types, …) show every entry;
  - numeric controls offer Default, Minimum, Maximum, Centre and 25/50/75 %;
  - AS buttons open the harmonics window or load a factory harmonic set;
  - LINKS LEDs offer the link's source, MIDI modifier and destinations;
  - the empty panel offers the theme editor, routing matrix, preferences and all notes off.
- **Routing matrix** window (PARM → *Routing matrix…*, or the right-click menus). The four modulation links shown as a matrix:
  - one row per link, with SOURCE and VIA pickers, a bipolar AMOUNT bar and six destination switches lit by the amount;
  - an overview grid of source → destination, where clicking a cell routes it (on the link that already uses that source, or a free link);
  - it stays in sync with the LINKS panel and host automation.
- **Remembered preferences.** The theme, LED displays, harmonic drawing, right-click menus and panel background are saved in the user settings (`%APPDATA%\PROBE\PROBE-ui.cfg` on Windows, `~/.config/PROBE/PROBE-ui.cfg` on Linux), so every new instance opens with the last look. They are also stored in the project, which is used when no settings file exists.
- The PARM dialog shows the release name; the plugin version is 1.5.3.

**Changed**
- The floating windows (additive, theme editor, routing matrix) now share one stacking order: clicking a window brings it to the front.
- The additive window, dialogs and menus use the theme's *Windows* colours.

**Fixed**
- Out-of-range parameter values arriving from a host are clamped in the editor instead of being displayed as-is.

**Verified**
- Theme, menus and matrix were driven through the CLAP build with audio on its own thread, under AddressSanitizer and UndefinedBehaviorSanitizer: clean, no leaks.
- 360,000 random editor events (six runs) across all windows, menus and presets: no errors.
- Preferences were checked to survive a restart, both from the settings file and from project state alone; this was also tested in the Windows build under Wine.
- VST3 validator: 47/47 on Windows and Linux.

---

## PROBE 1.5 CLv2.1 — Review sweep

- **Fixed:** loading a sound during playback could allocate memory on the audio thread (copy of the sound's name). The engine now copies only the sound data.
- **Fixed:** notes held only by HOLD kept sounding after switching to a sound with HOLD off. They are now released, as when HOLD is switched off by hand.
- **Faster:** at 44.1 kHz the first instance loads in about 12 ms instead of about 88 ms. The tables generated and then replaced by the original data are no longer built; the tables are byte-identical.

---

## PROBE 1.5 CLv2 — Integrity and fidelity update

**Sound**
- **Sample & Hold LFO now matches the original.** The 1998 program draws one random number whenever a panel LED changes, which shifts the S&H sequence. This is now reproduced. The factory sounds "brazil" and "under the see" were affected and now match exactly.
- **Original data files.** At 44.1 kHz the engine uses the original `sys/onde44.dat` wavetables and `sys/f44_*.flt` filter tables unchanged (embedded). Other sample rates use the original formulas in double precision.
- **Top octave band.** At 44.1 kHz, the original's top-band table selection for very high notes (e.g. 2′ above C6) is reproduced. The square wave there keeps a safe table, because the original read invalid data that silenced the output.
- **Delay time smoothing** (PARM option and host parameter, on by default). Large jumps in delay time from automation or fast drags glide at up to 4 ms per control block instead of scrambling the echoes. Changes the panel's arrow buttons can make pass through unchanged.

**Panel**
- Sliders can be grabbed anywhere. A click alone never changes the value; the value follows the mouse movement (Shift = fine).
- Cursor feedback shows what a click will do (drag vs. step buttons).
- *LED displays* option: the original "Display types" setting.
- *Draw harmonics with the mouse* option for the additive window. Skipped sliders are filled in along the stroke.
- Nearest-neighbour scaling at every window size, with the mouse mapped to the drawn pixel.
- A drag whose button release happens outside the window (focus taken by the DAW) now ends instead of sticking to the pointer.

**Memory safety** (found with AddressSanitizer, UndefinedBehaviorSanitizer, LeakSanitizer and ThreadSanitizer)
- Pulse-width modulation could read past the wavetables under extreme modulation.
- The distortion shaper could be indexed past its table.
- In the plugin framework (DPF): `String::asBase64` wrote one byte past its buffer on every project save, and the CLAP event queue was freed with the wrong deallocator.
- Threaded host sessions with preset and file loads during playback: clean, no data races.

**Other**
- Added `README-PORTING.md`, the porting and verification report, and the source package.

---

## PROBE 1.5 CLv1 — Initial port

- **Engine** reverse engineered from `ptvas-15.exe` and checked sample by sample against the original code under emulation:
  - 3 VCOs (sine, triangle, saw down/up, square, pulse width, additive), ring modulation and sync;
  - 2 multimode VCFs (6–24 dB low/high pass), 2 LFOs, 2 ADSRs, 4 modulation links, noise, portamento, arpeggiator;
  - distortion, delay and reverb.
- **Sounds:** the original `.psf` sound and `.pmf` harmonic-set formats are read and written. The 72 factory sounds are the plugin's programs, plus the 3 factory harmonic sets.
- **Panel:** rebuilt from the program's own bitmaps and drawing routines, with all 18 backgrounds and the additive (AS) window.
- **Formats:** VST3, VST2 and CLAP for Windows x64 and Linux x64.
- **DAW integration:**
  - every panel control is a host parameter, and the whole sound is saved in the project;
  - sample-accurate MIDI (notes, velocity, aftertouch, pitch bend with RPN range, CC1/5/7/10/64/120/121/123);
  - latency reporting and a low-latency mode;
  - sample rates from 22.05 to 192 kHz.
- **Tools:** LOAD / SAVE file dialogs, WAVE recording, FFT IN, sound bank list, resizable window, and a PARM dialog for polyphony, low latency, output clip and background.
- **Original bugs fixed** (stuck or wrong notes): portamento with pitch bend, hanging notes after fast repeated keys, sustain pedal, HOLD release, VCF II MODUL display, pitch bend fully down, channel pressure on one voice.

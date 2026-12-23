PROBE 1.5 - The Virtual Analog Studio
====================================

Laurent Lecatelier-Dudec wrote the original PROBE synthesizer. Synoptic published it.
Read the author's account of its development at
https://bricosique.blogspot.com/p/probe-virtual-analog-studio.html

This independent plugin port (CLv10, version 1.5.10) brings the 1998 Windows program
to VST3 and VST2 on Apple Silicon Macs and to VST3, VST2 and CLAP on Windows and Linux.
The port reproduces the synthesizer engine, sound format, panel and step sequencer of
ptvas-15.exe. The DSP was reverse engineered and checked against the original sample
by sample. Smart pixel scaling keeps the original grid at 100 % and draws the controls
and lettering at the window resolution above 100 %.

Right-click an empty part of the panel and choose "About PROBE..." to see the original
author credit. The repository's README-PORTING.md describes how the port was verified.

Everything the plugin needs (the original wave and filter tables, factory sounds,
harmonic sets, panel bitmaps and backgrounds, the 13 demo songs and the 85 samples of
the sequencer's drum kits) is built into the binary. There are no extra files to install.


INSTALL
-------
Use the download for your system: the Windows, Mac and Linux files do not load on another
system.

Windows (64-bit Windows 10 / 11), folder Windows-x64
  VST3 (recommended): the folder VST3\PROBE.vst3  to  C:\Program Files\Common Files\VST3
  VST2: VST2\PROBE.dll to your DAW's VST2 folder
  CLAP: CLAP\PROBE.clap to C:\Program Files\Common Files\CLAP
Mac (Apple Silicon, macOS 11 or newer), folder "PROBE 1.5 for Mac"
  Double-click "Install PROBE.pkg" (PROBE.vst3 and PROBE.vst into /Library/Audio/Plug-Ins),
  or copy PROBE.vst3 and PROBE.vst into the VST3 and VST folders of ~/Library/Audio/Plug-Ins.
  Quit your DAW before updating. Keep one copy of each format in the scanned folders.
  Keep VST2 if you use it in existing projects. See "Read me first.txt" for more on
  upgrading and macOS approval. Logic Pro and GarageBand require Audio Units.
  On the Mac, Control-click (or a two-finger click) is the right click, and Command does
  what Ctrl does in this manual.
Linux (x86-64), folder Linux-x64
  VST3\PROBE.vst3 (the whole folder) to ~/.vst3, CLAP\PROBE.clap to ~/.clap,
  VST2\PROBE.so to ~/.vst
Then let your DAW rescan its plug-ins. PROBE appears as the instrument "PROBE 1.5" by
"PROBE 1.5 port (original: Synoptic)". When updating by hand, replace the entire plugin
file or bundle. Store any backups outside the folders your DAW scans.


USING IT IN A DAW
-----------------
MIDI     All channels: note on/off, velocity, polyphonic and channel aftertouch,
         pitch wheel (RPN 0 sets the range, default 2 semitones), CC1 mod wheel (CTL1),
         CC5 portamento time, CC7 volume, CC10 pan, CC64 sustain pedal,
         CC120 / CC121 / CC123. Notes are sample accurate. Note-off starts the release
         of the envelopes; with the sustain pedal (or HOLD) down, released keys keep
         sounding until the pedal comes up.
Controls Every panel control is a host parameter and can be automated, MIDI-learned
         and recorded; panel edits are reported to the host as gestures.
Sounds   The 72 factory sounds are the plugin's programs (the host's preset list, in VST3
         and CLAP; the VST2 version has no host programs), and are also in the bank list
         that opens when you click the sound name tab under the keyboard.
         The whole sound (including additive harmonics and recorded arpeggios) is saved
         with your project. Sounds can be changed while notes are playing.
         PROBE ignores a host that sends the program that is already selected again (some
         hosts do this when the transport starts or a project is restored), so it can no
         longer undo NEW, LOAD or your edits. To reload the same factory sound, pick it in
         PROBE's bank list, or select another program in the host first.
NEW      resets the sound completely: every control to its initial value, the effects'
         echoes and reverb tails, the arpeggiator and the notes that are still sounding.
LOAD / SAVE  read and write the original .psf sound files (byte-compatible with
         PROBE 1.5); LOAD... / SAVE... in the additive window handle .pmf harmonic sets.
FFT IN   (additive window) analyses a .wav file into the 20 harmonics, exactly like the
         original (long samples fill MEM1/MEM2 and morph with ADSR II). Besides the
         original's 16-bit mono files it also accepts 8/24/32-bit, float and stereo files.
WAVE     records the plugin output to a 16-bit stereo .wav file (click again to stop).
SEQ      opens the sequencer (see SEQUENCER below).

Panel controls
  Sliders    press anywhere on a slider and drag up or down; the value only changes when
             the mouse moves (a click alone never changes it). The knob follows the
             pointer pixel by pixel, and the bottom of the travel is exactly the minimum
             (a level slider at the bottom is silent), the top exactly the maximum.
             Shift = fine steps (1 per pixel). The mouse wheel moves the knob two pixels
             per notch and also stops exactly at the ends; one turn of the wheel is one
             edit for the host (one undo step). While a slider moves, its name and value
             show in the tab under the keyboard.
  Displays   the upper / lower half of the arrow buttons step the value (hold to repeat,
             accelerating like the original); dragging up/down on the display or on the
             strip between the arrows changes it continuously. Shift = fine steps.
  Keyboard   plays notes (vertical position = velocity; drag up for modulation,
             sideways for pitch bend, Ctrl+drag to scroll). Notes held from the host
             are shown with dots, like in the original.


ARPEGGIATOR (GENERAL panel: HOLD, MEM, START, TEMPO)
-----------
  START with nothing recorded: the keys you hold are played one after the other in
         ascending order (a chord becomes an arpeggio). The arpeggio plays while keys are
         held and stops when you release them; HOLD (or the sustain pedal) keeps the last
         chord running, and a new chord then replaces it. Switch START off to stop.
  MEM    the original pattern recorder: switch MEM on, play a sequence of notes, then
         press START. The next key starts the recorded pattern from that note, and later
         keys transpose it. While START is on, the pattern plays while a key is held
         (HOLD or the sustain pedal keep it going without a key).
  TEMPO  with PARM > "Arpeggiator TEMPO in note values of the host tempo" (on by
         default) the TEMPO display shows a note value of the host's tempo:
           1/1  3/4  1/2  3/8  1/3  1/4  3/16  1/6  1/8  3/32  1/12  1/16  1/24  1/32
         (3/4, 3/8, 3/16, 3/32 are dotted 1/2, 1/4, 1/8, 1/16; 1/3, 1/6, 1/12, 1/24 are
         triplets). The arrows, a drag on the display and the mouse wheel step from one
         value to the next; the right-click menu lists them all. While the host plays, the
         steps are locked to its beat grid: the first note sounds when you press the keys,
         the next ones on the grid lines. While it is stopped, they run on at the host's
         tempo. A sound keeps its TEMPO number: 120 is 1/4, 240 is 1/8, 480 is 1/16 (the
         note value that number of steps per minute makes at 120 BPM), and any other
         number plays the nearest note value.
         With the option off, TEMPO is the original's speed in steps per minute and the
         display shows the number, as in the 1998 program.
  The arpeggio uses one voice, like the original.


SEQUENCER (SEQ)
---------------
The 17-track step sequencer of PROBE 1.5, in its original window. The SEQ button opens
and closes it (its LED is lit while it is open); the title bar moves it.

Tracks (left column)
  Type icon   drag up or down: none, sample, or a synth "tab" 1 to 8.
              Tab 1 is the sound on the panel (the polyphonic synthesizer, played by the
              track one note at a time). Tabs 2 to 8 are instruments of their own: each
              has its own sound and effects and plays one note at a time, like the
              voices of the original's multi-mono mode.
  Name        click to assign a sample (sample tracks: the 85 samples of PROBE 1.5's
              Wave folder - the gm-set and tr909-set kits and more - or any .wav file)
              or a sound (synth tracks: the factory sounds or any .psf file). A sound assigned to tab 1 is loaded into
              the panel.
  LEV, PAN    drag up/down or use the wheel (0..99, -10..+10).
  Mute        the button at the right end of the track; Solo is in the right-click menu.
Grid
  Click an empty cell for a note, click a note to remove it. Drag up or down on a cell
  to transpose the note (-24..+12 semitones; for samples this changes the playback
  speed), Ctrl+drag to change its velocity. The step lights under the grid set the
  pattern's length (1-24 steps).
Right-click on a track
  Assign Sample... / Assign Sound..., Mute, Solo, Note Velocity..., Note Duration... and
  Controller and transpose... (an edit window with one bar per step: draw the values
  with the mouse, right-drag erases), Fill, and cut / copy / paste of the track's notes
  in this pattern or in all patterns. The controller of a synth track automates one of
  37 sound parameters of its tab (on tab 1: the panel's controls, as the host sees them).
Right panel
  CLEAR (current pattern / all patterns / everything), LOAD... (the 13 demo songs, or a
  .psq song file), SAVE... (.psq files that PROBE 1.5 reads), COPY / PASTE (pattern),
  CLOSE, TEMPO, the INT / HOST switch, SONG PLAY and LOOP, and STEP / PATTERN / LOOP to
  edit the song list (100 steps: which pattern, how many times; pattern 0 ends the song,
  and its LOOP value is the step the song loops back to). Ctrl+click on a P button
  writes that pattern into the song list after STEP (the same pattern again adds a
  repetition), so a song can be built by clicking the patterns in order.
Bottom row
  HIDE folds the window to its track column, PLAY plays the selected pattern, and P1 to
  P16 select the pattern (while a pattern plays, the next one starts when it ends).
  WAVE and SYNTH set the level of the sample tracks and of the synth tracks.

HOST mode (default) - the sequencer follows the host
  Press PLAY (pattern) or SONG PLAY (song) once. From then on the sequence starts,
  stops, loops and jumps with the host's transport: one step is a 16th note of the host
  tempo, and step 1 of the pattern (or of the song) falls on the first beat of bar 1.
  Pressing PLAY while the host is stopped plays the sequence at the host tempo so you
  can hear it, until the host starts. TEMPO shows the host's tempo. Press PLAY again to
  disarm. Whether PLAY or SONG PLAY was pressed is saved with the project, so a saved
  project plays with the host again when it is reopened.
INT mode - the sequencer's own clock
  The original behaviour: PLAY or SONG PLAY starts the sequence at once, at the TEMPO
  set in the window (20-360 BPM), independent of the host's transport.

Saving
  The sequence is saved with your project: the song, the sounds of tabs 2-8 and the
  samples loaded from .wav files (up to 48 MB in all; beyond that a sample is read again
  from its file when the project is opened). The built-in kit samples are stored by
  name. If a linked WAV is offline, its path survives the next save. Return the file to
  that path and reopen the project, or right-click the track in SEQ to reassign it.

  LOAD of a .psq checks unqualified names against the kits and factory sounds. For a
  custom file, keep its path with the song. The loader also checks beside the .psq and
  in the usual Wave and Sound folders. The bundled demos use the factory library.
  When several tracks use the same synth tab, replacing its sound affects all of them.
  PROBE lists those tracks before the change. If all tabs are in use, choose a tab first.

  When saving, enter the extension as well if you intend to replace an existing file.
  If PROBE adds an extension for you, it will leave an existing file at that name alone.

Delay timing
------------
  TIME sets a nominal delay. Long uses milliseconds and Short uses tenths of a
  millisecond. TIME 250 means 250 ms in Long and 25 ms in Short. MOD FREQ counts
  cycles per minute independently of the host tempo.
  With control menus enabled, turn the delay on and right-click TIME. When host tempo
  is available, the menu lists divisions that fit. At 120 BPM, 1/4 sets Long to 500.
  This writes TIME once. Later tempo changes leave it alone.
  For repeatable echoes, enable delay before the phrase and keep event positions,
  sample rate and buffer size consistent through export. At 48 kHz, a new Long delay
  set to 250 with a 256-frame ramp measures about 249 ms. A note one frame after
  enabling the delay can extend the first echo to 1,104 ms. This is legacy behaviour.


POLY (GENERAL panel, the button that was CV IN)
----
CV IN switched the original's audio-input tracker, which PROBE 1.5 never runs, so the
button is now POLY (off by default):
  - POLY on: true polyphony - all 16 voices of the engine are used, whatever the PARM
    polyphony says, and a new key takes a voice that has fallen silent; when there is
    none, the voice that was released longest ago, and only when every voice is held,
    the oldest key. Release tails are not cut by the next note.
  - POLY off: the original's voice sharing over the PARM polyphony (default 8 voices):
    a new key takes the oldest voice, and released voices are reused first even while
    their release still sounds.
POLY is a host parameter and saved with the project; the last setting you chose is the
default of a new PROBE.


PANNING (plugin addition, off by default)
-------
Switch it on in PARM > "Enable panning". Then:
  - each VCO panel gets a PAN row at the bottom: the position of the VCO from -100
    (left) to +100 (right), on the panel's own display. RANGE, COARSE and FINE (and
    WAVE / S.VCO1 in VCO III) move up to make room, and move back when panning is
    switched off, so the panels keep the original layout without it.
  - each LINKS row gets a PAN destination (the small LED labelled PAN). Right-click it
    for the four pan destinations of the link: Master Pan (VCO Panning) moves all three
    VCOs, Pan 1 / Pan 2 / Pan 3 move VCO I, II or III alone. A link moves them between
    left and right with its source: an LFO at AMOUNT 100 sweeps from side to side,
    ADSR / velocity / CTL1 / aftertouch work as for the other destinations. A click on
    the LED switches the master pan on, or all of the link's pan destinations off; it is
    lit when any of them is on. The right-click menu of the destination LEDs lists them
    too.
  - the routing matrix (if enabled) gets PAN, PAN 1, PAN 2 and PAN 3 columns.
  - PAN in the GENERAL panel is still the master pan of the whole sound.
All of these are host parameters and part of the sound (.psf files keep them in an
addition PROBE 1.5 ignores). With the VCOs centred the sound is exactly the same as
without the option; with the option off, PROBE sounds exactly like the original.


PARM (preferences)
------------------
  Polyphony (1-16 voices, default 8), and:
  - Follow host buffer (on by default): the control blocks follow the host's buffer and
    PROBE adds no latency. Off: the original's fixed 512-sample block timing, with one
    block of latency reported to the host (see Latency).
  - Original output clip (on by default) applies the 1998 program's +/-0.99 limit.
    With it off, the plug-in still caps samples at +/-1. Invalid samples become silence.
    Full-scale audio can still be loud. Start with low monitoring volume.
  - Smooth delay time changes (on by default) moves TIME toward the new value in
    whole steps, up to 4 ms per full control block. Shorter segments scale this
    amount with a minimum of one step. Turning it off restores the original ramp.
  - DC offset protection (on by default): removes any constant (DC) offset from the
    output, after all effects and the sequencer's instruments and samples (a 5 Hz
    high-pass filter, inaudible). Asymmetric distortion settings, for example, can
    otherwise push the whole output to one side of zero, which wastes headroom and makes
    clicks when notes start and stop. Switch it off for the exact original output.
  - Arpeggiator TEMPO in note values of the host tempo (on by default): see ARPEGGIATOR.
  - Enable panning (off by default): see PANNING.
  - Enable matrix (off by default): the MATRIX button in the NOISE panel and the routing
    matrix (also its entries in the right-click menus). Off, the NOISE panel has its
    original layout.
  - LED displays: the original "Display types" option (red/green LED digits instead of
    the LCD look).
  - Draw harmonics with the mouse: in the additive (AS) window, press and drag across the
    20 harmonic sliders; each slider under the pointer jumps to the pointer's height, and
    sliders skipped by a fast stroke are filled in along the line.
  - Right-click menus on controls (off by default): see below.
  - Panel background (all 18 original backgrounds).
  - Theme editor... opens the window described below.
  - Reset to defaults: every setting above back to a fresh installation's (the theme and
    the window size stay).
  Every PARM setting is remembered in your user settings (Windows:
  %APPDATA%\PROBE\PROBE-ui.cfg, Mac: ~/Library/Application Support/PROBE/PROBE-ui.cfg,
  Linux: ~/.config/PROBE/PROBE-ui.cfg) as soon as you change
  it, so every new PROBE - also after closing or removing the plugin, or in a new project -
  opens with the settings, look and window size you chose last.
  Follow host buffer, the output clip, delay smoothing and DC protection are preferences
  for every PROBE: they apply at once to all PROBEs that are open, and neither a project
  nor the host changes them. Polyphony, panning, POLY and the arpeggiator setting belong
  to the project: a project keeps the values it was saved with.
  (Settings files of CLv5 are taken over, except its low-latency value: following the host
  buffer is the default from CLv6 on.)

Theme editor (PARM > Theme editor..., or the right-click menu of the empty panel)
  Recolours the panel without touching the sound. Pick a part on the left - All (applied
  on top of everything), Panels, Controls, Displays, LEDs, Keyboard, Windows - and adjust
  Hue (-180..+180), Saturation (0..300 %), Brightness and Contrast (-100..+100). The panel
  updates live while you drag. Right-click a slider to reset it; the mouse wheel steps it
  (Shift = fine). The swatches show each part before (top) and after (bottom). Presets:
  Original (1998), Midnight, Graphite, Ocean, Forest, Amber, Crimson Night, Lavender,
  High Contrast, Faded Print. "Reset all" returns to the original look exactly.

Right-click menus
  The empty panel always has one: theme editor, routing matrix (when enabled),
  preferences, window size, all notes off, and About PROBE... - the original's splash
  screen, in the plugin window (a click closes it).
  With PARM > "Right-click menus on controls", right-click a control to see and pick its
  choices directly:
  - list displays (waveforms incl. Additive / Pulse Width, ranges, filter types and slopes,
    noise colours, delay and distortion types, ...): every entry, the current one ticked;
  - numeric displays and sliders: Default, Minimum, Maximum, Centre, 25 / 50 / 75 %;
  - AS buttons: open the harmonics window, or load one of the factory harmonic sets;
  - the arpeggiator's TEMPO with the host tempo: the note values;
  - LINKS LEDs: the link's source, MIDI modifier or destinations (with the pan
    destinations when panning is enabled), and the routing matrix;
  - MATRIX button: open / close the routing matrix.

Routing matrix (PARM > "Enable matrix"; then the MATRIX button in the NOISE panel, or the
right-click menus)
  The MATRIX button opens and closes the window; its LED is lit while the matrix is open.
  The four modulation links of the LINKS panel as a modern matrix. Top: one row per link
  with SOURCE and VIA (MIDI modifier: CTL1 / VELO / AFTO) drop-down lists, a bipolar
  AMOUNT bar (drag; right-click = 0; wheel steps) and the destinations (VCO I/II/III,
  VCF I/II, VCA, and PAN, PAN 1, PAN 2, PAN 3 when panning is enabled) as switches. Colours: green = positive
  amount, red = negative amount, yellow = routed with amount 0 (no effect yet). A
  destination without a source is hatched. CTL1 or AFTO with no oscillator or
  envelope source appears as MIDI. The wheel and aftertouch can drive these directly.
  Overview uses a matching or unused link. It protects other routes, including PAN
  assignments hidden by PARM. A count such as x2 means multiple links share the cell.
  Click to choose which link to edit or remove all the listed routes. To free a whole
  link, open its SOURCE menu and choose Clear link.

Window size (bottom right corner)
  The readout shows the window size in percent. The green LED marks whole multiples
  of the original panel size, such as 100 % and 200 %.
  - Drag the grip in the corner for any size. Whole sizes catch the corner when it comes
    within a few pixels of them.
  - Click the readout or right-click the grip to choose 100 %, 125 %, 150 %, 175 %,
    200 %, 300 % or 400 %. On Windows, sizes larger than the screen are greyed out.
  - Smart pixel scaling is on by default. At 100 % you see the original pixel grid.
    Above 100 %, the editor draws the controls, displays, menus and lettering at the
    window resolution. Try 150 %. Uncheck the option for the old square pixels at
    every size. The choice stays on this computer and applies to newly opened editors.
    It does not change the project or the sound.
  - Menus unfold and tool windows open and close with a short title-bar animation.
    You can click again immediately.
  - The size is remembered with the other preferences and restored when the editor opens
    (resizing the host's window frame is remembered too).
  - On a scaled (HiDPI) screen the editor opens at the screen's scale, e.g. 150 %, and
    can be set to any of the sizes above, including 100 %.
  The grip and the menu ask the host to resize the window; a host that does not allow
  plugins to resize themselves keeps its size (its own window frame still works).

Latency  The original computed everything in 512-sample control blocks (11.6 ms). By
         default ("Follow host buffer") PROBE has no latency: notes start on their exact
         sample, and every voice keeps the original's 512-sample control grid of its own
         (counted from its note on and note off). Host buffers can still affect some
         modulation and effects. Keep the same buffer size for a bounce. With the option
         off, the whole engine runs on the original's fixed block grid one block behind
         the host and reports that block (512 samples at 44.1 kHz) as latency.
Sample rates 22.05 to 192 kHz. At 44.1 kHz the plugin uses the original data files of
         PROBE 1.5 (sys/onde44.dat and the sys/f44_*.flt filter tables) unchanged; at
         other rates the tables are generated with the original formulas.


DIFFERENCES FROM THE 1998 PROGRAM
---------------------------------
Fixed bugs of the original (they caused stuck or wrong notes, not part of the sound):
  portamento combined with pitch bend (the original applied the bend twice),
  notes hanging after fast repeated keys, sustain pedal, HOLD release,
  VCF II "MODUL" display (it showed VCF I's value), pitch bend fully down,
  channel pressure applied to one voice only.
Guards against reads outside the original's tables (the 1998 program read unrelated
  memory there; the result is otherwise identical): extreme pulse-width modulation of
  the square wave, distortion input beyond the shaper table, and the square wave played
  above 16.7 kHz in the top octave band (in the original this produced invalid numbers
  that silenced the whole output).
Arpeggiator: the original switched START off again when nothing had been recorded with
  MEM, and a recorded pattern kept playing after the keys were released until START was
  pressed again. PROBE now arpeggiates the held keys when nothing is recorded, plays
  while keys are held (HOLD or the sustain pedal latch it), and can follow the host
  tempo. With the host tempo option off and HOLD on, the timing is the original's.
Sequencer: the original's switch chose between its own timer (INT) and MIDI
  synchronisation. In the plugin it chooses INT or HOST: HOST follows the host's
  transport, and the switch reads HOST. Synth tracks of tab 1 play the panel's polyphonic
  sound, tabs 2-8 are monophonic instruments with their own sound and effects (in the
  original, synth tracks needed the multi-mono mode). Samples are played with the
  original's DirectSound volume and pan laws.
Additions: POLY, panning and its LINKS / matrix destinations, DC offset protection, the
  arpeggiator's host tempo, and the editor tools described above (theme editor,
  right-click menus, routing matrix, window size, slider value readout, About).
Not part of the plugin:
  - the multi-monophonic mode and SPLIT - use one PROBE per part (or the sequencer's
    tabs 2-8);
  - audio input: PROBE 1.5 never switches its audio-input processing on (its buffers
    are never allocated), so the VCO "input" waveform is silent, the LFO "input"
    waveform is a constant level and CV IN did nothing - in the original too (the button
    is POLY in the plugin). The plugin reproduces that exactly; the five "micro ..."
    factory sounds therefore play as they do in PROBE 1.5.
  - MIDI / audio device settings (the host does this).
The CPU light shows the plugin's own DSP load (the original showed the whole system's).

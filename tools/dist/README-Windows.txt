PROBE 1.5 for Windows
=====================
For 64-bit Windows 10 or 11.

  PROBE.vst3   VST3: Ableton Live, FL Studio, Cubase, Studio One, Reaper, Bitwig, ...
               (PROBE.vst3 is a folder: always copy the whole folder)
  PROBE.clap   CLAP: Bitwig, Reaper, FL Studio, ...
  PROBE.dll    VST2, for hosts without VST3


INSTALL
  Copy each plug-in into its folder (you may be asked for administrator permission):
    PROBE.vst3   C:\Program Files\Common Files\VST3
    PROBE.clap   C:\Program Files\Common Files\CLAP   (create the CLAP folder if it is missing)
    PROBE.dll    the VST2 folder your DAW scans, for example C:\Program Files\VSTPlugins
  Then let your DAW scan its plug-ins again (or restart it).
  Most DAWs need only one format: VST3 is the usual choice.


WHERE TO FIND IT
  An instrument named "PROBE 1.5" by "PROBE 1.5 port (original: Synoptic)".


IF YOUR DAW DOES NOT SHOW PROBE
  - The Mac and Linux files do not work on Windows; use the files from this folder.
  - Rescan the plug-ins in your DAW's settings, and check that the folder above is one of the
    folders it scans and that the format (VST3 / VST2 / CLAP) is switched on there.
  - Replace an older PROBE completely: delete the old PROBE.vst3 folder before copying the new one.


UNINSTALL
  Delete PROBE.vst3, PROBE.clap and PROBE.dll from those folders.
  PROBE keeps your PARM settings in %APPDATA%\PROBE.


Manual.txt is the full manual; Changes.txt lists what changed in each version.

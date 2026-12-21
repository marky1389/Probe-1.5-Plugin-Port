PROBE 1.5 CLv10 for Mac (1.5.10)
==============================
For Macs with Apple Silicon (M1 or newer), macOS 11 Big Sur or newer.

  PROBE.vst3        VST3: Ableton Live, Cubase, Studio One, Reaper, Bitwig, FL Studio, ...
  PROBE.vst         VST2, for hosts without VST3

Logic Pro and GarageBand load only Audio Units, so they do not list PROBE.

Click the percentage in the lower right to choose a size or switch Smart pixel scaling
on or off. It starts on. Try 150 % to see the vector controls and lettering. At 100 %
you get the original pixel grid. Turn the option off for square pixels at any size.

Close your DAW before updating. Keep the older bundle with your project backups.
With Original output clip disabled, PROBE still caps over-range samples at full scale.
Start with low monitoring volume.

INSTALL (the easy way)
  1. Double-click "Install PROBE.pkg".
     PROBE is not notarized by Apple, so macOS first refuses to open it. Click "Done", open
     System Settings > Privacy & Security, scroll down to the message about "Install PROBE.pkg"
     and click "Open Anyway". Enter your password when asked.
  2. Follow the installer. It puts PROBE.vst3 into /Library/Audio/Plug-Ins/VST3 and PROBE.vst into
     /Library/Audio/Plug-Ins/VST.
  3. Quit your DAW if it is open, and start it again.

INSTALL (by hand)
  Copy each plug-in into its folder. In Finder choose Go > Go to Folder... and paste the path:
    PROBE.vst3        ~/Library/Audio/Plug-Ins/VST3
    PROBE.vst         ~/Library/Audio/Plug-Ins/VST
  Files you download are marked by macOS, and DAWs then refuse to load them. Open Terminal and
  run this line once to clear the mark from the copied plug-ins:
    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/PROBE.vst3 ~/Library/Audio/Plug-Ins/VST/PROBE.vst
  Then restart your DAW.

  Use one way or the other: plug-ins installed both ways show up twice.


WHERE TO FIND IT
  An instrument named "PROBE 1.5" (maker "PROBE 1.5 port (original: Synoptic)").


IF YOUR DAW DOES NOT SHOW PROBE
  - The Windows and Linux files do not work on a Mac; use the files from this folder.
  - Let the DAW scan again: use the rescan button in its plug-in settings, and check that VST3
    (and, for PROBE.vst, VST2 / "Use VST Plug-ins System Folders" or similar) is switched on there.
  - If you copied PROBE by hand, run the xattr line above.
  - These plug-ins are for Apple Silicon. A DAW started "using Rosetta" (Finder > Get Info on the DAW)
    runs as an Intel program and does not see them: switch that option off.


UNINSTALL
  Delete PROBE.vst3 and PROBE.vst from the VST3 and VST folders in /Library/Audio/Plug-Ins
  (installer) or ~/Library/Audio/Plug-Ins (by hand).
  PROBE keeps your PARM settings in ~/Library/Application Support/PROBE.


Manual.txt is the full manual; Changes.txt lists what changed in each version.

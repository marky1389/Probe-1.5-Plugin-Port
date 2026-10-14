PROBE 1.5 for Mac
=================
For Macs with Apple Silicon (M1 or newer), macOS 11 Big Sur or newer.

  PROBE.component   Audio Unit: Logic Pro, GarageBand, Ableton Live, MainStage, ...
  PROBE.vst3        VST3: Ableton Live, Cubase, Studio One, Reaper, Bitwig, FL Studio, ...
  PROBE.vst         VST2, for hosts without VST3
  PROBE.clap        CLAP: Bitwig, Reaper, FL Studio, ...


INSTALL (the easy way)
  1. Double-click "Install PROBE.pkg".
     PROBE is not notarized by Apple, so macOS first refuses to open it. Click "Done", open
     System Settings > Privacy & Security, scroll down to the message about "Install PROBE.pkg"
     and click "Open Anyway". Enter your password when asked.
  2. Follow the installer. It puts all four plug-ins into /Library/Audio/Plug-Ins.
  3. Quit your DAW if it is open, and start it again.

INSTALL (by hand)
  Copy each plug-in into its folder. In Finder choose Go > Go to Folder... and paste the path:
    PROBE.component   ~/Library/Audio/Plug-Ins/Components
    PROBE.vst3        ~/Library/Audio/Plug-Ins/VST3
    PROBE.vst         ~/Library/Audio/Plug-Ins/VST
    PROBE.clap        ~/Library/Audio/Plug-Ins/CLAP
  Files you download are marked by macOS, and DAWs then refuse to load them. Open Terminal and
  run this line once to clear the mark from the copied plug-ins:
    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/*/PROBE.*
  Then restart your DAW.

  Use one way or the other: plug-ins installed both ways show up twice.


WHERE TO FIND IT
  Logic Pro / GarageBand: AU Instruments > PROBE 1.5 port (original by Synoptic) > PROBE 1.5
  Other DAWs: an instrument named "PROBE 1.5".


IF YOUR DAW DOES NOT SHOW PROBE
  - The Windows and Linux files do not work on a Mac; use the files from this folder.
  - Run the xattr line above (also after the installer, if you copied PROBE by hand before).
  - Let the DAW scan again: in Logic choose Logic Pro > Settings > Plug-in Manager, select PROBE
    and click "Reset & Rescan Selection"; in other DAWs use the rescan button in the plug-in settings
    and check that the VST3 / VST / Audio Unit / CLAP formats are switched on there.
  - Logic and GarageBand show only Audio Units (PROBE.component).


UNINSTALL
  Delete PROBE.component, PROBE.vst3, PROBE.vst and PROBE.clap from the Components, VST3, VST and
  CLAP folders in /Library/Audio/Plug-Ins (installer) or ~/Library/Audio/Plug-Ins (by hand).
  PROBE keeps your PARM settings in ~/Library/Application Support/PROBE.


Manual.txt is the full manual; Changes.txt lists what changed in each version.

PROBE 1.5 CLv10 for Mac (1.5.10)
================================

Laurent Lecatelier-Dudec wrote PROBE - The Virtual Analog Studio.
Synoptic published the original Windows instrument. Read the author's story at
https://bricosique.blogspot.com/p/probe-virtual-analog-studio.html

This independent plug-in port requires an Apple Silicon Mac (M1 or newer),
macOS 11 or later and a DAW running natively on Apple Silicon.

  PROBE.vst3        VST3, recommended for new projects
  PROBE.vst         VST2, for older hosts and projects that use this format

Both formats are version 1.5.10. Logic Pro and GarageBand require Audio Units.

Click the percentage in the lower right to choose a size or switch Smart pixel scaling
on or off. It starts on. Try 150 % to see the vector controls and lettering. At 100 %
you get the original pixel grid. Turn the option off for square pixels at any size.

With Original output clip disabled, PROBE still caps over-range samples at full scale.
Start with low monitoring volume.

BEFORE INSTALLING OR UPDATING
  Quit your DAW. Choose one installation method. You can keep VST3 and VST2
  together, but keep only one copy of each format in the folders your DAW scans.
  If you switch methods, move the old bundles out of the previous folders.
  Keep backups outside all scanned folders. Leave your projects and settings in place.

INSTALL FOR ALL USERS
  Double-click "Install PROBE.pkg". The installer replaces both bundles here.

    /Library/Audio/Plug-Ins/VST3/PROBE.vst3
    /Library/Audio/Plug-Ins/VST/PROBE.vst

  The package is unnotarized. If macOS cannot verify the developer, continue
  only if you trust the download. In System Settings > Privacy & Security,
  find "Install PROBE.pkg", choose "Open Anyway" and follow the prompts.
  See https://support.apple.com/en-us/102445 for Apple's guidance.

INSTALL BY HAND FOR YOUR ACCOUNT
  In Finder, choose Go > Go to Folder and open the folder for each format you need.
  Copy the entire bundle and choose Replace if there is an older copy.

    PROBE.vst3        ~/Library/Audio/Plug-Ins/VST3
    PROBE.vst         ~/Library/Audio/Plug-Ins/VST

  If macOS blocks a manually copied bundle because it is quarantined, verify
  the source first. For a trusted copy, run only the matching line in Terminal.

    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/PROBE.vst3
    xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST/PROBE.vst

AFTER INSTALLING
  Reopen your DAW and rescan plug-ins. Look for the instrument "PROBE 1.5"
  under "PROBE 1.5 port (original: Synoptic)". Right-click an empty part of
  the panel and choose "About PROBE..." to see the original author credit.

IF YOUR DAW DOES NOT SHOW PROBE
  - Use the Mac bundles from this download.
  - Enable VST3 or VST2 in your DAW's settings. If you ran the installer, enable
    scanning of system plug-in folders. Rescan after changing these settings.
  - These plug-ins are for Apple Silicon. A DAW started "using Rosetta" (Finder > Get Info on the DAW)
    runs as an Intel program. Switch that option off and reopen the DAW.

UNINSTALL
  Delete PROBE.vst3 and PROBE.vst from the VST3 and VST folders in /Library/Audio/Plug-Ins
  (installer) or ~/Library/Audio/Plug-Ins (by hand).
  PROBE keeps your PARM settings in ~/Library/Application Support/PROBE.

Manual.txt is the full manual. Changes.txt lists what changed in each version.

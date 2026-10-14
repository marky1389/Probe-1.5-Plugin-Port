#!/bin/bash
# Package the macOS build: out/package/PROBE-1.5-<release>-Mac.zip with one folder holding the four
# plug-ins, an installer (Install PROBE.pkg, all formats into /Library/Audio/Plug-Ins) and the texts.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
REL=$(sed -n 's/.*kVersionName = "PROBE 1.5 \(CLv[0-9]*\)".*/\1/p' src/gui/Gui.h)
VER=$(sed -n 's/.*d_version(\([0-9]*\), \([0-9]*\), \([0-9]*\)).*/\1.\2.\3/p' plugin/ProbePlugin.hpp)
NAME="PROBE 1.5 for Mac"
OUTP="$ROOT/out/package"
rm -rf "$OUTP"; mkdir -p "$OUTP/$NAME"
D="$OUTP/$NAME"

cp -R bin/PROBE.component bin/PROBE.vst3 bin/PROBE.vst bin/PROBE.clap "$D/"
cp tools/mac/README-Mac.txt "$D/Read me first.txt"
cp docs/README.txt "$D/Manual.txt"
cp docs/CHANGELOG.md "$D/Changes.txt"

# installer: every format into /Library/Audio/Plug-Ins; bundles are not "relocated" to copies found elsewhere
PR="$OUTP/pkgroot"; P="$PR/Library/Audio/Plug-Ins"
mkdir -p "$P/Components" "$P/VST3" "$P/VST" "$P/CLAP" "$OUTP/scripts"
cp -R bin/PROBE.component "$P/Components/"; cp -R bin/PROBE.vst3 "$P/VST3/"
cp -R bin/PROBE.vst "$P/VST/"; cp -R bin/PROBE.clap "$P/CLAP/"
# one entry per bundle: installed where the package says (never "relocated" to a copy found elsewhere on
# the Mac) and always replaced, whatever version is there now
{
    echo '<?xml version="1.0" encoding="UTF-8"?>'
    echo '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">'
    echo '<plist version="1.0"><array>'
    for b in Components/PROBE.component VST3/PROBE.vst3 VST/PROBE.vst CLAP/PROBE.clap; do
        echo "<dict><key>BundleHasStrictIdentifier</key><false/><key>BundleIsRelocatable</key><false/>"
        echo "<key>BundleIsVersionChecked</key><false/><key>BundleOverwriteAction</key><string>upgrade</string>"
        echo "<key>RootRelativeBundlePath</key><string>Library/Audio/Plug-Ins/$b</string></dict>"
    done
    echo '</array></plist>'
} > "$OUTP/components.plist"
plutil -lint "$OUTP/components.plist"
cat > "$OUTP/scripts/postinstall" <<'POST'
#!/bin/sh
# let Audio Unit hosts see the new PROBE.component without a restart of the Mac
killall -9 AudioComponentRegistrar 2>/dev/null || true
exit 0
POST
chmod +x "$OUTP/scripts/postinstall"
pkgbuild --root "$PR" --component-plist "$OUTP/components.plist" --scripts "$OUTP/scripts" \
    --identifier org.probe-port.probe15.plugins --version "$VER" --install-location / "$D/Install PROBE.pkg"
pkgutil --payload-files "$D/Install PROBE.pkg" > "$OUTP/payload.txt"
grep -c . "$OUTP/payload.txt"; grep -E "MacOS/PROBE$" "$OUTP/payload.txt"

# ditto keeps the permissions and code signatures of the bundles
(cd "$OUTP" && ditto -c -k --sequesterRsrc --keepParent "$NAME" "PROBE-1.5-$REL-Mac.zip")
ls -la "$OUTP"

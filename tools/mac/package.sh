#!/bin/bash
# Package the macOS build: out/package/PROBE-1.5-<release>-Mac.zip with one folder holding the VST3 and the
# VST2 plug-in, an installer (Install PROBE.pkg, both into /Library/Audio/Plug-Ins) and the texts.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
# The workflow collects diagnostics even on failure. Only package the checked binaries.
if [ "${GITHUB_ACTIONS:-}" = "true" ]; then
    shasum -a 256 -c out/validated.sha256
    for b in bin/PROBE.vst3 bin/PROBE.vst; do codesign --verify --strict "$b"; done
fi
REL=$(sed -n 's/.*kVersionName = "PROBE 1.5 \(CLv[0-9]*\)".*/\1/p' src/gui/Gui.h)
VER=$(sed -n 's/.*d_version(\([0-9]*\), \([0-9]*\), \([0-9]*\)).*/\1.\2.\3/p' plugin/ProbePlugin.hpp)
NAME="PROBE 1.5 for Mac"
OUTP="$ROOT/out/package"
rm -rf "$OUTP"; mkdir -p "$OUTP/$NAME"
D="$OUTP/$NAME"

cp -R bin/PROBE.vst3 bin/PROBE.vst "$D/"
cp tools/mac/README-Mac.txt "$D/Read me first.txt"
cp docs/README.txt "$D/Manual.txt"
cp docs/FONT-LICENSE.txt "$D/Font license.txt"
cp docs/CHANGELOG.md "$D/Changes.txt"

# installer: both formats into /Library/Audio/Plug-Ins. Files an installer writes carry no download mark
# (quarantine), so DAWs load them without the xattr step of a copy by hand.
PR="$OUTP/pkgroot"; P="$PR/Library/Audio/Plug-Ins"
mkdir -p "$P/VST3" "$P/VST"
cp -R bin/PROBE.vst3 "$P/VST3/"; cp -R bin/PROBE.vst "$P/VST/"
# one entry per bundle: installed where the package says (never "relocated" to a copy found elsewhere on
# the Mac) and always replaced, whatever version is there now
{
    echo '<?xml version="1.0" encoding="UTF-8"?>'
    echo '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">'
    echo '<plist version="1.0"><array>'
    for b in VST3/PROBE.vst3 VST/PROBE.vst; do
        echo "<dict><key>BundleHasStrictIdentifier</key><false/><key>BundleIsRelocatable</key><false/>"
        echo "<key>BundleIsVersionChecked</key><false/><key>BundleOverwriteAction</key><string>upgrade</string>"
        echo "<key>RootRelativeBundlePath</key><string>Library/Audio/Plug-Ins/$b</string></dict>"
    done
    echo '</array></plist>'
} > "$OUTP/components.plist"
plutil -lint "$OUTP/components.plist"
pkgbuild --root "$PR" --component-plist "$OUTP/components.plist" \
    --identifier org.probe-port.probe15.plugins --version "$VER" --install-location / "$D/Install PROBE.pkg"
pkgutil --payload-files "$D/Install PROBE.pkg" > "$OUTP/payload.txt"
grep -c . "$OUTP/payload.txt"; grep -E "MacOS/PROBE$" "$OUTP/payload.txt"

# on the CI runner: install the package as a user would, and check what it put where
if [ "${GITHUB_ACTIONS:-}" = "true" ] && [ "${RUNNER_ENVIRONMENT:-}" = "github-hosted" ]; then
    S="$ROOT/out/summary.txt"
    sudo rm -rf /Library/Audio/Plug-Ins/VST3/PROBE.vst3 /Library/Audio/Plug-Ins/VST/PROBE.vst
    if sudo installer -pkg "$D/Install PROBE.pkg" -target / > "$OUTP/installer.txt" 2>&1 \
       && codesign --verify --strict /Library/Audio/Plug-Ins/VST3/PROBE.vst3 \
       && codesign --verify --strict /Library/Audio/Plug-Ins/VST/PROBE.vst \
       && ! xattr -r /Library/Audio/Plug-Ins/VST3/PROBE.vst3 /Library/Audio/Plug-Ins/VST/PROBE.vst | grep -q quarantine; then
        echo "installer: PASS - PROBE.vst3 and PROBE.vst in /Library/Audio/Plug-Ins, signatures valid" | tee -a "$S"
    else
        echo "installer: FAIL - see package-output.txt" | tee -a "$S"; cat "$OUTP/installer.txt"
        exit 1
    fi
    sudo rm -rf /Library/Audio/Plug-Ins/VST3/PROBE.vst3 /Library/Audio/Plug-Ins/VST/PROBE.vst
fi

# ditto keeps the permissions and code signatures of the bundles
(cd "$OUTP" && ditto -c -k --sequesterRsrc --keepParent "$NAME" "PROBE-1.5-$REL-Mac.zip")
ls -la "$OUTP"

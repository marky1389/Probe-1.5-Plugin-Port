#!/bin/bash
# Build PROBE for macOS: Audio Unit (.component), VST3, VST2 (.vst) and CLAP, each ad-hoc signed.
# usage: tools/mac/build.sh   (needs the Xcode command line tools; ARCH=arm64 by default, ARCH=x86_64 for Intel)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-11.0}"
ARCH="${ARCH:-arm64}"
export CFLAGS="-arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET ${CFLAGS:-}"
export CXXFLAGS="-arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET ${CXXFLAGS:-}"
export LDFLAGS="-arch $ARCH -mmacosx-version-min=$MACOSX_DEPLOYMENT_TARGET ${LDFLAGS:-}"

make -C plugin -j"$(sysctl -n hw.ncpu)"

# DPF's generic Info.plist gives the VST3, VST2 and CLAP bundles one identifier and version 1.0: give each
# its own identifier and the plug-in's version (the AU's Info.plist is written by DPF's export tool)
VER=$(sed -n 's/.*d_version(\([0-9]*\), \([0-9]*\), \([0-9]*\)).*/\1.\2.\3/p' plugin/ProbePlugin.hpp)
for ext in vst3 vst clap; do
    pl="bin/PROBE.$ext/Contents/Info.plist"
    /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier org.probe-port.probe15.$ext" "$pl"
    /usr/libexec/PlistBuddy -c "Set :CFBundleVersion $VER" "$pl"
    /usr/libexec/PlistBuddy -c "Delete :CFBundleShortVersionString" "$pl" 2>/dev/null || true
    /usr/libexec/PlistBuddy -c "Add :CFBundleShortVersionString string $VER" "$pl"
    /usr/libexec/PlistBuddy -c "Delete :CFBundleName" "$pl" 2>/dev/null || true
    /usr/libexec/PlistBuddy -c "Add :CFBundleName string PROBE" "$pl"
done

# ad-hoc signatures: Apple Silicon runs no unsigned code, and the bundle seal covers Info.plist
for b in bin/PROBE.component bin/PROBE.vst3 bin/PROBE.vst bin/PROBE.clap; do
    codesign --force --sign - --timestamp=none "$b"
    codesign --verify --strict --verbose=1 "$b"
done
ls -la bin

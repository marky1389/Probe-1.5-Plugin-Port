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

# ad-hoc signatures: Apple Silicon runs no unsigned code, and the bundle seal covers Info.plist
for b in bin/PROBE.component bin/PROBE.vst3 bin/PROBE.vst bin/PROBE.clap; do
    codesign --force --sign - --timestamp=none "$b"
    codesign --verify --strict --verbose=1 "$b"
done
ls -la bin

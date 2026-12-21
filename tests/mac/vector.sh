#!/bin/bash
# Windowless editor tests. Run after tools/mac/build.sh.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p out/tools
clang++ -std=gnu++17 -O2 -fno-fast-math -ffp-contract=off -I. -Iplugin -Idpf/distrho -Idpf/distrho/src -Isrc/engine \
    tests/mac/vector.cpp build/src/gui/*.o build/src/engine/*.o \
    build/PROBE/{Settings,Params,SeqDoc,FactoryData,DemoSongs}.cpp.o -o out/tools/vector
out/tools/vector
scratch=$(mktemp -d "$PWD/out/native.XXXXXXXX")
trap 'rm -rf "$scratch"' EXIT
out/tools/vector --reference "$scratch"
reference="$PWD/tests/mac/ui-1.5.9.sha256"
(cd "$scratch" && shasum -a 256 -c "$reference")

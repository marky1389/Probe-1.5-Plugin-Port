#!/bin/bash
# Checks of a macOS build (run by .github/workflows/mac.yml after build.sh, from the repository root):
# bundle structure and signatures, renders of the VST2 and the CLAP build compared with each other and with
# the Linux x86-64 reference, the VST2 state round trip, the editor in a VST2 host window, pluginval and
# Steinberg's validator on the VST3, clap-validator. (The CLAP build is for the checks only.)
# Every check writes its log to out/logs; out/summary.txt lists PASS / FAIL / INFO per check.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$ROOT"
OUT="$ROOT/out"; LOGS="$OUT/logs"; R="$OUT/renders"; TOOLS="$OUT/tools"
mkdir -p "$LOGS" "$R" "$TOOLS"
SUMMARY="$OUT/summary.txt"; : > "$SUMMARY"
FAILED=0
note() { echo "$1: $2${3:+ - $3}" | tee -a "$SUMMARY"; [ "$2" = FAIL ] && FAILED=1; return 0; }
group() { echo "::group::$1"; }
endgroup() { echo "::endgroup::"; }

# Validate the actual built bundles. Never touch any installed plug-ins or user settings.
PLUG="$ROOT/bin"
rm -f "$OUT/validated.sha256"
export HOME="$(mktemp -d "$OUT/validator-home.XXXXXXXX")" || exit 1
BUNDLES="PROBE.vst3 PROBE.vst PROBE.clap"

# ---------------------------------------------------------------------------------------------------
group "bundles"
for b in $BUNDLES; do
    p="bin/$b"
    exe="$p/Contents/MacOS/PROBE"
    {
        echo "== $b"; find "$p" -print | sed "s|^bin/||"
        file "$exe"; lipo -info "$exe"
        otool -L "$exe"
        otool -l "$exe" | grep -A4 LC_BUILD_VERSION
        codesign -dvv "$p" 2>&1
        plutil -lint "$p/Contents/Info.plist"
        plutil -p "$p/Contents/Info.plist"
    } > "$LOGS/bundle_$b.txt" 2>&1
    if [ -f "$exe" ] && lipo -info "$exe" | grep -q arm64 && codesign --verify --strict "$p" 2>>"$LOGS/bundle_$b.txt" \
       && plutil -lint "$p/Contents/Info.plist" >/dev/null; then
        note "bundle $b" PASS "arm64, signed, Info.plist valid"
    else
        note "bundle $b" FAIL "see logs/bundle_$b.txt"
    fi
done
# fused multiply-adds would change the sound against the x86 builds: none in the engine's code
nfma=0
objects=0
for o in $(find build -name "*.o" | grep -E "/(synth|dsp|tables|patch|seqplay|sequence|ProbePlugin|Params)\.cpp\.o$"); do
    objects=$((objects + 1))
    c=$(otool -tv "$o" | grep -cE "[[:space:]]f(n)?m(add|sub)[[:space:]]" || true)
    echo "$o $c" >> "$LOGS/fma.txt"
    nfma=$((nfma + c))
done
[ "$objects" -ge 8 ] && [ "$nfma" -eq 0 ] && note "no FMA in engine code" PASS || note "no FMA in engine code" FAIL "$nfma fused ops, see logs/fma.txt"
endgroup

# ---------------------------------------------------------------------------------------------------
group "renders"
CXX="clang++ -std=gnu++17 -O2 -fno-fast-math -ffp-contract=off"
$CXX -Idpf/distrho/src tools/mac/host_clap.cpp -o "$TOOLS/host_clap" > "$LOGS/hosts_build.txt" 2>&1
$CXX -Iplugin tools/mac/host_vst2.cpp plugin/FactoryData.cpp -o "$TOOLS/host_vst2" >> "$LOGS/hosts_build.txt" 2>&1
$CXX -Isrc/engine -Iplugin tools/mac/regress.cpp plugin/FactoryData.cpp src/engine/synth.cpp src/engine/seqplay.cpp \
    src/engine/sequence.cpp src/engine/SampleKit.cpp src/engine/dsp.cpp src/engine/tables.cpp src/engine/patch.cpp \
    src/engine/OrigTables44.cpp -o "$TOOLS/regress" >> "$LOGS/hosts_build.txt" 2>&1
# a fresh home: no settings file (the PARM defaults), and nothing the validators' editor tests wrote
RH="$OUT/home"; mkdir -p "$RH"
for fs in 48000 44100; do
    HOME="$RH" PROBE_FS=$fs "$TOOLS/host_clap" bin/PROBE.clap tools/mac/render1.txt "$R/clap_$fs.wav" > "$LOGS/render_clap_$fs.txt" 2>&1
    HOME="$RH" PROBE_FS=$fs "$TOOLS/host_vst2" bin/PROBE.vst tools/mac/render1.txt "$R/vst2_$fs.wav" > "$LOGS/render_vst2_$fs.txt" 2>&1
    res=$(python3 tools/mac/compare.py "$R/vst2_$fs.wav" "$R/clap_$fs.wav")
    echo "VST2 vs CLAP $fs: $res"
    case "$res" in identical*) note "VST2 render = CLAP render ($fs Hz)" PASS "$res";; *) note "VST2 render = CLAP render ($fs Hz)" FAIL "$res";; esac
done
for m in 0 1 2; do "$TOOLS/regress" "$R/regress_$m.raw" $m > "$LOGS/regress_$m.txt" 2>&1; done
(cd "$R" && shasum -a 256 vst2_48000.wav vst2_44100.wav regress_0.raw regress_1.raw regress_2.raw > sha256.txt)
cat "$R/sha256.txt"
while read -r sum file; do
    ref=$(grep " $file\$" tools/mac/reference-linux-x86_64.sha256 | cut -d' ' -f1)
    if [ "$sum" = "$ref" ]; then note "$file = Linux x86-64 build" PASS "bit-identical"
    else note "$file = Linux x86-64 build" INFO "not bit-identical (compared in detail from the artifact)"; fi
done < "$R/sha256.txt"
# VST2 state: a chunk saved, another sound loaded, the chunk loaded again and saved: the same bytes
printf 'quiet\nprogram 8\nrender 50\nsave %s\nprogram 31\nrender 50\nload %s\nrender 50\nsave %s\n' \
    "$OUT/chunk_a.bin" "$OUT/chunk_a.bin" "$OUT/chunk_b.bin" > "$OUT/state.txt"
HOME="$RH" "$TOOLS/host_vst2" bin/PROBE.vst "$OUT/state.txt" "$OUT/state.wav" > "$LOGS/vst2_state.txt" 2>&1
if [ -s "$OUT/chunk_a.bin" ] && cmp -s "$OUT/chunk_a.bin" "$OUT/chunk_b.bin"; then
    note "VST2 state saved and restored" PASS "$(wc -c < "$OUT/chunk_a.bin" | tr -d ' ') bytes, identical after the round trip"
else note "VST2 state saved and restored" FAIL "see logs/vst2_state.txt"; fi
endgroup

# ---------------------------------------------------------------------------------------------------
group "editor"
# a test build of the VST2 (PROBE_TEST_HOOKS): it also reads every drawn frame back from OpenGL
( export CFLAGS="-arch arm64 -mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-11.0}" CXXFLAGS="-arch arm64 -mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-11.0}" \
         LDFLAGS="-arch arm64 -mmacosx-version-min=${MACOSX_DEPLOYMENT_TARGET:-11.0}"
  make -C plugin vst2 PROBE_EXTRA_FLAGS=-DPROBE_TEST_HOOKS DPF_BUILD_DIR="$ROOT/build-test/b" DPF_TARGET_DIR="$ROOT/bin-test" -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)" ) \
    > "$LOGS/test_build.txt" 2>&1 || echo "test build failed"
clang++ -std=gnu++17 -fobjc-arc -mmacosx-version-min="${MACOSX_DEPLOYMENT_TARGET:-11.0}" tools/mac/ui_vst2.mm -framework Cocoa -o "$TOOLS/ui_vst2" >> "$LOGS/hosts_build.txt" 2>&1
shots() {   # name bundle prefix [--hidpi]; the test build also writes its OpenGL frames
    local name="$1" bundle="$2" prefix="$3"; shift 3
    if [ "$name" = shipped ]; then HOME="$RH" "$TOOLS/ui_vst2" "$bundle" "$prefix" "$@" > "$LOGS/ui_$name.txt" 2>&1
    else HOME="$RH" PROBE_TEST_GLDUMP="$OUT/gldump-$name" "$TOOLS/ui_vst2" "$bundle" "$prefix" "$@" > "$LOGS/ui_$name.txt" 2>&1; fi
    local rc=$?
    grep -v "TODO" "$LOGS/ui_$name.txt" | head -80
    return $rc
}
changed() {   # log capture: the percentage of the panel that differs from capture 1
    grep -E "^capture $2: [0-9.]+ % of the panel differs" "$1" | sed -E 's/^capture [0-9]+: ([0-9.]+) %.*/\1/'
}
over() { [ -n "$1" ] && awk "BEGIN{exit !($1 > $2)}"; }
shots shipped bin/PROBE.vst "$R/editor"; rc=$?
L="$LOGS/ui_shipped.txt"
if [ $rc -eq 0 ] && [ -s "$R/editor-1.png" ]; then
    note "editor in a VST2 host window" PASS "opened at $(grep -m1 'editor rect after opening' "$L" | sed 's/.*: //'), closed cleanly"
else note "editor in a VST2 host window" FAIL "exit $rc, see logs/ui_shipped.txt"; fi
c=$(changed "$L" 2); over "$c" 5 && note "PARM opens the Parameters dialog" PASS "$c % of the window changed" \
                                  || note "PARM opens the Parameters dialog" FAIL "${c:-no} change, see renders/editor-2.png"
c=$(changed "$L" 3); over "$c" 0.5 && note "Control-click on the panel opens its menu" PASS "$c % changed" \
                                    || note "Control-click on the panel opens its menu" FAIL "${c:-no} change, see renders/editor-3.png"
c=$(changed "$L" 4); over "$c" 5 && note "About PROBE... shows the splash screen" PASS "$c % changed" \
                                  || note "About PROBE... shows the splash screen" FAIL "${c:-no} change, see renders/editor-4.png"
c=$(changed "$L" 5); [ -n "$c" ] && ! over "$c" 0.5 && note "the panel is back after About closes" PASS "$c % differs" \
                                  || note "the panel is back after About closes" FAIL "${c:-no} change, see renders/editor-5.png"
if [ -d bin-test/PROBE.vst ]; then
    shots test bin-test/PROBE.vst "$R/editor-test"; rc=$?
    lit=$(grep -E "^capture 1: OpenGL frame" "$LOGS/ui_test.txt" | sed -E 's/.*, ([0-9.]+) % non-black.*/\1/')
    gl=$(grep -m1 "^\[gl\]" "$LOGS/ui_test.txt" | cut -c1-120)
    if [ $rc -eq 0 ] && [ -n "$lit" ] && awk "BEGIN{exit !($lit > 50)}"; then
        note "editor draws the panel (OpenGL read-back)" PASS "$lit % of the frame drawn; $gl"
    else note "editor draws the panel (OpenGL read-back)" FAIL "exit $rc, frame ${lit:-missing} % drawn, see logs/ui_test.txt"; fi
    if bash tests/mac/vector.sh > "$LOGS/vector.txt" 2>&1; then
        note "Vector editor and window transitions" PASS "native reference screens and five zoom levels"
    else
        tail -18 "$LOGS/vector.txt"
        note "Vector editor and window transitions" FAIL "see logs/vector.txt"
    fi
    if python3 -E tests/mac/scaling.py > "$LOGS/scaling.txt" 2>&1; then
        note "Smart pixel scaling and zoom recall" PASS "100%, 125%, 149.8%, 150%, 175%, 200%"
    else
        tail -18 "$LOGS/scaling.txt"
        note "Smart pixel scaling and zoom recall" FAIL "see logs/scaling.txt"
    fi
else
    note "editor test build" FAIL "see logs/test_build.txt"
fi
endgroup

# ---------------------------------------------------------------------------------------------------
group "clap-validator"
# The macOS release contains separate arm64, Intel and universal archives with
# the same executable name. Pin the tested arm64 binary and check cached copies too.
cv_asset=clap-validator-0.4.1-127-g152b982-macos-15-aarch64.zip
cv_zip_sha=719a0248ea431718bb7c92c8a0b9a78afa0bb23d692cf452e80973fe8b89282d
cv_exe_sha=39d19636050bf3cb55362426d335e3b660ae3589503e17004bd5e9b44db652ec
check_clap_validator() {
    # Xcode 16 treats every argument after -verify_arch as an architecture.
    [ -x "$1" ] && lipo "$1" -verify_arch arm64 &&
        printf '%s  %s\n' "$cv_exe_sha" "$1" | shasum -a 256 -c -
}
install_clap_validator() (
    set -e
    local work
    work="$(mktemp -d "$TOOLS/cv.XXXXXXXX")"
    cd "$work"
    curl --fail --silent --show-error --location --retry 3 \
        "https://github.com/free-audio/clap-validator/releases/download/0.4.1/$cv_asset" -o "$cv_asset"
    printf '%s  %s\n' "$cv_zip_sha" "$cv_asset" | shasum -a 256 -c -
    unzip -oq "$cv_asset"
    tar -xzf *-aarch64.tar.gz
    chmod +x clap-validator
    check_clap_validator "$work/clap-validator"
    mv -f clap-validator "$TOOLS/clap-validator"
)
if ! check_clap_validator "$TOOLS/clap-validator" >"$LOGS/clap_validator_download.txt" 2>&1; then
    install_clap_validator >>"$LOGS/clap_validator_download.txt" 2>&1
fi
if check_clap_validator "$TOOLS/clap-validator" >>"$LOGS/clap_validator_download.txt" 2>&1; then
    "$TOOLS/clap-validator" validate --in-process bin/PROBE.clap > "$LOGS/clap_validator.txt" 2>&1; rc=$?
    tail -15 "$LOGS/clap_validator.txt"
    [ $rc -eq 0 ] && grep -Eq "^[1-9][0-9]* tests run" "$LOGS/clap_validator.txt" && note "clap-validator" PASS "$(grep -E '^[0-9]+ tests run' "$LOGS/clap_validator.txt" | tail -1)" \
                  || note "clap-validator" FAIL "exit $rc, see logs/clap_validator.txt"
else
    cat "$LOGS/clap_validator_download.txt"
    note "clap-validator" FAIL "missing or invalid arm64 validator, see logs/clap_validator_download.txt"
fi
endgroup

# ---------------------------------------------------------------------------------------------------
group "pluginval"
if [ ! -d "$TOOLS/pluginval.app" ]; then
    (cd "$TOOLS" && gh release download --repo Tracktion/pluginval --pattern "pluginval_macOS.zip" --clobber >/dev/null 2>&1 \
        && unzip -oq pluginval_macOS.zip) || true
fi
PV="$TOOLS/pluginval.app/Contents/MacOS/pluginval"
if [ -x "$PV" ]; then
    for b in "$PLUG/PROBE.vst3"; do
        n=$(basename "$b")
        # three rounds in random order: a crash that depends on timing shows up more reliably
        perl -e 'alarm shift; exec @ARGV' 2400 "$PV" --strictness-level 10 --validate-in-process --timeout-ms 600000 --verbose \
            --repeat 3 --randomise --output-dir "$LOGS" --validate "$b" > "$LOGS/pluginval_$n.txt" 2>&1; rc=$?
        tail -8 "$LOGS/pluginval_$n.txt"
        # pluginval names its own log after the maker, whose colon artifact uploads do not accept
        for f in "$LOGS"/*:*; do [ -e "$f" ] && mv "$f" "${f//:/-}"; done
        [ $rc -eq 0 ] && note "pluginval $n (strictness 10, with editor, 3 rounds)" PASS || note "pluginval $n" FAIL "exit $rc, see logs/pluginval_$n.txt"
    done
else
    note "pluginval" FAIL "could not be downloaded"
fi
endgroup

# ---------------------------------------------------------------------------------------------------
group "Steinberg VST3 validator"
VAL="$TOOLS/vst3sdk/build/bin/Release/validator"
if [ ! -x "$VAL" ]; then
    (cd "$TOOLS" && git clone --quiet --depth 1 --recursive --shallow-submodules https://github.com/steinbergmedia/vst3sdk.git \
        && cmake -S vst3sdk -B vst3sdk/build -DCMAKE_BUILD_TYPE=Release -DSMTG_ENABLE_VST3_PLUGIN_EXAMPLES=OFF \
               -DSMTG_ENABLE_VST3_HOSTING_EXAMPLES=OFF -DSMTG_ENABLE_VSTGUI_SUPPORT=OFF -DSMTG_CREATE_PLUGIN_LINK=OFF > "$LOGS/vst3sdk_cmake.txt" 2>&1 \
        && cmake --build vst3sdk/build --config Release --target validator -j"$(sysctl -n hw.ncpu 2>/dev/null || echo 4)" > "$LOGS/vst3sdk_build.txt" 2>&1) || true
    [ -x "$VAL" ] || VAL=$(find "$TOOLS/vst3sdk/build" -name validator -type f -perm -u+x 2>/dev/null | head -1)
fi
if [ -n "$VAL" ] && [ -x "$VAL" ]; then
    "$VAL" -e "$PLUG/PROBE.vst3" > "$LOGS/vst3_validator.txt" 2>&1; rc=$?
    res=$(grep -E "Result: [0-9]+ tests passed" "$LOGS/vst3_validator.txt" | tail -1)
    echo "$res"
    [ $rc -eq 0 ] && echo "$res" | grep -q ", 0 tests failed" && note "VST3 validator -e" PASS "$res" || note "VST3 validator -e" FAIL "exit $rc $res"
else
    note "VST3 validator" FAIL "could not be built (see logs/vst3sdk_*.txt)"
fi
endgroup

group "PROBE regression suite"
if bash tests/mac/run.sh > "$LOGS/reliability.txt" 2>&1; then
    note "Mac audio references, recall, MIDI, automation, effects, matrix and sanitizers" PASS
else
    tail -30 "$LOGS/reliability.txt"
    note "PROBE regression suite" FAIL "see logs/reliability.txt"
fi
endgroup
if [ "$FAILED" = 0 ]; then
    shasum -a 256 bin/PROBE.{vst3,vst,clap}/Contents/MacOS/PROBE > "$OUT/validated.sha256" || exit 1
fi
echo; echo "== summary"; cat "$SUMMARY"
exit $FAILED

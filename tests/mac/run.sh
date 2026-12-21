#!/bin/bash
# Run after tools/mac/build.sh in a clean Apple Silicon checkout. No audio device or installed plug-in needed.
set -euo pipefail
cd "$(dirname "$0")/../.."
T="$PWD/tests/mac"
mkdir -p out/{logs,tools,renders}
export HOME="$(mktemp -d "$PWD/out/test-home.XXXXXXXX")"
export PYTHONDONTWRITEBYTECODE=1
unset PYTHONOPTIMIZE
CXX=(clang++ -std=gnu++17 -O2 -fno-fast-math -ffp-contract=off -I. -Iplugin -Idpf/distrho -Idpf/distrho/src -Isrc/engine)
"${CXX[@]}" tools/mac/host_clap.cpp -o out/tools/host_clap
"${CXX[@]}" tools/mac/host_vst2.cpp plugin/FactoryData.cpp -o out/tools/host_vst2
sources=(plugin/FactoryData.cpp src/engine/{synth,seqplay,sequence,SampleKit,dsp,tables,patch,OrigTables44}.cpp)
"${CXX[@]}" tools/mac/regress.cpp "${sources[@]}" -o out/tools/regress
for fs in 44100 48000; do
    PROBE_FS=$fs out/tools/host_clap bin/PROBE.clap tools/mac/render1.txt "out/renders/clap_$fs.wav" >"out/logs/clap_$fs.txt"
    PROBE_FS=$fs out/tools/host_vst2 bin/PROBE.vst tools/mac/render1.txt "out/renders/vst2_$fs.wav" >"out/logs/vst2_$fs.txt"
    cmp "out/renders/vst2_$fs.wav" "out/renders/clap_$fs.wav"
done
for m in 0 1 2; do
    out/tools/regress "out/renders/regress_$m.raw" "$m"
done
(cd out/renders && shasum -a 256 vst2_48000.wav vst2_44100.wav regress_{0,1,2}.raw >sha256.txt)
baseline=0
shasum -a 256 -c "$T/engine-source.sha256" | tee out/logs/engine-integrity.txt || baseline=1
(cd out/renders && shasum -a 256 -c "../../tools/mac/reference-mac-arm64.sha256") | tee out/logs/baseline.txt || baseline=1
echo "Running editor, state, MIDI and buffer tests."
shared=(build/src/engine/*.o build/PROBE/{Settings,Params,SeqDoc,FactoryData,DemoSongs}.cpp.o)
"${CXX[@]}" -DDISTRHO_PLUGIN_TARGET_STATIC -DDGL_USE_FILE_BROWSER "$T/recall.cpp" dpf/distrho/DistrhoPluginMain.cpp build/PROBE/ProbePlugin.cpp.o "${shared[@]}" -o out/tools/recall
"${CXX[@]}" "$T/editor.cpp" build/src/gui/*.o "${shared[@]}" -o out/tools/editor
out/tools/recall | tee out/logs/recall.txt
out/tools/editor | tee out/logs/editor.txt
python3 -u "$T/hosts.py" | tee out/logs/hosts.txt
"${CXX[@]}" "$T/vst3.cpp" -o out/tools/vst3
out/tools/vst3 | tee out/logs/vst3.txt
python3 "$T/demo.py" | tee out/logs/demo.txt
"${CXX[@]}" "$T/paramchecks.cpp" build/PROBE/FactoryData.cpp.o -o out/tools/paramchecks
out/tools/paramchecks | tee out/logs/paramchecks.txt
for name in fxpanel matrix; do
    "${CXX[@]}" "$T/$name.cpp" build/src/gui/*.o "${shared[@]}" -o "out/tools/$name"
    "out/tools/$name" >"out/logs/$name.txt"
    tail -2 "out/logs/$name.txt"
done
"${CXX[@]}" "$T/effects.cpp" build/src/engine/*.o -o out/tools/effects
out/tools/effects >out/logs/effects.txt
head -10 out/logs/effects.txt
python3 -u "$T/timing.py" >out/logs/timing.txt
tail -8 out/logs/timing.txt
"${CXX[@]}" "$T/grid.cpp" build/src/engine/*.o build/PROBE/FactoryData.cpp.o -o out/tools/grid
out/tools/grid >out/logs/grid.txt
grep Summary out/logs/grid.txt
python3 -u "$T/buffers.py" >out/logs/buffers.txt
grep 'VST2 summary' out/logs/buffers.txt
if [[ "${SANITIZE:-1}" == 1 ]]; then
    flags=(-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all)
    common=(plugin/{Settings,Params,SeqDoc,DemoSongs}.cpp)
    for name in grid effects recall matrix vector; do
        extra=("$T/$name.cpp")
        case "$name" in
          recall) extra+=(-DDISTRHO_PLUGIN_TARGET_STATIC -DDGL_USE_FILE_BROWSER
                         dpf/distrho/DistrhoPluginMain.cpp plugin/ProbePlugin.cpp "${common[@]}") ;;
          matrix|vector) extra+=(src/gui/*.cpp src/engine/fftin.cpp "${common[@]}") ;;
        esac
        "${CXX[@]}" "${flags[@]}" "${sources[@]}" "${extra[@]}" -o "out/tools/$name-sanitized"
        "out/tools/$name-sanitized" >"out/logs/$name-sanitized.txt" 2>&1 || {
            tail -35 "out/logs/$name-sanitized.txt"
            exit 1
        }
        echo "Sanitized $name completed."
    done
fi
exit "$baseline"

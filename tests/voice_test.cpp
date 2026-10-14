// Run one Voice through a scripted scenario (block by block) and dump the VCA output.
// The same scenario is replayed on the original code under emulation (tests/emu_voice.py).
#define private public          // the test drives one voice and sets the arpeggiator LED like the engine
#include "../src/engine/synth.h"
#undef private
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>

static std::vector<uint8_t> readFile(const char* p) {
    std::vector<uint8_t> d; FILE* f = fopen(p, "rb"); if (!f) return d;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); d.resize(n);
    size_t r = fread(d.data(), 1, n, f); (void)r; fclose(f); return d;
}

// scenario file lines: "<block> on <note>" | "<block> off" | "<block> bend <v>" | "<block> mod <v>" | "<block> set <field> <value>"
int main(int argc, char** argv) {
    if (argc < 5) { fprintf(stderr, "usage: voice_test patch.psf scenario.txt blocks out.bin [patchdump.bin]\n"); return 1; }
    auto data = readFile(argv[1]);
    probe::Patch p; std::string err;
    if (!p.loadPSF(data.data(), data.size(), &err)) { fprintf(stderr, "load: %s\n", err.c_str()); return 1; }
    probe::Synth s;
    s.setSampleRate(44100);
    s.setPolyphony(1);
    s.loadPatch(p);
    probe::Patch& P = s.patch();
    struct Ev { int block; std::string cmd; double a; int f, v; };
    std::vector<Ev> evs;
    FILE* sc = fopen(argv[2], "r");
    char line[256];
    while (sc && fgets(line, sizeof line, sc)) {
        Ev e{}; char cmd[32] = {0};
        if (sscanf(line, "%d %31s", &e.block, cmd) < 2) continue;
        e.cmd = cmd;
        if (e.cmd == "on" || e.cmd == "bend" || e.cmd == "mod") sscanf(line, "%*d %*s %lf", &e.a);
        if (e.cmd == "set") sscanf(line, "%*d %*s %d %d", &e.f, &e.v);
        evs.push_back(e);
    }
    if (sc) fclose(sc);
    if (argc > 5) { FILE* f = fopen(argv[5], "wb"); fwrite(P.v, 4, probe::F::NUM, f); fclose(f); }
    const int blocks = atoi(argv[3]);
    probe::Voice& v = s.voiceRef(0);
    v.init(s.tables(), 0, 512, 100000);
    FILE* out = fopen(argv[4], "wb");
    for (int b = 0; b < blocks; b++) {
        uint32_t now = 100000 + (uint32_t)(((uint64_t)b * 512 * 1000) / 44100);
        for (auto& e : evs) {
            if (e.block != b) continue;
            if (e.cmd == "on") { v.velocity = 1.0; v.aftertouch = 0; v.noteOn(s, P, (int)e.a, now); }
            else if (e.cmd == "off") v.release(P, now);
            else if (e.cmd == "bend") v.bend = e.a;
            else if (e.cmd == "mod") v.modwheel = e.a;
            else if (e.cmd == "set") P[e.f] = e.v;
        }
        {   // the arpeggiator LED as Synth::arpTick computes it (the original's free-running blink)
            const int tempo = std::max(1, P[probe::F::ARP_TEMPO]);
            const uint32_t qi = (uint32_t)std::max(1, probe::ftol(30000.0 / (double)tempo));
            s.arpLedWant = (((now - (uint32_t)P[probe::F::ARP_START]) / qi) & 1) == 0;
        }
        v.process(s, P, 512, now, false);
        v.vca(P, 512, false, 512);
        fwrite(v.out.data(), 8, 512, out);
    }
    fclose(out);
    return 0;
}

// Engine regression: every factory sound (except the arpeggio ones) plays the same phrase; the raw float
// output (L then R, 130000 frames per sound) goes to a file. Mode 0: plugin defaults with DC protection off,
// 1: VCO panning on (centred), 2: arpeggiator on the host tempo while the host plays.
// The output of a build is compared with the reference build's (Linux x86-64) by its SHA-256.
#include "synth.h"
#include "FactoryData.h"
#if defined(__SSE__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#define QUANT(t) (((t) + 511) / 512 * 512)
int main(int argc, char** argv) {
    // as in the plugin's run(): denormals flushed to zero
#if defined(__SSE__) || defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#elif defined(__aarch64__)
    uint64_t fpcr; __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
    __asm__ __volatile__("msr fpcr, %0" :: "r"(fpcr | 0x1000000ull)); __asm__ __volatile__("isb");
#endif
    if (argc < 2) { fprintf(stderr, "usage: regress out.raw [mode]\n"); return 1; }
    const char* out = argv[1];
    int mode = argc > 2 ? atoi(argv[2]) : 0;
    int fs = 44100, buf = 512;
    FILE* f = fopen(out, "wb");
    for (int si = 0; si < probe::factorySoundCount(); si++) {
        const probe::FactoryItem& it = probe::factorySound(si);
        probe::Patch p; std::string err;
        if (!p.loadPSF(it.data, it.size, &err)) { fprintf(stderr, "fail %s\n", it.name); continue; }
        if (p[probe::F::ARP_PLAY]) continue;   // arpeggiator behaviour changed on purpose
        probe::Synth s(fs);
        {
        s.setDcBlock(false); s.setArpHost(mode == 2); s.setVcoPan(mode == 1);
        }
        s.loadPatch(p);
        struct E { uint64_t t; uint8_t a, b, c; };
        std::vector<E> ev = {{4410, 0x90, 60, 100}, {4410, 0x90, 64, 90}, {8000, 0x90, 67, 80}, {20000, 0xB0, 1, 90},
            {30000, 0xE0, 0, 80}, {40000, 0x80, 60, 0}, {40000, 0x80, 64, 0}, {45000, 0x80, 67, 0},
            {50000, 0xB0, 64, 127}, {52000, 0x90, 48, 127}, {56000, 0x80, 48, 0}, {70000, 0xB0, 64, 0},
            {72000, 0x90, 72, 60}, {75000, 0xE0, 0, 64}, {90000, 0x80, 72, 0}};
        const int N = 130000;
        std::vector<float> L(N), R(N);
        size_t ei = 0;
        for (int pos = 0; pos < N; pos += buf) {
            int n = std::min(buf, N - pos);
            while (ei < ev.size() && ev[ei].t < (uint64_t)(pos + n)) { s.queueMidi(QUANT(ev[ei].t), ev[ei].a, ev[ei].b, ev[ei].c); ei++; }
            if (mode == 2) { probe::Transport t; t.valid = true; t.playing = true; t.bpm = 123.0; t.ppq = pos / (44100.0 * 60.0 / 123.0); s.setTransport(t); }
            s.render(L.data() + pos, R.data() + pos, n);
        }
        fwrite(L.data(), 4, N, f); fwrite(R.data(), 4, N, f);
    }
    fclose(f);
    return 0;
}

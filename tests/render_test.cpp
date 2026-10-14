// Offline render test: load a PSF, play a short phrase, write a 16-bit stereo WAV
#include "../src/engine/synth.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>

static std::vector<uint8_t> readFile(const char* p) {
    std::vector<uint8_t> d; FILE* f = fopen(p, "rb"); if (!f) return d;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); d.resize(n);
    if (fread(d.data(), 1, n, f) != (size_t)n) d.clear(); fclose(f); return d;
}
static void writeWav(const char* p, const std::vector<float>& L, const std::vector<float>& R, int fs) {
    FILE* f = fopen(p, "wb"); if (!f) return;
    uint32_t n = (uint32_t)L.size(), bytes = n * 4;
    auto w32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(2); w32(fs); w32(fs * 4); w16(4); w16(16);
    fwrite("data", 1, 4, f); w32(bytes);
    for (uint32_t i = 0; i < n; i++) {
        int l = (int)(L[i] * 32767.0f), r = (int)(R[i] * 32767.0f);
        l = l < -32768 ? -32768 : l > 32767 ? 32767 : l; r = r < -32768 ? -32768 : r > 32767 ? 32767 : r;
        w16((uint16_t)(int16_t)l); w16((uint16_t)(int16_t)r);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: render_test file.psf out.wav [fs] [buf] [lookahead]\n"); return 1; }
    int fs = argc > 3 ? atoi(argv[3]) : 44100;
    int buf = argc > 4 ? atoi(argv[4]) : 512;
    bool la = argc > 5 ? atoi(argv[5]) != 0 : true;
    auto data = readFile(argv[1]);
    probe::Patch p; std::string err;
    if (!p.loadPSF(data.data(), data.size(), &err)) { fprintf(stderr, "load failed: %s\n", err.c_str()); return 1; }
    probe::Synth s;
    s.setLookahead(la);
    s.setSampleRate(fs);
    s.loadPatch(p);
    // phrase: C4 E4 G4 chord then melody
    struct N { double t, len; int note; };
    std::vector<N> notes = {{0.1, 1.2, 60}, {0.1, 1.2, 64}, {0.1, 1.2, 67}, {1.6, 0.3, 72}, {2.0, 0.3, 71}, {2.4, 0.3, 69}, {2.8, 0.9, 67}};
    const double total = 5.0;
    const int N_ = (int)(total * fs);
    std::vector<float> L(N_), R(N_);
    struct E { uint64_t t; uint8_t s, a, b; };
    std::vector<E> ev;
    for (auto& n : notes) { ev.push_back({(uint64_t)(n.t * fs), 0x90, (uint8_t)n.note, 100}); ev.push_back({(uint64_t)((n.t + n.len) * fs), 0x80, (uint8_t)n.note, 0}); }
    std::sort(ev.begin(), ev.end(), [](const E& a, const E& b) { return a.t < b.t; });
    size_t ei = 0;
    for (int pos = 0; pos < N_; pos += buf) {
        int n = std::min(buf, N_ - pos);
        while (ei < ev.size() && ev[ei].t < (uint64_t)(pos + n)) { s.queueMidi(ev[ei].t, ev[ei].s, ev[ei].a, ev[ei].b); ei++; }
        s.render(L.data() + pos, R.data() + pos, n);
    }
    double pk = 0, rms = 0; for (int i = 0; i < N_; i++) { pk = std::max(pk, (double)std::fabs(L[i])); pk = std::max(pk, (double)std::fabs(R[i])); rms += L[i]*L[i] + R[i]*R[i]; }
    rms = std::sqrt(rms / (2.0 * N_));
    printf("%s: peak %.3f rms %.4f latency %d\n", argv[1], pk, rms, s.latency());
    writeWav(argv[2], L, R, fs);
    return 0;
}

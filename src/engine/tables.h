// PROBE 1.5 engine port - lookup tables (wavetables, LFO, additive, noise, filters)
// Reverse-engineered from Synoptic PROBE 1.5 (ptvas-15.exe, 1999-2004).
#pragma once
#include <cstdint>
#include <vector>
#include <memory>

namespace probe {

constexpr double kBaseFreq = 8.17579891;      // Hz of pitch 0 (MIDI note 0)
constexpr int kWaveLen = 2048;                // wavetable period
constexpr int kNumWaves = 5;                  // sine, tri, saw down, saw up, square
constexpr int kLfoLen = 4096;
constexpr int kFiltRecords = 2060;            // cutoff steps: 8.1758 Hz * 2^(i/200)

// MSVC CRT rand() (per-thread state seeded with 1)
struct MsvcRand {
    uint32_t state = 1;
    int next() { state = state * 214013u + 2531011u; return (int)((state >> 16) & 0x7fff); }
    // FUN_0041d8d0: uniform -1..1
    double uniform() { return (double)next() * 6.103701895199438e-05 - 1.0; }
};

struct Tables {
    int fs = 44100;
    int numBands = 11;                         // octave bands per waveform
    double maxPitch = 11.39713132;             // highest playable pitch (octaves) before folding
    std::vector<double> wave;                  // [kNumWaves][numBands][2048]
    double lfo[kNumWaves][kLfoLen];
    int32_t addSin[kWaveLen][20];              // ftol(sin(h*i*2pi/2048)*65536)
    std::vector<double> noise[3];              // white, pink, brown (fs samples each)
    // filters [hp][order-1] : kFiltRecords records of (2*order+3) doubles [G, x0..xN, y0..yN]
    std::vector<double> filt[2][4];
    int filtMaxIndex = 2059;

    const double* waveTable(int w, int band) const { return &wave[((size_t)w * numBands + band) * kWaveLen]; }
    const double* filtRecord(int hp, int order, int idx) const { return &filt[hp][order - 1][(size_t)idx * (2 * order + 3)]; }

    void build(int sampleRate);
    static std::shared_ptr<const Tables> get(int sampleRate);   // cached per sample rate
};

// mkfilter-style Butterworth design (bilinear, prewarped). out: [G, x0..xN, y0..yN]
void designButterworth(int order, bool highpass, double alpha, double* out);

} // namespace probe

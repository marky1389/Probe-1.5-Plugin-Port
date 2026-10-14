// PROBE 1.5 engine port - "FFT IN" of the additive window: harmonic analysis of a sample
// (FUN_00409ee0 with FUN_0040ad50 Hamming window, FUN_0040aa20 FFT and FUN_0040adb0 harmonic picker)
#pragma once
#include <cstddef>
#include <cstdint>

namespace probe {

// FUN_0040aa20: in-place radix-2 FFT of 2^m complex points (interleaved re/im), no scaling
void fftInPlace(double* a, int m);

// FUN_0040ad50: Hamming window over n complex points
void hammingWindow(double* a, int n);

// FUN_0040adb0: amplitudes of harmonics 1..20 relative to the strongest spectral peak (taken as the
// fundamental); `a` holds the FFT of n points and is overwritten with the power spectrum. Returns the
// frequency of the peak. dbOut (n/2 values) may be null.
double harmonicAnalysis(int n, int width, double* a, double* dbOut, double* harm, double fs);

struct FftInResult {
    bool twoSlots = false;   // long sample: attack spectrum in MEM2, end spectrum in MEM1, morph by ADSR II
    double single[20];       // short sample: goes to the current slot
    double start[20];
    double end[20];
};

enum FftInError { kFftInOk = 0, kFftInTooSmall = 0xfa4, kFftInNoMemory = 0xfa7 };

// The analysis of FUN_00409ee0 for a 16-bit mono sample of n frames at sample rate fs
int fftInAnalyse(const int16_t* s, size_t n, int fs, FftInResult& r);

} // namespace probe

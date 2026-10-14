// PROBE 1.5 engine port - DSP building blocks (oscillator, filter, envelope, effects)
#pragma once
#include "tables.h"
#include <cstdint>
#include <cmath>
#include <vector>
#include <algorithm>

namespace probe {

// MSVC __ftol: truncation toward zero
inline int ftol(double x) { return (int)x; }

// audio taper helpers (FUN_00401b20, FUN_00401b70, FUN_00401aa0)
inline double taper(double x) {           // 1 - log10(10 - 9x)
    if (x < 0.0) x = 0.0; else if (x > 1.0) x = 1.0;
    return 1.0 - std::log10(10.0 - x * 9.0);
}
inline double taperInv(double x) {        // log10(1 + 9x)
    if (x < 0.0) x = 0.0; else if (x > 1.0) x = 1.0;
    return std::log10(x * 9.0 + 1.0);
}
inline double taperSigned(double x) {
    if (x < 0.0) {
        if (x < -1.0) x = -1.0;
        return -(1.0 - std::log10(x * 9.0 + 10.0));
    }
    if (x > 1.0) x = 1.0;
    return 1.0 - std::log10(10.0 - x * 9.0);
}

// ---------------------------------------------------------------------------
// Oscillator (VCO), 400-byte object in the original (FUN_00406440)
struct Osc {
    const Tables* T = nullptr;
    double fsDiv = 44100.0 / 2048.0;    // +0x00
    double phase = 0.0;                 // +0x08
    int wave = -1;                      // +0x160
    double pw = 0.0;                    // +0x168 PWM value (interpolated)
    static constexpr double P170 = 128.0, P178 = 896.0, P180 = 1024.0, P188 = 1920.0;

    void init(const Tables* t) { T = t; fsDiv = t->fs * 0.00048828125; phase = 0; wave = -1; pw = 0; }
    void setWave(int w) { if (w < 5 && wave != w) wave = w; }   // FUN_00407560
    double clampPitch(double p) const { while (p > T->maxPitch) p -= 1.0; return p; }
    double freq(double pitch, int gtune) const {
        return std::pow(2.0, pitch) * ((double)gtune * 0.001 + 1.0) * kBaseFreq;
    }
    int band(double pitch) const { int b = ftol(pitch); if (b < 0) b = 0; if (b >= T->numBands) b = T->numBands - 1; return b; }

    // FUN_004064e0: plain wavetable, with hard-sync master/slave
    void render(double* out, int n, double pitch, double level, int* flag, int syncMode, double* sync, int gtune);
    // FUN_00406ac0: wavetable with ring modulation
    void renderRing(double* out, int n, double pitch, double level, double ringAmt, const double* ring, int* flag, int gtune);
    // FUN_00406750: pulse (PWM built from the square table)
    void renderPWM(double* out, int n, double pitch, double level, double pwTarget, int* flag, int gtune);
    // FUN_00406ca0 / FUN_004070e0: additive (20 harmonics, 2 morph slots)
    void renderAdd(double* out, int n, double pitch, double level, const int32_t* mwa, double morph,
                   double ringAmt, const double* ring, int* flag, int gtune);
};

// ---------------------------------------------------------------------------
// Filter (VCF), 0x60f8-byte object (FUN_0040b0a0 / FUN_0040c250 / FUN_0040b1a0)
struct Filter {
    const Tables* T = nullptr;
    double maxReso = 1.0;
    int hp = -1, order = -1;
    double reso = 0.0;
    double cutoff = 0.0;     // octaves (current, ramps toward target)
    double G = 0.0;          // gain of the active record
    double x[5] = {0, 0, 0, 0, 0}, y[5] = {0, 0, 0, 0, 0};
    const double* rec = nullptr;
    // the cutoff ramp of the current control period (see Voice::ctlLeft): it may span several blocks
    double rampStep = 0.0, rampTarget = 0.0;
    int rampLeft = 0;
    bool rampRestart = true;   // after a reset: a ramp starts with the next block

    void init(const Tables* t) { T = t; maxReso = 1.0; hp = -1; order = -1; reso = 0; reset(); }
    void reset() {             // FUN_0040e700
        for (int i = 0; i < 5; i++) { x[i] = 0; y[i] = 0; }
        cutoff = 0; rampLeft = 0; rampTarget = 0; rampRestart = true;
    }
    void setup(int ord, int highpass, double r) {   // FUN_0040c250
        if (order != ord || hp != highpass) reset();
        order = ord; hp = highpass; reso = r;
        if (maxReso < r) reso = maxReso;
        if (reso < 0.0) reso = 0.0;
    }
    // FUN_0040b1a0 for one block; ref = the original's block length, gp = the control point in this
    // block (where a new ramp toward target starts), -1 none
    void process(double* buf, int n, double target, int ref, int gp);
};

// ---------------------------------------------------------------------------
// ADSR (0x30-byte object, FUN_004015b0 / FUN_00401600 / FUN_00401620 / FUN_00401640)
struct Env {
    int A = 0, D = 0, R = 0;
    double S = 0.0, level = 0.0;
    uint32_t t0 = 0;
    int gate = 0, finished = 1;

    void set(int a, int d, int s, int r) {
        A = ftol((double)a * 3.0); D = ftol((double)d * 3.0);
        S = (double)s * 0.001001001001001001; R = ftol((double)r * 3.0);
    }
    void on(uint32_t now) { t0 = now; gate = 1; finished = 0; }
    void off(uint32_t now) { if (gate) t0 = now; gate = 0; }
    double eval(uint32_t now) {
        if (finished) return 0.0;
        int t = (int)(now - t0);
        if (gate) {
            if (A > 0 && t < A) { level = (double)t / (double)A; return level; }
            if (D > 0 && t < D + A) {
                level = (1.0 - S) * (1.0 - (double)(t - A) / (double)D) + S;
                return level;
            }
            level = S;
            return level;
        }
        if (t >= R) { finished = 1; return 0.0; }
        if (R > 0) return ((double)(R - t) * level) / (double)R;
        return 0.0;
    }
};

// ---------------------------------------------------------------------------
// Effects (0x80-byte object): distortion -> delay -> reverb (FUN_0041b770.. FUN_0041bc10)
struct DelayLine {     // FUN_0041fa20 family (fractional, linear interp)
    std::vector<double> buf;
    int len = 0, w = 0, r = 0, fbMode = -1;
    double out = 0, frac = 0, ifrac = 1, level = 0.5;
    void init(int n) { len = n; buf.assign(n, 0.0); out = 0; w = n >> 1; r = 0; fbMode = -1; level = -1.0; }
    void setDelay(double d) {     // FUN_0041fb30
        double p = (double)w - d;
        while (p < 0.0) p += (double)len;
        r = ftol(p);
        frac = p - (double)r;
        ifrac = 1.0 - frac;
    }
    double process(double x) {    // FUN_0041fb90
        out = buf[r] * ifrac;
        r++;
        if (r < len) out = buf[r] * frac + out;
        else { r -= len; out = frac * buf[0] + out; }
        double y = level * out + x;
        buf[w] = (fbMode == 1) ? x : y;
        w++;
        if (w == len) w -= len;
        return y;
    }
};

struct RevLine {       // FUN_0041f8f0 family (integer delay)
    std::vector<double> buf;
    int len = 0, w = 0, r = 0;
    double last = 0;
    void init(int n) { len = n; buf.assign(n, 0.0); last = 0; w = 0; r = 0; }
    void clear() { std::fill(buf.begin(), buf.end(), 0.0); last = 0; }
    void setDelay(double d) { r = w - ftol(d); while (r < 0) r += len; }
    double write(double x) {
        buf[w] = x; w++; if (w == len) w -= len;
        last = buf[r]; r++; if (len <= r) r -= len;
        return last;
    }
};

struct Reverb {        // FUN_0041fc50 / FUN_0041ff00
    RevLine d[4];
    double g0 = 0.7, g1 = 0.62, g2 = -0.71, mix = 0.4;
    double L = 0, R = 0;
    void init(double halfFs) {
        // buffer sizes: 20 - ftol(h * -k)  (FUN_0041fc50)
        d[0].init(20 - ftol(halfFs * -0.164631)); d[1].init(20 - ftol(halfFs * -0.513434));
        d[2].init(ftol(halfFs) + 20); d[3].init(20 - ftol(halfFs * -0.830484));
        for (auto& l : d) { l.w = 0; l.r = 0; }
        setTime(halfFs);
        g0 = 0.7; g1 = 0.62; g2 = -0.71; mix = 0.4;
        for (auto& l : d) l.clear();
        L = R = 0;
    }
    void setTime(double samples) {   // FUN_0041fff0
        d[0].setDelay((double)ftol(samples * 0.164631));
        d[1].setDelay((double)ftol(samples * 0.513434));
        d[2].setDelay((double)ftol(samples));
        d[3].setDelay((double)ftol(samples * 0.830484));
    }
    double process(double x) {
        double t = d[0].last;
        double a = t * g0 + x;
        d[0].write(a);
        double b = t - a * g0;
        double t2 = d[1].last;
        double c = t2 * g0 + b;
        d[1].write(c);
        double dd = t2 - c * g0;
        double t3 = d[2].last, t4 = d[3].last;
        double l = d[2].write(t3 * g1 + dd) * mix;
        double r = d[3].write(t4 * g2 + dd) * mix;
        double dry = (1.0 - mix) * x;
        L = dry + l;
        R = r + dry;
        return (R + L) * 0.5;
    }
};

struct Fx {
    const Tables* T = nullptr;
    int fs = 44100;
    // distortion
    int distType = 0; double distPos = 1.0, distNeg = 1.0;
    // delay
    bool delayOn = false; DelayLine delay; double dLevel = 0; int dFb = -1;
    double dCur = 0, dOld = 0, dInc = 0; int dCount = 0, dBlock = 512; uint32_t dT0 = 0;
    // reverb
    bool revOn = false; Reverb rev; double revMix = -1, revTime = 0;
    double mainOut = 0, alt = 0;   // FUN_0041bc10 return (+0x78) and FUN_0041bc00 (+0x70)

    void init(const Tables* t, uint32_t now);
    void setDistortion(int type, int pos, int neg) { distType = type; distPos = pos * 0.1; distNeg = neg * 0.1; }
    void setDelay(int type, int level, int time, int modLevel, int modFreq, uint32_t now, int blockLen, int refLen);
    void setReverb(int on, int balance, int timeMs);
    double process(double x);     // returns the main output; alt holds the reverb's first comb channel
};

} // namespace probe

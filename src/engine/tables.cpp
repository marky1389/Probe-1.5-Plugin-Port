// PROBE 1.5 engine port - table generation (faithful to the original generators)
#include "tables.h"
#include "OrigTables44.h"
#include <cmath>
#include <complex>
#include <map>
#include <mutex>
#include <cstring>

namespace probe {

typedef long double ld;
typedef std::complex<ld> cld;

static const ld kPi = 3.141592653589793238462643383279502884L;

// ---------------------------------------------------------------------------
// mkfilter (A.J. Fisher) Butterworth design, as embedded in PROBE (FUN_0040d050), in plain double
// precision with mkfilter's own complex arithmetic (the 1998 code ran the x87 at 53-bit precision).
// At 44.1 kHz the original sys/f44_*.flt data is used instead (embedded); this reproduces those
// files to the last bit for ~95% of the coefficients and within 4e-6 (relative) for the rest.
namespace {
struct Cx { double re, im; Cx(double r = 0.0, double i = 0.0) : re(r), im(i) {} };
inline Cx operator*(Cx a, Cx b) { return Cx(a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re); }
inline Cx operator*(Cx a, double b) { return Cx(a.re * b, a.im * b); }
inline Cx operator/(Cx a, Cx b)
{
    const double mag = b.re * b.re + b.im * b.im;
    return Cx((a.re * b.re + a.im * b.im) / mag, (a.im * b.re - a.re * b.im) / mag);
}
inline Cx operator+(Cx a, Cx b) { return Cx(a.re + b.re, a.im + b.im); }
inline Cx operator-(Cx a, Cx b) { return Cx(a.re - b.re, a.im - b.im); }
inline Cx operator-(Cx a) { return Cx(-a.re, -a.im); }
}

void designButterworth(int order, bool highpass, double alpha, double* out)
{
    const double PI = 3.14159265358979323846, TWOPI = 2.0 * PI;
    Cx spoles[8], szeros[8];
    int np = 0;
    for (int i = 0; i < 2 * order; i++) {
        const double theta = (order & 1) ? (i * PI) / order : ((i + 0.5) * PI) / order;
        const Cx z(std::cos(theta), std::sin(theta));
        if (z.re < 0.0) spoles[np++] = z;
    }
    const double warped = std::tan(PI * alpha) / PI;
    const double w1 = TWOPI * warped;
    int nz = 0;
    if (!highpass) {
        for (int i = 0; i < np; i++) spoles[i] = spoles[i] * w1;
    } else {
        for (int i = 0; i < np; i++) spoles[i] = Cx(w1) / spoles[i];
        for (int i = 0; i < np; i++) szeros[i] = Cx(0.0);
        nz = np;
    }
    Cx zp[8], zz[8];
    for (int i = 0; i < np; i++) zp[i] = (Cx(2.0) + spoles[i]) / (Cx(2.0) - spoles[i]);
    for (int i = 0; i < nz; i++) zz[i] = (Cx(2.0) + szeros[i]) / (Cx(2.0) - szeros[i]);
    while (nz < np) zz[nz++] = Cx(-1.0);
    auto expand = [](const Cx* pz, int n, Cx* c) {
        c[0] = Cx(1.0);
        for (int i = 0; i < n; i++) c[i + 1] = Cx(0.0);
        for (int k = 0; k < n; k++) {
            const Cx nw = -pz[k];
            for (int i = n; i >= 1; i--) c[i] = (nw * c[i]) + c[i - 1];
            c[0] = nw * c[0];
        }
    };
    Cx top[9], bot[9];
    expand(zz, nz, top);
    expand(zp, np, bot);
    auto ev = [](const Cx* c, int n, Cx z) {
        Cx sum(0.0);
        for (int i = n; i >= 0; i--) sum = (sum * z) + c[i];
        return sum;
    };
    const Cx gain = highpass ? ev(top, nz, Cx(-1.0)) / ev(bot, np, Cx(-1.0))
                             : ev(top, nz, Cx(1.0)) / ev(bot, np, Cx(1.0));
    out[0] = std::hypot(gain.re, gain.im);
    for (int i = 0; i <= nz; i++) out[1 + i] = top[i].re / bot[np].re;
    for (int i = 0; i <= np; i++) out[2 + nz + i] = -(bot[i].re / bot[np].re);
}

// ---------------------------------------------------------------------------
// FUN_0041da40: harmonic amplitudes for the band-limited waveforms
static void harmonicAmps(int type, ld* amps, int n, ld& scale)
{
    for (int i = 0; i < n; i++) amps[i] = 0;
    amps[0] = 1.0L;
    scale = 0.4L;
    if (type == 2) {                       // triangle: odd harmonics 1/h^2
        for (int h = 3; h - 1 < n; h += 2) amps[h - 1] = 1.0L / (ld)(h * h);
        return;
    }
    if (type == 5 || type == 3 || type == 4) {   // odd harmonics 1/h
        for (int h = 3; h - 1 < n; h += 2) amps[h - 1] = 1.0L / (ld)h;
        scale = 0.4L;
    }
    if (type == 3 || type == 4) {          // even harmonics too (saw)
        for (int h = 2; h - 1 < n; h += 2) amps[h - 1] = 1.0L / (ld)h;
        scale = 0.3L;
    }
}

// FUN_0041db50: sum of sines into a 2048 table
static void genWave(double* out, int type, int nharm)
{
    std::vector<ld> amps(nharm > 20 ? nharm : 20);
    ld scale;
    harmonicAmps(type, amps.data(), nharm, scale);
    // exact sin table (k*i mod 2048) - more accurate than x87 fsin with huge args
    static ld sinTab[kWaveLen];
    static bool init = false;
    if (!init) {
        for (int i = 0; i < kWaveLen; i++) sinTab[i] = sinl((ld)i * 2.0L * kPi / (ld)kWaveLen);
        init = true;
    }
    for (int i = 0; i < kWaveLen; i++) {
        ld v = 0;
        for (int k = 1; k <= nharm; k++) {
            ld a = amps[k - 1];
            if (a == 0) continue;
            v += sinTab[(int)(((int64_t)k * i) % kWaveLen)] * a;
        }
        v = v * scale;
        if (v >= 1.0L) v = 0.99L;
        if (v <= -1.0L) v = -0.99L;
        out[i] = (double)v;
    }
}

void Tables::build(int sampleRate)
{
    fs = sampleRate;
    // highest pitch below Nyquist (original: 11.39713132 @44.1k, 10.39713132 @22.05k)
    maxPitch = std::log2((double)fs * 0.5 / kBaseFreq);
    if (fs == 44100) maxPitch = 11.39713132;
    else if (fs == 22050) maxPitch = 10.39713132;
    numBands = (int)std::floor(maxPitch) + 1;
    if (numBands < 11) numBands = 11;

    // ---- wavetables (onde44.dat / onde22.dat)
    wave.assign((size_t)kNumWaves * numBands * kWaveLen, 0.0);
    std::vector<double> tmp(kWaveLen);
    for (int w = 0; w < kNumWaves; w++) {
        for (int t = 0; t < numBands; t++) {
            if (fs == 44100 && t < 11) continue;   // replaced by the original sys/onde44.dat below
            ld ft = powl(2.0L, (ld)t) * (ld)kBaseFreq;
            ld limit = (ld)fs * (ld)0.35714285714285715;
            int n = 1;
            if (ft < limit) {
                do { n++; } while ((ld)n * ft < limit);
            }
            double* dst = &wave[((size_t)w * numBands + t) * kWaveLen];
            if (w == 3) {
                genWave(tmp.data(), 3, n);
                for (int j = 0; j < kWaveLen; j++) dst[j] = tmp[kWaveLen - 1 - j];
            } else {
                genWave(dst, w == 4 ? 5 : w + 1, n);
            }
        }
    }

    if (fs == 44100) {
        // the 1998 program's own data file (sys/onde44.dat) for bands 0..10
        for (int w = 0; w < kNumWaves; w++)
            for (int t = 0; t < 11; t++)
                memcpy(&wave[((size_t)w * numBands + t) * kWaveLen], &kOnde44[((size_t)w * 11 + t) * kWaveLen],
                       sizeof(double) * kWaveLen);
        // Pitches 11.0..11.397 (e.g. the 2' range above C6) select band 11, which the original
        // addressed as table w * 11 + 11: the lowest band of the next waveform. Reproduced for
        // waveforms 0..3; for the square (4) that address lies past the wavetables (the additive
        // sine table read as doubles: NaNs that silenced the whole output), so it keeps the
        // generated band-limited table.
        for (int w = 0; w + 1 < kNumWaves; w++)
            memcpy(&wave[((size_t)w * numBands + 11) * kWaveLen], &wave[((size_t)(w + 1) * numBands + 0) * kWaveLen],
                   sizeof(double) * kWaveLen);
    }

    // ---- LFO tables (FUN_0041d900)
    for (int i = 0; i < kLfoLen; i++)
        lfo[0][i] = (double)(sinl((ld)i * (ld)0.0015339807878856412) * (ld)0.9);
    {
        ld v = 0; const ld st = (ld)0.00087890625;
        int k = 0;
        for (int i = 0; i < 1024; i++) { lfo[1][k++] = (double)v; v += st; }
        for (int i = 0; i < 2048; i++) { lfo[1][k++] = (double)v; v -= st; }
        for (int i = 0; i < 1024; i++) { lfo[1][k++] = (double)v; v += st; }
    }
    {
        ld v = 0; const ld st = (ld)0.000439453125;
        for (int i = 0; i < 2048; i++) { lfo[3][i] = (double)v; v += st; }
        v = -v;
        for (int i = 2048; i < 4096; i++) { lfo[3][i] = (double)v; v += st; }
        for (int i = 0; i < 4096; i++) lfo[2][i] = lfo[3][4095 - i];
    }
    for (int i = 0; i < 2048; i++) lfo[4][i] = 0.9;
    for (int i = 2048; i < 4096; i++) lfo[4][i] = -0.9;

    // ---- additive sine table (int)
    for (int i = 0; i < kWaveLen; i++)
        for (int h = 1; h <= 20; h++) {
            ld a = (ld)h * (ld)i * (ld)0.0030679615757712823;
            addSin[i][h - 1] = (int32_t)(sinl(a) * 65536.0L);   // ftol truncation
        }

    // ---- filter tables (f44_*.flt)
    for (int hp = 0; hp < 2; hp++)
        for (int order = 1; order <= 4; order++) {
            int rec = 2 * order + 3;
            filt[hp][order - 1].assign((size_t)kFiltRecords * rec, 0.0);
            if (fs == 44100) {   // the original sys/f44_*.flt files
                memcpy(filt[hp][order - 1].data(), kFlt44[hp][order - 1], sizeof(double) * (size_t)kFiltRecords * rec);
                continue;
            }
            for (int i = 0; i < kFiltRecords; i++) {
                const double a = std::pow(2.0, (double)i * 0.005) * kBaseFreq / (double)fs;
                designButterworth(order, hp != 0, a, &filt[hp][order - 1][(size_t)i * rec]);
            }
        }
    // maximal usable cutoff index (original: 2059 @44.1k, 1959 @22.05k)
    if (fs == 22050) filtMaxIndex = 0x7a7;
    else if (fs >= 44100) filtMaxIndex = 0x80b;
    else {
        int m = (int)std::floor(200.0 * std::log2(0.3294 * fs / kBaseFreq));
        filtMaxIndex = m > 0x80b ? 0x80b : m;
    }

    // ---- noise tables (main-thread rand() sequence from seed 1)
    MsvcRand rnd;
    for (int k = 0; k < 3; k++) noise[k].assign(fs, 0.0);
    for (int i = 0; i < fs; i++) noise[0][i] = rnd.uniform();
    {
        // pinking: 61-tap integer FIR (DAT_00476278)
        static const int fir[61] = {0, 40, 42, 51, 56, 71, 79, 98, 108, 137, 150, 194, 203, 257, 275, 307, 332, 390,
            395, 438, 452, 531, 556, 636, 643, 732, 770, 954, 1012, 1599, 3953, 1599, 1012, 954, 770, 732, 643, 636, 556,
            531, 452, 438, 395, 390, 332, 307, 275, 257, 203, 194, 150, 137, 108, 98, 79, 71, 56, 51, 42, 40, 0};
        int32_t d[61];
        memset(d, 0, sizeof(d));
        for (int i = 0; i < fs; i++) {
            double x = rnd.uniform();
            int32_t acc = 0;
            for (int j = 60; j >= 0; j--) {
                acc += fir[j] * d[j];
                if (j > 0) d[j] = d[j - 1];
            }
            d[0] = (int32_t)(x * 32767.0);
            noise[1][i] = (double)(acc >> 16) * 3.0517578125e-05 * 4.0;
        }
    }
    {
        // brown: order-1 LP (cutoff index 400) with the filter structure of FUN_0040bd10
        const double* r = filtRecord(0, 1, 400);
        double x0 = 0, x1 = 0, y0 = 0, y1 = 0;
        for (int i = 0; i < fs; i++) {
            double in = rnd.uniform();
            x0 = x1;
            x1 = (in - 0.0 * y1) / r[0];
            y0 = y1;
            y1 = y1 * r[3] + r[2] * x1 + r[1] * x0;
            noise[2][i] = y1 * 7.0;
        }
        (void)y0;
    }
}

std::shared_ptr<const Tables> Tables::get(int sampleRate)
{
    static std::mutex m;
    static std::map<int, std::weak_ptr<const Tables>> cache;
    std::lock_guard<std::mutex> lock(m);
    auto it = cache.find(sampleRate);
    if (it != cache.end()) {
        if (auto sp = it->second.lock()) return sp;
    }
    auto t = std::make_shared<Tables>();
    t->build(sampleRate);
    cache[sampleRate] = t;
    return t;
}

} // namespace probe

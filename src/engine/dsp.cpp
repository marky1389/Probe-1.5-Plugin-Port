// PROBE 1.5 engine port - DSP building blocks
#include "dsp.h"
#include "patch.h"
#include <cstring>

namespace probe {

// ===========================================================================
// Oscillators
// ===========================================================================
void Osc::render(double* out, int n, double pitch, double level, int* flag, int mode, double* sync, int gtune)
{
    pitch = clampPitch(pitch);
    const double inc = freq(pitch, gtune) / fsDiv;
    const double* tab = T->waveTable(wave < 0 ? 0 : wave, band(pitch));
    const bool acc = (*flag != 0);
    for (int i = 0; i < n; i++) {
        if (!acc && mode == 2 && sync[i] >= 0.0) phase = sync[i];
        double s = level * tab[ftol(phase)];
        out[i] = acc ? s + out[i] : s;
        double p = inc + phase;
        if (p >= 2048.0) {
            phase = p - 2048.0;
            if (mode == 1) { sync[i + 1] = phase; continue; }
        } else {
            phase = p;
            if (mode == 1) { sync[i + 1] = -1.0; continue; }
        }
        if (mode == 2 && sync[i + 1] >= 0.0) phase = sync[i + 1];
    }
    *flag = 1;
}

void Osc::renderRing(double* out, int n, double pitch, double level, double ringAmt, const double* ring, int* flag, int gtune)
{
    pitch = clampPitch(pitch);
    const double inc = freq(pitch, gtune) / fsDiv;
    const double* tab = T->waveTable(wave < 0 ? 0 : wave, band(pitch));
    const double one = 1.0 - ringAmt;
    const bool acc = (*flag != 0);
    for (int i = 0; i < n; i++) {
        double s = (ringAmt * ring[i] + one) * tab[ftol(phase)] * level;
        out[i] = acc ? s + out[i] : s;
        double p = inc + phase;
        phase = (p >= 2048.0) ? p - 2048.0 : p;
    }
    *flag = 1;
}

void Osc::renderPWM(double* out, int n, double pitch, double level, double pwTarget, int* flag, int gtune)
{
    const double dpw = (pwTarget - pw) / (double)n;
    pitch = clampPitch(pitch);
    const double inc = freq(pitch, gtune) / fsDiv;
    const double* tab = T->waveTable(4, band(pitch));
    const double* t178 = tab + ftol(P178);
    // The original lets the edge counter run on (it only restarts below the edge), so with extreme
    // modulation it reads past the wavetables into unrelated memory. Reads inside the table block are
    // kept (the following tables, as in the original); anything beyond the block plays silence.
    const long long room = (long long)(T->wave.data() + T->wave.size() - t178);
    const double A = level * tab[ftol(P170)];
    const double B = level * tab[ftol(P188)];
    double cnt = -1.0;
    const bool acc = (*flag != 0);
    for (int i = 0; i < n; i++) {
        double s;
        if (phase <= P170 || !(phase < P188)) {
            s = level * tab[ftol(phase)];
        } else {
            double w = acc ? (1.0 - pw) * P180 : (pw + 1.0) * P180;   // (sic) direction differs
            double lo = w - P170, hi = w + P170;
            if (hi < phase) s = B;
            else if (phase < lo) { s = A; cnt = -1.0; }
            else {
                if (cnt < 0.0) cnt = phase - lo;
                s = cnt < (double)room ? level * t178[ftol(cnt)] : 0.0;
                cnt += inc;
            }
        }
        out[i] = acc ? s + out[i] : s;
        double p = inc + phase;
        phase = (p >= 2048.0) ? p - 2048.0 : p;
        pw = dpw + pw;
    }
    *flag = 1;
}

void Osc::renderAdd(double* out, int n, double pitch, double level, const int32_t* mwa, double morph,
                    double ringAmt, const double* ring, int* flag, int gtune)
{
    pitch = clampPitch(pitch);
    const double f = freq(pitch, gtune);
    const double inc = f / fsDiv;
    const double nyq = (double)(T->fs / 2);
    double mlevel; memcpy(&mlevel, &mwa[MWA::LEVEL_D], 8);
    const double level2 = level * mlevel;
    int32_t amps[20];
    double hf = f;
    auto H = [&](int slot, int k) { double d; memcpy(&d, &mwa[(slot ? MWA::SLOT2_D : MWA::SLOT1_D) + 2 * k], 8); return d; };
    if (morph >= 0.0 && morph <= 5.0) {
        for (int k = 0; k < 20; k++) {
            if (hf < nyq) amps[k] = ftol(((H(1, k) - H(0, k)) * morph * 0.2 + H(0, k)) * 4096.0);
            else amps[k] = 0;
            hf += f;
        }
    } else {
        int slot = mwa[MWA::CURSLOT] != 0;
        for (int k = 0; k < 20; k++) {
            amps[k] = (hf < nyq) ? ftol(H(slot, k) * 4096.0) : 0;
            hf += f;
        }
    }
    const bool acc = (*flag != 0);
    const double one = 1.0 - ringAmt;
    for (int i = 0; i < n; i++) {
        const int32_t* row = T->addSin[ftol(phase)];
        uint32_t sum = 0;
        for (int k = 19; k >= 0; k--) sum += (uint32_t)row[k] * (uint32_t)amps[k];
        double s = (double)(int32_t)sum * 3.725290298461914e-09;
        if (ring) s = s * (ringAmt * ring[i] + one);
        s = s * level2;
        out[i] = acc ? s + out[i] : s;
        double p = inc + phase;
        phase = (p >= 2048.0) ? p - 2048.0 : p;
    }
    *flag = 1;
}

// ===========================================================================
// Filter (direct form mkfilter recurrence with resonance feedback)
// ===========================================================================
void Filter::process(double* buf, int n, double target, int ref, int gp)
{
    // The original evaluated the cutoff once per 512-sample block and ramped it across that block (the
    // first quarter for jumps above an octave), ending each block exactly on its target. Here the ramp
    // runs on the voice's control grid, so a shorter block continues it instead of compressing it; with
    // 512-sample blocks on the grid this is the original computation, sample for sample.
    const int maxIdx = T->filtMaxIndex;
    const int N = order;
    if (N < 1 || N > 4) { cutoff = target; rampTarget = target; rampLeft = 0; return; }
    if (rampRestart) { gp = 0; rampRestart = false; }

    auto selectRec = [&](int idx) {
        if (idx < 1) idx = 1;
        if (maxIdx < idx) idx = maxIdx;
        rec = T->filtRecord(hp, N, idx);
    };
    auto applyGain = [&]() {
        if (rec[0] != G) {
            double r = G / rec[0];
            for (int k = 1; k <= N; k++) x[k] = r * x[k];
        }
        G = rec[0];
    };
    auto tick = [&](double& s) {
        double in = s - y[N] * reso;
        for (int k = 0; k < N; k++) x[k] = x[k + 1];
        x[N] = in / rec[0];
        for (int k = 0; k < N; k++) y[k] = y[k + 1];
        double acc = 0.0;
        for (int k = 0; k <= N; k++) acc += rec[1 + k] * x[k];
        for (int k = 0; k < N; k++) acc += rec[N + 2 + k] * y[k];
        y[N] = acc;
        s = acc;
    };
    bool settled = false;                 // the post-ramp gain update of this block was done
    for (int i = 0; i < n; i++) {
        if (i == gp) {                    // control point: a new ramp toward this block's target
            if (rampLeft == 0) cutoff = rampTarget;
            const double diff = target - cutoff;
            int ramp = ref;
            if (diff > 1.0) ramp = (ref + ((ref >> 31) & 3)) >> 2;
            rampStep = diff / (double)ramp;
            rampLeft = ramp;
            rampTarget = target;
            settled = false;
        }
        if (rampLeft > 0) {
            selectRec(ftol(cutoff * 200.0));
            applyGain();
            tick(buf[i]);
            cutoff = rampStep + cutoff;
            rampLeft--;
        } else {
            if (!settled) {
                if (!rec) selectRec(ftol(cutoff * 200.0));
                applyGain();
                settled = true;
            }
            tick(buf[i]);
        }
    }
}

// ===========================================================================
// Effects
// ===========================================================================
static const double kShaper[12] = {0.0, 0.1, 0.3, 0.2, 0.5, 0.4, 0.7, 0.6, 0.9, 0.8, 0.6, 0.0};
static inline double shaper(double v)   // v >= 0 (already x*10)
{
    if (!(v < 11.0)) return 0.0;        // beyond the original table: ~0 (denormal data); also inf / NaN
    if (v < 0.0) return 0.0;
    const int i = ftol(v);
    return (v - (double)i) * (kShaper[i + 1] - kShaper[i]) + kShaper[i];
}

void Fx::init(const Tables* t, uint32_t now)
{
    T = t; fs = t->fs;
    distType = 0; distPos = 1.0; distNeg = 1.0;
    delayOn = false; delay.buf.clear(); delay.len = 0; dLevel = -1.0; dFb = -1;
    // reserve the line memory up front so switching the effects on never allocates on the audio thread
    delay.buf.reserve((size_t)fs + 5000);
    for (auto& l : rev.d) { l.buf.clear(); l.len = 0; l.buf.reserve((size_t)(fs / 2) + 64); }
    dCur = 0; dOld = 0; dInc = 0; dCount = 0; dBlock = 512; dT0 = now;
    revOn = false; revMix = -1; revTime = -1;
    mainOut = alt = 0;
}

void Fx::setDelay(int type, int level, int time, int modLevel, int modFreq, uint32_t now, int blockLen, int refLen)
{
    // FUN_0041b9e0
    double unit = (type > 2) ? 0.0001 : 0.001;
    double dly = (double)fs * (double)time * unit;
    int fbMode = (type == 0 || type == 2 || type == 4) ? 1 : 0;
    double lev = (double)level * 0.01;
    if (type < 1 || delay.len != 0) {
        if (type == 0 && delay.len != 0) { delay.buf.clear(); delay.len = 0; }
    } else {
        delay.init(fs + 5000);
        dBlock = refLen; dCount = refLen;
        dT0 = now;
    }
    delayOn = type > 0;
    if (!delayOn) { dCur = 0; dOld = 0; dLevel = -1.0; dFb = -1; return; }
    if (dLevel != lev) delay.level = lev;
    if (dFb != fbMode) delay.fbMode = fbMode;
    if (modLevel > 0) {
        double period = 60000.0 / (double)(modFreq > 0 ? modFreq : 1);
        int el = (int)(now - dT0);
        int nn = ftol((double)el / period);
        double frac = (double)el - (double)nn * period;
        int idx = -ftol((frac * -4096.0) / period);
        if (idx < 0) idx = 0;
        if (idx > 4095) idx = 4095;
        dly = ((double)modLevel * T->lfo[0][idx] * 0.004166666666666667 + 1.0) * dly;
    }
    if (dly != dOld) {
        dCur = dOld;
        dCount = 0;
        dBlock = blockLen;
        dInc = (dly - dOld) / (double)blockLen;
    }
    dOld = dly;
    dLevel = lev;
    dFb = fbMode;
}

void Fx::setReverb(int on, int balance, int timeMs)
{
    // FUN_0041b8a0
    double samples = (double)fs * (double)timeMs * 0.001;
    double mix = (double)balance * 0.005;
    if (!on) {
        if (revOn || !rev.d[0].buf.empty()) { for (auto& l : rev.d) { l.buf.clear(); l.len = 0; } }
    } else if (rev.d[0].len == 0) {
        rev.init((double)(fs / 2));
        rev.setTime(samples);
        rev.mix = mix;
    }
    revOn = on != 0;
    if (revOn) {
        if (revMix != mix) rev.mix = mix;
        if (samples != revTime) rev.setTime(samples);
        revTime = samples;
        revMix = mix;
    }
}

double Fx::process(double x)
{
    // FUN_0041bc10
    if (distType == 1) {
        if (x > 0.0) x = x * distPos;
        else if (x < 0.0) x = x * distNeg;
    }
    if (distType == 2) {
        if (x > 0.0) x = shaper(x * 10.0) * distPos;
        else if (x < 0.0) x = -(shaper(x * -10.0) * distNeg);
    }
    if (delayOn) {
        if (dCount < dBlock) {
            delay.setDelay(dCur);
            dCount++;
            dCur = dInc + dCur;
        }
        x = delay.process(x);
    }
    if (revOn) {
        mainOut = rev.process(x);     // (L + R) / 2
        alt = rev.L;                  // FUN_0041fef0
        return mainOut;
    }
    alt = x;
    mainOut = x;
    return x;
}

} // namespace probe

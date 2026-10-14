// PROBE 1.5 engine port - voices and the polyphonic synthesizer
#include "synth.h"
#include <cstring>
#include <cmath>
#include <algorithm>

namespace probe {

namespace {
constexpr double k12   = 0.08333333333333333;     // DAT_00464820 (1/12)
constexpr double k1200 = 0.0008333333333333334;   // DAT_00464858 (1/1200)
constexpr double k999  = 0.001001001001001001;    // DAT_004647c8 (1/999)
constexpr double k150  = 0.006666666666666667;    // DAT_00464840 (1/150)
constexpr double k127  = 0.007874015748031496;    // DAT_00464828 (1/127)

// FUN_0041dda0: additive LFO, 20 integer harmonics of the current slot (no Nyquist guard)
double additiveLfo(const Tables* T, const int32_t* blk, int idx)
{
    const int base = blk[MWA::CURSLOT] != 0 ? MWA::SLOT2_D : MWA::SLOT1_D;
    int32_t amps[20];
    for (int k = 0; k < 20; k++) {
        double h; memcpy(&h, &blk[base + 2 * k], 8);
        amps[k] = ftol(h * 4096.0);
    }
    const int32_t* row = T->addSin[idx];
    uint32_t sum = 0;   // 32-bit wrap-around like the original integer sum
    for (int k = 19; k >= 0; k--) sum += (uint32_t)row[k] * (uint32_t)amps[k];
    double lvl; memcpy(&lvl, &blk[MWA::LEVEL_D], 8);
    return (double)(int32_t)sum * 3.725290298461914e-09 * lvl;
}

inline bool finite(double x) { return std::isfinite(x); }

// note values as fractions of a whole note: straight, dotted (3/8 = dotted 1/4) and triplet (1/6 = 1/4
// triplet) values from 1/1 to 1/32; tempo = 120 / quarters
const ArpDivision kArpDiv[kArpDivCount] = {
    {1, 1, 4.0, 30},          {3, 4, 3.0, 40},          {1, 2, 2.0, 60},          {3, 8, 1.5, 80},
    {1, 3, 4.0 / 3.0, 90},    {1, 4, 1.0, 120},         {3, 16, 0.75, 160},       {1, 6, 2.0 / 3.0, 180},
    {1, 8, 0.5, 240},         {3, 32, 0.375, 320},      {1, 12, 1.0 / 3.0, 360},  {1, 16, 0.25, 480},
    {1, 24, 1.0 / 6.0, 720},  {1, 32, 0.125, 960},
};
} // namespace

const ArpDivision& arpDivision(int i) { return kArpDiv[std::max(0, std::min(kArpDivCount - 1, i))]; }

int arpDivisionIndex(int tempo)
{
    // nearest on a logarithmic scale (the ratio of two tempi), ties to the slower value
    const double t = std::log((double)std::max(1, tempo));
    int best = 0;
    double bestD = 1e9;
    for (int i = 0; i < kArpDivCount; i++) {
        const double d = std::fabs(t - std::log((double)kArpDiv[i].tempo));
        if (d < bestD - 1e-12) { bestD = d; best = i; }
    }
    return best;
}

// ===========================================================================
// Voice
// ===========================================================================
void Voice::init(const Tables* T, int idx, int maxBlock, uint32_t now)
{
    // FUN_00401c00 (voice constructor)
    index = idx; master = (idx == 0);
    pitch = 0; bend = 0; target = 0; portaStep = 0;
    velocity = 1.0; aftertouch = 0; modwheel = 0; volume = 1.0;
    bendRange = 2; portaCC = 0; noteOffTime = 0; note = 28;
    lfo1T0 = lfo2T0 = now;
    vcaGain = 0; vcaReset = 0; noteOnFlag = 0;
    ctlLeft = 0; ctlGp = -1; gateEvent = false; vcaStep = 0; vcaTarget = 0; vcaLeft = 0;
    for (auto& o : osc) o.init(T);
    for (auto& f : vcf) f.init(T);
    for (auto& f : vcfR) f.init(T);
    for (auto& e : env) { e = Env(); }
    out.assign((size_t)maxBlock * 2, 0.0);
    outR.assign((size_t)maxBlock * 2, 0.0);
    tmp.assign((size_t)maxBlock, 0.0);
    ring.assign((size_t)maxBlock, 0.0);
    sync.assign((size_t)maxBlock + 1, -1.0);
    lfo1 = lfo2 = adsr1 = adsr2 = 0;
    for (double& m : mod) m = 0;
    bendOct = 0; ringFlag = 0; written[0] = written[1] = 0;
    sh1Cur = sh1Prev = 1; sh1Val = 0; sh2Cur = sh2Prev = 1; sh2Val = 0;
    noiseIdx = 0;
    for (double& r : ringAmt) r = 0;
    panMod[0] = panMod[1] = panMod[2] = 0.0;
    for (auto& g : panG) { g[0] = 1.0; g[1] = 1.0; }
    stereoLast = false;
}

void Voice::trigger(Synth& s, Patch& p, uint32_t now)
{
    (void)s;
    // FUN_00402510
    if (p[F::LFO1_SYNC] == 1) lfo1T0 = now;
    if (p[F::LFO2_SYNC] == 1) lfo2T0 = now;
    const double old = target;
    target = pitch;
    aftertouch = 0.0;
    noteOnFlag = 1;
    const int t = p[F::PORTA] + portaCC;
    if (t > 0) {
        const double dir = (old < pitch) ? 1.0 : -1.0;
        portaStep = (22.0 - (double)t * 0.2) * dir * 0.01;
        pitch = old;
    }
    auto stage = [&](int f) { return ftol(taper((double)p[f] * k999) * 999.0); };
    env[0].set(stage(F::ADSR1_A), stage(F::ADSR1_D), stage(F::ADSR1_S), stage(F::ADSR1_R));
    env[0].on(now);
    env[1].set(stage(F::ADSR2_A), stage(F::ADSR2_D), stage(F::ADSR2_S), stage(F::ADSR2_R));
    env[1].on(now);
}

void Voice::noteOn(Synth& s, Patch& p, int n, uint32_t now)
{
    // FUN_00402380 (the arpeggiator branches live in Synth::arpKeyOn)
    pitch = (double)n * k12;
    note = n;
    if (p[F::ARP_REC] == 1) {              // MEM: record (first note absolute, then intervals)
        int c = p[F::ARP_COUNT];
        if (c < 0) c = 0;
        if (c > 99) c = 99;
        if (c == 0) p.setD(F::ARP_NOTES_D, pitch);
        else p.setD(F::ARP_NOTES_D + 2 * c, pitch - p.getD(F::ARP_NOTES_D));
        c++;
        if (c > 99) c = 99;
        p[F::ARP_COUNT] = c;
    }
    trigger(s, p, now);
}

void Voice::release(const Patch& p, uint32_t now)
{
    // FUN_00402990 (the arpeggio's own voice is never released through here)
    if (p[F::HOLD] == 0) {
        env[0].off(now);
        env[1].off(now);
        gateEvent = true;
    }
}

void Voice::process(Synth& s, Patch& p, int n, uint32_t now, bool stereo)
{
    // FUN_00402a30 - one control block
    const Tables* T = s.T.get();
    const int gt = s.gtune;
    if (noteOnFlag) { vcaReset = 1; noteOnFlag = 0; }
    // control point of this block: at its start after a note on / off, else where the grid falls
    if (vcaReset != 0 || gateEvent) ctlGp = 0;
    else ctlGp = ctlLeft < n ? ctlLeft : -1;
    gateEvent = false;
    written[0] = written[1] = 0;
    for (double& m : mod) m = 0.0;
    if (stereo && !stereoLast) {       // panning switched on: the right filters continue from the left ones
        vcfR[0] = vcf[0];
        vcfR[1] = vcf[1];
    }
    stereoLast = stereo;

    // ---- LFOs and envelopes
    lfo1 = s.lfoEval(0, now, *this, p, master ? &s.lfo1Led : nullptr);
    lfo2 = s.lfoEval(1, now, *this, p, master ? &s.lfo2Led : nullptr);
    adsr1 = taper(env[0].eval(now)) * 5.0;
    adsr2 = taper(env[1].eval(now)) * 5.0;

    // ---- modulation links
    for (double& r : ringAmt) r = 0.0;
    ringFlag = 0;
    panMod[0] = panMod[1] = panMod[2] = 0.0;
    bendOct = (double)bendRange * bend * k12;
    for (int l = 0; l < 4; l++) {
        auto L = [&](int f) { return p.link(l, f) == 1; };
        const int amt = p.link(l, LNK::AMOUNT);
        double v = 0.0;
        if (L(LNK::S_LFO1))  v = taperSigned((double)amt * 0.01) * lfo1;
        if (L(LNK::S_LFO2))  v = taperSigned((double)amt * 0.01) * lfo2;
        if (L(LNK::S_ADSR1)) v = taperSigned((double)amt * 0.01) * adsr1;
        if (L(LNK::S_ADSR2)) v = taperSigned((double)amt * 0.01) * adsr2;
        if (L(LNK::M_CTL1))  v = (v == 0.0) ? modwheel * 5.0 * (double)amt * 0.01 : modwheel * v;
        if (L(LNK::M_VELO))  v = velocity * v;
        if (L(LNK::M_AFTO))  v = (v == 0.0) ? aftertouch * 5.0 * (double)amt * 0.01 : aftertouch * v;
        for (int d = 0; d < 6; d++)
            if (L(LNK::D_VCO1 + d)) mod[d] = v + mod[d];
        // plugin-era PAN destinations: a full-scale LFO at amount 100 sweeps a VCO from left to right;
        // the master PAN moves all three, PAN 1 / 2 / 3 one VCO each
        if (stereo) {
            const double pm = v * 0.4;
            if (p[F::LINK_PAN + l] == 1) { panMod[0] += pm; panMod[1] += pm; panMod[2] += pm; }
            for (int k = 0; k < 3; k++)
                if (p[F::LINK_VPAN + l * 3 + k] == 1) panMod[k] += pm;
        }
        if (L(LNK::S_VCO3)) {           // VCO3 as ring-modulation source
            const double r = (double)amt * 0.01;
            if (L(LNK::D_VCO1)) { ringAmt[0] = r + ringAmt[0]; ringFlag = 1; }
            if (L(LNK::D_VCO2)) { ringAmt[1] = r + ringAmt[1]; ringFlag = 1; }
            if (L(LNK::D_VCF1)) { ringAmt[2] = r + ringAmt[2]; ringFlag = 1; }
            if (L(LNK::D_VCF2)) { ringAmt[3] = r + ringAmt[3]; ringFlag = 1; }
            if (L(LNK::D_VCA))  { ringAmt[4] = r + ringAmt[4]; ringFlag = 1; }
        }
    }

    // ---- arpeggiator LED (its rand() draw happens here in the original, between the voices' LFOs)
    if (master) s.setLed(s.arpLed, s.arpLedWant);

    // ---- VCO3 pre-render into the ring-modulation buffer
    if (ringFlag) {
        const int w3 = p[F::VCO3_WAVE];
        if (w3 < 5 && w3 >= 0) {
            double pr = (double)p[F::VCO3_TUNE] * k12 + (double)p[F::VCO3_FINE] * k1200;
            pr = pr + (double)p[F::VCO3_RANGE];
            pr = pr + mod[2] * 0.2;
            pr = pr + pitch;
            pr = pr + bendOct;
            osc[2].setWave(w3);
            int tmpFlag = 0;
            osc[2].render(ring.data(), n, pr, 1.9, &tmpFlag, 0, nullptr, gt);
        }
        // waves 5/6 (pulse, audio in) leave the previous buffer contents (original behaviour)
    }

    auto busL = [&](int route) { return out.data() + (route == 1 ? n : 0); };
    auto busR = [&](int route) { return outR.data() + (route == 1 ? n : 0); };
    auto flagOf = [&](int route) { return &written[route == 1 ? 1 : 0]; };

    // One source into its routing bus. Mono: rendered in place (the original). Stereo: rendered on its
    // own (in the same accumulate state, which the pulse wave depends on), then panned into both buses
    // with the gains ramped across the block; a centred source gives exactly the mono samples.
    auto emit = [&](int route, int vco, auto&& render) {
        double* bl = busL(route);
        int* flag = flagOf(route);
        if (!stereo) { render(bl, flag); return; }
        double* br = busR(route);
        const bool acc = *flag != 0;
        int tf = acc ? 1 : 0;
        if (acc) std::fill(tmp.begin(), tmp.begin() + n, 0.0);
        render(tmp.data(), &tf);
        if (!tf) return;
        double gl1 = 1.0, gr1 = 1.0, gl0 = 1.0, gr0 = 1.0;
        if (vco >= 0) {
            double pp = (double)p[F::VCO1_PAN + vco] * 0.01 + panMod[vco];
            if (pp < -1.0) pp = -1.0; else if (pp > 1.0) pp = 1.0;
            gl1 = pp > 0.0 ? 1.0 - pp : 1.0;
            gr1 = pp < 0.0 ? 1.0 + pp : 1.0;
            gl0 = panG[vco][0]; gr0 = panG[vco][1];
            panG[vco][0] = gl1; panG[vco][1] = gr1;
        }
        const double dl = (gl1 - gl0) / (double)n, dr = (gr1 - gr0) / (double)n;
        if (!acc) {
            for (int i = 0; i < n; i++) {
                const double x = tmp[i];
                bl[i] = x * (gl0 + dl * (double)i);
                br[i] = x * (gr0 + dr * (double)i);
            }
            *flag = 1;
        } else {
            for (int i = 0; i < n; i++) {
                const double x = tmp[i];
                bl[i] = bl[i] + x * (gl0 + dl * (double)i);
                br[i] = br[i] + x * (gr0 + dr * (double)i);
            }
        }
    };

    // ---- VCO1 / VCO2
    for (int o = 0; o < 2; o++) {
        const int b = o ? F::VCO2_ROUTE : F::VCO1_ROUTE;
        const int level = p[b + 5];
        if (level < 1) continue;
        const int w = p[b + 1];
        const double mt = (w != 5) ? mod[o] * 0.2 : 0.0;
        double pr = (double)p[b + 3] * k12 + (double)p[b + 4] * k1200;
        pr = pr + (double)p[b + 2];
        pr = pr + mt;
        pr = pr + pitch;
        pr = pr + bendOct;
        const int route = p[b];
        const double ra = ringAmt[o];
        switch (w) {
        case 0: case 1: case 2: case 3: case 4:
            osc[o].setWave(w);
            emit(route, o, [&](double* buf, int* flag) {
                if (ra == 0.0) {
                    if (o == 0) osc[0].render(buf, n, pr, taper((double)level * k999), flag, p[F::SYNC], sync.data(), gt);
                    else        osc[1].render(buf, n, pr, taper((double)level * k999), flag, 0, nullptr, gt);
                } else {
                    // (sic) the original uses VCO1's level for a ring-modulated VCO2
                    const double lv = taper((double)p[F::VCO1_LEVEL] * k999);
                    osc[o].renderRing(buf, n, pr, lv, ra, ring.data(), flag, gt);
                }
            });
            break;
        case 5:
            emit(route, o, [&](double* buf, int* flag) {
                osc[o].renderPWM(buf, n, pr, taper((double)level * k999), mod[o], flag, gt);
            });
            break;
        case 6: {
            const int blk = o ? F::MWA_VCO2 : F::MWA_VCO1;
            double morph;
            switch (p[blk + MWA::MODSRC]) {
            case 0: morph = -1.0; break;
            case 1: morph = lfo1 + 2.5; break;
            case 2: morph = lfo2 + 2.5; break;
            case 3: morph = adsr1; break;
            case 4: morph = adsr2; break;
            default: morph = -2.0; break;   // not rendered (no case in the original)
            }
            if (morph == -2.0) break;
            emit(route, o, [&](double* buf, int* flag) {
                osc[o].renderAdd(buf, n, pr, taper((double)level * k999), &p.v[blk], morph,
                                 ra, ra != 0.0 ? ring.data() : nullptr, flag, gt);
            });
            break;
        }
        default:
            break;   // 7: audio input (not available in the plugin)
        }
    }

    // ---- VCO3
    {
        const int level = p[F::VCO3_LEVEL];
        if (level >= 1) {
            const int route = p[F::VCO3_ROUTE];
            const int w = p[F::VCO3_WAVE];
            if (w >= 0 && w < 5) {
                double pr = (double)p[F::VCO3_TUNE] * k12 + (double)p[F::VCO3_FINE] * k1200;
                pr = pr + (double)p[F::VCO3_RANGE];
                pr = pr + mod[2] * 0.2;
                pr = pr + pitch;
                pr = pr + bendOct;
                osc[2].setWave(w);
                emit(route, 2, [&](double* buf, int* flag) {
                    osc[2].render(buf, n, pr, taper((double)level * k999), flag, p[F::SYNC] != 0 ? 2 : 0, sync.data(), gt);
                });
            } else if (w == 5) {
                double pr = (double)p[F::VCO3_TUNE] * k12 + (double)p[F::VCO3_FINE] * k1200;
                pr = pr + (double)p[F::VCO3_RANGE];
                pr = pr + pitch;
                pr = pr + bendOct;
                emit(route, 2, [&](double* buf, int* flag) {
                    osc[2].renderPWM(buf, n, pr, taper((double)level * k999), mod[2], flag, gt);
                });
            }
        }
    }

    // ---- noise (centred)
    {
        const int nt = p[F::NOISE_TYPE];
        if (nt > 0 && nt <= 3) {
            const int route = p[F::NOISE_ROUTE];
            const double* tab = T->noise[nt - 1].data();
            const int len = (int)T->noise[nt - 1].size();
            const double lvl = (double)p[F::NOISE_LEVEL] * 0.001;
            emit(route, -1, [&](double* buf, int* flag) {
                if (*flag == 0) {
                    for (int i = 0; i < n; i++) {
                        buf[i] = lvl * tab[noiseIdx];
                        if (++noiseIdx >= len) noiseIdx = 0;
                    }
                    *flag = 1;
                } else {
                    for (int i = 0; i < n; i++) {
                        buf[i] = lvl * tab[noiseIdx] + buf[i];
                        if (++noiseIdx >= len) noiseIdx = 0;
                    }
                }
            });
        }
    }

    // ---- filters
    for (int f = 0; f < 2; f++) {
        const int b = f ? F::VCF2_ROUTE : F::VCF1_ROUTE;
        const int type = p[b + 1];
        const int route = p[b];
        if (type <= 0 || type > 2 || !*flagOf(route)) continue;
        const int iMode  = f ? F::VCF2_MODE : F::VCF1_MODE;
        const int iSlope = f ? F::VCF2_SLOPE : F::VCF1_SLOPE;
        const int iReso  = f ? F::VCF2_RESO : F::VCF1_RESO;
        const int iTrack = f ? F::VCF2_TRACK : F::VCF1_TRACK;
        const int iCut   = f ? F::VCF2_CUTOFF : F::VCF1_CUTOFF;
        const double m = mod[3 + f];
        const int mode = p[iMode];
        const double rm = (mode > 0) ? m * 0.5 : 0.0;
        const double cm = (mode != 1) ? m + m : 0.0;
        const double tgt = (double)p[iCut] * k150 + (pitch + bendOct) * (double)p[iTrack] * 0.01 + cm;
        for (int side = 0; side < (stereo ? 2 : 1); side++) {
            Filter& flt = side ? vcfR[f] : vcf[f];
            double* bb = side ? busR(route) : busL(route);
            flt.setup(p[iSlope] + 1, type - 1, (double)p[iReso] * 0.0125 + rm);
            flt.process(bb, n, tgt, s.refLen, ctlGp);
            if (!finite(flt.y[flt.order > 0 && flt.order <= 4 ? flt.order : 0])) {
                flt.reset();      // guard: never let a blown-up filter latch NaN/inf
                for (int i = 0; i < n; i++) bb[i] = 0.0;
            }
        }
    }

    // ---- sum the two buses into bus A
    for (int side = 0; side < (stereo ? 2 : 1); side++) {
        std::vector<double>& o = side ? outR : out;
        if (!written[0]) {
            if (!written[1]) {
                std::fill(o.begin(), o.begin() + n, 0.0);
            } else {
                std::copy(o.begin() + n, o.begin() + 2 * n, o.begin());
            }
        } else if (written[1]) {
            for (int i = 0; i < n; i++) o[i] = o[n + i] + o[i];
        }
    }

    // ---- portamento (one step per control block, scaled for short blocks)
    if (p[F::PORTA] + portaCC > 0) {
        const double step = (n == s.refLen) ? portaStep : portaStep * (double)n / (double)s.refLen;
        const double np = step + pitch;
        // The original compares against target+bend and lands on target+raw bend when gliding down,
        // which doubles / skews pitch-bend whenever portamento is on.  Bend is applied at the VCOs.
        const double tgt = target;
        if (portaStep >= 0.0) pitch = (np < tgt) ? np : tgt;
        else pitch = (np <= tgt) ? tgt : np;
    }

    // ---- scheduled note-off
    if (noteOffTime != 0 && noteOffTime < now) {
        noteOffTime = 0;
        forceOff(now);
    }
}

void Voice::vca(const Patch& p, int n, bool stereo, int ref)
{
    // FUN_00402260: the gain ramps from its value to the block's target across the block (the first
    // quarter for a rise above 0.25 and after a note on) and ends exactly on the target. The ramp runs
    // on the voice's control grid (see ctlLeft), which on 512-sample blocks is this computation exactly.
    double lv = taper((double)p[F::LEVEL] * 0.01);
    lv = (double)(p[F::MUTE] == 0) * lv;
    const double tgt = mod[5] * 0.2 * volume * (lv + lv);
    const double ra = ringAmt[4];
    const bool useRing = ra != 0.0;
    double g = vcaGain;
    const int gp = ctlGp;
    auto startRamp = [&]() {
        if (vcaLeft == 0) g = vcaTarget;              // the previous ramp ended on its target exactly
        const double diff = tgt - g;
        int ramp = ref;
        if (diff > 0.25 || vcaReset != 0) ramp = (ref + ((ref >> 31) & 3)) >> 2;
        vcaReset = 0;
        vcaStep = diff / (double)ramp;
        vcaLeft = ramp;
        vcaTarget = tgt;
    };
    if (!stereo) {
        for (int i = 0; i < n; i++) {
            if (i == gp) startRamp();
            double x = g * out[i];
            if (useRing) x = ((1.0 - ra) + ra * ring[i]) * x;
            out[i] = x;
            if (vcaLeft > 0) { g = vcaStep + g; vcaLeft--; }
        }
    } else {
        for (int i = 0; i < n; i++) {
            if (i == gp) startRamp();
            double x = g * out[i], y = g * outR[i];
            if (useRing) { const double r = (1.0 - ra) + ra * ring[i]; x = r * x; y = r * y; }
            out[i] = x;
            outR[i] = y;
            if (vcaLeft > 0) { g = vcaStep + g; vcaLeft--; }
        }
    }
    vcaGain = g;
    ctlLeft = gp >= 0 ? ref - (n - gp) : ctlLeft - n;
}

// ===========================================================================
// FxChain
// ===========================================================================
void FxChain::init(const Tables* T, uint32_t now)
{
    fx.init(T, now);
    fxR.init(T, now);
    panCache = 0;
    panA = panB = taperInv(0.5);
    glideTime = -1; glideClass = -1;
    stereoLast = false;
}

void FxChain::setup(const Patch& p, uint32_t now, int n, int refLen, bool glide, bool stereo)
{
    // pan law of the sound, ramped over the block when it changes (FUN_00404ba0)
    const int pan = p[F::PAN];
    dA = dB = 0.0;
    ramp = false;
    if (panCache == pan) {
        A = panA; B = panB;
    } else {
        const double An = taperInv(1.0 - ((double)pan + 100.0) * 0.005);
        const double Bn = taperInv(((double)pan + 100.0) * 0.005);
        A = taperInv(1.0 - ((double)panCache + 100.0) * 0.005);
        B = taperInv(((double)panCache + 100.0) * 0.005);
        dB = (Bn - B) / (double)n;
        dA = (An - A) / (double)n;
        ramp = true;
        panCache = pan; panA = An; panB = Bn;
    }
    if (stereo && !stereoLast) fxR = fx;    // the right channel continues the mono effect state
    stereoLast = stereo;
    int dlyTime = p[F::DLY_TIME];
    if (glide) {
        const int cls = p[F::DLY_TYPE] > 2 ? 1 : 0;          // 0.1 ms units for types 3 and 4
        if (glideTime < 0 || cls != glideClass || p[F::DLY_TYPE] == 0) {
            glideTime = dlyTime;
        } else {
            const int unit = cls ? 40 : 4;
            const int step = n >= refLen ? unit : std::max(1, (int)(((long long)unit * n) / refLen));
            if (dlyTime > glideTime + step) glideTime += step;
            else if (dlyTime < glideTime - step) glideTime -= step;
            else glideTime = dlyTime;
        }
        glideClass = cls;
        dlyTime = glideTime;
    }
    for (int side = 0; side < (stereo ? 2 : 1); side++) {
        Fx& f = side ? fxR : fx;
        f.setDistortion(p[F::DIST_TYPE], p[F::DIST_POS], p[F::DIST_NEG]);
        f.setDelay(p[F::DLY_TYPE], p[F::DLY_LEVEL], dlyTime, p[F::DLY_MODLEV], p[F::DLY_MODFREQ], now, n, refLen);
        f.setReverb(p[F::REV_ON], p[F::REV_LEVEL], p[F::REV_TIME]);
    }
}

double FxChain::process(const double* inL, const double* inR, int n, float* outL, float* outR, bool add, bool clip)
{
    double pk = 0.0;
    for (int i = 0; i < n; i++) {
        double m, a;
        if (inR == nullptr) {
            m = fx.process(inL[i]);
            a = fx.alt;
        } else {
            fx.process(inL[i]);
            a = fx.alt;                          // left = the reverb's first comb (alt) of the left chain
            m = fxR.process(inR[i]);             // right = the main output of the right chain
        }
        const double mono = std::fabs((a + m) * 0.5);
        if (mono > pk) pk = mono;
        if (clip) {
            if (!(m <= 0.99)) m = 0.99; else if (m < -0.99) m = -0.99;
            if (!(a <= 0.99)) a = 0.99; else if (a < -0.99) a = -0.99;
        } else {
            if (!finite(m)) m = 0.0;
            if (!finite(a)) a = 0.0;
        }
        if (add) {
            outL[i] += (float)(A * a);
            outR[i] += (float)(B * m);
        } else {
            outL[i] = (float)(A * a);
            outR[i] = (float)(B * m);
        }
        if (ramp) { A = dA + A; B = dB + B; }
    }
    return pk;
}

// ===========================================================================
// Synth
// ===========================================================================
Synth::Synth(int sampleRate)
{
    evq.resize(kEvCap);
    for (int t = 0; t < seq::kTracks; t++) seqTrackPanSent[t] = INT32_MIN;
    setSampleRate(sampleRate);
}

void Synth::setSampleRate(int rate)
{
    if (rate < 8000) rate = 8000;
    fs = rate;
    T = Tables::get(fs);
    refLen = (int)std::lround((double)fs * 512.0 / 44100.0);
    if (refLen < 16) refLen = 16;
    fifoL.assign(refLen, 0.0f);
    fifoR.assign(refLen, 0.0f);
    mixL.assign((size_t)refLen, 0.0);
    mixR.assign((size_t)refLen, 0.0);
    // DC blocker: one-pole high-pass at 5 Hz
    dcR = 1.0 - (2.0 * 3.141592653589793 * 5.0) / (double)fs;
    reset();
}

void Synth::reset()
{
    hostPos = 0; intPos = 0;
    msNow = msBase;
    for (int i = 0; i < kMaxVoices; i++) voices[i].init(T.get(), i, refLen, msNow);
    for (auto& sl : slots) sl = VoiceSlot();
    slotClock = 0;
    mainFx.init(T.get(), msNow);
    for (int k = 1; k < seq::kTabs; k++) {
        tabs[k].v.init(T.get(), 1, refLen, msNow);
        tabs[k].v.master = false;
        tabs[k].fx.init(T.get(), msNow);
    }
    for (auto& sp : samples) { sp.cur = nullptr; sp.tail = nullptr; sp.tailLeft = 0; }
    sustain = false;
    rpnMsb = rpnLsb = nrpnMsb = nrpnLsb = 127;
    evHead = evCount = 0;
    fbHead = fbCount = 0;
    anchorHead = anchorCount = 0;
    std::fill(fifoL.begin(), fifoL.end(), 0.0f);
    std::fill(fifoR.begin(), fifoR.end(), 0.0f);
    fifoPos = 0;
    fifoLen = lookahead ? refLen : 0;
    snd[F::ARP_PLAYING] = 0;
    snd[F::ARP_STEP] = -1;
    arpOn = arpPending = false; arpKeyCount = 0; arpCounter = -1; arpGrid = INT64_MIN; arpT0 = 0; arpFreeK = 0;
    peak = 0;
    audioRand = MsvcRand();
    lfo1Led = lfo2Led = arpLed = false;   // the audio thread switches its LEDs off when it stops
    ccVolume = 1.0;
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0;
    // the sequencer keeps its song, sounds and PLAY state; it restarts from the transport
    seqRunning = false; seqPreview = false; seqLastG = INT64_MIN; seqArmFrame = 0;
    seqStat.running = false; seqStat.step = -1;
    for (int t = 0; t < seq::kTracks; t++) seqTrackPanSent[t] = INT32_MIN;
}

void Synth::silence()
{
    for (int i = 0; i < kMaxVoices; i++) voices[i].init(T.get(), i, refLen, msNow);   // same sizes: no allocation
    for (auto& sl : slots) sl = VoiceSlot();
    slotClock = 0;
    mainFx.init(T.get(), msNow);          // buffers keep their reserved capacity
    sustain = false;
    rpnMsb = rpnLsb = nrpnMsb = nrpnLsb = 127;
    snd[F::ARP_PLAYING] = 0;
    snd[F::ARP_STEP] = -1;
    arpOn = arpPending = false; arpKeyCount = 0; arpCounter = -1;
    lfo1Led = lfo2Led = arpLed = false;
    ccVolume = 1.0;
}

void Synth::setLookahead(bool on)
{
    if (lookahead == on) return;
    lookahead = on;
    reset();
}

void Synth::setPolyphony(int n)
{
    userPoly = std::max(1, std::min(kMaxVoices, n));
    applyVoiceCount();
}

void Synth::setPolyMode(bool on)
{
    if (polyMode == on) return;
    polyMode = on;
    applyVoiceCount();
}

void Synth::applyVoiceCount()
{
    const int n = polyMode ? kMaxVoices : userPoly;
    if (n == numVoices) return;
    if (n > numVoices) {
        for (int i = numVoices; i < n; i++) {
            voices[i].init(T.get(), i, refLen, msNow);
            slots[i] = VoiceSlot();
        }
    } else {
        for (int i = n; i < numVoices; i++) slots[i] = VoiceSlot();
    }
    numVoices = n;
}

void Synth::loadPatch(const Patch& p)
{
    // FUN_0042b220: stop the arpeggiator, then replace the sound (held notes keep playing)
    const bool wasPlaying = arpOn;
    const bool wasHold = snd[F::HOLD] != 0;
    // sound fields only: the name (std::string) is not used here, and copying it could allocate
    // on the audio thread
    memcpy(snd.v, p.v, sizeof(snd.v));
    snd[F::ARP_STEP] = -1;
    snd[F::ARP_PLAYING] = 0;
    mainFx.glideTime = -1;                // a new sound sets its delay time directly
    if (wasPlaying) {
        arpOn = arpPending = false;
        arpKeyCount = 0;
        voices[0].forceOff(msNow);
        slots[0] = VoiceSlot();
    }
    // keys held only by HOLD are released when the new sound has HOLD off (as switching HOLD off does)
    if (wasPlaying || (wasHold && snd[F::HOLD] == 0)) releaseUnheld();
}

void Synth::pushFieldChange(int field, int value)
{
    if (fbCount >= kFbCap) { fbHead = (fbHead + 1) % kFbCap; fbCount--; }
    const int i = (fbHead + fbCount) % kFbCap;
    fbField[i] = field; fbValue[i] = value; fbCount++;
}

bool Synth::popFieldChange(int& field, int& value)
{
    if (fbCount == 0) return false;
    field = fbField[fbHead]; value = fbValue[fbHead];
    fbHead = (fbHead + 1) % kFbCap; fbCount--;
    return true;
}

void Synth::heldNotes(uint32_t bits[4]) const
{
    bits[0] = bits[1] = bits[2] = bits[3] = 0;
    for (int k = 0; k < numVoices; k++) {
        const int n = slots[k].note;
        if (slots[k].keyDown && n >= 0 && n < 128) bits[n >> 5] |= 1u << (n & 31);
    }
    for (int k = 0; k < arpKeyCount; k++) {
        const int n = arpKeys[k];
        if (arpDown[k] && n >= 0 && n < 128) bits[n >> 5] |= 1u << (n & 31);
    }
}

void Synth::stopArp()
{
    // START switched off (or MEM switched on): the arpeggio ends, its note is released
    snd[F::ARP_PLAYING] = 0;
    if (arpOn) {
        voices[0].forceOff(msNow);
        slots[0] = VoiceSlot();
    }
    arpOn = arpPending = false;
    arpKeyCount = 0;
    releaseUnheld();
}

void Synth::releaseUnheld()
{
    if (sustain || snd[F::HOLD] != 0) return;
    for (int k = 0; k < numVoices; k++) {
        if (k == 0 && arpOn) continue;          // the arpeggio's voice ends with the arpeggio
        if (slots[k].seqTrack >= 0) continue;   // sequencer notes end by their duration
        if (!slots[k].keyDown) {
            voices[k].release(snd, msNow);
            slots[k].time = 0;
            slots[k].relTime = ++relClock;
        }
    }
}

void Synth::setField(int f, int v)
{
    if (f < 0 || f >= F::NUM) return;
    switch (f) {
    case F::ARP_PLAY: {          // START button (command 0x7dd)
        if (snd[f] == v) return;
        snd[f] = v;
        if (snd[F::ARP_REC] == 1) { snd[F::ARP_REC] = 0; pushFieldChange(F::ARP_REC, 0); }
        // (the original switched START off again when nothing was recorded; without a recorded
        // pattern the plugin arpeggiates the held keys instead)
        if (v != 1) stopArp();
        return;
    }
    case F::ARP_REC: {           // MEM button (command 0x7dc)
        if (snd[f] == v) return;
        snd[f] = v;
        if (snd[F::ARP_PLAY] == 1) {
            snd[F::ARP_PLAY] = 0;
            pushFieldChange(F::ARP_PLAY, 0);
            stopArp();
        }
        if (v == 1) snd[F::ARP_COUNT] = 0;
        return;
    }
    case F::HOLD: {
        const bool wasOn = snd[f] != 0;
        snd[f] = v;
        if (wasOn && v == 0) { releaseUnheld(); arpLatchRelease(); }
        return;
    }
    default:
        snd[f] = v;
        return;
    }
}

double Synth::lfoEval(int which, uint32_t now, Voice& v, const Patch& p, bool* led)
{
    // LFO section of FUN_00402a30
    const int base = which ? F::LFO2_WAVE : F::LFO1_WAVE;
    const int wave = p[base];
    const int freq = std::max(1, p[base + 1]);
    const int delay = p[base + 2];
    const uint32_t t0 = which ? v.lfo2T0 : v.lfo1T0;
    double val = which ? v.lfo2 : v.lfo1;       // undefined waves keep the previous value
    const int el = (int)(now - t0);
    const double period = 60000.0 / (double)freq;
    const int nn = ftol((double)el / period);
    const double frac = (double)el - (double)nn * period;
    switch (wave) {
    case 0: case 1: case 2: case 3: case 4: {
        int idx = ftol(frac * 4096.0 / period);
        idx = std::max(0, std::min(kLfoLen - 1, idx));
        if (led) setLed(*led, idx > 0x800);
        val = T->lfo[wave][idx] * 2.5;
        break;
    }
    case 5: {
        int idx = ftol(frac * 2048.0 / period);
        idx = std::max(0, std::min(kWaveLen - 1, idx));
        if (led) setLed(*led, idx > 0x400);
        val = additiveLfo(T.get(), &p.v[which ? F::MWA_LFO2 : F::MWA_LFO1], idx) * 2.5;
        break;
    }
    case 6: {
        const int idx = ftol(frac * 2048.0 / period);
        int& cur = which ? v.sh2Cur : v.sh1Cur;
        int& prev = which ? v.sh2Prev : v.sh1Prev;
        double& sv = which ? v.sh2Val : v.sh1Val;
        cur = idx > 0x400;
        if (cur != prev) { sv = audioRand.uniform() * 2.5; prev = cur; }
        val = sv;
        break;
    }
    case 7:
        val = 0.8 * 5.0;    // audio-input level (DAT_004760f8 keeps its initial 0.8 without an input)
        break;
    default:
        break;
    }
    if (delay > 0) {
        const int d = ftol((double)delay * 0.03 * 1000.0);
        int e = el;
        if (d < e) e = d;
        if (d > 0) val = (1.0 - (double)(d - e) / (double)d) * val;
    }
    return val;
}

// ---------------------------------------------------------------------------
// transport
void Synth::setTransport(const Transport& t)
{
    // one anchor per render call; a repeated call for the same frame replaces the last one
    if (anchorCount > 0) {
        Anchor& last = anchors[(anchorHead + anchorCount - 1) % kAnchors];
        if (last.frame == hostPos) { last.t = t; return; }
    }
    if (anchorCount == kAnchors) { anchorHead = (anchorHead + 1) % kAnchors; anchorCount--; }
    Anchor& a = anchors[(anchorHead + anchorCount) % kAnchors];
    a.frame = hostPos;
    a.t = t;
    anchorCount++;
}

Synth::TransportAt Synth::transportAt(uint64_t frame) const
{
    TransportAt r;
    if (anchorCount == 0) return r;
    const Anchor* a = &anchors[anchorHead];            // oldest, used when the frame precedes them all
    for (int k = anchorCount - 1; k >= 0; k--) {
        const Anchor& c = anchors[(anchorHead + k) % kAnchors];
        if (c.frame <= frame) { a = &c; break; }
    }
    r.valid = a->t.valid;
    r.playing = a->t.valid && a->t.playing;
    r.bpm = (a->t.bpm > 1.0 && a->t.bpm < 1000.0) ? a->t.bpm : 120.0;
    r.ppq = a->t.ppq;
    if (r.playing) r.ppq += ((double)(int64_t)(frame - a->frame)) * r.bpm / (60.0 * (double)fs);
    return r;
}

uint64_t Synth::transportBreak(uint64_t frame) const
{
    // In lookahead mode the host's transport is known up to one control block ahead. A block must not
    // run across a start, stop, locate or tempo change, or the clocked parts (sequencer, arpeggiator)
    // would follow it up to a block late; plain continuation of the timeline is no break.
    if (anchorCount < 2) return UINT64_MAX;
    int k = anchorCount - 1;
    while (k > 0 && anchors[(anchorHead + k) % kAnchors].frame > frame) k--;
    const Anchor& a = anchors[(anchorHead + k) % kAnchors];
    if (a.frame > frame) return UINT64_MAX;
    const bool aPlay = a.t.valid && a.t.playing;
    for (int j = k + 1; j < anchorCount; j++) {
        const Anchor& c = anchors[(anchorHead + j) % kAnchors];
        const bool cPlay = c.t.valid && c.t.playing;
        if (c.t.valid != a.t.valid || cPlay != aPlay) return c.frame;
        if (!cPlay) continue;
        if (std::fabs(c.t.bpm - a.t.bpm) > 1e-6) return c.frame;
        const double bpm = (a.t.bpm > 1.0 && a.t.bpm < 1000.0) ? a.t.bpm : 120.0;
        const double spb = bpm / (60.0 * (double)fs);                   // beats per sample
        const double want = a.t.ppq + (double)(int64_t)(c.frame - a.frame) * spb;
        if (std::fabs(c.t.ppq - want) > 2.0 * spb) return c.frame;      // more than 2 samples off: a jump
    }
    return UINT64_MAX;
}

// ---------------------------------------------------------------------------
// arpeggiator
//
// The 1998 arpeggiator is a pattern recorder: MEM records the notes played, START arms it and the
// next key starts the pattern (later keys transpose it), and it then runs until START is pressed
// again, at the panel's TEMPO. The plugin keeps that, and in addition
//  - with nothing recorded, START arpeggiates the held keys (ascending);
//  - the arpeggio stops when every key is released, unless HOLD or the sustain pedal latches it;
//  - the steps can follow the host tempo (setting "Arpeggiator sync"), on the host's beat grid
//    while the transport runs.
void Synth::arpKeyOn(int note, int vel)
{
    bool anyDown = false;
    for (int k = 0; k < arpKeyCount; k++) anyDown = anyDown || arpDown[k];
    if (!anyDown) arpKeyCount = 0;              // a new chord replaces a latched one
    int at = 0;
    while (at < arpKeyCount && arpKeys[at] < note) at++;
    if (at < arpKeyCount && arpKeys[at] == note) {
        arpVel[at] = (uint8_t)vel;
        arpDown[at] = true;
    } else if (arpKeyCount < (int)(sizeof(arpKeys) / sizeof(arpKeys[0]))) {
        for (int k = arpKeyCount; k > at; k--) { arpKeys[k] = arpKeys[k - 1]; arpVel[k] = arpVel[k - 1]; arpDown[k] = arpDown[k - 1]; }
        arpKeys[at] = note; arpVel[at] = (uint8_t)vel; arpDown[at] = true;
        arpKeyCount++;
    }
    const double pd = (double)note * k12;
    if (snd[F::ARP_COUNT] > 0) {
        if (!arpOn) {                           // FUN_00402380: the first key is the pattern's root
            snd.setD(F::ARP_NOTES_D, pd);
            snd.setD(F::ARP_ROOT_D, pd);
            arpVelocity = (double)vel * k127;
        } else {
            snd.setD(F::ARP_ROOT_D, pd);        // later keys transpose from the next cycle on
        }
    }
    if (!arpOn) {
        arpOn = true;
        arpPending = true;
        arpCounter = -1;
        snd[F::ARP_PLAYING] = 1;
        snd[F::ARP_STEP] = 0;
        VoiceSlot& sl = slots[0];
        sl = VoiceSlot();
        if (++slotClock == 0) slotClock = 1;
        sl.time = slotClock;
    }
}

void Synth::arpKeyOff(int note)
{
    for (int k = 0; k < arpKeyCount; k++) {
        if (arpKeys[k] != note) continue;
        arpDown[k] = false;
        break;
    }
    if (!sustain && snd[F::HOLD] == 0) arpLatchRelease();
}

void Synth::arpLatchRelease()
{
    if (sustain || snd[F::HOLD] != 0) return;
    int w = 0;
    for (int k = 0; k < arpKeyCount; k++) {
        if (!arpDown[k]) continue;
        arpKeys[w] = arpKeys[k]; arpVel[w] = arpVel[k]; arpDown[w] = true; w++;
    }
    arpKeyCount = w;
    if (arpOn && arpKeyCount == 0) {
        arpOn = arpPending = false;
        snd[F::ARP_PLAYING] = 0;
        voices[0].forceOff(msNow);
        slots[0] = VoiceSlot();
    }
}

uint64_t Synth::arpTick(const TransportAt& tr)
{
    const bool synced = arpHost && tr.valid;
    const double divQ = kArpDiv[arpDivisionIndex(snd[F::ARP_TEMPO])].quarters;
    bool step = false;
    double phase = 0.0, toNext = 0.0;
    if (synced && tr.playing) {
        const double div = divQ;
        const double spq = 60.0 / tr.bpm * (double)fs;          // samples per quarter note
        const double q = tr.ppq / div;
        const int64_t g = (int64_t)std::floor(q + 1e-7);
        double frac = q - (double)g;
        if (frac < 0.0) frac = 0.0;
        phase = frac;
        toNext = (1.0 - frac) * div * spq;
        if (arpPending) {
            arpPending = false;
            step = true;
            // a key just before a grid line belongs to that line (no double step)
            if (1.0 - frac < 0.125) { arpGrid = g + 1; toNext += div * spq; }
            else arpGrid = g;
        } else if (g != arpGrid) {
            arpGrid = g;
            step = true;
        }
        arpT0 = intPos;                                         // a transport stop continues from here
        arpFreeK = 0;
    } else {
        arpGrid = INT64_MIN;
        double len;
        if (synced) {
            len = divQ * 60.0 / tr.bpm * (double)fs;
        } else {
            // the original's step: two ticks of ftol(30000 / TEMPO) ms
            const int tempo = std::max(1, snd[F::ARP_TEMPO]);
            const int qi = std::max(1, ftol(30000.0 / (double)tempo));
            len = (double)(2 * qi) * (double)fs * 0.001;
        }
        if (len < 1.0) len = 1.0;
        if (arpPending) {
            arpPending = false;
            step = true;
            arpT0 = intPos;
            arpFreeK = 0;
            snd[F::ARP_START] = (int32_t)msNow;
        }
        const double el = (double)(int64_t)(intPos - arpT0);
        const int64_t k = (int64_t)std::floor(el / len + 1e-9);
        phase = el / len - (double)k;
        if (k != arpFreeK) { arpFreeK = k; step = true; }
        toNext = (double)(k + 1) * len - el;
    }
    if (!synced || !arpOn) {
        // the original's LED: on for the first of the two ftol(30000 / TEMPO) ms halves of a step,
        // counted from the arpeggio's start time (ARP_START). It blinks whether or not an arpeggio
        // plays, and every change draws a random number the sample-and-hold LFO then misses, so it
        // keeps the original's timing unless an arpeggio runs on the host tempo.
        const int tempo = std::max(1, snd[F::ARP_TEMPO]);
        const uint32_t qi = (uint32_t)std::max(1, ftol(30000.0 / (double)tempo));
        const uint32_t elMs = msNow - (uint32_t)snd[F::ARP_START];
        phase = ((elMs / qi) & 1) ? 0.75 : 0.25;
    }
    arpLedWant = phase < 0.5;
    if (step && arpOn) arpStep();
    if (!arpOn) return UINT64_MAX;
    return (uint64_t)std::max(1.0, std::ceil(toNext - 1e-6));
}

void Synth::arpStep()
{
    Voice& v = voices[0];
    const int count = std::max(0, std::min(99, snd[F::ARP_COUNT]));
    arpCounter++;
    if (count > 0) {                            // recorded pattern (original)
        const int i = (int)(arpCounter % count);
        snd[F::ARP_STEP] = i;
        if (i == 0) {
            snd.setD(F::ARP_NOTES_D, snd.getD(F::ARP_ROOT_D));
            v.pitch = snd.getD(F::ARP_NOTES_D);
        } else {
            v.pitch = snd.getD(F::ARP_NOTES_D + 2 * i) + snd.getD(F::ARP_NOTES_D);
        }
        v.velocity = arpVelocity;
    } else {                                    // held keys, ascending
        if (arpKeyCount == 0) return;
        const int i = (int)(arpCounter % arpKeyCount);
        v.pitch = (double)arpKeys[i] * k12;
        v.note = arpKeys[i];
        v.velocity = (double)arpVel[i] * k127;
        snd[F::ARP_STEP] = i;
    }
    if (arpCounter == 0) { v.lfo1T0 = msNow; v.lfo2T0 = msNow; }
    v.volume = ccVolume;
    v.noteOffTime = 0;
    v.trigger(*this, snd, msNow);
}

// ---------------------------------------------------------------------------
// MIDI
void Synth::queueMidi(uint64_t frame, uint8_t st, uint8_t d1, uint8_t d2)
{
    if (evCount >= kEvCap) {           // queue overflow: apply now rather than drop
        const uint8_t d[3] = {st, d1, d2};
        applyMidi(d);
        return;
    }
    // keep the queue ordered (hosts deliver sorted events; be tolerant anyway)
    int pos = evCount;
    while (pos > 0 && evq[(evHead + pos - 1) % kEvCap].time > frame) pos--;
    for (int i = evCount; i > pos; i--) evq[(evHead + i) % kEvCap] = evq[(evHead + i - 1) % kEvCap];
    MidiEv& e = evq[(evHead + pos) % kEvCap];
    e.time = frame; e.d[0] = st; e.d[1] = d1; e.d[2] = d2;
    evCount++;
}

void Synth::midi(uint8_t st, uint8_t d1, uint8_t d2)
{
    const uint8_t d[3] = {st, d1, d2};
    applyMidi(d);
}

void Synth::applyMidi(const uint8_t* d)
{
    // FUN_00417aa0 (polyphonic mode, all channels)
    const int st = d[0] & 0xF0;
    const int d1 = d[1] & 0x7F, d2 = d[2] & 0x7F;
    switch (st) {
    case 0x90:
        if (d2 != 0) noteOn(d1, d2);
        else noteOff(d1);
        break;
    case 0x80:
        noteOff(d1);
        break;
    case 0xA0: {                          // polyphonic key pressure
        const double a = (double)d2 * k127;
        for (int k = 0; k < numVoices; k++)
            if (slots[k].note == d1 && slots[k].keyDown) { slots[k].aftertouch = a; voices[k].aftertouch = a; }
        if (arpOn && voices[0].note == d1) voices[0].aftertouch = a;
        break;
    }
    case 0xD0: {                          // channel pressure (applies to every voice)
        const double a = (double)d1 * k127;
        for (int k = 0; k < numVoices; k++) voices[k].aftertouch = a;
        break;
    }
    case 0xE0: {                          // pitch bend
        int v = ((d2 << 7) | d1) - 0x2000;
        if (v < -0x1fff) v = -0x1fff;     // original ignores -0x2000 (full down); clamp instead
        const double b = (double)v * 0.0001220703125;
        for (int k = 0; k < kMaxVoices; k++) voices[k].bend = b;
        break;
    }
    case 0xB0:
        controlChange(d1, d2);
        break;
    default:
        break;
    }
}

int Synth::allocVoice()
{
    // oldest slot (free slots have time 0), first on ties; the arpeggio keeps voice 0
    const int first = (arpOn && numVoices > 1) ? 1 : 0;
    if (polyMode) {
        // POLY: a released voice whose VCA is silent, else the voice released longest ago, else the
        // oldest key
        int best = first, bestClass = 3;
        uint32_t bestStamp = UINT32_MAX;
        for (int i = first; i < numVoices; i++) {
            const VoiceSlot& sl = slots[i];
            const Voice& v = voices[i];
            int cls;
            uint32_t stamp;
            if (sl.time == 0) {
                const bool silent = v.vcaLeft == 0 && std::fabs(v.vcaGain) < 1e-7 && std::fabs(v.vcaTarget) < 1e-7;
                cls = silent ? 0 : 1;
                stamp = sl.relTime;
            } else {
                cls = 2;
                stamp = sl.time;
            }
            if (cls < bestClass || (cls == bestClass && stamp < bestStamp)) { best = i; bestClass = cls; bestStamp = stamp; }
        }
        return best;
    }
    int k = first;
    for (int i = first + 1; i < numVoices; i++)
        if (slots[i].time < slots[k].time) k = i;
    return k;
}

void Synth::noteOn(int note, int vel)
{
    if (snd[F::ARP_PLAY] == 1) {          // START: every key goes to the arpeggiator
        arpKeyOn(note, vel);
        return;
    }
    const int k = allocVoice();
    VoiceSlot& sl = slots[k];
    sl.note = note;
    if (++slotClock == 0) slotClock = 1;
    sl.time = slotClock;
    sl.keyDown = true;
    sl.seqTrack = -1;
    sl.velocity = (double)vel * k127;
    Voice& v = voices[k];
    v.velocity = sl.velocity;
    v.volume = ccVolume;
    v.noteOffTime = 0;
    sl.aftertouch = 0.0;
    v.aftertouch = 0.0;
    v.noteOn(*this, snd, note, msNow);
}

void Synth::noteOff(int note)
{
    int k = -1;
    for (int i = 0; i < numVoices; i++)
        if (slots[i].note == note && slots[i].keyDown && slots[i].seqTrack < 0) { k = i; break; }
    if (k >= 0) {
        slots[k].keyDown = false;
        if (!(sustain || snd[F::HOLD] != 0)) {   // held: the slot stays allocated
            voices[k].release(snd, msNow);
            slots[k].time = 0;
            slots[k].relTime = ++relClock;
        }
    }
    if (arpKeyCount > 0) arpKeyOff(note);
}

void Synth::controlChange(int cc, int val)
{
    switch (cc) {
    case 1: {                                   // modulation wheel (CTL1)
        const double m = (double)val * k127;
        for (int k = 0; k < kMaxVoices; k++) voices[k].modwheel = m;
        break;
    }
    case 5: {                                   // portamento time (added to the panel value)
        const int t = ftol((double)val * 0.7874015748031495);
        for (int k = 0; k < kMaxVoices; k++) voices[k].portaCC = t;
        break;
    }
    case 6:                                     // data entry MSB: RPN 0 = pitch-bend range
        if (rpnMsb == 0 && rpnLsb == 0) {
            const int r = std::min(val, 48);
            for (int k = 0; k < kMaxVoices; k++) voices[k].bendRange = r;
        }
        break;
    case 7: {                                   // channel volume
        const double v = (double)val * k127;
        ccVolume = v;
        for (int k = 0; k < kMaxVoices; k++) if (slots[k].seqTrack < 0) voices[k].volume = v;
        break;
    }
    case 10: {                                  // pan -> sound PAN field
        const int pan = (val * 200) / 127 - 100;
        if (snd[F::PAN] != pan) { snd[F::PAN] = pan; pushFieldChange(F::PAN, pan); }
        break;
    }
    case 64: {                                  // sustain pedal
        const bool on = val >= 64;
        if (on == sustain) break;
        sustain = on;
        if (!on) { releaseUnheld(); arpLatchRelease(); }
        break;
    }
    case 98: nrpnLsb = val; rpnMsb = rpnLsb = 127; break;
    case 99: nrpnMsb = val; rpnMsb = rpnLsb = 127; break;
    case 100: rpnLsb = val; nrpnMsb = nrpnLsb = 127; break;
    case 101: rpnMsb = val; nrpnMsb = nrpnLsb = 127; break;
    case 120: {                                 // all sound off
        for (int k = 0; k < kMaxVoices; k++) {
            for (auto& e : voices[k].env) { e.gate = 0; e.finished = 1; }
            slots[k] = VoiceSlot();
        }
        snd[F::ARP_PLAYING] = 0;
        arpOn = arpPending = false;
        arpKeyCount = 0;
        break;
    }
    case 121:                                   // reset all controllers
        for (int k = 0; k < kMaxVoices; k++) {
            Voice& v = voices[k];
            v.modwheel = 0.0; v.velocity = 1.0; v.aftertouch = 0.0; v.volume = 1.0;
            v.bend = 0.0; v.bendRange = 2; v.portaCC = 0;
        }
        ccVolume = 1.0;
        rpnMsb = rpnLsb = nrpnMsb = nrpnLsb = 127;
        if (sustain) { sustain = false; releaseUnheld(); arpLatchRelease(); }
        break;
    case 123:                                   // all notes off
        for (int k = 0; k < numVoices; k++) if (slots[k].seqTrack < 0) slots[k].keyDown = false;
        for (int k = 0; k < arpKeyCount; k++) arpDown[k] = false;
        releaseUnheld();
        arpLatchRelease();
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// rendering
void Synth::render(float* L, float* R, int n)
{
    const uint64_t endHost = hostPos + (uint64_t)n;
    int done = 0;
    while (done < n) {
        if (fifoPos >= fifoLen) {
            // In lookahead mode the internal timeline runs one control block behind the host,
            // so every event that can affect the next block is already queued.
            const uint64_t limit = lookahead ? UINT64_MAX : endHost;
            renderNextBlock(limit);
        }
        const int k = std::min(n - done, fifoLen - fifoPos);
        memcpy(L + done, fifoL.data() + fifoPos, sizeof(float) * k);
        memcpy(R + done, fifoR.data() + fifoPos, sizeof(float) * k);
        done += k;
        fifoPos += k;
    }
    hostPos = endHost;
}

void Synth::renderNextBlock(uint64_t limit)
{
    msNow = msBase + (uint32_t)((intPos * 1000ull) / (uint64_t)fs);
    while (evCount > 0 && evq[evHead].time <= intPos) {
        applyMidi(evq[evHead].d);
        evHead = (evHead + 1) % kEvCap;
        evCount--;
    }
    // clocked events at this position: arpeggiator and sequencer steps (they end the block early)
    const TransportAt tr = transportAt(intPos);
    uint64_t len = (uint64_t)refLen;
    len = std::min(len, arpTick(tr));
    len = std::min(len, seqTick(tr));
    if (evCount > 0) len = std::min(len, evq[evHead].time - intPos);
    if (limit == UINT64_MAX) {
        const uint64_t brk = transportBreak(intPos);
        if (brk != UINT64_MAX && brk > intPos) len = std::min(len, brk - intPos);
    }
    if (limit != UINT64_MAX && limit > intPos) len = std::min(len, limit - intPos);
    if (len < 1) len = 1;
    renderBlock((int)len, fifoL.data(), fifoR.data());
    fifoPos = 0;
    fifoLen = (int)len;
    intPos += len;
}

void Synth::renderBlock(int n, float* outL, float* outR)
{
    // audio thread body of FUN_00404ba0 (polyphonic mode, stereo output)
    const uint32_t now = msNow;
    const bool st = vcoPan;
    Patch& p = snd;
    for (int v = 0; v < numVoices; v++) {
        voices[v].process(*this, p, n, now, st);
        voices[v].vca(p, n, st, refLen);
        // a sequencer note on tab 1 frees its slot once its duration is over
        if (slots[v].seqTrack >= 0 && voices[v].env[0].gate == 0) { slots[v].seqTrack = -1; slots[v].time = 0; }
    }
    // effect settings come from the master voice's sound
    mainFx.setup(p, now, n, refLen, delayGlide, st);
    double* xl = mixL.data();
    double* xr = mixR.data();
    for (int i = 0; i < n; i++) {
        double x = 0.0;
        for (int v = 0; v < numVoices; v++) x = x + voices[v].out[i];
        xl[i] = x;
    }
    if (st) {
        for (int i = 0; i < n; i++) {
            double x = 0.0;
            for (int v = 0; v < numVoices; v++) x = x + voices[v].outR[i];
            xr[i] = x;
        }
    }
    double pk = std::max(peak, mainFx.process(xl, st ? xr : nullptr, n, outL, outR, false, clipOutput));

    // sequencer instruments (tabs 2..8, one monophonic voice and effects each) and samples
    bool extra = false;
    if (songLoaded) {
        for (int k = 1; k < seq::kTabs; k++) {
            TabInst& tb = tabs[k];
            if (!tb.loaded || !seqUsesTab(k + 1)) continue;
            tb.v.process(*this, tb.p, n, now, st);
            tb.v.vca(tb.p, n, st, refLen);
            tb.fx.setup(tb.p, now, n, refLen, delayGlide, st);
            (void)tb.fx.process(tb.v.out.data(), st ? tb.v.outR.data() : nullptr, n, outL, outR, true, clipOutput);
            extra = true;
        }
    }
    for (int t = 0; t < seq::kTracks; t++) {
        SamplePlay& sp = samples[t];
        if (sp.tail && sp.tailLeft > 0) {
            const seq::Sample* s = sp.tail;
            const int c = s->channels;
            for (int i = 0; i < n && sp.tailLeft > 0; i++, sp.tailLeft--) {
                const size_t idx = (size_t)sp.tpos;
                if (idx >= s->frames) { sp.tailLeft = 0; break; }
                const float fr = (float)(sp.tpos - (double)idx);
                const size_t j = idx + 1 < s->frames ? idx + 1 : idx;
                const float a0 = s->data[idx * c], a1 = s->data[j * c];
                const float b0 = c > 1 ? s->data[idx * c + 1] : a0, b1 = c > 1 ? s->data[j * c + 1] : a1;
                const float fade = (float)sp.tailLeft / (float)sp.tailLen;
                outL[i] += (a0 + (a1 - a0) * fr) * sp.tgL * fade;
                outR[i] += (b0 + (b1 - b0) * fr) * sp.tgR * fade;
                sp.tpos += sp.tinc;
            }
            if (sp.tailLeft <= 0) sp.tail = nullptr;
            extra = true;
        }
        if (sp.cur) {
            const seq::Sample* s = sp.cur;
            const int c = s->channels;
            for (int i = 0; i < n; i++) {
                const size_t idx = (size_t)sp.pos;
                if (idx >= s->frames) { sp.cur = nullptr; break; }
                const float fr = (float)(sp.pos - (double)idx);
                const size_t j = idx + 1 < s->frames ? idx + 1 : idx;
                const float a0 = s->data[idx * c], a1 = s->data[j * c];
                const float b0 = c > 1 ? s->data[idx * c + 1] : a0, b1 = c > 1 ? s->data[j * c + 1] : a1;
                outL[i] += (a0 + (a1 - a0) * fr) * sp.gL;
                outR[i] += (b0 + (b1 - b0) * fr) * sp.gR;
                sp.pos += sp.inc;
            }
            extra = true;
        }
    }

    // DC offset protection (plugin option, on by default): 5 Hz high-pass after the effects
    if (dcBlock) {
        double x0 = dcX[0], y0 = dcY[0], x1 = dcX[1], y1 = dcY[1];
        const double r = dcR;
        for (int i = 0; i < n; i++) {
            const double l = (double)outL[i], rr = (double)outR[i];
            y0 = l - x0 + r * y0; x0 = l;
            y1 = rr - x1 + r * y1; x1 = rr;
            outL[i] = (float)y0;
            outR[i] = (float)y1;
        }
        // keep the filter state out of the denormal range
        if (std::fabs(y0) < 1e-20) y0 = 0.0;
        if (std::fabs(y1) < 1e-20) y1 = 0.0;
        dcX[0] = x0; dcY[0] = y0; dcX[1] = x1; dcY[1] = y1;
    }
    if (extra || dcBlock) {
        for (int i = 0; i < n; i++) {
            float l = outL[i], r = outR[i];
            if (extra) {
                const double mono = std::fabs(((double)l + (double)r) * 0.5);
                if (mono > pk) pk = mono;
            }
            if (clipOutput) {
                if (!(l <= 0.99f)) l = 0.99f; else if (l < -0.99f) l = -0.99f;
                if (!(r <= 0.99f)) r = 0.99f; else if (r < -0.99f) r = -0.99f;
            } else {
                if (!std::isfinite(l)) l = 0.0f;
                if (!std::isfinite(r)) r = 0.0f;
            }
            outL[i] = l;
            outR[i] = r;
        }
    }
    peak = pk;
}

} // namespace probe

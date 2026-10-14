// PROBE 1.5 engine port - step sequencer data, .psq files and samples (see sequence.h)
#include "sequence.h"
#include "patch.h"
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace probe { namespace seq {

// ---------------------------------------------------------------------------------------------
// song data

void Song::clearPattern(int p)
{
    // FUN_004237e0 (mode 0): the events of one pattern; its length goes back to 16 steps
    if (p < 0 || p >= kPatterns) return;
    patterns[p] = Pattern();
}

void Song::clearPatterns()
{
    for (int p = 0; p < kPatterns; p++) patterns[p] = Pattern();
}

void Song::clearAll()
{
    // FUN_004237e0 (mode 2): new sequence
    tempo = 120; loop = 1; wave = 100; synth = 100; sync = 1;
    for (Track& t : tracks) t = Track();
    clearPatterns();
    for (SongStep& s : song) { s.reps = 1; s.pattern = 0; }
}

// ---------------------------------------------------------------------------------------------
// controllers (FUN_004255f0's switch; names of the original's parameter list)

namespace {
const Controller kCtl[kControllers] = {
    {"VCO1 Tune",       F::VCO1_TUNE,    -12, 12, -12, 24},
    {"VCO1 Fine",       F::VCO1_FINE,   -100, 100, -100, 200},
    {"VCO1 Level",      F::VCO1_LEVEL,     0, 999, 0, 999},
    {"VCO2 Tune",       F::VCO2_TUNE,    -12, 12, -12, 24},
    {"VCO2 Fine",       F::VCO2_FINE,   -100, 100, -100, 200},
    {"VCO2 Level",      F::VCO2_LEVEL,     0, 999, 0, 999},
    {"VCO3 Tune",       F::VCO3_TUNE,    -12, 12, -12, 24},
    {"VCO3 Fine",       F::VCO3_FINE,   -100, 100, -100, 200},
    {"VCO3 Level",      F::VCO3_LEVEL,     0, 999, 0, 999},
    {"VCF1 Reson.",     F::VCF1_RESO,      0, 100, 0, 100},
    {"VCF1 Track",      F::VCF1_TRACK,     0, 200, 0, 200},
    {"VCF1 Cutoff",     F::VCF1_CUTOFF,    0, 999, 0, 999},
    {"VCF2 Reson.",     F::VCF2_RESO,      0, 100, 0, 100},
    {"VCF2 Track",      F::VCF2_TRACK,     0, 200, 0, 200},
    {"VCF2 Cutoff",     F::VCF2_CUTOFF,    0, 999, 0, 999},
    {"LFO1 Freq.",      F::LFO1_FREQ,      1, 999, 1, 998},
    {"LFO1 Delay",      F::LFO1_DELAY,     0, 100, 0, 100},
    {"LFO2 Freq.",      F::LFO2_FREQ,      1, 999, 1, 998},
    {"LFO2 Delay",      F::LFO2_DELAY,     0, 100, 0, 100},
    {"NOISE Level",     F::NOISE_LEVEL,    0, 999, 0, 999},
    {"ADSR1 Attack",    F::ADSR1_A,        0, 999, 0, 999},
    {"ADSR1 Decay",     F::ADSR1_D,        0, 999, 0, 999},
    {"ADSR1 Sustain",   F::ADSR1_S,        0, 999, 0, 999},
    {"ADSR1 Release",   F::ADSR1_R,        0, 999, 0, 999},
    {"ADSR2 Attack",    F::ADSR2_A,        0, 999, 0, 999},
    {"ADSR2 Decay",     F::ADSR2_D,        0, 999, 0, 999},
    {"ADSR2 Sustain",   F::ADSR2_S,        0, 999, 0, 999},
    {"ADSR2 Release",   F::ADSR2_R,        0, 999, 0, 999},
    {"DELAY Delay",     F::DLY_TIME,       1, 999, 1, 998},
    {"DELAY Level",     F::DLY_LEVEL,      0, 100, 0, 100},
    {"DELAY Mod Level", F::DLY_MODLEV,     0, 100, 0, 100},
    {"DELAY Mod Freq.", F::DLY_MODFREQ,    1, 999, 1, 998},
    {"REVERB Delay",    F::REV_TIME,       1, 500, 1, 998},
    {"REVERB Mix",      F::REV_LEVEL,      0, 100, 0, 100},
    {"DISTOR. Pos.",    F::DIST_POS,     -20, 20, -20, 40},
    {"DISTOR. Neg.",    F::DIST_NEG,     -20, 20, -20, 40},
    {"MAIN Pan",        F::PAN,         -100, 100, -100, 200},
};
} // namespace

const Controller& controller(int index)
{
    return kCtl[std::max(0, std::min(kControllers - 1, index))];
}

int controllerValue(int index, int v)
{
    const Controller& c = controller(index);
    v = std::max(0, std::min(127, v));
    const int x = (v * c.scaleTo) / 127 + c.offset;
    return std::max(c.lo, std::min(c.hi, x));
}

const double kDuration[kDurations] = {
    0.0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0, 1.2, 1.4, 1.6, 1.8, 2.0, 2.5,
    3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0, 11.0, 12.0, 13.0, 14.0, 15.0, 16.0, 17.0, 18.0,
    19.0, 20.0, 21.0, 22.0, 23.0, 24.0};

std::string noteName(int note)
{
    static const char* const kN[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    if (note < 0) note = 0;
    char buf[16];
    std::snprintf(buf, sizeof buf, "%s%d", kN[note % 12], note / 12 + 1);
    return buf;
}

// ---------------------------------------------------------------------------------------------
// .psq (FUN_00424020 load, FUN_00424970 save)

namespace {
struct Rd {
    const uint8_t* p; size_t n, pos = 0; bool ok = true;
    Rd(const uint8_t* d, size_t s) : p(d), n(s) {}
    bool need(size_t k) { if (!ok || pos + k > n) { ok = false; return false; } return true; }
    int32_t i32() { if (!need(4)) return 0; int32_t x; memcpy(&x, p + pos, 4); pos += 4; return x; }
    int16_t i16() { if (!need(2)) return 0; int16_t x; memcpy(&x, p + pos, 2); pos += 2; return x; }
    uint8_t u8() { if (!need(1)) return 0; return p[pos++]; }
    std::string cstr() {
        uint32_t len = u8();
        if (len == 0xff) {
            len = (uint16_t)i16();
            if (len == 0xffff) len = (uint32_t)i32();
        }
        if (!need(len)) return std::string();
        std::string s((const char*)p + pos, len);
        pos += len;
        return s;
    }
};
struct Wr {
    std::vector<uint8_t> b;
    void i32(int32_t x) { const uint8_t* q = (const uint8_t*)&x; b.insert(b.end(), q, q + 4); }
    void i16(int16_t x) { const uint8_t* q = (const uint8_t*)&x; b.insert(b.end(), q, q + 2); }
    void u8(uint8_t x) { b.push_back(x); }
    void cstr(const std::string& s) {
        if (s.size() < 0xff) b.push_back((uint8_t)s.size());
        else { b.push_back(0xff); b.push_back(s.size() & 0xff); b.push_back((s.size() >> 8) & 0xff); }
        b.insert(b.end(), s.begin(), s.end());
    }
};
template <class T> T clampT(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
} // namespace

bool loadPSQ(const uint8_t* data, size_t size, Song& out, std::string names[kTracks], std::string* err)
{
    Rd r(data, size);
    const std::string ver = r.cstr();
    int v = 0;
    if (ver == "SEQ1.1") v = 11;
    else if (ver == "SEQ1.3") v = 13;
    else if (ver == "SEQ1.4") v = 14;
    else if (ver == "SEQ1.5") v = 15;
    else if (ver == "SEQ1.6") v = 16;
    if (!r.ok || v == 0) {
        if (err) *err = "not a PROBE sequence file";
        return false;
    }
    std::unique_ptr<Song> s(new Song());
    std::string nm[kTracks];
    s->tempo = r.i32();
    s->loop = r.i32();
    if (v >= 13) { s->wave = r.i32(); s->synth = r.i32(); }
    else { s->wave = 100; s->synth = 100; }
    // SEQ1.6 stores the INT / MIDI clock switch; the plugin's switch is INT / HOST. Older files
    // follow the host, which is what a song inside a DAW normally wants.
    s->sync = v >= 16 ? (r.i32() != 0 ? 1 : 0) : 1;
    for (int t = 0; t < kTracks; t++) {
        Track& tr = s->tracks[t];
        tr.type = r.i16();
        nm[t] = r.cstr();
        tr.vol = r.i32();
        tr.pan = r.i32();
        tr.flags = v >= 14 ? r.i32() : 0;
    }
    for (int p = 0; p < kPatterns; p++) {
        Pattern& pt = s->patterns[p];
        pt.length = r.i16();
        for (int t = 0; t < kTracks; t++) {
            TrackPattern& tp = pt.tracks[t];
            if (v >= 13) { tp.ctrl = r.u8(); tp.root = r.u8(); }
            else { tp.ctrl = 11; tp.root = 36; }
            for (int k = 0; k < kSteps; k++) {
                Step& st = tp.steps[k];
                st.cval = v >= 13 ? r.u8() : 0;
                const uint8_t vel = r.u8();
                st.vel = v == 11 ? (uint8_t)((vel + 4) * 20) : vel;
                st.transp = (int8_t)r.u8();
                st.note = r.u8();
                st.dur = v >= 15 ? r.i32() : 0;
            }
        }
    }
    for (int k = 0; k < kSongSteps; k++) {
        s->song[k].reps = r.i16();
        s->song[k].pattern = r.i16();
    }
    if (!r.ok) {
        if (err) *err = "truncated sequence file";
        return false;
    }
    // sanitize everything the engine indexes with (files are untrusted input)
    s->tempo = clampT(s->tempo, 20, 360);
    s->loop = s->loop != 0 ? 1 : 0;
    s->wave = clampT(s->wave, 0, 127);
    s->synth = clampT(s->synth, 0, 127);
    for (int t = 0; t < kTracks; t++) {
        Track& tr = s->tracks[t];
        if (tr.type < 0 || tr.type > kTabs + 1) tr.type = 0;
        tr.vol = clampT(tr.vol, 0, 99);
        tr.pan = clampT(tr.pan, -10, 10);
        tr.flags &= (kMute | kSolo | kSoloMuted);
        if (nm[t].size() > 260) nm[t].resize(260);
    }
    for (Pattern& pt : s->patterns) {
        pt.length = clampT<int16_t>(pt.length, 1, kSteps);
        for (TrackPattern& tp : pt.tracks) {
            if (tp.ctrl >= kControllers) tp.ctrl = 11;
            tp.root = clampT<uint8_t>(tp.root, 24, 72);
            for (Step& st : tp.steps) {
                if (st.cval > 128) st.cval = 128;
                if (st.vel > 127) st.vel = 127;
                st.transp = clampT<int8_t>(st.transp, -24, 12);
                st.note = st.note == 1 ? 1 : 0;
                st.dur = clampT(st.dur, 0, kDurations - 1);
            }
        }
    }
    for (SongStep& ss : s->song) {
        ss.pattern = clampT<int16_t>(ss.pattern, 0, kPatterns);
        ss.reps = clampT<int16_t>(ss.reps, 1, 100);
    }
    out = *s;
    for (int t = 0; t < kTracks; t++) names[t] = nm[t];
    return true;
}

std::vector<uint8_t> savePSQ(const Song& s, const std::string names[kTracks])
{
    Wr w;
    w.cstr("SEQ1.6");
    w.i32(s.tempo);
    w.i32(s.loop);
    w.i32(s.wave);
    w.i32(s.synth);
    w.i32(s.sync);
    for (int t = 0; t < kTracks; t++) {
        const Track& tr = s.tracks[t];
        w.i16(tr.type);
        w.cstr(names[t]);
        w.i32(tr.vol);
        w.i32(tr.pan);
        w.i32(tr.flags);
    }
    for (const Pattern& pt : s.patterns) {
        w.i16(pt.length);
        for (const TrackPattern& tp : pt.tracks) {
            w.u8(tp.ctrl);
            w.u8(tp.root);
            for (const Step& st : tp.steps) {
                w.u8(st.cval);
                w.u8(st.vel);
                w.u8((uint8_t)st.transp);
                w.u8(st.note);
                w.i32(st.dur);
            }
        }
    }
    for (const SongStep& ss : s.song) {
        w.i16(ss.reps);
        w.i16(ss.pattern);
    }
    return w.b;
}

// ---------------------------------------------------------------------------------------------
// WAV decoding

bool decodeWav(const uint8_t* d, size_t n, Sample& out, std::string* err)
{
    auto fail = [&](const char* m) { if (err) *err = m; return false; };
    auto u16 = [&](size_t o) { return (uint32_t)d[o] | ((uint32_t)d[o + 1] << 8); };
    auto u32 = [&](size_t o) { return u16(o) | (u16(o + 2) << 16); };
    if (n < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) return fail("not a .wav file");
    size_t pos = 12;
    int fmtTag = 0, channels = 0, bits = 0;
    uint32_t rate = 0;
    const uint8_t* pcm = nullptr;
    size_t pcmBytes = 0;
    while (pos + 8 <= n) {
        const uint32_t len = u32(pos + 4);
        const size_t body = pos + 8;
        const size_t avail = n - body;
        if (memcmp(d + pos, "fmt ", 4) == 0 && len >= 16 && avail >= 16) {
            fmtTag = (int)u16(body);
            channels = (int)u16(body + 2);
            rate = u32(body + 4);
            bits = (int)u16(body + 14);
            if (fmtTag == 0xFFFE && len >= 26 && avail >= 26) fmtTag = (int)u16(body + 24);   // extensible
        } else if (memcmp(d + pos, "data", 4) == 0) {
            pcm = d + body;
            pcmBytes = std::min<size_t>(len, avail);       // tolerate a truncated last chunk
        }
        if (len > avail) break;
        pos = body + len + (len & 1);
    }
    if (fmtTag == 0 || pcm == nullptr) return fail("the .wav file has no audio data");
    if (channels < 1 || channels > 8) return fail("unsupported channel count");
    if (rate < 1000 || rate > 768000) return fail("unsupported sample rate");
    const bool isFloat = fmtTag == 3;
    if (!(fmtTag == 1 || isFloat)) return fail("compressed .wav files are not supported");
    if (isFloat ? !(bits == 32 || bits == 64) : !(bits == 8 || bits == 16 || bits == 24 || bits == 32))
        return fail("unsupported sample format");
    const size_t bpsamp = (size_t)bits / 8, frameBytes = bpsamp * (size_t)channels;
    size_t frames = pcmBytes / frameBytes;
    constexpr size_t kMaxSamples = (size_t)24 << 20;       // 96 MB of floats at most
    const int outCh = channels >= 2 ? 2 : 1;
    if (frames * (size_t)outCh > kMaxSamples) frames = kMaxSamples / (size_t)outCh;
    if (frames == 0) return fail("the .wav file is empty");
    Sample s;
    s.rate = (int)rate;
    s.channels = outCh;
    s.frames = frames;
    s.data.resize(frames * (size_t)outCh);
    auto sampleAt = [&](const uint8_t* q) -> float {
        if (isFloat) {
            if (bits == 32) { float f; memcpy(&f, q, 4); return std::isfinite(f) ? f : 0.0f; }
            double x; memcpy(&x, q, 8); return std::isfinite(x) ? (float)x : 0.0f;
        }
        switch (bits) {
        case 8: return ((int)q[0] - 128) * (1.0f / 128.0f);
        case 16: return (float)(int16_t)(q[0] | (q[1] << 8)) * (1.0f / 32768.0f);
        case 24: { int32_t x = (int32_t)((uint32_t)q[0] << 8 | (uint32_t)q[1] << 16 | (uint32_t)q[2] << 24); return (float)(x >> 8) * (1.0f / 8388608.0f); }
        default: { int32_t x; memcpy(&x, q, 4); return (float)((double)x * (1.0 / 2147483648.0)); }
        }
    };
    for (size_t f = 0; f < frames; f++) {
        const uint8_t* q = pcm + f * frameBytes;
        if (outCh == 1) s.data[f] = sampleAt(q);
        else {
            s.data[2 * f] = sampleAt(q);
            s.data[2 * f + 1] = sampleAt(q + bpsamp);
        }
    }
    out = std::move(s);
    return true;
}

int findBuiltinSample(const std::string& fileName)
{
    auto norm = [](std::string s) {
        for (char& c : s) { if (c == '/') c = '\\'; if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a'); }
        return s;
    };
    auto base = [](const std::string& s) { const size_t k = s.find_last_of('\\'); return k == std::string::npos ? s : s.substr(k + 1); };
    const std::string want = norm(fileName);
    const int n = builtinSampleCount();
    for (int i = 0; i < n; i++)
        if (norm(builtinSampleName(i)) == want) return i;
    // an absolute path of the author's machine (C:\avesy\dessin2.wav) or another folder: by file name
    const std::string wb = base(want);
    for (int i = 0; i < n; i++)
        if (base(norm(builtinSampleName(i))) == wb) return i;
    return -1;
}

}} // namespace probe::seq

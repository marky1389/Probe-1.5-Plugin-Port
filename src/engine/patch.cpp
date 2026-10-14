// PROBE 1.5 engine port - patch defaults and PSF/PMF serialization
#include "patch.h"
#include <cstdio>
#include <cstdlib>

namespace probe {

void Patch::mwaDefault(int32_t* b)
{
    // FUN_0041e2c0
    memset(b, 0, MWA::SIZE * 4);
    double one = 1.0, half = 0.5;
    memcpy(&b[MWA::SLOT1_D], &one, 8);
    memcpy(&b[MWA::SLOT2_D], &one, 8);
    b[MWA::MODSRC] = 0;
    b[MWA::CURSLOT] = 0;
    memcpy(&b[MWA::LEVEL_D], &half, 8);
}

void Patch::setDefault()
{
    // FUN_0042ce00
    memset(v, 0, sizeof(v));
    v[0x00] = 0; v[0x01] = 1; v[0x02] = 0; v[0x03] = 0; v[0x04] = 0; v[0x05] = 999;
    v[0x06] = 0; v[0x07] = 1; v[0x08] = 1; v[0x09] = 0; v[0x0a] = 0; v[0x0b] = 499;
    v[0x0c] = 0; v[0x0d] = 1; v[0x0e] = 2; v[0x0f] = 0; v[0x10] = 0; v[0x11] = 0;
    v[0x12] = 0; v[0x13] = 0;
    v[0x14] = 1; v[0x15] = 2; v[0x16] = 0; v[0x18] = 499; v[0x17] = 100; v[0x19] = 0;
    v[0x1a] = 0; v[0x1b] = 0; v[0x1c] = 1; v[0x1e] = 0; v[0x1f] = 0; v[0x1d] = 100; v[0x20] = 0;
    v[0x21] = 0; v[0x22] = 60; v[0x23] = 0; v[0x24] = 1;
    v[0x25] = 0; v[0x26] = 60; v[0x27] = 0; v[0x28] = 1;
    v[0x29] = 0; v[0x2a] = 0; v[0x2b] = 0;
    v[0x2c] = 0; v[0x2d] = 0; v[0x2e] = 999; v[0x2f] = 0;
    v[0x30] = 0; v[0x31] = 166; v[0x32] = 0; v[0x33] = 0;
    v[0x37] = 0; v[0x38] = 0; v[0x39] = 0; v[0x3a] = 0; v[0x3b] = 240;
    for (int i = 0; i < 0x48; i++) v[0x1ae + i] = 0;
    v[0x1b1] = 1; v[0x1b4] = 1; v[0x1bb] = 1; v[0x1bc] = 100; v[0x1be] = 0; v[0x1bf] = 0;
    v[0x1c4] = 1; v[0x1c5] = 0; v[0x1d0] = 0; v[0x1e2] = 0; v[0x1cb] = 1; v[0x1ce] = 0; v[0x1d1] = 0;
    v[0x1d2] = 1; v[0x1d9] = 0; v[0x1da] = 1; v[0x1db] = 1; v[0x1dc] = 1; v[0x1e0] = 0; v[0x1e3] = 0;
    for (int i = 0; i < 200; i++) v[0x1f6 + i] = 0;
    v[0x2c4] = 0; v[0x2bf] = 0; v[0x2be] = -1;
    v[0x4a] = 200; v[0x4b] = 65; v[0x4c] = 0; v[0x4d] = 40; v[0x4e] = 0;
    v[0x52] = 0; v[0x4f] = 0; v[0x51] = 150; v[0x50] = 20;
    v[0x3c] = 66; v[0x3d] = 0; v[0x3e] = 0;
    v[0x34] = 0; v[0x35] = 10; v[0x36] = 10;
    mwaDefault(&v[F::MWA_VCO1]); mwaDefault(&v[F::MWA_VCO2]);
    mwaDefault(&v[F::MWA_LFO1]); mwaDefault(&v[F::MWA_LFO2]);
    v[0x53] = 0; v[0x54] = 0; v[0x55] = 0; v[0x56] = 2; v[0x57] = 1; v[0x58] = 0; v[0x59] = 0;
    v[0x5a] = 55; v[0x5b] = 35; v[0x5c] = 20;
    // plugin-era fields (centre pans, no PAN destinations) are already 0
    name = "Untitled";
}

// ---------------------------------------------------------------------------
namespace {
struct Reader {
    const uint8_t* p; size_t n, pos = 0; bool ok = true;
    Reader(const uint8_t* d, size_t s) : p(d), n(s) {}
    int32_t i32() { if (pos + 4 > n) { ok = false; return 0; } int32_t x; memcpy(&x, p + pos, 4); pos += 4; return x; }
    void raw8(int32_t* dst) { if (pos + 8 > n) { ok = false; return; } memcpy(dst, p + pos, 8); pos += 8; }
    std::string cstr() {   // MFC CArchive CString (ANSI)
        if (pos >= n) { ok = false; return ""; }
        uint32_t len = p[pos++];
        if (len == 0xff) {
            if (pos + 2 > n) { ok = false; return ""; }
            len = p[pos] | (p[pos + 1] << 8); pos += 2;
            if (len == 0xffff) { if (pos + 4 > n) { ok = false; return ""; } memcpy(&len, p + pos, 4); pos += 4; }
        }
        if (pos + len > n) { ok = false; return ""; }
        std::string s((const char*)p + pos, len); pos += len; return s;
    }
};
struct Writer {
    std::vector<uint8_t> b;
    void i32(int32_t x) { const uint8_t* q = (const uint8_t*)&x; b.insert(b.end(), q, q + 4); }
    void raw8(const int32_t* s) { const uint8_t* q = (const uint8_t*)s; b.insert(b.end(), q, q + 8); }
    void cstr(const std::string& s) {
        if (s.size() < 0xff) b.push_back((uint8_t)s.size());
        else { b.push_back(0xff); b.push_back(s.size() & 0xff); b.push_back((s.size() >> 8) & 0xff); }
        b.insert(b.end(), s.begin(), s.end());
    }
};

bool readMWA(Reader& r, int32_t* blk)
{
    // FUN_0040a7c0
    std::string tag = r.cstr();
    if (!r.ok) return false;
    if (tag != "MWA1.0") return true;   // unknown tag: leave block untouched (original behaviour)
    blk[MWA::MODSRC] = r.i32();
    blk[MWA::CURSLOT] = r.i32();
    r.raw8(&blk[MWA::LEVEL_D]);
    for (int k = 0; k < 20; k++) {
        r.raw8(&blk[MWA::SLOT1_D + 2 * k]);
        r.raw8(&blk[MWA::SLOT2_D + 2 * k]);
    }
    return r.ok;
}
void writeMWA(Writer& w, const int32_t* blk)
{
    // FUN_0040a650
    w.cstr("MWA1.0");
    w.i32(blk[MWA::MODSRC]);
    w.i32(blk[MWA::CURSLOT]);
    w.raw8(&blk[MWA::LEVEL_D]);
    for (int k = 0; k < 20; k++) {
        w.raw8(&blk[MWA::SLOT1_D + 2 * k]);
        w.raw8(&blk[MWA::SLOT2_D + 2 * k]);
    }
}
} // namespace

bool Patch::loadPSF(const uint8_t* data, size_t size, std::string* err)
{
    // FUN_0042c170 (CSyntheDoc::Serialize, loading)
    Reader r(data, size);
    std::string hdr = r.cstr();
    if (!r.ok || hdr.size() < 9 || hdr.compare(0, 6, "SYNLLD") != 0) {
        if (err) *err = "not a PROBE sound file";
        return false;
    }
    int ver = (int)(atof(hdr.substr(6, 3).c_str()) * 10.0 + 1e-9);   // "1.9" -> 19
    Patch p;   // start from defaults so fields absent in old versions get sane values
    int32_t* v = p.v;
    auto rd = [&](int idx) { v[idx] = r.i32(); };
    auto rdw = [&](int idx) { v[idx] = r.i32(); if (ver < 20 && v[idx] > 4) v[idx]++; };
    rdw(1); rd(2); rd(3); rd(4); rd(5);
    rdw(7); rd(8); rd(9); rd(10); rd(0xb);
    rdw(0xd); rd(0xe); rd(0xf); rd(0x10); rd(0x11);
    rd(0x14); rd(0x15); rd(0x16); rd(0x18); rd(0x17);
    if (ver < 19) v[0x19] = 0; else rd(0x19);
    rd(0x1b); rd(0x1c); rd(0x1e); rd(0x1f); rd(0x1d);
    if (ver < 19) v[0x20] = 0; else rd(0x20);
    for (int i = 0x21; i <= 0x28; i++) rd(i);
    rd(0x2a); rd(0x2b);
    for (int i = 0x2c; i <= 0x33; i++) rd(i);
    if (ver < 16) { v[0x34] = 0; v[0x35] = 10; v[0x36] = 10; }
    else { rd(0x34); rd(0x35); rd(0x36); }
    for (int l = 0; l < 4; l++) {
        int b = F::LINKS + l * LNK::STRIDE;
        rd(b + 0); rd(b + 1); rd(b + 2); rd(b + 3); rd(b + 4);
        rd(b + 8); rd(b + 9); rd(b + 10); rd(b + 11); rd(b + 12); rd(b + 13);
        rd(b + 5); rd(b + 6); rd(b + 7);
        r.raw8(&v[b + 16]);
        rd(b + 14);
    }
    rd(0x37); rd(0x38); rd(0x39); rd(0x3a);
    for (int k = 0; k < 100; k++) r.raw8(&v[F::ARP_NOTES_D + 2 * k]);
    rd(0x2bf);
    rd(0x3b);
    if (ver > 11) { rd(0x4a); rd(0x4b); rd(0x4c); rd(0x4d); rd(0x4e); }
    if (ver > 12) {
        rd(0x51); rd(0x52); rd(0x50); rd(0x4f);
        if (ver < 17) { v[0x51] = 150; v[0x50] = 20; v[0x4f] = 0; }
    }
    if (ver > 13) { rd(0x3c); rd(0x3d); }
    if (ver > 17) { for (int i = 0x53; i <= 0x5c; i++) rd(i); }
    if (ver > 14) {
        if (!readMWA(r, &v[F::MWA_VCO1]) || !readMWA(r, &v[F::MWA_VCO2]) ||
            !readMWA(r, &v[F::MWA_LFO1]) || !readMWA(r, &v[F::MWA_LFO2])) {
            if (err) *err = "truncated additive data";
            return false;
        }
    }
    if (ver < 20) { v[0] = 0; v[6] = 0; v[0xc] = 0; v[0x13] = 0; v[0x1a] = 0; v[0x29] = 0; v[0x12] = 0; }
    else { rd(0); rd(6); rd(0xc); rd(0x13); rd(0x1a); rd(0x29); rd(0x12); }
    if (!r.ok) { if (err) *err = "truncated sound file"; return false; }
    // plugin trailer: "PROBEX1", count, then (field, value) pairs of the plugin-era fields
    if (r.pos < r.n) {
        const size_t mark = r.pos;
        const std::string tag = r.cstr();
        if (r.ok && tag == "PROBEX1") {
            const int count = r.i32();
            for (int k = 0; k < count && k < 256 && r.ok; k++) {
                const int f = r.i32(), val = r.i32();
                if (!r.ok) break;
                if (f >= F::VCO1_PAN && f <= F::VCO3_PAN) v[f] = val < -100 ? -100 : val > 100 ? 100 : val;
                else if (f >= F::LINK_PAN && f < F::LINK_PAN + 4) v[f] = val != 0 ? 1 : 0;
                else if (f >= F::LINK_VPAN && f < F::LINK_VPAN + 12) v[f] = val != 0 ? 1 : 0;
            }
        }
        r.pos = mark;
        r.ok = true;              // an unreadable trailer never invalidates the sound itself
    }
    // runtime state
    v[F::ARP_PLAYING] = 0; v[F::ARP_STEP] = -1; v[F::MUTE] = 0;
    for (int l = 0; l < 4; l++) { v[F::LINKS + l * LNK::STRIDE + 16] = 0; v[F::LINKS + l * LNK::STRIDE + 17] = 0; }
    std::string keepName = name;
    *this = p;
    name = keepName;
    return true;
}

std::vector<uint8_t> Patch::savePSF() const
{
    // FUN_0042b5e0 (CSyntheDoc::Serialize, storing) - writes SYNLLD2.0
    Writer w;
    w.cstr("SYNLLD2.0");
    auto wr = [&](int idx) { w.i32(v[idx]); };
    for (int i : {1, 2, 3, 4, 5, 7, 8, 9, 10, 0xb, 0xd, 0xe, 0xf, 0x10, 0x11, 0x14, 0x15, 0x16, 0x18, 0x17, 0x19,
                  0x1b, 0x1c, 0x1e, 0x1f, 0x1d, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28,
                  0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36})
        wr(i);
    for (int l = 0; l < 4; l++) {
        int b = F::LINKS + l * LNK::STRIDE;
        for (int o : {0, 1, 2, 3, 4, 8, 9, 10, 11, 12, 13, 5, 6, 7}) wr(b + o);
        w.raw8(&v[b + 16]);
        wr(b + 14);
    }
    wr(0x37); wr(0x38); wr(0x39); wr(0x3a);
    for (int k = 0; k < 100; k++) w.raw8(&v[F::ARP_NOTES_D + 2 * k]);
    wr(0x2bf); wr(0x3b);
    wr(0x4a); wr(0x4b); wr(0x4c); wr(0x4d); wr(0x4e);
    wr(0x51); wr(0x52); wr(0x50); wr(0x4f);
    wr(0x3c); wr(0x3d);
    for (int i = 0x53; i <= 0x5c; i++) wr(i);
    writeMWA(w, &v[F::MWA_VCO1]); writeMWA(w, &v[F::MWA_VCO2]);
    writeMWA(w, &v[F::MWA_LFO1]); writeMWA(w, &v[F::MWA_LFO2]);
    wr(0); wr(6); wr(0xc); wr(0x13); wr(0x1a); wr(0x29); wr(0x12);
    // plugin trailer, only when a plugin-era field differs from its default (plain sounds stay byte-identical)
    bool ext = false;
    for (int f = F::EXT_FIRST; f <= F::EXT_LAST; f++) ext = ext || v[f] != 0;
    if (ext) {
        w.cstr("PROBEX1");
        w.i32(F::EXT_LAST - F::EXT_FIRST + 1);
        for (int f = F::EXT_FIRST; f <= F::EXT_LAST; f++) { w.i32(f); w.i32(v[f]); }
    }
    return w.b;
}

bool Patch::loadPMF(const uint8_t* data, size_t size, int32_t* blk)
{
    Reader r(data, size);
    int32_t tmp[MWA::SIZE];
    memcpy(tmp, blk, sizeof(tmp));
    size_t save = r.pos;
    std::string tag = r.cstr();
    if (!r.ok || tag != "MWA1.0") return false;
    r.pos = save;
    if (!readMWA(r, tmp)) return false;
    memcpy(blk, tmp, sizeof(tmp));
    return true;
}

std::vector<uint8_t> Patch::savePMF(const int32_t* blk)
{
    Writer w;
    writeMWA(w, blk);
    return w.b;
}

} // namespace probe

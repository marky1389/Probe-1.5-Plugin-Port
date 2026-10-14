// PROBE 1.5 engine port - sound patch ("CSyntheDoc" sound struct, PSF format)
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace probe {

// Field indices (int32 slots) of the original 0xd28-byte sound structure.
namespace F {
enum : int {
    VCO1_ROUTE = 0x00, VCO1_WAVE, VCO1_RANGE, VCO1_TUNE, VCO1_FINE, VCO1_LEVEL,
    VCO2_ROUTE = 0x06, VCO2_WAVE, VCO2_RANGE, VCO2_TUNE, VCO2_FINE, VCO2_LEVEL,
    VCO3_ROUTE = 0x0c, VCO3_WAVE, VCO3_RANGE, VCO3_TUNE, VCO3_FINE, VCO3_LEVEL,
    SYNC = 0x12,
    VCF1_ROUTE = 0x13, VCF1_TYPE, VCF1_SLOPE, VCF1_RESO, VCF1_TRACK, VCF1_CUTOFF, VCF1_MODE,
    VCF2_ROUTE = 0x1a, VCF2_TYPE, VCF2_SLOPE, VCF2_TRACK, VCF2_RESO, VCF2_CUTOFF, VCF2_MODE,
    LFO1_WAVE = 0x21, LFO1_FREQ, LFO1_DELAY, LFO1_SYNC,
    LFO2_WAVE = 0x25, LFO2_FREQ, LFO2_DELAY, LFO2_SYNC,
    NOISE_ROUTE = 0x29, NOISE_TYPE, NOISE_LEVEL,
    ADSR1_A = 0x2c, ADSR1_D, ADSR1_S, ADSR1_R,
    ADSR2_A = 0x30, ADSR2_D, ADSR2_S, ADSR2_R,
    DIST_TYPE = 0x34, DIST_POS, DIST_NEG,
    HOLD = 0x37, UNK38, ARP_REC, ARP_PLAY, ARP_TEMPO,
    LEVEL = 0x3c, PAN, MUTE,
    RING_VCO1_D = 0x40, RING_VCO2_D = 0x42, RING_VCF1_D = 0x44, RING_VCF2_D = 0x46, RING_VCA_D = 0x48, // runtime doubles
    DLY_TIME = 0x4a, DLY_LEVEL, DLY_MODLEV, DLY_MODFREQ, DLY_TYPE,
    REV_ON = 0x4f, REV_LEVEL, REV_TIME,
    PORTA = 0x52,
    CV_FIRST = 0x53,                   // 10 audio-input (CV) settings 0x53..0x5c
    CV_F2V = 0x54, CV_ADSR1 = 0x58, CV_ADSR2 = 0x59,
    MWA_LFO1 = 0x5e, MWA_LFO2 = 0xb2, MWA_VCO1 = 0x106, MWA_VCO2 = 0x15a,  // 0x54 ints each
    LINKS = 0x1ae,                      // 4 x 0x12 ints
    ARP_NOTES_D = 0x1f6,                // 100 doubles
    ARP_STEP = 0x2be, ARP_COUNT = 0x2bf, ARP_START = 0x2c0, ARP_ROOT_D = 0x2c2, ARP_PLAYING = 0x2c4,
    // plugin-era sound fields in the tail the original never uses or saves; .psf files carry them in a
    // trailer after the original data ("PROBEX1"), which PROBE 1.5 ignores
    VCO1_PAN = 0x2d0, VCO2_PAN, VCO3_PAN,             // -100 (left) .. 100 (right)
    LINK_PAN = 0x2d4,                                  // + link 0..3: master PAN destination (all VCOs, 0/1)
    LINK_VPAN = 0x2d8,                                 // + link * 3 + VCO 0..2: PAN 1 / 2 / 3 destination (CLv6)
    EXT_FIRST = 0x2d0, EXT_LAST = 0x2e3,
    NUM = 0x34a
};
}
// MWA (additive) block offsets (ints, relative to block start)
namespace MWA { enum : int { SLOT1_D = 0, SLOT2_D = 0x28, MODSRC = 0x50, CURSLOT = 0x51, LEVEL_D = 0x52, SIZE = 0x54 }; }
// link slot offsets
namespace LNK { enum : int { S_LFO1 = 0, S_LFO2, S_VCO3, S_ADSR1, S_ADSR2, M_CTL1, M_VELO, M_AFTO,
                             D_VCO1, D_VCO2, D_VCO3, D_VCF1, D_VCF2, D_VCA, AMOUNT, PAD, VALUE_D, STRIDE = 0x12 }; }

struct Patch {
    int32_t v[F::NUM];
    std::string name = "Untitled";

    Patch() { setDefault(); }
    int& operator[](int i) { return v[i]; }
    int operator[](int i) const { return v[i]; }
    double getD(int i) const { double d; memcpy(&d, &v[i], 8); return d; }
    void setD(int i, double d) { memcpy(&v[i], &d, 8); }
    double mwaH(int block, int slot, int h) const { return getD(block + (slot ? MWA::SLOT2_D : MWA::SLOT1_D) + 2 * h); }
    void setMwaH(int block, int slot, int h, double d) { setD(block + (slot ? MWA::SLOT2_D : MWA::SLOT1_D) + 2 * h, d); }
    int& link(int l, int f) { return v[F::LINKS + l * LNK::STRIDE + f]; }
    int link(int l, int f) const { return v[F::LINKS + l * LNK::STRIDE + f]; }

    void setDefault();                    // FUN_0042ce00 "new sound"
    static void mwaDefault(int32_t* blk); // FUN_0041e2c0

    // PSF (MFC CArchive "SYNLLDx.y") I/O
    bool loadPSF(const uint8_t* data, size_t size, std::string* err = nullptr);
    std::vector<uint8_t> savePSF() const;   // writes SYNLLD2.0
    // PMF (MWA1.0 harmonic set) for one additive block
    static bool loadPMF(const uint8_t* data, size_t size, int32_t* blk);
    static std::vector<uint8_t> savePMF(const int32_t* blk);
};

} // namespace probe

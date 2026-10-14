// PROBE plugin - parameter table
#include "Params.h"

namespace probe {

namespace {
const char* const kRoute[]     = {"A", "B"};
const char* const kVcoWave[]   = {"Sine", "Triangle", "Saw Down", "Saw Up", "Square", "Pulse Width", "Additive", "Audio In"};
const char* const kVco3Wave[]  = {"Sine", "Triangle", "Saw Down", "Saw Up", "Square", "Pulse Width", "Audio In"};
const char* const kRange[]     = {"32'", "16'", "8'", "4'", "2'"};
const char* const kOffOn[]     = {"Off", "On"};
const char* const kVcfType[]   = {"Off", "Low Pass", "High Pass"};
const char* const kSlope[]     = {"6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct"};
const char* const kVcfMode[]   = {"Frequency", "Resonance", "Both"};
const char* const kLfoWave[]   = {"Sine", "Triangle", "Saw Down", "Saw Up", "Square", "Additive", "Random", "Audio In"};
const char* const kNoise[]     = {"Off", "White", "Pink", "Brown"};
const char* const kDelay[]     = {"Off", "Long + Feedback", "Long", "Short + Feedback", "Short"};
const char* const kDist[]      = {"Off", "Algorithm 1", "Algorithm 2"};
const char* const kLblLinkSrc[]   = {"None", "LFO I", "LFO II", "VCO III (ring)", "ADSR I", "ADSR II"};
const char* const kLblLinkMidi[]  = {"None", "Mod Wheel", "Velocity", "Aftertouch"};
const char* const kLblArpSync[]   = {"Panel TEMPO (bpm)", "Host tempo"};

#define FLD(sym, name, sh, f, lo, hi, lab, unit) {sym, name, sh, kField, f, 0, lo, hi, 0, lab, true, unit}
#define LINK(n) \
    {"link" #n "_source", "Link " #n " Source", "L" #n " Src", kLinkSource, n - 1, 0, 0, 5, 0, kLblLinkSrc, true, ""}, \
    {"link" #n "_midi", "Link " #n " MIDI", "L" #n " MIDI", kLinkMidi, n - 1, 0, 0, 3, 0, kLblLinkMidi, true, ""}, \
    {"link" #n "_vco1", "Link " #n " > VCO I", "L" #n " VCO1", kLinkDest, n - 1, 0, 0, 1, 0, kOffOn, true, ""}, \
    {"link" #n "_vco2", "Link " #n " > VCO II", "L" #n " VCO2", kLinkDest, n - 1, 1, 0, 1, 0, kOffOn, true, ""}, \
    {"link" #n "_vco3", "Link " #n " > VCO III", "L" #n " VCO3", kLinkDest, n - 1, 2, 0, 1, 0, kOffOn, true, ""}, \
    {"link" #n "_vcf1", "Link " #n " > VCF I", "L" #n " VCF1", kLinkDest, n - 1, 3, 0, 1, 0, kOffOn, true, ""}, \
    {"link" #n "_vcf2", "Link " #n " > VCF II", "L" #n " VCF2", kLinkDest, n - 1, 4, 0, 1, 0, kOffOn, true, ""}, \
    {"link" #n "_vca", "Link " #n " > VCA", "L" #n " VCA", kLinkDest, n - 1, 5, 0, 1, 0, kOffOn, true, ""}, \
    {"link" #n "_amount", "Link " #n " Amount", "L" #n " Amt", kField, F::LINKS + (n - 1) * LNK::STRIDE + LNK::AMOUNT, 0, -100, 100, 0, nullptr, true, "%"}

const ParamInfo kParams[kParamCount] = {
    // VCO I
    FLD("vco1_route",  "VCO I Route",   "VCO1 Rt",  F::VCO1_ROUTE, 0, 1, kRoute, ""),
    FLD("vco1_wave",   "VCO I Wave",    "VCO1 Wav", F::VCO1_WAVE, 0, 7, kVcoWave, ""),
    FLD("vco1_range",  "VCO I Range",   "VCO1 Rng", F::VCO1_RANGE, 0, 4, kRange, ""),
    FLD("vco1_coarse", "VCO I Coarse",  "VCO1 Crs", F::VCO1_TUNE, -12, 12, nullptr, "st"),
    FLD("vco1_fine",   "VCO I Fine",    "VCO1 Fin", F::VCO1_FINE, -100, 100, nullptr, "ct"),
    FLD("vco1_level",  "VCO I Level",   "VCO1 Lvl", F::VCO1_LEVEL, 0, 999, nullptr, ""),
    // VCO II
    FLD("vco2_route",  "VCO II Route",  "VCO2 Rt",  F::VCO2_ROUTE, 0, 1, kRoute, ""),
    FLD("vco2_wave",   "VCO II Wave",   "VCO2 Wav", F::VCO2_WAVE, 0, 7, kVcoWave, ""),
    FLD("vco2_range",  "VCO II Range",  "VCO2 Rng", F::VCO2_RANGE, 0, 4, kRange, ""),
    FLD("vco2_coarse", "VCO II Coarse", "VCO2 Crs", F::VCO2_TUNE, -12, 12, nullptr, "st"),
    FLD("vco2_fine",   "VCO II Fine",   "VCO2 Fin", F::VCO2_FINE, -100, 100, nullptr, "ct"),
    FLD("vco2_level",  "VCO II Level",  "VCO2 Lvl", F::VCO2_LEVEL, 0, 999, nullptr, ""),
    // VCO III
    FLD("vco3_route",  "VCO III Route", "VCO3 Rt",  F::VCO3_ROUTE, 0, 1, kRoute, ""),
    FLD("vco3_wave",   "VCO III Wave",  "VCO3 Wav", F::VCO3_WAVE, 0, 6, kVco3Wave, ""),
    FLD("vco3_range",  "VCO III Range", "VCO3 Rng", F::VCO3_RANGE, 0, 4, kRange, ""),
    FLD("vco3_coarse", "VCO III Coarse","VCO3 Crs", F::VCO3_TUNE, -12, 12, nullptr, "st"),
    FLD("vco3_fine",   "VCO III Fine",  "VCO3 Fin", F::VCO3_FINE, -100, 100, nullptr, "ct"),
    FLD("vco3_level",  "VCO III Level", "VCO3 Lvl", F::VCO3_LEVEL, 0, 999, nullptr, ""),
    FLD("vco3_sync",   "VCO III Sync to VCO I", "VCO3 Syn", F::SYNC, 0, 1, kOffOn, ""),
    // VCF I
    FLD("vcf1_route",  "VCF I Route",   "VCF1 Rt",  F::VCF1_ROUTE, 0, 1, kRoute, ""),
    FLD("vcf1_type",   "VCF I Type",    "VCF1 Typ", F::VCF1_TYPE, 0, 2, kVcfType, ""),
    FLD("vcf1_slope",  "VCF I Slope",   "VCF1 Slp", F::VCF1_SLOPE, 0, 3, kSlope, ""),
    FLD("vcf1_reso",   "VCF I Resonance", "VCF1 Res", F::VCF1_RESO, 0, 100, nullptr, "%"),
    FLD("vcf1_track",  "VCF I Key Track", "VCF1 Trk", F::VCF1_TRACK, 0, 200, nullptr, "%"),
    FLD("vcf1_cutoff", "VCF I Cutoff",  "VCF1 Cut", F::VCF1_CUTOFF, 0, 999, nullptr, ""),
    FLD("vcf1_mode",   "VCF I Mod Mode","VCF1 Mod", F::VCF1_MODE, 0, 2, kVcfMode, ""),
    // VCF II
    FLD("vcf2_route",  "VCF II Route",  "VCF2 Rt",  F::VCF2_ROUTE, 0, 1, kRoute, ""),
    FLD("vcf2_type",   "VCF II Type",   "VCF2 Typ", F::VCF2_TYPE, 0, 2, kVcfType, ""),
    FLD("vcf2_slope",  "VCF II Slope",  "VCF2 Slp", F::VCF2_SLOPE, 0, 3, kSlope, ""),
    FLD("vcf2_reso",   "VCF II Resonance", "VCF2 Res", F::VCF2_RESO, 0, 100, nullptr, "%"),
    FLD("vcf2_track",  "VCF II Key Track", "VCF2 Trk", F::VCF2_TRACK, 0, 200, nullptr, "%"),
    FLD("vcf2_cutoff", "VCF II Cutoff", "VCF2 Cut", F::VCF2_CUTOFF, 0, 999, nullptr, ""),
    FLD("vcf2_mode",   "VCF II Mod Mode","VCF2 Mod", F::VCF2_MODE, 0, 2, kVcfMode, ""),
    // LFO I / II
    FLD("lfo1_wave",   "LFO I Wave",    "LFO1 Wav", F::LFO1_WAVE, 0, 7, kLfoWave, ""),
    FLD("lfo1_freq",   "LFO I Frequency", "LFO1 Frq", F::LFO1_FREQ, 1, 999, nullptr, "bpm"),
    FLD("lfo1_delay",  "LFO I Delay",   "LFO1 Dly", F::LFO1_DELAY, 0, 100, nullptr, ""),
    FLD("lfo1_sync",   "LFO I Key Sync","LFO1 Syn", F::LFO1_SYNC, 0, 1, kOffOn, ""),
    FLD("lfo2_wave",   "LFO II Wave",   "LFO2 Wav", F::LFO2_WAVE, 0, 7, kLfoWave, ""),
    FLD("lfo2_freq",   "LFO II Frequency", "LFO2 Frq", F::LFO2_FREQ, 1, 999, nullptr, "bpm"),
    FLD("lfo2_delay",  "LFO II Delay",  "LFO2 Dly", F::LFO2_DELAY, 0, 100, nullptr, ""),
    FLD("lfo2_sync",   "LFO II Key Sync","LFO2 Syn", F::LFO2_SYNC, 0, 1, kOffOn, ""),
    // Noise
    FLD("noise_route", "Noise Route",   "Nse Rt",   F::NOISE_ROUTE, 0, 1, kRoute, ""),
    FLD("noise_type",  "Noise Type",    "Nse Typ",  F::NOISE_TYPE, 0, 3, kNoise, ""),
    FLD("noise_level", "Noise Level",   "Nse Lvl",  F::NOISE_LEVEL, 0, 999, nullptr, ""),
    // ADSR I / II
    FLD("adsr1_attack",  "ADSR I Attack",  "ADSR1 A", F::ADSR1_A, 0, 999, nullptr, ""),
    FLD("adsr1_decay",   "ADSR I Decay",   "ADSR1 D", F::ADSR1_D, 0, 999, nullptr, ""),
    FLD("adsr1_sustain", "ADSR I Sustain", "ADSR1 S", F::ADSR1_S, 0, 999, nullptr, ""),
    FLD("adsr1_release", "ADSR I Release", "ADSR1 R", F::ADSR1_R, 0, 999, nullptr, ""),
    FLD("adsr2_attack",  "ADSR II Attack", "ADSR2 A", F::ADSR2_A, 0, 999, nullptr, ""),
    FLD("adsr2_decay",   "ADSR II Decay",  "ADSR2 D", F::ADSR2_D, 0, 999, nullptr, ""),
    FLD("adsr2_sustain", "ADSR II Sustain","ADSR2 S", F::ADSR2_S, 0, 999, nullptr, ""),
    FLD("adsr2_release", "ADSR II Release","ADSR2 R", F::ADSR2_R, 0, 999, nullptr, ""),
    // General
    FLD("hold",        "Hold",          "Hold",     F::HOLD, 0, 1, kOffOn, ""),
    FLD("arp_mem",     "Arpeggiator Mem (record)", "Arp Mem", F::ARP_REC, 0, 1, kOffOn, ""),
    FLD("arp_start",   "Arpeggiator Start", "Arp Run", F::ARP_PLAY, 0, 1, kOffOn, ""),
    FLD("arp_tempo",   "Arpeggiator Tempo", "Arp Tmp", F::ARP_TEMPO, 1, 999, nullptr, "bpm"),
    FLD("portamento",  "Portamento",    "Porta",    F::PORTA, 0, 100, nullptr, ""),
    FLD("level",       "Level",         "Level",    F::LEVEL, 0, 100, nullptr, ""),
    FLD("pan",         "Pan",           "Pan",      F::PAN, -100, 100, nullptr, ""),
    FLD("mute",        "Mute",          "Mute",     F::MUTE, 0, 1, kOffOn, ""),
    // Effects
    FLD("delay_type",  "Delay Type",    "Dly Typ",  F::DLY_TYPE, 0, 4, kDelay, ""),
    FLD("delay_time",  "Delay Time",    "Dly Tim",  F::DLY_TIME, 1, 999, nullptr, ""),
    FLD("delay_level", "Delay Level",   "Dly Lvl",  F::DLY_LEVEL, 0, 100, nullptr, "%"),
    FLD("delay_mod_level", "Delay Mod Level", "Dly MLv", F::DLY_MODLEV, 0, 100, nullptr, "%"),
    FLD("delay_mod_freq",  "Delay Mod Frequency", "Dly MFq", F::DLY_MODFREQ, 1, 999, nullptr, "bpm"),
    FLD("reverb_on",   "Reverb",        "Rev On",   F::REV_ON, 0, 1, kOffOn, ""),
    FLD("reverb_time", "Reverb Time",   "Rev Tim",  F::REV_TIME, 1, 500, nullptr, "ms"),
    FLD("reverb_level","Reverb Balance","Rev Bal",  F::REV_LEVEL, 0, 100, nullptr, "%"),
    FLD("dist_type",   "Distortion",    "Dist",     F::DIST_TYPE, 0, 2, kDist, ""),
    FLD("dist_pos",    "Distortion Pos Level", "Dist +", F::DIST_POS, -20, 20, nullptr, ""),
    FLD("dist_neg",    "Distortion Neg Level", "Dist -", F::DIST_NEG, -20, 20, nullptr, ""),
    // Links
    LINK(1), LINK(2), LINK(3), LINK(4),
    // globals
    {"gene_pitch",  "Gene. Pitch (master tune)", "Tune", kGlobalTune, 0, 0, -100, 100, 0, nullptr, true, ""},
    {"polyphony",   "Polyphony",     "Voices",   kPolyphony, 0, 0, 1, 16, 8, nullptr, false, ""},
    {"low_latency", "Follow Host Buffer (low latency)", "HostBuf", kLowLatency, 0, 0, 0, 1, 1, kOffOn, false, ""},
    {"output_clip", "Output Clip (original)", "Clip", kOutputClip, 0, 0, 0, 1, 1, kOffOn, false, ""},
    {"delay_glide", "Delay Time Smoothing", "DlyGlide", kDelayGlide, 0, 0, 0, 1, 1, kOffOn, false, ""},
    // CLv5: VCO panning (active when "VCO panning" is switched on in PARM)
    FLD("vco1_pan",    "VCO I Pan",     "VCO1 Pan", F::VCO1_PAN, -100, 100, nullptr, ""),
    FLD("vco2_pan",    "VCO II Pan",    "VCO2 Pan", F::VCO2_PAN, -100, 100, nullptr, ""),
    FLD("vco3_pan",    "VCO III Pan",   "VCO3 Pan", F::VCO3_PAN, -100, 100, nullptr, ""),
    FLD("link1_pan",   "Link 1 > Master Pan",  "L1 Pan",   F::LINK_PAN + 0, 0, 1, kOffOn, ""),
    FLD("link2_pan",   "Link 2 > Master Pan",  "L2 Pan",   F::LINK_PAN + 1, 0, 1, kOffOn, ""),
    FLD("link3_pan",   "Link 3 > Master Pan",  "L3 Pan",   F::LINK_PAN + 2, 0, 1, kOffOn, ""),
    FLD("link4_pan",   "Link 4 > Master Pan",  "L4 Pan",   F::LINK_PAN + 3, 0, 1, kOffOn, ""),
    {"vco_pan_on",  "Enable Panning", "PanOn", kVcoPanOn, 0, 0, 0, 1, 0, kOffOn, false, ""},
    {"dc_block",    "DC Offset Protection", "DC Block", kDcBlock, 0, 0, 0, 1, 1, kOffOn, false, ""},
    {"arp_sync",    "Arpeggiator Tempo Source", "Arp Sync", kArpSync, 0, 0, 0, 1, 1, kLblArpSync, false, ""},
    // CLv6
    {"poly_mode",   "POLY (one voice per key)", "POLY", kPolyMode, 0, 0, 0, 1, 0, kOffOn, false, ""},
    // CLv6: per-VCO PAN destinations of the links (Pan 1 / 2 / 3)
    FLD("link1_pan1",  "Link 1 > Pan 1", "L1 Pan1",  F::LINK_VPAN + 0, 0, 1, kOffOn, ""),
    FLD("link1_pan2",  "Link 1 > Pan 2", "L1 Pan2",  F::LINK_VPAN + 1, 0, 1, kOffOn, ""),
    FLD("link1_pan3",  "Link 1 > Pan 3", "L1 Pan3",  F::LINK_VPAN + 2, 0, 1, kOffOn, ""),
    FLD("link2_pan1",  "Link 2 > Pan 1", "L2 Pan1",  F::LINK_VPAN + 3, 0, 1, kOffOn, ""),
    FLD("link2_pan2",  "Link 2 > Pan 2", "L2 Pan2",  F::LINK_VPAN + 4, 0, 1, kOffOn, ""),
    FLD("link2_pan3",  "Link 2 > Pan 3", "L2 Pan3",  F::LINK_VPAN + 5, 0, 1, kOffOn, ""),
    FLD("link3_pan1",  "Link 3 > Pan 1", "L3 Pan1",  F::LINK_VPAN + 6, 0, 1, kOffOn, ""),
    FLD("link3_pan2",  "Link 3 > Pan 2", "L3 Pan2",  F::LINK_VPAN + 7, 0, 1, kOffOn, ""),
    FLD("link3_pan3",  "Link 3 > Pan 3", "L3 Pan3",  F::LINK_VPAN + 8, 0, 1, kOffOn, ""),
    FLD("link4_pan1",  "Link 4 > Pan 1", "L4 Pan1",  F::LINK_VPAN + 9, 0, 1, kOffOn, ""),
    FLD("link4_pan2",  "Link 4 > Pan 2", "L4 Pan2",  F::LINK_VPAN + 10, 0, 1, kOffOn, ""),
    FLD("link4_pan3",  "Link 4 > Pan 3", "L4 Pan3",  F::LINK_VPAN + 11, 0, 1, kOffOn, ""),
};
#undef FLD
#undef LINK

static_assert(sizeof(kParams) / sizeof(kParams[0]) == kParamCount, "parameter table size");
} // namespace

int paramCount() { return kParamCount; }
const ParamInfo& paramInfo(int index) { return kParams[index]; }

int paramIndexForField(int field)
{
    for (int i = 0; i < kParamCount; i++)
        if (kParams[i].kind == kField && kParams[i].field == field) return i;
    return -1;
}

int paramGet(const Patch& p, int index)
{
    const ParamInfo& pi = kParams[index];
    switch (pi.kind) {
    case kField:
        return p[pi.field];
    case kLinkSource:
        for (int s = 0; s < 5; s++) if (p.link(pi.field, LNK::S_LFO1 + s) == 1) return s + 1;
        return 0;
    case kLinkMidi:
        for (int s = 0; s < 3; s++) if (p.link(pi.field, LNK::M_CTL1 + s) == 1) return s + 1;
        return 0;
    case kLinkDest:
        return p.link(pi.field, LNK::D_VCO1 + pi.sub) == 1 ? 1 : 0;
    default:
        return pi.def;
    }
}

void paramSet(Patch& p, int index, int value)
{
    const ParamInfo& pi = kParams[index];
    if (value < pi.minimum) value = pi.minimum;
    if (value > pi.maximum) value = pi.maximum;
    switch (pi.kind) {
    case kField:
        p[pi.field] = value;
        break;
    case kLinkSource:
        for (int s = 0; s < 5; s++) p.link(pi.field, LNK::S_LFO1 + s) = (value == s + 1) ? 1 : 0;
        break;
    case kLinkMidi:
        for (int s = 0; s < 3; s++) p.link(pi.field, LNK::M_CTL1 + s) = (value == s + 1) ? 1 : 0;
        break;
    case kLinkDest:
        p.link(pi.field, LNK::D_VCO1 + pi.sub) = value ? 1 : 0;
        break;
    default:
        break;
    }
}

} // namespace probe

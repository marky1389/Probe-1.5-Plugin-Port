// PROBE plugin - parameter table (shared by DSP and UI)
#pragma once
#include "../src/engine/patch.h"
#include <cstdint>

namespace probe {

enum ParamKind : uint8_t {
    kField,        // plain integer sound field
    kLinkSource,   // enum over the 5 exclusive source flags of a link
    kLinkMidi,     // enum over the 3 exclusive MIDI-modifier flags of a link
    kLinkDest,     // one destination toggle of a link
    kGlobalTune,   // GENE. PITCH (engine global)
    kPolyphony,    // number of voices (plugin setting)
    kLowLatency,   // run without the one-block lookahead
    kOutputClip,   // the original +-0.99 output clip
    kDelayGlide,   // smooth delay-time changes (DAW automation)
    kVcoPanOn,     // plugin addition: VCO I/II/III panning and the PAN link destination
    kDcBlock,      // plugin addition: DC offset protection after the effects
    kArpSync,      // plugin addition: arpeggiator TEMPO as a note value of the host tempo (0 = the original)
    kPolyMode,     // plugin addition: POLY button (one voice per key over all voices)
};

struct ParamInfo {
    const char* symbol;
    const char* name;
    const char* shortName;
    ParamKind kind;
    int field;            // sound field (kField), link index (link kinds)
    int sub;              // destination index for kLinkDest
    int minimum, maximum, def;
    const char* const* labels;   // enumeration labels (nullptr for numbers)
    bool automatable;
    const char* unit;
};

int paramCount();
const ParamInfo& paramInfo(int index);
int paramIndexForField(int field);       // -1 when the field is not exposed directly
inline bool isGlobalKind(ParamKind k) { return k >= kGlobalTune; }
// PARM settings (kept in the user's settings file, not in sounds)
inline bool isSettingKind(ParamKind k) { return k >= kPolyphony; }

// read/write a parameter against a patch (link kinds touch several fields)
int  paramGet(const Patch& p, int index);
void paramSet(Patch& p, int index, int value);   // raw write without engine side effects

// global non-patch parameters
enum : int {
    kParamGlobalTune = 107,
    kParamPolyphony,
    kParamLowLatency,
    kParamOutputClip,
    kParamDelayGlide,
    // CLv5 additions (appended so the indices of earlier versions stay)
    kParamVco1Pan,          // 112..114: VCO I / II / III pan (sound fields)
    kParamVco2Pan,
    kParamVco3Pan,
    kParamLink1Pan,         // 115..118: PAN destination of links 1..4 (sound fields)
    kParamLink2Pan,
    kParamLink3Pan,
    kParamLink4Pan,
    kParamVcoPanOn,         // 119: settings
    kParamDcBlock,
    kParamArpSync,
    // CLv6 additions
    kParamPolyMode,         // 122: POLY button
    kParamLinkVPan,         // 123..134: link 1..4 > Pan 1 / 2 / 3 (sound fields, index + link * 3 + VCO)
    kParamCount = kParamLinkVPan + 12
};

// PARM preferences every PROBE follows (projects and hosts do not change them, see Settings.h)
inline bool isGlobalPrefKind(ParamKind k) { return k == kLowLatency || k == kOutputClip || k == kDelayGlide || k == kDcBlock; }

} // namespace probe

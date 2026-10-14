// PROBE GUI - theme editor model: hue / saturation / brightness / contrast per part of the panel
#pragma once
#include "Graphics.h"
#include <string>
#include <vector>

namespace probe { namespace gui {

enum ThemePart {
    kTpAll = 0,       // applied on top of every other part
    kTpPanels,        // section panels, side strips, the sound tab, the additive window body
    kTpControls,      // sliders, buttons, switches, spin buttons
    kTpDisplays,      // LCD / LED digit and icon displays
    kTpLeds,          // LED matrices, LFO / arpeggiator / CPU lights, level meter
    kTpKeyboard,      // test keyboard and its note dots
    kTpWindows,       // window frames, captions, dialogs, menus, editor windows
    kTpCount
};

struct ThemeAdjust {
    int hue = 0;        // -180 .. 180 degrees
    int sat = 100;      // 0 .. 300 %
    int bright = 0;     // -100 .. 100
    int contrast = 0;   // -100 .. 100
    bool identity() const { return hue == 0 && sat == 100 && bright == 0 && contrast == 0; }
    bool operator==(const ThemeAdjust& o) const { return hue == o.hue && sat == o.sat && bright == o.bright && contrast == o.contrast; }
    bool operator!=(const ThemeAdjust& o) const { return !(*this == o); }
};

struct Theme {
    ThemeAdjust part[kTpCount];

    bool identity() const;
    bool operator==(const Theme& o) const;
    bool operator!=(const Theme& o) const { return !(*this == o); }
    // colour of `part`, then the global adjustment; untouched when both are neutral
    uint32_t apply(int p, uint32_t rgb) const;
    void applyImage(Image& img, int p) const;
    void applyRegion(Image& img, int p, int x0, int y0, int x1, int y1) const;

    std::string serialize() const;            // "h,s,b,c/h,s,b,c/..." (kTpCount groups)
    bool parse(const std::string& s);         // false (theme unchanged) when malformed

    static const char* partName(int p);
    static int presetCount();
    static const char* presetName(int i);
    static Theme preset(int i);
    int matchingPreset() const;               // -1 = custom
};

// one adjustment on its own (used by the editor's preview swatches)
uint32_t adjustColor(uint32_t rgb, const ThemeAdjust& a);

}} // namespace probe::gui

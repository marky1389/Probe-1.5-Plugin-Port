// PROBE GUI - the LLDCtrl control class (FUN_0040fd10 and its paint routines)
#pragma once
#include "Graphics.h"

namespace probe { namespace gui {

// control types of the original
enum CtlType {
    kCtlLcd = 1,        // 3-digit LCD with spin buttons
    kCtlIcon = 2,       // LCD icon with spin buttons
    kCtlSlider = 3,     // fader 25x98
    kCtlButton = 4,     // small push button (AS)
    kCtlLedButton = 5,  // push button with LED and label
    kCtlLedMatrix = 6,  // column of LEDs
    kCtlSmallSlider = 7,
    kCtlThinSlider = 8, // additive harmonic slider
    kCtlMenuButton = 9, // labelled push button (additive window)
    kCtlSwitch = 12     // A/B switch
};

struct Ctl {
    int type = 0, id = 0;
    int x = 0, y = 0, w = 0, h = 0;   // rectangle in its window
    int minV = 0, maxV = 0;           // +0xec / +0xe8
    const int* labels = nullptr;      // +0xf8 display table
    int style = 0;                    // label index (LED / menu buttons)
    int count = 0;                    // LED matrix size
    int labelW = 0;                   // plugin-era wide LED button: width of its own label image (B)
    bool exclusive = false;           // LED matrix exclusivity (+0xf0)
    bool strip = false;               // plugin-era control in the tab strip (painted after the strip)
    int value = 0;                    // current value (synced by the owner before painting)
    int fracNum = 0, fracDen = 0;     // LCD: show the note value num/den instead of the value (fracDen > 0)
    int leds[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    // binding (owner specific)
    int param = -1, special = -1, link = 0, ledKind = 0, localValue = 0;
    // bitmaps
    Image A, B, C;
    // runtime
    int spin = 0, repeatMs = 0, repeatLeft = 0;
    int dragY = 0, dragVal = 0;
    int dragPix = 0;                  // slider: knob pixel when the drag (re)started
    bool dragFine = false;            // the drag runs in fine steps (shift held)
    bool editing = false;

    bool hit(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

// FUN_0040fd10: load and composite the bitmaps of a control placed at (x, y) of its window;
// bgx/bgy is the matching position on the background image
void buildCtl(Ctl& c, const Scheme& s, const Background& bg, int bgx, int bgy);
// Plugin-era LED button wider than the original 28 px (the MATRIX button): built from bitmap 157 with
// its middle columns repeated, carrying its own label image (composed from the glyphs of bitmap 158)
void buildWideLedButton(Ctl& c, const Scheme& s, const Background& bg, int bgx, int bgy, int width, Image label);
// a label for an LED button spelled with the glyphs of bitmap 158 (see Controls.cpp for the letters)
Image composeButtonLabel(const Scheme& s, const char* text, int width);
// FUN_004113c0
void ctlKnobRect(const Ctl& c, int& kx, int& ky, int& kw, int& kh);
int ctlTrackLength(const Ctl& c);
// slider value <-> knob pixel above the bottom of the travel (0 .. track length), as the knob is drawn;
// ctlSliderValue gives the largest value drawn at that pixel, so the bottom pixel is exactly the
// minimum and the top pixel exactly the maximum
int ctlSliderPixel(const Ctl& c, int value);
int ctlSliderValue(const Ctl& c, int pixel);
// paint routines (FUN_004129b0, FUN_004121a0, FUN_00411530, FUN_00411e70, FUN_00411a40, FUN_00411f70,
// FUN_00411c50, FUN_00411f10); `pressed` = the control holds the mouse capture
void paintCtl(Image& out, const Ctl& c, const Scheme& s, bool pressed);

}} // namespace probe::gui

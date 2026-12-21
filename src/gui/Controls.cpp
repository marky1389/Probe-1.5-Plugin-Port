// PROBE GUI - the LLDCtrl control class (FUN_0040fd10 and its paint routines)
#include "Controls.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace probe { namespace gui {

namespace {
constexpr int kSlashX = 140;          // the "/" glyph appended to the LCD digit strip (bitmap 134)

// Bitmap 134 with one more glyph, "/", for note values on the displays: a two-pixel diagonal in the
// colour of a lit segment on the display's own background, so the mapping and smoothing of the digits
// give it their look on both the LCD and the LED displays. (The strip stays a multiple of 4 pixels wide.)
const Image& digitStrip()
{
    static const Image strip = [] {
        const Image& raw = rawBitmap(134);
        Image im(raw.w + 12, raw.h, raw.get(0, 0));
        blit(im, 0, 0, raw, 0, 0, raw.w, raw.h);
        constexpr uint32_t lit = 0xff0000;
        for (int y = 1; y <= 14; y++) {
            const int x0 = (int)(8.5 - (double)(y - 1) * 6.0 / 13.0);
            im.set(kSlashX + x0, y, lit);
            im.set(kSlashX + x0 - 1, y, lit);
        }
        return im;
    }();
    return strip;
}
} // namespace

void buildCtl(Ctl& c, const Scheme& s, const Background& bg, int bgx, int bgy)
{
    uint32_t key = 0x008080 | 0x01000000;
    auto comp = [&](int bmp, int fx, int fy) {
        Image im = mappedBitmap(bmp, s.map, s.mapCount);
        compositeOnBackground(im, bg, bgx, bgy, fx, fy, key);
        return im;
    };
    auto src = [&](int bmp) -> const Image& { return bmp == 134 ? digitStrip() : rawBitmap(bmp); };
    auto digits = [&](int bmp) {   // FUN_0040fbd0 (registry clr_digit = 1, the default): black LCD + smoothing
        const ColorMapEntry m[5] = {{0x000000, s.gray}, {0x800000, s.gray}, {0xff0000, 0x000000},
                                    {0x008000, s.gray}, {0x00ff00, 0x000000}};
        Image im = mapImage(src(bmp), m, 5);
        smoothImage(im);
        return im;
    };
    auto ledDigits = [&](int bmp) {   // FUN_0040faf0: LED displays keep the red / green segments, smoothed
        Image im = mapImage(src(bmp), s.map, s.mapCount);
        smoothImage(im);
        return im;
    };
    switch (c.type) {
    case kCtlLcd:   // FUN_0040fd10 case 1: digits 134 on display 211 (LCD) or 219 (LED)
        c.A = mappedBitmap(137, s.map, s.mapCount);
        c.B = s.led ? ledDigits(134) : digits(134);
        c.C = comp(s.led ? 219 : 211, 1, 1);
        c.w = c.C.w; c.h = c.C.h;
        break;
    case kCtlIcon:  // case 2: icons 136 on display 211 (LCD) or 179 (LED)
        c.A = mappedBitmap(137, s.map, s.mapCount);
        c.B = s.led ? ledDigits(136) : digits(136);
        c.C = comp(s.led ? 179 : 211, 1, 1);
        c.w = c.C.w; c.h = c.C.h;
        break;
    case kCtlSlider:
        c.A = comp(139, 1, 1);
        c.B = comp(140, 1, 1);
        c.w = c.B.w; c.h = c.B.h;
        break;
    case kCtlButton:
        c.A = comp(138, 1, 3);
        c.w = c.A.w; c.h = c.A.h / 3;
        break;
    case kCtlLedButton:
        c.A = comp(157, 1, 4);
        c.B = mappedBitmap(158, s.map, s.mapCount);
        c.w = c.A.w; c.h = c.A.h / 4;
        break;
    case kCtlLedMatrix:
        c.A = comp(c.maxV != 0 ? 0xef : 0xee, 2, 1);
        c.w = 9; c.h = c.count * 9;
        break;
    case kCtlSmallSlider:
        c.A = comp(218, 1, 1);
        c.B = comp(168, 1, 1);
        c.w = c.B.w; c.h = c.B.h;
        break;
    case kCtlThinSlider:
        c.A = comp(171, 1, 1);
        c.B = comp(170, 1, 1);
        c.w = c.B.w; c.h = c.B.h;
        break;
    case kCtlMenuButton:
        c.A = comp(173, 1, 2);
        c.B = mappedBitmap(172, s.map, s.mapCount);
        c.w = c.A.w; c.h = c.A.h / 2;
        break;
    case kCtlSwitch:
        c.A = comp(241, 1, 2);
        c.w = c.A.w; c.h = c.A.h / 2;
        break;
    }
}

void buildWideLedButton(Ctl& c, const Scheme& s, const Background& bg, int bgx, int bgy, int width, Image label)
{
    // Repeat a two-column period from the middle of the button (columns 13/14), so the dotted edges
    // keep their alternating pattern and the LED and label strip simply get longer.
    const Image src = mappedBitmap(157, s.map, s.mapCount);
    int extra = std::max(0, width - src.w);
    extra -= extra & 1;
    Image im(src.w + extra, src.h, 0);
    constexpr int mid = 13;
    for (int y = 0; y < src.h; y++)
        for (int x = 0; x < im.w; x++) {
            const int sx = x < mid ? x : x < mid + extra ? mid + ((x - mid) & 1) : x - extra;
            im.set(x, y, src.get(sx, y));
        }
    uint32_t key = 0x008080 | 0x01000000;
    compositeOnBackground(im, bg, bgx, bgy, 1, 4, key);
    c.A = std::move(im);
    c.w = c.A.w;
    c.h = c.A.h / 4;
    c.B = std::move(label);
    c.labelW = std::min(c.B.w, c.w - 4);
}

Image composeButtonLabel(const Scheme& s, const char* text, int width)
{
    // Letters of the original labels in bitmap 158 (rows of 9 px, glyphs 5 px tall): label row,
    // first column, width. Only the letters the plugin needs are listed.
    struct Glyph { char ch; int row, x, w; };
    static const Glyph kGlyphs[] = {
        {'M', 17, 4, 5},    // MIDI
        {'A', 16, 6, 4},    // PARM
        {'T', 3, 6, 3},     // START
        {'R', 3, 14, 4},    // START
        {'I', 17, 10, 1},   // MIDI
        {'X', 18, 8, 3},    // EXIT
        {'P', 9, 2, 4},     // PLAY
        {'O', 0, 7, 4},     // HOLD
        {'L', 9, 7, 3},     // PLAY
        {'Y', 9, 16, 3},    // PLAY
    };
    const Image glyphs = mappedBitmap(158, s.map, s.mapCount);
    const uint32_t paper = glyphs.get(0, 10 * 9);          // label background (left column of NEW)
    Image out(width, 8, paper);
    int total = -1;
    for (const char* p = text; *p; p++)
        for (const Glyph& g : kGlyphs) if (g.ch == *p) { total += g.w + 1; break; }
    int x = std::max(0, (width - total) / 2);
    for (const char* p = text; *p; p++) {
        for (const Glyph& g : kGlyphs) {
            if (g.ch != *p) continue;
            blit(out, x, 0, glyphs, g.x, g.row * 9, g.w, 8);
            x += g.w + 1;
            break;
        }
    }
    return out;
}

int ctlTrackLength(const Ctl& c)
{
    return c.type == kCtlSlider ? 0x43 : c.type == kCtlSmallSlider ? 0x20 : 0x50;
}

static int knobPos(const Ctl& c, int value)
{
    const int Lr = ctlTrackLength(c);
    const int range = (c.maxV - c.minV) != 0 ? (c.maxV - c.minV) : 1;
    return (int)((double)Lr - (double)((value - c.minV) * Lr) / (double)range + 1.0);
}

int ctlSliderPixel(const Ctl& c, int value)
{
    const int Lr = ctlTrackLength(c);
    return std::max(0, std::min(Lr, Lr + 1 - knobPos(c, std::max(c.minV, std::min(c.maxV, value)))));
}

int ctlSliderValue(const Ctl& c, int pixel)
{
    const int Lr = ctlTrackLength(c);
    pixel = std::max(0, std::min(Lr, pixel));
    const int range = c.maxV - c.minV;
    if (pixel >= Lr) return c.maxV;
    int v = c.minV + (int)(((long long)pixel * range) / Lr);
    // integer rounding must not move the value off its pixel
    while (v > c.minV && ctlSliderPixel(c, v) > pixel) v--;
    while (v < c.maxV && ctlSliderPixel(c, v + 1) <= pixel) v++;
    return v;
}

void ctlKnobRect(const Ctl& c, int& kx, int& ky, int& kw, int& kh)
{
    const int pos = knobPos(c, c.value);
    switch (c.type) {
    case kCtlSlider: kx = 5; ky = pos + 3; kw = 0x11; kh = 0x17; break;
    case kCtlSmallSlider: kx = 5; ky = pos; kw = 0x11; kh = 0x11; break;
    default: kx = 2; ky = pos; kw = 9; kh = 0xd; break;
    }
}

void paintCtl(Canvas& out, const Ctl& c, const Scheme& s, bool pressed)
{
    Canvas t(c.w, c.h, 0);
    switch (c.type) {
    case kCtlLcd: {
        blit(t, 0, 0, c.C, 0, 0, c.w, c.h);
        if (pressed) blit(t, 0x2b, 0, c.A, (c.spin > 0 ? 2 : c.spin < 0 ? 0 : 1) * 11, 0, 11, 18);
        if (c.fracDen > 0) {
            // a note value (arpeggiator TEMPO with the host tempo): "1/8", "3/16" right-aligned over the
            // three digits and the sign position
            char buf[16];
            snprintf(buf, sizeof buf, "%d/%d", c.fracNum, c.fracDen);
            const int n = (int)strlen(buf);
            static const int kSlot[4] = {0x1e, 0x14, 0x0a, 1};
            for (int k = 0; k < 4; k++) {
                const int i = n - 1 - k;
                if (i < 0) { if (k < 3) blit(t, kSlot[k], 1, c.B, 0, 0, 10, 15); continue; }
                const int gx = buf[i] == '/' ? kSlashX : (buf[i] - '0' + 1) * 10;
                blit(t, kSlot[k], 1, c.B, gx, 0, 10, 15);
            }
            break;
        }
        int v = c.value;
        if (c.labels) { const int n = c.maxV - c.minV + 1; int i = std::max(0, std::min(n - 1, v - c.minV)); v = c.labels[i]; }
        if (c.minV < 0) {
            if (v < 0) { blit(t, 1, 1, c.B, 0x6e, 0, 10, 15); v = -v; }
            else blit(t, 1, 1, c.B, v < 1 ? 0x82 : 0x78, 0, 10, 15);
        }
        int x = 0x1e;
        for (; v > 0 || x == 0x1e; x -= 10) { blit(t, x, 1, c.B, (v % 10 + 1) * 10, 0, 10, 15); v /= 10; }
        for (; x > 9; x -= 10) blit(t, x, 1, c.B, 0, 0, 10, 15);
        break;
    }
    case kCtlIcon: {
        blit(t, 0, 0, c.C, 0, 0, c.w, c.h);
        if (pressed) blit(t, 0x2b, 0, c.A, (c.spin > 0 ? 2 : c.spin < 0 ? 0 : 1) * 11, 0, 11, 18);
        const int n = c.maxV - c.minV + 1;
        const int i = std::max(0, std::min(n - 1, c.value - c.minV));
        blit(t, 0, 0, c.B, 0, c.labels[i] * 18, 0x29, 0x11);
        break;
    }
    case kCtlSlider: case kCtlSmallSlider: case kCtlThinSlider: {
        blit(t, 0, 0, c.B, 0, 0, c.w, c.h);
        int kx, ky, kw, kh;
        ctlKnobRect(c, kx, ky, kw, kh);
        blit(t, kx, ky, c.A, 0, 0, kw, kh);
        if (c.type == kCtlThinSlider) {
            gdiLine(t, kx + 1, ky + kh, kx + 9, ky + kh, s.shadow);
            gdiLine(t, kx + 9, ky + kh, kx + 9, ky, s.shadow);
            gdiLine(t, kx + 10, ky + 0xc, kx + 10, ky + 1, s.gray);
        } else {
            gdiLine(t, kx + 1, ky + kh, kx + 0x11, ky + kh, s.shadow);
            gdiLine(t, kx + 0x11, ky + kh, kx + 0x11, ky, s.shadow);
            gdiLine(t, kx + 0x12, ky + kh - 1, kx + 0x12, ky + 1, s.gray);
            const int lim = c.type == kCtlSlider ? 0x43 - 6 : 0x20 - 3;
            if (ky < lim) gdiLine(t, kx + 6, ky + kh, kx + 10, ky + kh, 0x000000);
        }
        break;
    }
    case kCtlButton:
        blit(t, 0, 0, c.A, 0, pressed ? c.h : 0, c.w, c.h);
        break;
    case kCtlLedButton:
        blit(t, 0, 0, c.A, 0, ((c.value ? 1 : 0) + (pressed ? 2 : 0)) * c.h, c.w, c.h);
        if (c.labelW > 0) blit(t, 2, 0xc, c.B, 0, 0, c.labelW, 8);   // wide button: its own label
        else blit(t, 2, 0xc, c.B, 0, c.style * 9, 0x15, 8);
        break;
    case kCtlLedMatrix:
        for (int i = 0; i < c.count; i++) blit(t, 0, i * 9, c.A, (c.leds[i] ? 1 : 0) * 9, i * 9, c.w, c.h);
        break;
    case kCtlMenuButton:
        blit(t, 0, 0, c.A, 0, pressed ? c.h : 0, c.w, c.h);
        blit(t, pressed ? 4 : 3, pressed ? 3 : 2, c.B, 0, c.style * 0xf, 0x2e, 0xe);
        break;
    case kCtlSwitch:
        blit(t, 0, 0, c.A, 0, (c.value ? 1 : 0) * c.h, c.w, c.h);
        break;
    }
    blit(out, c.x, c.y, t, 0, 0, c.w, c.h);
}

}} // namespace probe::gui

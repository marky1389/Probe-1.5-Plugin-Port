// PROBE GUI - theme editor, routing matrix and right-click menus
#include "ToolWindows.h"
#include "Gui.h"
#include "../../plugin/Params.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace probe { namespace gui {

namespace {
void frame3d(Image& o, int x0, int y0, int x1, int y1, uint32_t tl, uint32_t br)
{
    gdiLine(o, x0, y1 - 1, x0, y0, tl);
    gdiLine(o, x0, y0, x1, y0, tl);
    gdiLine(o, x1 - 1, y0 + 1, x1 - 1, y1, br);
    gdiLine(o, x0, y1 - 1, x1 - 1, y1 - 1, br);
}

uint32_t hsl(float h, float s, float l)
{
    auto f = [&](float p, float q, float t) {
        if (t < 0.0f) t += 1.0f;
        if (t > 1.0f) t -= 1.0f;
        if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
        if (t < 0.5f) return q;
        if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
        return p;
    };
    float r = l, g = l, b = l;
    if (s > 0.0f) {
        const float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
        const float p = 2.0f * l - q;
        r = f(p, q, h + 1.0f / 3.0f); g = f(p, q, h); b = f(p, q, h - 1.0f / 3.0f);
    }
    return rgb((int)std::lround(r * 255.0f), (int)std::lround(g * 255.0f), (int)std::lround(b * 255.0f));
}

uint32_t mix(uint32_t a, uint32_t b, float t)
{
    auto ch = [&](int sh) { return (int)std::lround(((a >> sh) & 0xff) * (1.0f - t) + ((b >> sh) & 0xff) * t); };
    return rgb(ch(16), ch(8), ch(0));
}

const char* const kSrcNames[6] = {"None", "LFO I", "LFO II", "VCO III", "ADSR I", "ADSR II"};
const char* const kViaNames[4] = {"-", "CTL1", "VELO", "AFTO"};
const char* const kViaLong[4] = {"None", "CTL1 (mod wheel)", "VELO (velocity)", "AFTO (aftertouch)"};
// with PARM "Enable panning": the master pan of the VCOs and the pan of each VCO
const char* const kDstNames[10] = {"VCO I", "VCO II", "VCO III", "VCF I", "VCF II", "VCA", "PAN", "PAN 1", "PAN 2", "PAN 3"};
constexpr int kPanDsts = 4;

void dropArrow(Image& o, int x, int y, uint32_t c)
{
    for (int r = 0; r < 4; r++) for (int i = r; i < 7 - r; i++) o.set(x + i, y + r, c);
}
} // namespace

// =============================================================================================
// ToolWindow
// =============================================================================================
ToolWindow::ToolWindow(Gui* g, const std::string& t, int clientW, int clientH)
    : FloatWindow(g), title(t), cw(clientW), ch(clientH) {}

uint32_t ToolWindow::W(uint32_t c) const { return gui->tc(kTpWindows, c); }

void ToolWindow::show()
{
    const int Wd = cw + 2 * kFrame, Hd = ch + kCaption + 2 * kFrame;
    if (!placed) {
        wx = (Gui::kWidth - Wd) / 2;
        wy = std::max(0, (Gui::kHeight - Hd) / 2);
        placed = true;
    }
    open_ = true;
    sync();
}

bool ToolWindow::contains(int x, int y) const
{
    if (!open_) return false;
    return x >= wx && y >= wy && x < wx + cw + 2 * kFrame && y < wy + ch + kCaption + 2 * kFrame;
}

void ToolWindow::mouseDown(int x, int y, int button, int mods)
{
    if (!open_) return;
    const int Wd = cw + 2 * kFrame;
    if (y < wy + kFrame + kCaption) {
        if (button != 1) return;
        if (x >= wx + Wd - 19 && x < wx + Wd - 5 && y >= wy + 5 && y < wy + 17) { close(); return; }
        dragging = true; dragDX = x - wx; dragDY = y - wy;
        return;
    }
    clientDown(x - (wx + kFrame), y - (wy + kFrame + kCaption), button, mods);
}

void ToolWindow::mouseMove(int x, int y, int mods)
{
    if (dragging) {
        const int Wd = cw + 2 * kFrame;
        wx = std::max(40 - Wd, std::min(Gui::kWidth - 40, x - dragDX));
        wy = std::max(0, std::min(Gui::kHeight - 30, y - dragDY));
        return;
    }
    clientMove(x - (wx + kFrame), y - (wy + kFrame + kCaption), mods);
}

void ToolWindow::mouseUp(int x, int y, int button, int mods)
{
    if (dragging) { dragging = false; return; }
    clientUp(x - (wx + kFrame), y - (wy + kFrame + kCaption), button, mods);
}

void ToolWindow::wheel(int x, int y, float dy, int mods)
{
    clientWheel(x - (wx + kFrame), y - (wy + kFrame + kCaption), dy, mods);
}

int ToolWindow::cursorAt(int x, int y) const
{
    if (!open_ || y < wy + kFrame + kCaption) return 0;
    return clientCursor(x - (wx + kFrame), y - (wy + kFrame + kCaption));
}

void ToolWindow::paint(Image& out)
{
    if (!open_) return;
    const int Wd = cw + 2 * kFrame, Hd = ch + kCaption + 2 * kFrame;
    paintWindowFrame(gui, out, wx, wy, Wd, Hd, title, true);
    Image client(cw, ch, W(0xc0c0c0));
    paintClient(client);
    blit(out, wx + kFrame, wy + kFrame + kCaption, client, 0, 0, cw, ch);
}

void ToolWindow::groupBox(Image& o, int x0, int y0, int x1, int y1, const char* t) const
{
    // etched frame with the title cut into the top edge
    frame3d(o, x0, y0 + 6, x1, y1, W(0x808080), W(0xffffff));
    frame3d(o, x0 + 1, y0 + 7, x1 - 1, y1 - 1, W(0xffffff), W(0x808080));
    if (t && *t) {
        const int tw = textWidth(t);
        fillRect(o, x0 + 6, y0, x0 + 12 + tw, y0 + 13, W(0xc0c0c0));
        drawText(o, x0 + 9, y0, t, W(0x000000));
    }
}

void ToolWindow::boldText(Image& o, int x, int y, const char* s, uint32_t c) const
{
    drawTextBold(o, x, y, s, c);
}

// =============================================================================================
// ThemeEditor
// =============================================================================================
namespace {
constexpr int kListX = 8, kListY = 26, kRowH = 20;
constexpr int kTrackX = 134, kTrackW = 220, kSliderY0 = 26, kSliderDY = 38;
const int kMin[4] = {-180, 0, -100, -100};
const int kMax[4] = {180, 300, 100, 100};
const int kDef[4] = {0, 100, 0, 0};
const char* const kSliderName[4] = {"Hue", "Saturation", "Brightness", "Contrast"};
enum { kBtnPrev = 0, kBtnNext, kBtnResetPart, kBtnResetAll, kBtnClose, kBtnCount };
struct Rect { int x, y, w, h; };
const Rect kButtons[kBtnCount] = {{60, 196, 20, 20}, {278, 196, 20, 20}, {8, 226, 110, 22}, {124, 226, 110, 22}, {282, 226, 82, 22}};
const char* const kButtonText[kBtnCount] = {"<", ">", "Reset part", "Reset all", "Close"};

// a colour that shows what a part looks like (list swatches)
uint32_t partSample(const Gui* g, int p)
{
    switch (p) {
    case kTpPanels: return g->scheme.gray;
    case kTpControls: return g->scheme.button;
    case kTpDisplays: return g->scheme.led ? 0xe00000 : g->scheme.gray;
    case kTpLeds: return 0xff2020;
    case kTpKeyboard: return 0xf0f0f0;
    case kTpWindows: return 0x000080;
    default: return 0x808080;
    }
}
} // namespace

ThemeEditor::ThemeEditor(Gui* g) : ToolWindow(g, "Theme editor", 372, 254) {}

void ThemeEditor::sync()
{
    if (captureId < 0) theme = gui->theme;
}

int ThemeEditor::value(int s) const
{
    const ThemeAdjust& a = theme.part[sel];
    return s == 0 ? a.hue : s == 1 ? a.sat : s == 2 ? a.bright : a.contrast;
}

void ThemeEditor::setValue(int s, int v, bool persist)
{
    v = std::max(kMin[s], std::min(kMax[s], v));
    ThemeAdjust& a = theme.part[sel];
    int& f = s == 0 ? a.hue : s == 1 ? a.sat : s == 2 ? a.bright : a.contrast;
    if (f == v && !persist) return;
    f = v;
    apply(persist);
}

void ThemeEditor::apply(bool persist)
{
    gui->setTheme(theme, persist);
}

void ThemeEditor::applyPreset(int i)
{
    theme = Theme::preset(i);
    apply(true);
}

int ThemeEditor::sliderAt(int cx, int cy) const
{
    for (int s = 0; s < kSliders; s++) {
        const int y = kSliderY0 + s * kSliderDY + 14;
        if (cx >= kTrackX - 4 && cx < kTrackX + kTrackW + 4 && cy >= y - 2 && cy < y + 18) return s;
    }
    return -1;
}

int ThemeEditor::buttonAt(int cx, int cy) const
{
    for (int b = 0; b < kBtnCount; b++)
        if (cx >= kButtons[b].x && cy >= kButtons[b].y && cx < kButtons[b].x + kButtons[b].w && cy < kButtons[b].y + kButtons[b].h) return b;
    return -1;
}

int ThemeEditor::partAt(int cx, int cy) const
{
    if (cx < kListX + 4 || cx >= 112 || cy < kListY) return -1;
    const int p = (cy - kListY) / kRowH;
    return p < kTpCount ? p : -1;
}

int ThemeEditor::valueFromX(int s, int cx) const
{
    const double t = std::max(0.0, std::min(1.0, (double)(cx - kTrackX) / (double)(kTrackW - 1)));
    return kMin[s] + (int)std::lround(t * (kMax[s] - kMin[s]));
}

void ThemeEditor::clientDown(int cx, int cy, int button, int mods)
{
    (void)mods;
    const int s = sliderAt(cx, cy);
    if (s >= 0) {
        if (button == 2) { setValue(s, kDef[s], true); return; }   // right-click: back to neutral
        if (button != 1) return;
        captureId = s;
        setValue(s, valueFromX(s, cx), false);
        return;
    }
    if (button != 1) return;
    const int p = partAt(cx, cy);
    if (p >= 0) { sel = p; return; }
    const int b = buttonAt(cx, cy);
    if (b >= 0) { pressedId = b; captureId = 100 + b; }
}

void ThemeEditor::clientMove(int cx, int cy, int mods)
{
    (void)cy; (void)mods;
    if (captureId >= 0 && captureId < kSliders) setValue(captureId, valueFromX(captureId, cx), false);
    else if (captureId >= 100) pressedId = buttonAt(cx, cy) == captureId - 100 ? captureId - 100 : -1;
}

void ThemeEditor::clientUp(int cx, int cy, int button, int mods)
{
    (void)button; (void)mods;
    const int cap = captureId;
    captureId = -1;
    pressedId = -1;
    if (cap >= 0 && cap < kSliders) { apply(true); return; }        // persist once the drag ends
    if (cap >= 100 && buttonAt(cx, cy) == cap - 100) {
        const int cur = theme.matchingPreset();
        const int n = Theme::presetCount();
        switch (cap - 100) {
        case kBtnPrev: applyPreset(cur < 0 ? n - 1 : (cur + n - 1) % n); break;
        case kBtnNext: applyPreset(cur < 0 ? 0 : (cur + 1) % n); break;
        case kBtnResetPart: theme.part[sel] = ThemeAdjust(); apply(true); break;
        case kBtnResetAll: theme = Theme(); apply(true); break;
        case kBtnClose: close(); break;
        }
    }
}

void ThemeEditor::clientWheel(int cx, int cy, float dy, int mods)
{
    const int s = sliderAt(cx, cy);
    if (s >= 0) {
        const int step = (mods & Gui::kModShift) ? 1 : 5;
        setValue(s, value(s) + (dy > 0 ? step : -step), true);
        return;
    }
    if (partAt(cx, cy) >= 0 || cx < 116) sel = std::max(0, std::min(kTpCount - 1, sel + (dy > 0 ? -1 : 1)));
}

int ThemeEditor::clientCursor(int cx, int cy) const
{
    if (captureId >= 0 && captureId < kSliders) return 4;
    if (sliderAt(cx, cy) >= 0) return 4;                            // left/right
    if (partAt(cx, cy) >= 0 || buttonAt(cx, cy) >= 0) return 1;
    return 0;
}

void ThemeEditor::paintClient(Image& o)
{
    const uint32_t ink = W(0x000000);
    // --- part list
    groupBox(o, 4, 4, 116, 186, "Part");
    fillRect(o, kListX + 4, kListY - 2, 112, kListY + kTpCount * kRowH + 2, W(0xffffff));
    frame3d(o, kListX + 3, kListY - 3, 113, kListY + kTpCount * kRowH + 3, W(0x808080), W(0xffffff));
    for (int p = 0; p < kTpCount; p++) {
        const int y = kListY + p * kRowH;
        const bool on = p == sel;
        if (on) fillRect(o, kListX + 4, y, 112, y + kRowH, W(0x000080));
        // swatch: the part's sample colour before / after (top / bottom half)
        const uint32_t base = partSample(gui, p);
        fillRect(o, kListX + 8, y + 4, kListX + 22, y + 10, base);
        fillRect(o, kListX + 8, y + 10, kListX + 22, y + 16, gui->theme.apply(p, base));
        frame3d(o, kListX + 7, y + 3, kListX + 23, y + 17, W(0x404040), W(0x404040));
        drawText(o, kListX + 28, y + 3, Theme::partName(p), on ? W(0xffffff) : ink);
        if (!theme.part[p].identity()) drawText(o, 100, y + 3, "*", on ? W(0xffffff) : ink);
    }
    // --- sliders of the selected part
    char buf[64];
    snprintf(buf, sizeof buf, "Adjust: %s", Theme::partName(sel));
    groupBox(o, 122, 4, 366, 186, buf);
    const ThemeAdjust& a = theme.part[sel];
    for (int s = 0; s < kSliders; s++) {
        const int y = kSliderY0 + s * kSliderDY;
        drawText(o, kTrackX, y, kSliderName[s], ink);
        const int v = value(s);
        if (s == 1) snprintf(buf, sizeof buf, "%d%%", v);
        else snprintf(buf, sizeof buf, "%+d", v);
        drawText(o, kTrackX + kTrackW - textWidth(buf), y, buf, ink);
        // track with a gradient that previews the adjustment
        const int ty = y + 16, th = 10;
        for (int i = 0; i < kTrackW; i++) {
            const float t = (float)i / (float)(kTrackW - 1);
            uint32_t c0, c1;
            switch (s) {
            case 0: c0 = c1 = hsl(t, 0.75f, 0.5f); break;                              // hue: the colour wheel
            case 1: { const float hh = (float)((a.hue % 360 + 360 + 30) % 360) / 360.0f;   // saturation: grey -> colour
                      c0 = c1 = hsl(hh, std::min(1.0f, t), 0.5f); break; }
            case 2: c0 = c1 = mix(0x000000, 0xffffff, t); break;                         // brightness: black -> white
            default: c0 = mix(0x808080, 0x000000, t); c1 = mix(0x808080, 0xffffff, t); break;   // contrast: flat -> hard
            }
            for (int j = 0; j < th; j++) o.set(kTrackX + i, ty + j, j < th / 2 ? c0 : c1);
        }
        frame3d(o, kTrackX - 1, ty - 1, kTrackX + kTrackW + 1, ty + th + 1, W(0x808080), W(0xffffff));
        // neutral mark
        const int nx = kTrackX + (int)std::lround((double)(kDef[s] - kMin[s]) * (kTrackW - 1) / (kMax[s] - kMin[s]));
        gdiLine(o, nx, ty + th + 1, nx, ty + th + 4, W(0x404040));
        // knob
        const int kx = kTrackX + (int)std::lround((double)(v - kMin[s]) * (kTrackW - 1) / (kMax[s] - kMin[s]));
        fillRect(o, kx - 3, ty - 4, kx + 4, ty + th + 4, W(0xc0c0c0));
        frame3d(o, kx - 3, ty - 4, kx + 4, ty + th + 4, W(0xffffff), W(0x404040));
        gdiLine(o, kx, ty - 1, kx, ty + th + 1, W(0x404040));
    }
    drawText(o, 134, 170, "Right-click a slider to reset it.", W(0x606060));
    // --- presets and buttons
    drawText(o, 8, 199, "Preset", ink);
    fillRect(o, 82, 196, 276, 216, W(0xffffff));
    frame3d(o, 82, 196, 276, 216, W(0x808080), W(0xffffff));
    const int cur = theme.matchingPreset();
    const char* pn = cur >= 0 ? Theme::presetName(cur) : "Custom";
    drawText(o, 179 - textWidth(pn) / 2, 199, pn, ink);
    for (int b = 0; b < kBtnCount; b++)
        paintPushButton(gui, o, kButtons[b].x, kButtons[b].y, kButtons[b].w, kButtons[b].h, kButtonText[b], pressedId == b);
}

// =============================================================================================
// RoutingMatrix
// =============================================================================================
namespace {
constexpr int kRowY0 = 40, kRowDY = 24, kRowH2 = 20;
constexpr int kSrcX = 30, kSrcW = 96, kViaX = 132, kViaW = 70, kAmtX = 208, kAmtW = 112;
constexpr int kDstX = 332, kDstDX = 41, kDstW = 35;
constexpr int kOvY0 = 182, kOvDY = 19, kOvH = 17;
// Hit areas tile the tables without gaps: every element owns its whole row band and the space up to
// the middle of the gaps around it, so a click on a cell's border or between two cells still lands.
constexpr int kHitSrc0 = 27, kHitVia0 = 129, kHitAmt0 = 205, kHitDst0 = 326;
constexpr int kBaseClientW = 584;

int dstColumn(int cx, int n)
{
    const int end = kDstX + (n - 1) * kDstDX + kDstW + 3;
    if (cx < kHitDst0 || cx >= end) return -1;
    return std::max(0, std::min(n - 1, (cx - (kDstX - 3)) / kDstDX));
}

// the panel's LED colours: green = positive amount, red = negative, yellow = routed with amount 0
constexpr uint32_t kLedGreen = 0x10d020, kLedRed = 0xff2010, kLedYellow = 0xf0d000;

uint32_t inkOn(uint32_t bg)   // black or white, whichever reads better on bg
{
    const int luma = (cr(bg) * 299 + cg(bg) * 587 + cb(bg) * 114) / 1000;
    return luma > 140 ? 0x000000 : 0xffffff;
}

void hatch(Image& o, int x0, int y0, int x1, int y1, uint32_t c)
{
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++)
            if (((x + y) & 3) == 0) o.set(x, y, c);
}

void dottedRect(Image& o, int x0, int y0, int x1, int y1, uint32_t c)   // focus rectangle, [x0,x1) x [y0,y1)
{
    for (int x = x0; x < x1; x++) { if (((x + y0) & 1) == 0) o.set(x, y0, c); if (((x + y1 - 1) & 1) == 0) o.set(x, y1 - 1, c); }
    for (int y = y0; y < y1; y++) { if (((x0 + y) & 1) == 0) o.set(x0, y, c); if (((x1 - 1 + y) & 1) == 0) o.set(x1 - 1, y, c); }
}

void signedText(char* buf, size_t n, int v) { snprintf(buf, n, v ? "%+d" : "0", v); }
} // namespace

RoutingMatrix::RoutingMatrix(Gui* g) : ToolWindow(g, "Routing matrix", kBaseClientW + (g->vcoPanUi() ? kPanDsts * kDstDX : 0), 300)
{
    // first opened at the left, so the MATRIX button (NOISE panel) stays visible to close it again
    wx = 12;
    wy = g->vcoPanUi() ? 0 : (Gui::kHeight - (ch + kCaption + 2 * kFrame)) / 2;
    placed = true;
}

int RoutingMatrix::val(int link, int which) const { return gui->vals[Gui::linkParamIndex(link, which)]; }

int RoutingMatrix::dstCount() const { return gui->vcoPanUi() ? 6 + kPanDsts : 6; }

static int panDstParam(int link, int d)   // d 6 = master pan, 7..9 = Pan 1 / 2 / 3
{
    return d == 6 ? Gui::linkPanParamIndex(link) : kParamLinkVPan + link * 3 + (d - 7);
}

int RoutingMatrix::dval(int link, int d) const
{
    return d < 6 ? val(link, 2 + d) : gui->vals[panDstParam(link, d)];
}

void RoutingMatrix::dset(int link, int d, int v)
{
    if (d < 6) set(link, 2 + d, v);
    else gui->editValue(panDstParam(link, d), v);
}

void RoutingMatrix::rebuild()
{
    const int w = kBaseClientW + (dstCount() - 6) * kDstDX;
    if (w != cw) {
        const int centered = (Gui::kHeight - (ch + kCaption + 2 * kFrame)) / 2;
        if (wy == (cw == kBaseClientW ? centered : 0))
            wy = w == kBaseClientW ? centered : 0;
        cw = w;
        wx = std::max(0, std::min(wx, Gui::kWidth - (cw + 2 * kFrame)));
    }
}

void RoutingMatrix::set(int link, int which, int v)
{
    gui->editValue(Gui::linkParamIndex(link, which), v);
}

void RoutingMatrix::setNote(const std::string& text, int ms)
{
    note = text;
    noteMs = text.empty() ? 0 : ms;
}

void RoutingMatrix::endCapture()
{
    if (captureId >= 0) gui->editEnd(Gui::linkParamIndex(captureId, 8));
    captureId = -1;
}

RoutingMatrix::Hit RoutingMatrix::hitTest(int cx, int cy) const
{
    Hit h;
    if (cy >= kRowY0 - 2 && cy < kRowY0 + 4 * kRowDY - 2) {
        if (cx >= kHitSrc0 && cx < kHitVia0) h.kind = 1;
        else if (cx >= kHitVia0 && cx < kHitAmt0) h.kind = 2;
        else if (cx >= kHitAmt0 && cx < kHitDst0) h.kind = 3;
        else if (dstColumn(cx, dstCount()) >= 0) { h.kind = 4; h.idx = dstColumn(cx, dstCount()); }
        if (h.kind) h.link = (cy - (kRowY0 - 2)) / kRowDY;
        return h;
    }
    if (cy >= kOvY0 - 1 && cy < kOvY0 + 5 * kOvDY - 1 && dstColumn(cx, dstCount()) >= 0) {
        h.kind = 5;
        h.link = (cy - (kOvY0 - 1)) / kOvDY;
        h.idx = dstColumn(cx, dstCount());
    }
    return h;
}

void RoutingMatrix::amountFromX(int link, int cx)
{
    setNote("", 0);
    const double t = std::max(0.0, std::min(1.0, (double)(cx - kAmtX - 2) / (double)(kAmtW - 5)));
    gui->editSet(Gui::linkParamIndex(link, 8), cx == kAmtX + kAmtW / 2 ? 0 : (int)std::lround(t * 200.0 - 100.0));
}

bool RoutingMatrix::hasSource(int l) const
{
    return val(l, 0) != 0 || val(l, 1) == 1 || val(l, 1) == 3;
}

void RoutingMatrix::destClick(int l, int dst)
{
    const int now = dval(l, dst) ? 0 : 1;
    dset(l, dst, now);
    char buf[128];
    if (now && !hasSource(l)) {
        // routed, but nothing modulates this link yet: point at its SOURCE
        attnLink = l;
        attnMs = 2400;
        snprintf(buf, sizeof buf, "Link %d has no source yet: choose one under SOURCE to modulate %s.", l + 1, kDstNames[dst]);
        setNote(buf, 5000);
    } else if (now && val(l, 8) == 0) {
        snprintf(buf, sizeof buf, "Link %d routes to %s with amount 0: drag AMOUNT to hear it.", l + 1, kDstNames[dst]);
        setNote(buf, 5000);
    } else {
        setNote("", 0);
    }
}

void RoutingMatrix::overviewClick(int src, int dst)
{
    // Preserve controller-only links and PAN assignments even when PAN columns are hidden.
    int matches = 0, connected = 0, freeLink = -1;
    for (int l = 0; l < 4; ++l) {
        if (val(l, 0) == src + 1) {
            matches |= 1 << l;
            if (dval(l, dst)) connected |= 1 << l;
        }
        if (freeLink >= 0 || val(l, 0) || val(l, 1)) continue;
        bool occupied = false;
        for (int d = 0; d < 6 + kPanDsts; ++d) occupied |= dval(l, d) != 0;
        if (!occupied) freeLink = l;
    }
    const int choices = connected ? connected : matches;
    if (choices && (choices & (choices - 1))) {
        std::vector<MenuItem> items{MenuItem::head(connected ? "Remove route" : "Add destination")};
        for (int l = 0; l < 4; ++l) if (choices & (1 << l)) {
            char label[64];
            snprintf(label, sizeof label, "Link %d    %+d    %s", l + 1, val(l, 8), kViaNames[val(l, 1)]);
            MenuItem row; row.text = label; row.id = l;
            items.push_back(row);
        }
        if (connected) {
            MenuItem all; all.text = "Remove all listed routes"; all.id = 4;
            items.push_back(all);
        }
        gui->openMenu(wx + kFrame + kDstX + dst * kDstDX, wy + kFrame + kCaption + kOvY0 + (src + 1)*kOvDY,
                      items, [this, src, dst, choices, connected](int id) {
            for (int l = 0; l < 4; ++l)
                if ((id == l || id == 4) && (choices & (1 << l)) && val(l, 0) == src + 1)
                    dset(l, dst, connected ? 0 : 1);
            setNote("", 0);
        });
        return;
    }
    for (int l = 0; l < 4; ++l) if (choices & (1 << l)) {
        destClick(l, dst);
        return;
    }
    if (freeLink < 0) {
        setNote("All four links are reserved. Choose Clear link in a SOURCE menu to free one.", 5000);
        return;
    }
    set(freeLink, 0, src + 1);
    if (val(freeLink, 8) == 0) set(freeLink, 8, 50);
    dset(freeLink, dst, 1);
    setNote("", 0);
}

void RoutingMatrix::clientDown(int cx, int cy, int button, int mods)
{
    (void)mods;
    const Hit h = hitTest(cx, cy);
    hover = h;
    if (h.kind == 0) return;
    const int ox = wx + kFrame, oy = wy + kFrame + kCaption;   // client -> panel coordinates
    switch (h.kind) {
    case 1: case 2: {
        if (button != 1 && button != 2) return;
        const int which = h.kind == 1 ? 0 : 1;
        const int n = h.kind == 1 ? 6 : 4;
        std::vector<MenuItem> items;
        char buf[48];
        snprintf(buf, sizeof buf, "Link %d %s", h.link + 1, h.kind == 1 ? "source" : "MIDI modifier");
        items.push_back(MenuItem::head(buf));
        for (int i = 0; i < n; i++) {
            MenuItem m;
            m.text = h.kind == 1 ? (i == 3 ? "VCO III (ring mod.)" : kSrcNames[i]) : kViaLong[i];
            m.id = i;
            m.checked = val(h.link, which) == i;
            items.push_back(m);
        }
        if (which == 0) {
            items.push_back(MenuItem::sep());
            MenuItem reset; reset.text = "Clear link (all destinations)"; reset.id = 6;
            items.push_back(reset);
        }
        const int link = h.link;
        const int x0 = ox + (h.kind == 1 ? kSrcX : kViaX), x1 = x0 + (h.kind == 1 ? kSrcW : kViaW);
        const int y0 = oy + kRowY0 + link * kRowDY, y1 = y0 + kRowH2;
        // a drop-down list under the cell; clicking the cell again closes it
        gui->openMenu(x0 - 1, y1 + 1, items, [this, link, which](int id) {
            if (which == 0 && id == 6) {
                for (int d = 0; d < 6 + kPanDsts; ++d) if (dval(link, d)) dset(link, d, 0);
                set(link, 0, 0);
                set(link, 1, 0);
                set(link, 8, 0);
            } else set(link, which, id);
            if (which == 0 && link == attnLink) attnMs = 0;
            setNote("", 0);
        }, x0 - 1, y0 - 1, x1 + 1, y1 + 1);
        return;
    }
    case 3:
        if (button == 2) { setNote("", 0); set(h.link, 8, 0); return; }            // right-click: amount 0
        if (button != 1) return;
        gui->editBegin(Gui::linkParamIndex(h.link, 8));
        captureId = h.link;
        amountFromX(h.link, cx);
        return;
    case 4:
        if (button == 1) destClick(h.link, h.idx);
        return;
    case 5:
        if (button == 1) overviewClick(h.link, h.idx);
        return;
    }
}

void RoutingMatrix::clientMove(int cx, int cy, int mods)
{
    (void)mods;
    if (captureId >= 0) { amountFromX(captureId, cx); return; }
    hover = hitTest(cx, cy);
}

void RoutingMatrix::clientUp(int cx, int cy, int button, int mods)
{
    (void)button; (void)mods;
    endCapture();
    hover = hitTest(cx, cy);
}

void RoutingMatrix::clientWheel(int cx, int cy, float dy, int mods)
{
    const Hit h = hitTest(cx, cy);
    const int dir = dy > 0 ? 1 : -1;
    if (h.kind == 3) {
        const int step = (mods & Gui::kModShift) ? 1 : 5;
        setNote("", 0);
        gui->wheelValue(Gui::linkParamIndex(h.link, 8), val(h.link, 8) + dir * step);
    } else if (h.kind == 1) {
        set(h.link, 0, std::max(0, std::min(5, val(h.link, 0) + dir)));
    } else if (h.kind == 2) {
        set(h.link, 1, std::max(0, std::min(3, val(h.link, 1) + dir)));
    }
}

int RoutingMatrix::clientCursor(int cx, int cy) const
{
    if (captureId >= 0) return 4;
    const Hit h = hitTest(cx, cy);
    if (h.kind == 3) return 4;
    return h.kind ? 1 : 0;
}

uint32_t RoutingMatrix::offColor() const
{
    return gui->tc(kTpDisplays, gui->scheme.led ? 0x200000 : 0xb8b8b0);
}

uint32_t RoutingMatrix::amountColor(int amount) const
{
    // green for positive amounts, red for negative ones, intensity following |amount|; yellow when
    // the route exists but its amount is 0
    const uint32_t base = gui->scheme.led ? 0x200000 : 0xb8b8b0;
    if (amount == 0) return gui->tc(kTpLeds, mix(base, kLedYellow, 0.6f));
    const float t = 0.35f + 0.65f * std::min(1.0f, std::fabs((float)amount) / 100.0f);
    return gui->tc(kTpLeds, mix(base, amount > 0 ? kLedGreen : kLedRed, t));
}

void RoutingMatrix::idle(int ms)
{
    if (attnMs > 0) {
        attnMs = attnLink >= 0 && hasSource(attnLink) ? 0 : attnMs - ms;   // until the link has a source
        gui->requestRepaint();                                    // the SOURCE cell flashes
    }
    if (noteMs > 0) {
        noteMs -= ms;
        if (noteMs <= 0) { note.clear(); gui->requestRepaint(); }
    }
}

std::string RoutingMatrix::help(const Hit& h) const
{
    char buf[160];
    switch (h.kind) {
    case 1: snprintf(buf, sizeof buf, "Link %d SOURCE: what modulates the link. Click to choose (wheel = next / previous).", h.link + 1); break;
    case 2: snprintf(buf, sizeof buf, "Link %d VIA: a MIDI controller that scales the amount (CTL1 mod wheel, VELO, AFTO).", h.link + 1); break;
    case 3: snprintf(buf, sizeof buf, "Link %d AMOUNT %+d: drag left / right. Right-click = 0, wheel = 5 (Shift = 1).", h.link + 1, val(h.link, 8)); break;
    case 4:
        if (val(h.link, 0) == 3 && !val(h.link, 1) && (h.idx == 2 || h.idx >= 6))
            return "VCO III ring alone cannot modulate itself or PAN. The switch is stored with the patch.";
        snprintf(buf, sizeof buf, "Link %d -> %s: click to switch %s.%s", h.link + 1, kDstNames[h.idx], dval(h.link, h.idx) ? "off" : "on",
                 !hasSource(h.link) ? " The link has no source yet." : h.idx == 6 ? " (pans VCO I-III together)" :
                 h.idx == 7 ? " (pans VCO I)" : h.idx == 8 ? " (pans VCO II)" : h.idx == 9 ? " (pans VCO III)" : "");
        break;
    case 5: {
        bool on = false;
        for (int l = 0; l < 4; l++) if (val(l, 0) == h.link + 1 && dval(l, h.idx)) on = true;
        snprintf(buf, sizeof buf, on ? "%s reaches %s: click to remove the route." : "Click to route %s to %s.",
                 h.link == 2 ? "VCO III" : kSrcNames[h.link + 1], kDstNames[h.idx]);
        break;
    }
    default:
        return "Green = positive amount, red = negative, yellow = routed at 0. Point at a cell for help.";
    }
    return buf;
}

void RoutingMatrix::paintClient(Image& o)
{
    const uint32_t ink = W(0x000000);
    const bool led = gui->scheme.led;
    // display cells use the panel's LCD / LED look
    const uint32_t lcdBg = gui->tc(kTpDisplays, led ? 0x000000 : gui->scheme.gray);
    const uint32_t lcdInk = gui->tc(kTpDisplays, led ? 0xff2020 : 0x000000);
    const uint32_t off = offColor();
    auto cell = [&](int x0, int y0, int x1, int y1, uint32_t bg) {
        fillRect(o, x0, y0, x1, y1, bg);
        frame3d(o, x0 - 1, y0 - 1, x1 + 1, y1 + 1, W(0x808080), W(0xffffff));
    };
    auto hot = [&](const Hit& h) { return captureId < 0 && hover == h; };
    auto focus = [&](int x0, int y0, int x1, int y1, uint32_t bg) { dottedRect(o, x0 + 1, y0 + 1, x1 - 1, y1 - 1, inkOn(bg)); };
    char buf[64];
    // ---- links table
    groupBox(o, 4, 4, cw - 4, 140, "Links");
    boldText(o, 14, 22, "#", ink);
    boldText(o, kSrcX, 22, "SOURCE", ink);
    boldText(o, kViaX, 22, "VIA", ink);
    boldText(o, kAmtX, 22, "AMOUNT", ink);
    const int nd = dstCount();
    std::string detail;
    for (int d = 0; d < nd; d++) drawText(o, kDstX + d * kDstDX + kDstW / 2 - textWidth(kDstNames[d]) / 2, 22, kDstNames[d], ink);
    for (int l = 0; l < 4; l++) {
        const int y = kRowY0 + l * kRowDY;
        const int src = val(l, 0), via = val(l, 1), amt = val(l, 8);
        const bool direct = src == 0 && (via == 1 || via == 3);
        const bool active = src > 0 || direct;
        snprintf(buf, sizeof buf, "%d", l + 1);
        boldText(o, 15, y + 4, buf, active ? ink : W(0x808080));
        // SOURCE / VIA drop-downs
        cell(kSrcX, y, kSrcX + kSrcW, y + kRowH2, lcdBg);
        drawText(o, kSrcX + 5, y + 4, direct ? "MIDI" : src >= 0 && src < 6 ? kSrcNames[src] : "?", lcdInk);
        dropArrow(o, kSrcX + kSrcW - 11, y + 8, lcdInk);
        if (hot({1, l, -1})) focus(kSrcX, y, kSrcX + kSrcW, y + kRowH2, lcdBg);
        if (l == attnLink && attnMs > 0 && !active && (attnMs / 300) % 2 == 0) {   // "choose a source here"
            const uint32_t a = gui->tc(kTpLeds, 0xff2010);
            frame3d(o, kSrcX - 3, y - 3, kSrcX + kSrcW + 3, y + kRowH2 + 3, a, a);
            frame3d(o, kSrcX - 2, y - 2, kSrcX + kSrcW + 2, y + kRowH2 + 2, a, a);
        }
        cell(kViaX, y, kViaX + kViaW, y + kRowH2, lcdBg);
        drawText(o, kViaX + 5, y + 4, via >= 0 && via < 4 ? kViaNames[via] : "?", lcdInk);
        dropArrow(o, kViaX + kViaW - 11, y + 8, lcdInk);
        if (hot({2, l, -1})) focus(kViaX, y, kViaX + kViaW, y + kRowH2, lcdBg);
        // bipolar amount bar: green to the right (positive), red to the left (negative)
        const uint32_t barBg = gui->tc(kTpControls, gui->scheme.shadow);
        cell(kAmtX, y, kAmtX + kAmtW, y + kRowH2, barBg);
        const int mid = kAmtX + kAmtW / 2;
        const int len = (int)std::lround((double)std::abs(amt) * (kAmtW / 2 - 2) / 100.0);
        if (amt > 0) fillRect(o, mid, y + 3, mid + len, y + kRowH2 - 3, amountColor(amt));
        else if (amt < 0) fillRect(o, mid - len, y + 3, mid, y + kRowH2 - 3, amountColor(amt));
        gdiLine(o, mid, y + 1, mid, y + kRowH2 - 1, gui->tc(kTpControls, gui->scheme.light));
        signedText(buf, sizeof buf, amt);
        const int tx = amt >= 0 ? kAmtX + 4 : kAmtX + kAmtW - 4 - textWidth(buf);
        drawText(o, tx, y + 4, buf, gui->tc(kTpControls, gui->scheme.light));
        if (hot({3, l, -1}) || captureId == l) focus(kAmtX, y, kAmtX + kAmtW, y + kRowH2, barBg);
        // destinations: lit by the amount when the link has a source, hatched when it has none
        for (int d = 0; d < nd; d++) {
            const int x = kDstX + d * kDstDX;
            const bool on = dval(l, d) != 0;
            const uint32_t bg = on && active ? amountColor(amt) : off;
            cell(x, y, x + kDstW, y + kRowH2, bg);
            const int mx = x + kDstW / 2, my = y + kRowH2 / 2;
            if (on && active) {
                fillRect(o, mx - 3, my - 3, mx + 4, my + 4, inkOn(bg));
            } else if (on) {
                hatch(o, x, y, x + kDstW, y + kRowH2, W(0x808080));
                fillRect(o, mx - 3, my - 3, mx + 4, my + 4, off);
                frame3d(o, mx - 3, my - 3, mx + 4, my + 4, inkOn(off), inkOn(off));
            }
            const bool contributes = src > 0 && on && hot({5, src - 1, d});
            if (hot({4, l, d}) || contributes) focus(x, y, x + kDstW, y + kRowH2, bg);
            if (direct && on && hot({4, l, d})) {
                char line[128];
                snprintf(line, sizeof line, "Link %d    %s controls %s directly at %+d.", l + 1,
                         kViaLong[via], kDstNames[d], amt);
                detail = line;
            }
        }
    }
    // ---- overview: what reaches each destination from each source
    groupBox(o, 4, 146, cw - 4, 282, "Overview (click a cell to route a source to a destination)");
    for (int d = 0; d < nd; d++) drawText(o, kDstX + d * kDstDX + kDstW / 2 - textWidth(kDstNames[d]) / 2, 164, kDstNames[d], ink);
    boldText(o, 14, 164, "SOURCE", ink);
    boldText(o, 110, 164, "LINKS", ink);
    for (int s = 0; s < 5; s++) {
        const int y = kOvY0 + s * kOvDY;
        drawText(o, 14, y + 2, s == 2 ? "VCO III (ring)" : kSrcNames[s + 1], ink);
        std::string used;
        int sum[10] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        int count[10] = {};
        bool any[10] = {false, false, false, false, false, false, false, false, false, false};
        for (int l = 0; l < 4; l++) {
            if (val(l, 0) != s + 1) continue;
            snprintf(buf, sizeof buf, "%s%d%s%s", used.empty() ? "" : ", ", l + 1, val(l, 1) ? " " : "", val(l, 1) ? kViaNames[val(l, 1)] : "");
            used += buf;
            for (int d = 0; d < nd; d++) if (dval(l, d)) { sum[d] += val(l, 8); any[d] = true; ++count[d]; }
        }
        drawText(o, 110, y + 2, used.empty() ? "-" : used.c_str(), used.empty() ? W(0x808080) : ink, 110, kDstX - 6);
        for (int d = 0; d < nd; d++) {
            const int x = kDstX + d * kDstDX;
            const int v = std::max(-100, std::min(100, sum[d]));
            const bool stacked = count[d] > 1;
            const uint32_t bg = stacked ? lcdBg : any[d] ? amountColor(v) : off;
            cell(x, y, x + kDstW, y + kOvH, bg);
            if (stacked) {
                snprintf(buf, sizeof buf, "x%d", count[d]);
                boldText(o, x + (kDstW - textWidthBold(buf)) / 2, y + 2, buf, lcdInk);
                const bool selected = hot({5, s, d});
                if (selected) detail = std::string(kSrcNames[s + 1]) + " -> " + kDstNames[d];
                int n = 0;
                for (int l = 0; l < 4; ++l) {
                    if (val(l, 0) != s + 1 || !dval(l, d)) continue;
                    const int side = n % 2 == 0 ? x + 3 : x + kDstW - 7;
                    const int top = y + 3 + 6 * (n / 2);
                    fillRect(o, side, top, side + 4, top + (count[d] == 2 ? 11 : 5), amountColor(val(l, 8)));
                    ++n;
                    if (selected) {
                        snprintf(buf, sizeof buf, "      Link %d    %+d", l + 1, val(l, 8));
                        detail += buf;
                        if (val(l, 1)) detail += std::string(" via ") + kViaNames[val(l, 1)];
                    }
                }
            } else if (any[d]) {
                signedText(buf, sizeof buf, sum[d]);
                drawText(o, x + kDstW / 2 - textWidth(buf) / 2, y + 2, buf, inkOn(bg));
            }
            if (hot({5, s, d})) focus(x, y, x + kDstW, y + kOvH, bg);
        }
    }
    // ---- status line: a message after an action, else help for what is under the pointer
    const bool msg = !note.empty();
    drawText(o, 10, 285, !detail.empty() ? detail.c_str() : msg ? note.c_str() : help(captureId >= 0 ? Hit{3, captureId, -1} : hover).c_str(),
             W(msg ? 0x800000 : 0x404040), 10, cw - 8);
}

// =============================================================================================
// PopupMenu
// =============================================================================================
PopupMenu::PopupMenu(Gui* g, int px, int py, std::vector<MenuItem> it, std::function<void(int)> onPick)
    : gui(g), items(std::move(it)), pick(std::move(onPick)), x(px), y(py)
{
    int maxw = 100;
    int hh = 4;
    for (const MenuItem& m : items) {
        itemY.push_back(hh);
        hh += m.separator ? 7 : 16;
        if (!m.separator) maxw = std::max(maxw, (m.header ? textWidthBold(m.text.c_str()) : textWidth(m.text.c_str())) + (m.header ? 16 : 40));
    }
    w = maxw; h = hh + 3;
    if (x + w > Gui::kWidth) x = std::max(0, Gui::kWidth - w);
    if (y + h > Gui::kHeight) y = std::max(0, Gui::kHeight - h);
    openX = px; openY = py;
}

bool PopupMenu::contains(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }

int PopupMenu::itemAt(int px, int py) const
{
    if (!contains(px, py)) return -1;
    for (size_t i = 0; i < items.size(); i++) {
        const int iy = y + itemY[i], ih = items[i].separator ? 7 : 16;
        if (py >= iy && py < iy + ih) return items[i].enabled ? (int)i : -1;
    }
    return -1;
}

void PopupMenu::mouseDown(int px, int py, int button)
{
    (void)button;
    if (!contains(px, py)) { done = true; return; }
    pressed = itemAt(px, py);
}

void PopupMenu::mouseMove(int px, int py)
{
    hover = itemAt(px, py);
    if (std::abs(px - openX) > 3 || std::abs(py - openY) > 3) armed = true;
}

void PopupMenu::mouseUp(int px, int py, int button)
{
    (void)button;
    const int i = itemAt(px, py);
    // a click on an item, or the opening button released over an item after moving onto it
    if (i >= 0 && (i == pressed || (pressed < 0 && armed))) { chosen = i; done = true; }
    pressed = -1;
}

std::function<void(int)> PopupMenu::takePick(int& id)
{
    id = chosen >= 0 ? items[chosen].id : -1;
    return chosen >= 0 ? pick : std::function<void(int)>();
}

void PopupMenu::paint(Image& out) const
{
    auto W = [&](uint32_t c) { return gui->tc(kTpWindows, c); };
    fillRect(out, x, y, x + w, y + h, W(0xc0c0c0));
    frame3d(out, x, y, x + w, y + h, W(0xdfdfdf), W(0x000000));
    frame3d(out, x + 1, y + 1, x + w - 1, y + h - 1, W(0xffffff), W(0x808080));
    for (size_t i = 0; i < items.size(); i++) {
        const MenuItem& m = items[i];
        const int iy = y + itemY[i];
        if (m.separator) {
            gdiLine(out, x + 3, iy + 3, x + w - 3, iy + 3, W(0x808080));
            gdiLine(out, x + 3, iy + 4, x + w - 3, iy + 4, W(0xffffff));
            continue;
        }
        if (m.header) {
            drawTextBold(out, x + 8, iy + 1, m.text.c_str(), W(0x000080), x + 3, x + w - 3);
            continue;
        }
        const bool hot = (int)i == hover && m.enabled;
        if (hot) fillRect(out, x + 3, iy, x + w - 3, iy + 16, W(0x000080));
        const uint32_t ink = !m.enabled ? W(0x808080) : hot ? W(0xffffff) : W(0x000000);
        if (m.checked) {   // check mark
            for (int k = 0; k < 7; k++) {
                const int dy = k < 3 ? k : 4 - (k - 2);
                out.set(x + 8 + k, iy + 7 + dy, ink);
                out.set(x + 8 + k, iy + 8 + dy, ink);
            }
        }
        drawText(out, x + 22, iy + 1, m.text.c_str(), ink, x + 3, x + w - 4);
    }
}

}} // namespace probe::gui

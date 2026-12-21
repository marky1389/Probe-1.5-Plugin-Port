// PROBE GUI - main panel reproduced from CSyntheView (FUN_0042d700) and the LLDCtrl control class
#include "Gui.h"
#include "Dialogs.h"
#include "ToolWindows.h"
#include "SeqWindow.h"
#include "Assets.h"
#include "../../plugin/Params.h"
#include "../engine/synth.h"

#include <cstring>
#include <cstdio>
#include <algorithm>
#include <cmath>

namespace probe { namespace gui {

namespace {
// display tables (DAT_00477a84 ...)
const int kLblVcoWave[]  = {0, 1, 2, 3, 4, 26, 5, 19};
const int kLblRange[]    = {32, 16, 8, 4, 2};
const int kLblLfoWave[]  = {0, 1, 2, 3, 4, 5, 6, 19};
const int kLblVcfType[]  = {12, 7, 8};
const int kLblSlope[]    = {6, 12, 18, 24};
const int kLblNoise[]    = {12, 10, 11, 22};
const int kLblDelay[]    = {12, 15, 16, 17, 18};
const int kLblOffOn[]    = {12, 13};
const int kLblVco3Wave[] = {0, 1, 2, 3, 4, 26, 19};
const int kLblDist[]     = {12, 20, 21};
const int kLblVcfMode[]  = {23, 24, 25};

constexpr int L = 17;              // width of the side strips (DAT_00476400)

enum Special { kSpAsVco1 = 1000, kSpAsVco2, kSpAsLfo1, kSpAsLfo2, kSpPanic = 1005, kSpMatrix, kSpCmd0 = 2000 };

// plugin-era additions to the panel (layout pixels)
constexpr int kMatrixBtnX = 0x73, kMatrixBtnY = 0x2c, kMatrixBtnW = 36;     // in the NOISE panel
constexpr int kGripX0 = 754, kGripY0 = 448;                                  // size grip hit area .. (789, 466)
constexpr int kGripDrawX = 758, kGripDrawY = 452, kGripSize = 13;
constexpr int kZoomX0 = 690, kZoomX1 = 752, kZoomY0 = 450, kZoomY1 = 464;    // zoom readout field
// PARM "Enable panning": a PAN row at the bottom of each VCO panel (the rows above move up), a PAN LED
// per link in LINKS
constexpr int kLinkPanLedX = 0x64, kLinkPanLedDY = 0x2d, kLinkPanLabelX = 0x61, kLinkPanLabelDY = 0x26;
constexpr int kVcoPanRowY = 121;             // PAN display of VCO I / II / III (RANGE 61, COARSE 81, FINE 101)
constexpr int kPanLabelX = 13;

// Raw bitmap of VCO I / II / III with the PAN row: the labels of the rows that move up 10 pixels (9 for
// VCO III's WAVE) move with their displays, and "PAN" is set in the panel's own letters - P from the
// VCF panel's "TYPE", A and N from "RANGE" - like the label of each row above it.
Image vcoPanLayout(int bmp)
{
    Image im = rawBitmap(bmp);
    constexpr uint32_t key = 0x008080, ink = 0x000000;
    struct Glyph { const Image* src; int x, y, w; };
    const Image& vcf = rawBitmap(149);
    const Image orig = im;
    const Glyph pan[3] = {{&vcf, 24, 37, 6}, {&orig, 19, 77, 6}, {&orig, 26, 77, 6}};
    struct Move { int y0, y1, dy; };
    static const Move kVco12[] = {{77, 83, -10}, {97, 103, -10}, {117, 123, -10}};
    static const Move kVco3[] = {{37, 43, -9}, {57, 63, -10}, {77, 83, -10}, {97, 103, -10}, {117, 123, -10}};
    const Move* mv = bmp == 143 ? kVco3 : kVco12;
    const int nm = bmp == 143 ? 5 : 3;
    for (int k = 0; k < nm; k++)            // top to bottom: a label never lands on one still to move
        for (int y = mv[k].y0; y <= mv[k].y1; y++)
            for (int x = 2; x < 60; x++)
                if (orig.get(x, y) == ink) { im.set(x, y, key); im.set(x, y + mv[k].dy, ink); }
    int x = kPanLabelX;
    for (const Glyph& g : pan) {
        for (int j = 0; j < 7; j++)
            for (int i = 0; i < g.w; i++)
                if (g.src->get(g.x + i, g.y + j) == ink) im.set(x + i, kVcoPanRowY + 6 + j, ink);
        x += g.w + 1;
    }
    return im;
}

inline int linkParam(int link, int which) { return 71 + link * 9 + which; }   // see Params.cpp
} // namespace

std::vector<std::string> Gui::backgroundNames()
{
    std::vector<std::string> v;
    for (int i = 0; i < backgroundAssetCount(); i++) v.push_back(backgroundAsset(i).name);
    return v;
}

Gui::Gui(HostIface* h) : host(h)
{
    for (int i = 0; i < 256; i++) vals[i] = 0;
    Patch def;
    def.setDefault();
    patch = def;
    for (int i = 0; i < paramCount(); i++) {
        const ParamInfo& pi = paramInfo(i);
        vals[i] = (pi.kind == kField || pi.kind == kLinkSource || pi.kind == kLinkMidi || pi.kind == kLinkDest)
                      ? paramGet(def, i) : pi.def;
    }
    for (int i = 0; i < 256; i++) { defVals[i] = vals[i]; ownVal[i] = vals[i]; guardMs[i] = 0; }
    setBackground("default");
}

Gui::~Gui()
{
    finishGestures();
    delete menu;
    delete additive;
    delete themeEd;
    delete matrix;
    delete seqWin;
    delete dialog;
    for (Dialog* d : retired) delete d;
}

void Gui::retireDialog()
{
    ++dialogGeneration;
    if (dialog) retired.push_back(dialog);
    dialog = nullptr;
    dirty = true;
}

void Gui::setBackground(const std::string& name)
{
    int idx = 0;
    for (int i = 0; i < backgroundAssetCount(); i++)
        if (name == backgroundAsset(i).name) { idx = i; break; }
    if (!bg.load(idx)) bg.load(0);
    bgName = bg.name;
    scheme = computeScheme(bg);
    scheme.led = optLed;
    build();
    for (FloatWindow* w : stack) w->rebuild();
    dirty = true;
}

void Gui::setTheme(const Theme& t, bool persist)
{
    if (t != theme) {
        theme = t;
        themePending = true;          // rebuilt once per frame in render()
        dirty = true;
    }
    if (persist && host) host->command(kCmdUiOptions);
}

void Gui::themeCtl(Ctl& c) const
{
    if (theme.identity()) return;
    switch (c.type) {
    case kCtlLcd: case kCtlIcon:
        theme.applyImage(c.A, kTpControls);                       // spin buttons (pressed states)
        theme.applyImage(c.B, kTpDisplays);                       // digits / icons
        theme.applyRegion(c.C, kTpDisplays, 0, 0, 0x2a, c.C.h);   // display window
        theme.applyRegion(c.C, kTpControls, 0x2a, 0, c.C.w, c.C.h);
        break;
    case kCtlLedMatrix:
        theme.applyImage(c.A, kTpLeds);
        break;
    default:
        theme.applyImage(c.A, kTpControls);
        theme.applyImage(c.B, kTpControls);
        theme.applyImage(c.C, kTpControls);
        break;
    }
}

void Gui::applyThemeToPanel()
{
    ctlScheme = scheme;
    ctlScheme.gray = tc(kTpControls, scheme.gray);
    ctlScheme.shadow = tc(kTpControls, scheme.shadow);
    ctlScheme.light = tc(kTpControls, scheme.light);
    ctlScheme.button = tc(kTpControls, scheme.button);
    if (theme.identity()) { stripKeys(); return; }
    for (Panel& p : panels) theme.applyImage(p.img, kTpPanels);
    theme.applyImage(stripL, kTpPanels);
    theme.applyImage(stripR, kTpPanels);
    theme.applyImage(tabBmp, kTpPanels);
    theme.applyImage(tabLed, kTpLeds);
    for (Ctl& c : ctls) themeCtl(c);
    for (Led* l : {&lfo1Led, &lfo2Led, &arpLed, &cpuLed}) theme.applyImage(l->img, kTpLeds);
    theme.applyImage(meterBmp, kTpLeds);
    theme.applyImage(kbd, kTpKeyboard);
    stripKeys();
}

void Gui::stripKeys()
{
    // the displays in the tab strip sit on the strip's colour, not on the panel background
    const Image& raw = rawBitmap(scheme.led ? 219 : 211);
    const uint32_t face = tc(kTpPanels, scheme.button);
    for (Ctl& c : ctls) {
        if (!c.strip || c.type != kCtlLcd) continue;
        for (int y = 0; y < std::min(c.C.h, raw.h); y++)
            for (int x = 0; x < std::min(c.C.w, raw.w); x++)
                if (raw.get(x, y) == 0x008080) c.C.set(x, y, face);
    }
}

void Gui::setOptions(bool ledDisplays, bool drawHarmonics)
{
    optDraw = drawHarmonics;
    if (ledDisplays != optLed) {
        optLed = ledDisplays;
        scheme.led = optLed;
        build();
        for (FloatWindow* w : stack) w->rebuild();
    }
    dirty = true;
}

bool Gui::dragActive() const
{
    return captured >= 0 || kbdNote >= 0 || capturingWindow() != nullptr;
}

void Gui::raise(FloatWindow* w)
{
    stack.erase(std::remove(stack.begin(), stack.end(), w), stack.end());
    stack.push_back(w);
    dirty = true;
}

FloatWindow* Gui::windowAt(int x, int y) const
{
    for (auto it = stack.rbegin(); it != stack.rend(); ++it)
        if ((*it)->isOpen() && (*it)->contains(x, y)) return *it;
    return nullptr;
}

FloatWindow* Gui::capturingWindow() const
{
    for (FloatWindow* w : stack) if (w->isOpen() && w->capturing()) return w;
    return nullptr;
}

void Gui::syncWindows()
{
    for (FloatWindow* w : stack) if (w->isOpen()) w->sync();
}

void Gui::cancelDrag()
{
    if (dragActive()) mouseUp(lastX, lastY, 1, 0);
}

// ---------------------------------------------------------------------------------------------
// construction

Gui::Panel Gui::makePanel(int bmp, int x, int y)
{
    // FUN_0040e750: mapped bitmap composited at (x - 17, y) on the background
    Panel p;
    p.bmp = bmp;
    if (optVcoPan && bmp >= 141 && bmp <= 143) p.img = mapImage(vcoPanLayout(bmp), scheme.map, scheme.mapCount);
    else p.img = mappedBitmap(bmp, scheme.map, scheme.mapCount);
    uint32_t key = 0x008080 | 0x01000000;
    compositeOnBackground(p.img, bg, x - L, y, 1, 1, key);
    p.x = x; p.y = y; p.w = p.img.w; p.h = p.img.h;
    return p;
}

Ctl& Gui::addCtl(const Panel* panel, int x, int y, int id, int type, int param, int minV, int maxV, const int* labels, int count)
{
    // FUN_0040fd10 (controls on a panel are composited at panel position - 17)
    Ctl c;
    c.type = type; c.id = id; c.param = param; c.minV = minV; c.maxV = maxV; c.labels = labels; c.count = count;
    c.x = x + (panel ? panel->x : 0);
    c.y = y + (panel ? panel->y : 0);
    buildCtl(c, scheme, bg, c.x - L, c.y);
    ctls.push_back(std::move(c));
    return ctls.back();
}

void Gui::build()
{
    // the controls are rebuilt: a gesture still open on the held control is ended first
    if (captured >= 0 && captured < (int)ctls.size() && ctls[captured].editing) {
        endEdit(ctls[captured].param);
        ctls[captured].editing = false;
    }
    panels.clear();
    ctls.clear();
    ctls.reserve(256);
    captured = -1;
    // side strips (FUN_0040fb80: mapped, not composited)
    stripL = mappedBitmap(224, scheme.map, scheme.mapCount);
    stripR = mappedBitmap(225, scheme.map, scheme.mapCount);

    auto P = [&](int bmp, int x, int y) { panels.push_back(makePanel(bmp, x, y)); return (int)panels.size() - 1; };
    auto R = [&](int i) { return panels[i].x + panels[i].w - 1; };
    auto B = [&](int i) { return panels[i].y + panels[i].h - 1; };
    const int pVco1 = P(141, L, 0);
    const int pVco2 = P(142, R(pVco1), 0);
    const int pVco3 = P(143, R(pVco2), 0);
    const int pLfo1 = P(144, L, B(pVco1));
    const int pLfo2 = P(146, R(pLfo1), panels[pLfo1].y);
    const int pAdsr1 = P(147, L, B(pLfo1));
    const int pAdsr2 = P(148, R(pAdsr1), panels[pAdsr1].y);
    const int pLinks = P(152, panels[pVco3].x, B(pVco3));
    const int pVcf1 = P(149, R(pVco3), 0);
    const int pVcf2 = P(150, R(pVco3), B(pVcf1));
    const int pNoise = P(151, R(pVco3), B(pVcf2));
    const int pFx = P(161, R(pVcf1), 0);
    const int pGene = P(155, L, B(pAdsr1));
    const int pGen = P(154, panels[pNoise].x, B(pNoise));
    // paint order of FUN_004312e0
    {
        const int order[] = {pVco1, pVco2, pVco3, pLfo1, pLfo2, pAdsr1, pAdsr2, pLinks, pVcf1, pVcf2, pNoise, pFx, pGene, pGen};
        std::vector<Panel> sorted;
        for (int i : order) sorted.push_back(panels[i]);
        panels.swap(sorted);
    }
    auto pn = [&](int bmp) -> const Panel* { for (auto& p : panels) if (p.bmp == bmp) return &p; return nullptr; };

    // keyboard to the right of GENE. PITCH
    kbdX = pn(155)->x + pn(155)->w - 1;
    kbdY = pn(155)->y;
    buildKeyboard();

    addCtl(pn(155), 0x20, 0xf, 0x1068, 1, kParamGlobalTune, -100, 100);
    // VCO I / II
    const int vcoBmp[3] = {141, 142, 143};
    // with PARM "Enable panning" the RANGE / COARSE / FINE rows move up 10 pixels for the PAN row
    const int up = optVcoPan ? 10 : 0;
    auto panRow = [&](const Panel* p, int vco) {
        if (!optVcoPan) return;
        addCtl(p, 0x35, kVcoPanRowY, 0x1100 + vco, 1, kParamVco1Pan + vco, -100, 100);
    };
    for (int o = 0; o < 2; o++) {
        const Panel* p = pn(vcoBmp[o]);
        const int b = o * 6;
        addCtl(p, 0x6b, 8, 0x514 + o, 12, b + 0, 0, 1);
        addCtl(p, 0x35, 0x1f, o ? 0x3ed : 1000, 2, b + 1, 0, 7, kLblVcoWave);
        addCtl(p, 0x35, 0x32, o ? 0xfa2 : 0xfa1, 4, -1, 0, 0).special = o ? kSpAsVco2 : kSpAsVco1;
        addCtl(p, 0x35, 0x47 - up, 0x3e9 + o * 5, 1, b + 2, 0, 4, kLblRange);
        addCtl(p, 0x35, 0x5b - up, 0x3ea + o * 5, 1, b + 3, -12, 12);
        addCtl(p, 0x35, 0x6f - up, 0x3eb + o * 5, 1, b + 4, -100, 100);
        panRow(p, o);
        addCtl(p, 0x77, 0x1f, 0x3ec + o * 5, 3, b + 5, 0, 999);
    }
    {   // VCO III
        const Panel* p = pn(143);
        addCtl(p, 0x6b, 8, 0x516, 12, 12, 0, 1);
        addCtl(p, 0x35, 0x1f - (optVcoPan ? 9 : 0), 0x3f2, 2, 13, 0, 6, kLblVco3Wave);
        addCtl(p, 0x35, 0x33 - up, 0x517, 2, 18, 0, 1, kLblOffOn);
        addCtl(p, 0x35, 0x47 - up, 0x3f3, 1, 14, 0, 4, kLblRange);
        addCtl(p, 0x35, 0x5b - up, 0x3f4, 1, 15, -12, 12);
        addCtl(p, 0x35, 0x6f - up, 0x3f5, 1, 16, -100, 100);
        panRow(p, 2);
        addCtl(p, 0x77, 0x1f, 0x3f6, 3, 17, 0, 999);
    }
    // VCF I / II (the original wired VCF II's MODUL display to VCF I's field; fixed here)
    for (int f = 0; f < 2; f++) {
        const Panel* p = pn(f ? 150 : 149);
        const int b = 19 + f * 7;
        addCtl(p, 0x6b, 8, 0x518 + f, 12, b + 0, 0, 1);
        addCtl(p, 0x35, 0x1f, f ? 0x3fc : 0x3f7, 2, b + 1, 0, 2, kLblVcfType);
        addCtl(p, 0x35, 0x33, f ? 0x3fd : 0x3f8, 1, b + 2, 0, 3, kLblSlope);
        addCtl(p, 0x35, 0x47, f ? 0x3fe : 0x3f9, 1, b + 3, 0, 100);
        addCtl(p, 0x35, 0x5b, f ? 0x3ff : 0x3fa, 1, b + 4, 0, 200);
        addCtl(p, 0x77, 0x1f, f ? 0x400 : 0x3fb, 3, b + 5, 0, 999);
        addCtl(p, 0x35, 0x6f, f ? 0x427 : 0x426, 2, b + 6, 0, 2, kLblVcfMode);
    }
    // LFO I / II
    for (int l = 0; l < 2; l++) {
        const Panel* p = pn(l ? 146 : 144);
        const int b = 33 + l * 4;
        addCtl(p, 0x35, 0x1f, l ? 0x406 : 0x401, 2, b + 0, 0, 7, kLblLfoWave);
        addCtl(p, 0x35, 0x32, l ? 0xfac : 0xfab, 4, -1, 0, 0).special = l ? kSpAsLfo2 : kSpAsLfo1;
        addCtl(p, 0x35, 0x47, l ? 0x407 : 0x402, 1, b + 1, 1, 999);
        addCtl(p, 0x35, 0x5b, l ? 0x408 : 0x403, 1, b + 2, 0, 100);
        addCtl(p, 0x77, 0x58, l ? 0x409 : 0x404, 5, b + 3, 0, 0).style = 4;
    }
    // ADSR I / II
    for (int e = 0; e < 2; e++) {
        const Panel* p = pn(e ? 148 : 147);
        const int xs[4] = {0xe, 0x31, 0x54, 0x77};
        for (int k = 0; k < 4; k++) addCtl(p, xs[k], 0x1f, 0x410 + e * 4 + k, 3, 44 + e * 4 + k, 0, 999);
    }
    {   // NOISE
        const Panel* p = pn(151);
        addCtl(p, 0x6b, 8, 0x51a, 12, 41, 0, 1);
        addCtl(p, 0x35, 0x24, 0x424, 2, 42, 0, 3, kLblNoise);
        addCtl(p, 0x35, 0x38, 0x425, 1, 43, 0, 999);
        if (optMatrix) {
            // PARM "Enable matrix": the routing matrix button, in the free space right of TYPE / LEVEL
            Ctl& mx = addCtl(p, kMatrixBtnX, kMatrixBtnY, 0xc90, kCtlLedButton, -1, 0, 0);
            mx.special = kSpMatrix;
            buildWideLedButton(mx, scheme, bg, mx.x - L, mx.y, kMatrixBtnW, composeButtonLabel(scheme, "MATRIX", kMatrixBtnW - 6));
        }
    }
    {   // GENERAL (first block)
        const Panel* p = pn(154);
        addCtl(p, 0x10, 0x10, 0x7da, 5, 52, 0, 0).style = 0;                       // HOLD
        // CV IN (the audio input's CV mode, which the plugin has no input for) is the POLY button:
        // one voice per key over all of the engine's voices; its label in the original's letters
        Ctl& poly = addCtl(p, 0x2f, 0x10, 0x7db, 5, kParamPolyMode, 0, 1);
        poly.style = 1;
        poly.B = composeButtonLabel(scheme, "POLY", 0x15);
        poly.labelW = 0x15;
        addCtl(p, 0x10, 0x37, 0x7dc, 5, 53, 0, 0).style = 2;                       // MEM
        addCtl(p, 0x2f, 0x37, 0x7dd, 5, 54, 0, 0).style = 3;                       // START
        addCtl(p, 0x51, 0x38, 0x7de, 1, 55, 1, 999);                               // arp tempo
    }
    {   // LINKS
        const Panel* p = pn(152);
        for (int l = 0; l < 4; l++) {
            const int y0 = 0x1b + l * 0x3a;
            Ctl* c = &addCtl(p, 0x29, y0, 0x7f8 + l * 10, 6, -1, 0, 0, nullptr, 5);
            c->exclusive = true; c->ledKind = 0; c->link = l;
            c = &addCtl(p, 0x55, y0 + 0x1b, 0x7f9 + l * 10, 6, -1, 0, 1, nullptr, 3);
            c->exclusive = true; c->ledKind = 1; c->link = l;
            c = &addCtl(p, 0x73, y0, 0x7fa + l * 10, 6, -1, 0, 0, nullptr, 6);
            c->exclusive = false; c->ledKind = 2; c->link = l;
            addCtl(p, 0x39, y0 + 1, 0x7fb + l * 10, 1, linkParam(l, 8), -100, 100);
            if (optVcoPan) {
                // plugin addition: the link's PAN destination, between the MIDI and destination LEDs
                c = &addCtl(p, kLinkPanLedX, y0 + kLinkPanLedDY, 0x7fc + l * 10, 6, -1, 0, 0, nullptr, 1);
                c->exclusive = false; c->ledKind = 3; c->link = l;
            }
        }
    }
    {   // EFFECTS
        const Panel* p = pn(161);
        addCtl(p, 0x35, 0x1e, 0x81f, 2, 60, 0, 4, kLblDelay);
        addCtl(p, 0x35, 0x32, 0x820, 1, 61, 1, 999);
        addCtl(p, 0x35, 0x46, 0x821, 1, 62, 0, 100);
        addCtl(p, 0x35, 0x5a, 0x822, 1, 63, 0, 100);
        addCtl(p, 0x35, 0x6e, 0x823, 1, 64, 1, 999);
        addCtl(p, 0x35, 0x83, 0x825, 2, 65, 0, 1, kLblOffOn);
        addCtl(p, 0x35, 0x97, 0x826, 1, 66, 1, 500);
        addCtl(p, 0x35, 0xab, 0x827, 1, 67, 0, 100);
        addCtl(p, 0x35, 0xc0, 0x82a, 2, 68, 0, 2, kLblDist);
        addCtl(p, 0x35, 0xd4, 0x82c, 1, 69, -20, 20);
        addCtl(p, 0x35, 0xe8, 0x82d, 1, 70, -20, 20);
    }
    {   // GENERAL (second block) and LEDs / meter
        const Panel* p = pn(154);
        addCtl(p, 0x51, 0x11, 0xbb9, 1, 56, 0, 100);                               // portamento
        addCtl(p, 0xb3, 0x1a, 0xbc2, 7, 57, 0, 100);                               // level
        addCtl(p, 0xd6, 0x1a, 0xbc3, 7, 58, -100, 100);                            // pan
        addCtl(p, 0x8d, 0x10, 0xbc4, 5, 59, 0, 0).style = 6;                       // MUTE
        Ctl& pan = addCtl(p, 0xf8, 0x2b, 0xbc5, 5, -1, 0, 0); pan.style = 0x26; pan.special = kSpPanic;
        // command buttons in the EFFECTS panel
        const Panel* fx = pn(161);
        for (int i = 0; i < 9; i++) {
            Ctl& c = addCtl(fx, (i % 3) * 0x21 + 0xf, (i / 3) * 0x1b + 0x114, 0xc80 + i, 5, -1, 0, 0);
            c.style = i + 10;
            c.special = kSpCmd0 + i;
        }
        auto mkLed = [&](Led& l, const Panel* pp, int x, int y, int kind, int color) {
            // FUN_00427c00
            l.x = pp->x + x; l.y = pp->y + y; l.kind = kind;
            uint32_t key = 0x008080 | 0x01000000;
            if (kind == 0) {
                l.img = mappedBitmap(0xeb + color, scheme.map, scheme.mapCount);
                compositeOnBackground(l.img, bg, l.x - L, l.y, 2, 1, key);
                l.w = l.img.w / 2; l.h = l.img.h;
            } else {
                l.img = mappedBitmap(0xa7, scheme.map, scheme.mapCount);
                compositeOnBackground(l.img, bg, l.x - L, l.y, 1, 3, key);
                l.w = l.img.w; l.h = l.img.h / 3;
            }
        };
        mkLed(lfo1Led, pn(144), 0x7c, 0x34, 0, 1);
        mkLed(lfo2Led, pn(146), 0x7c, 0x34, 0, 1);
        mkLed(arpLed, p, 0x92, 0x37, 0, 1);
        mkLed(cpuLed, p, 0xf7, 0x1d, 1, 0);
        meterBmp = mappedBitmap(0x9c, scheme.map, scheme.mapCount);
        meterX = p->x + 0xb3; meterY = p->y + 6;
    }
    if (optVcoPan) {
        // the "PAN" label of the GENERAL panel (its own pixels) above each link's PAN LED
        Panel* links = nullptr; const Panel* gen = nullptr;
        for (Panel& pp : panels) { if (pp.bmp == 152) links = &pp; if (pp.bmp == 154) gen = &pp; }
        if (links && gen) {
            const Image& raw = rawBitmap(154);
            for (int l = 0; l < 4; l++) {
                const int y0 = 0x1b + l * 0x3a + kLinkPanLabelDY;
                for (int j = 0; j < 5; j++)
                    for (int i = 0; i < 14; i++)
                        if (raw.get(219 + i, 20 + j) == 0x000000)
                            links->img.set(kLinkPanLabelX + i, y0 + j, gen->img.get(219 + i, 20 + j));
            }
        }
    }
    // voice tab strip (single tab in polyphonic mode)
    tabBmp = mappedBitmap(186, scheme.map, scheme.mapCount);
    tabLed = mappedBitmap(201, scheme.map, scheme.mapCount);
    applyThemeToPanel();
    built = true;
    dirty = true;
}

void Gui::buildKeyboard()
{
    // FUN_0041a520: six 92px octaves overlapping by one pixel, then the closing piece
    const Image oct = mappedBitmap(0x99, scheme.map, scheme.mapCount);
    const Image last = mappedBitmap(0xb9, scheme.map, scheme.mapCount);
    kbd = Image(oct.w * 7 + last.w, oct.h, 0);
    int x = 0;
    for (int i = 0; i < 6; i++) { blit(kbd, x, 0, oct, 0, 0, oct.w, oct.h); x += oct.w - 1; }
    for (int i = 0; i < 20; i++) kbd.set((i % 4) + 1 + oct.w * 4, i / 4 + 0x26, 0x808080);   // middle C marker
    blit(kbd, x, 0, last, 0, 0, last.w, last.h);
}

// ---------------------------------------------------------------------------------------------
// values

int Gui::ctlValue(const Ctl& c) const
{
    if (c.special >= 0) return c.localValue;
    if (c.param >= 0) return vals[c.param];
    return 0;
}

void Gui::beginEdit(int param) { if (param >= 0 && host) host->editParam(param, true); }
void Gui::endEdit(int param) { if (param >= 0 && host) host->editParam(param, false); }

void Gui::ctlSet(Ctl& c, int v)
{
    if (c.special >= 0) { c.localValue = v; dirty = true; return; }
    if (c.param < 0) return;
    if (v < c.minV && c.type != 5 && c.type != 12) v = c.minV;
    if (v > c.maxV && c.type != 5 && c.type != 12) v = c.maxV;
    if (vals[c.param] == v) return;
    sendParam(c.param, v);
}

void Gui::sendParam(int param, int v)
{
    if (param < 0 || param >= 256) return;
    vals[param] = v;
    ownVal[param] = v;
    guardMs[param] = kEchoGuardMs;
    if (param == 60 || param == 61 || param == 64) {
        char text[64];
        if (param == 64) std::snprintf(text, sizeof text, "MOD %d/min", v);
        else if (!vals[60]) std::snprintf(text, sizeof text, "DELAY OFF   TIME %d", vals[61]);
        else if (vals[60] <= 2) std::snprintf(text, sizeof text, "LONG %d ms", vals[61]);
        else std::snprintf(text, sizeof text, "SHORT %d.%d ms", vals[61]/10, vals[61]%10);
        setStatus(text);
    }
    if (host) host->setParam(param, v);
    dirty = true;
}

bool Gui::gestureOn(int param) const
{
    if (param < 0) return false;
    if (wheelParam == param) return true;
    return captured >= 0 && captured < (int)ctls.size() && ctls[captured].editing && ctls[captured].param == param;
}

void Gui::endWheel()
{
    if (wheelParam < 0) return;
    const int p = wheelParam;
    wheelParam = -1;
    endEdit(p);
}

void Gui::finishGestures()
{
    endWheel();
    if (matrix && matrix->capturing()) matrix->close();
    if (kbdNote >= 0) {
        if (host) {
            host->sendMidi(0x80, (uint8_t)kbdNote, 0);
            if (kbdBend != 0x2000) host->sendMidi(0xE0, 0, 0x40);
            if (kbdMod != 0) host->sendMidi(0xB0, 1, 0);
        }
        noteDisplay(kbdNote, false);
        kbdNote = -1;
    }
    if (captured >= 0 && captured < (int)ctls.size()) {
        Ctl& c = ctls[captured];
        if (c.editing) { endEdit(c.param); c.editing = false; }
        c.spin = 0;
    }
    captured = -1;
}

void Gui::settleParams(int ms)
{
    // a wheel movement is one gesture for the host (one undo step), closed when the wheel rests
    if (wheelParam >= 0) {
        wheelIdleMs += ms;
        if (wheelIdleMs >= kWheelGestureMs) endWheel();
    }
    const int n = std::min(256, paramCount());
    for (int p = 0; p < n; p++) {
        if (guardMs[p] <= 0 || gestureOn(p)) continue;
        guardMs[p] -= std::max(0, ms);
        if (guardMs[p] > 0) continue;
        guardMs[p] = 0;
        if (!host) continue;
        const int real = host->engineParamValue(p);
        if (real == HostIface::kParamUnknown || real == ownVal[p]) continue;
        // The host may already be playing automation. An idle callback must never create an edit.
        setParamValue(p, real, kFromWrapper);
    }
}

int Gui::ledValue(const Ctl& c, int i) const
{
    switch (c.ledKind) {
    case 0: return vals[linkParam(c.link, 0)] == i + 1 ? 1 : 0;
    case 1: return vals[linkParam(c.link, 1)] == i + 1 ? 1 : 0;
    case 3: {   // any of the link's pan destinations (master, Pan 1 / 2 / 3)
        if (vals[linkPanParamIndex(c.link)]) return 1;
        for (int k = 0; k < 3; k++) if (vals[kParamLinkVPan + c.link * 3 + k]) return 1;
        return 0;
    }
    default: return vals[linkParam(c.link, 2 + i)] ? 1 : 0;
    }
}

void Gui::ledClick(Ctl& c, int i)
{
    // FUN_00410b40 case 6: toggle; exclusive groups clear the others
    int param, v;
    switch (c.ledKind) {
    case 0: param = linkParam(c.link, 0); v = (vals[param] == i + 1) ? 0 : i + 1; break;
    case 1: param = linkParam(c.link, 1); v = (vals[param] == i + 1) ? 0 : i + 1; break;
    case 3:
        // the PAN LED: switches the master pan on, or every pan destination of the link off
        if (ledValue(c, 0)) {
            for (int k = 0; k < 3; k++) if (vals[kParamLinkVPan + c.link * 3 + k]) editValue(kParamLinkVPan + c.link * 3 + k, 0);
            param = linkPanParamIndex(c.link); v = 0;
            if (!vals[param]) { dirty = true; return; }
        } else {
            param = linkPanParamIndex(c.link); v = 1;
        }
        break;
    default: param = linkParam(c.link, 2 + i); v = (param >= 0 && param < 256 && vals[param]) ? 0 : 1; break;
    }
    if (param < 0 || param >= 256) return;
    beginEdit(param);
    sendParam(param, v);
    endEdit(param);
}

void Gui::setParamValue(int index, int value, ValueSource src)
{
    if (index < 0 || index >= 256) return;
    if (index < paramCount()) value = std::max(paramInfo(index).minimum, std::min(paramInfo(index).maximum, value));
    if (src == kFromHost) {
        if (gestureOn(index)) return;
        // Filter a stale notification only when the engine already has another value.
        if (guardMs[index] > 0 && value != ownVal[index] && host) {
            const int real = host->engineParamValue(index);
            if (real != HostIface::kParamUnknown && real != value) return;
        }
    } else {
        ownVal[index] = value;
        guardMs[index] = src == kFromPanel ? kEchoGuardMs : 0;
    }
    if (vals[index] != value) { vals[index] = value; dirty = true; }
    if (index < paramCount()) {
        const ParamInfo& pi = paramInfo(index);
        if (pi.kind == kField || pi.kind == kLinkSource || pi.kind == kLinkMidi || pi.kind == kLinkDest)
            paramSet(patch, index, value);
    }
    if (index == kParamVcoPanOn) setVcoPanUi(value != 0);
    syncWindows();
}

void Gui::setPatch(const Patch& p)
{
    patch = p;
    soundName = p.name;
    syncWindows();
    dirty = true;
}

void Gui::setSoundName(const std::string& name)
{
    if (soundName != name) { soundName = name; dirty = true; }
}

void Gui::setLeds(int l, float peak)
{
    if (peak > peakHold) peakHold = peak;
    if (l != leds) { leds = l; dirty = true; }
    const int s1 = (l & 1) ? 1 : 0, s2 = (l & 2) ? 1 : 0, s3 = (l & 4) ? 1 : 0;
    if (lfo1Led.state != s1 || lfo2Led.state != s2 || arpLed.state != s3) {
        lfo1Led.state = s1; lfo2Led.state = s2; arpLed.state = s3; dirty = true;
    }
    const int cpu = (l >> 8) & 3;
    if (cpuLed.state != cpu) { cpuLed.state = cpu; dirty = true; }
}

void Gui::noteDisplay(int note, bool on)
{
    if (note < 0 || note > 127) return;
    if (kbdNotes[note] != on) { kbdNotes[note] = on; dirty = true; }
}

void Gui::setExternalNotes(const uint32_t bits[4])
{
    for (int n = 0; n < 128; n++) {
        const bool on = (bits[n >> 5] >> (n & 31)) & 1u;
        if (extNotes[n] != on) { extNotes[n] = on; dirty = true; }
    }
}

void Gui::clearKeyboard()
{
    for (int n = 0; n < 128; n++) {
        if (kbdNotes[n] || extNotes[n]) dirty = true;
        if (n != kbdNote) kbdNotes[n] = false;
        extNotes[n] = false;
    }
}

void Gui::setCommandLed(int idx, bool on)
{
    for (Ctl& c : ctls) {
        if (c.special != kSpCmd0 + idx) continue;
        const int v = on ? 1 : 0;
        if (c.localValue != v) { c.localValue = v; dirty = true; }
        return;
    }
}

void Gui::setFactoryList(const std::vector<std::string>& names, int current)
{
    factoryNames = names;
    factoryCurrent = current;
}

void Gui::setStatus(const std::string& msg)
{
    status = msg;
    statusMs = msg.empty() ? 0 : 4000;
    dirty = true;
}

void Gui::showValue(const Ctl& c)
{
    // sliders have no readout of their own: while one moves, its value shows in the tab (in place of the
    // sound name, like the other short messages)
    if (c.param < 0 || c.param >= paramCount()) return;
    const ParamInfo& pi = paramInfo(c.param);
    char buf[96];
    const char* unit = pi.unit != nullptr ? pi.unit : "";
    std::snprintf(buf, sizeof(buf), "%s  %d%s%s", pi.name, vals[c.param], (unit[0] && unit[0] != '%') ? " " : "", unit);
    if (status != buf) { status = buf; dirty = true; }
    statusMs = 1500;
}

// ---------------------------------------------------------------------------------------------
// painting (control paint routines FUN_004129b0, FUN_004121a0, FUN_00411530, ...)

void Gui::syncCtl(Ctl& c) const
{
    if (c.special == kSpMatrix) c.localValue = matrixOpen() ? 1 : 0;
    c.value = ctlValue(c);
    if (c.type == kCtlLedMatrix)
        for (int i = 0; i < c.count; i++) c.leds[i] = ledValue(c, i);
    if (arpDivMode(c)) {
        const ArpDivision& d = arpDivision(arpDivisionIndex(c.value));
        c.fracNum = d.num; c.fracDen = d.den;
    } else {
        c.fracDen = 0;
    }
}

bool Gui::arpDivMode(const Ctl& c) const
{
    // the arpeggiator's TEMPO with PARM "Arpeggiator TEMPO in note values of the host tempo"
    static const int tempoParam = paramIndexForField(F::ARP_TEMPO);
    return c.type == kCtlLcd && c.param == tempoParam && c.param >= 0 && vals[kParamArpSync] != 0;
}

int Gui::stepValue(const Ctl& c, int dir) const
{
    // one step of the spin buttons / wheel: the next note value in note-value mode
    if (arpDivMode(c)) {
        const int i = std::max(0, std::min(kArpDivCount - 1, arpDivisionIndex(ctlValue(c)) + (dir > 0 ? 1 : dir < 0 ? -1 : 0)));
        return arpDivision(i).tempo;
    }
    return ctlValue(c) + dir;
}

void Gui::paintLed(Canvas& out, const Led& l)
{
    // FUN_00427e50
    if (l.kind == 0) blit(out, l.x, l.y, l.img, l.state * 15, 0, l.w, l.h);
    else blit(out, l.x, l.y, l.img, 0, l.state * 9, l.w, l.h);
}

void Gui::paintMeter(Canvas& out)
{
    // FUN_00401190
    const int w = meterBmp.w, h = 11;
    Canvas t(w, h, 0);
    blit(t, 0, 0, meterBmp, 0, 0, w, h);
    const int lv = meterLevel;
    int n = lv < 0xe ? lv : 0xd;
    if (n > 0) blit(t, 0, 0, meterBmp, 0, 0xb, n * 5 + 1, h);
    if (lv > 0xd) { n = std::min(lv - 0xe, 3); if (n > 0) blit(t, 0x41, 0, meterBmp, 0, 0x16, n * 5 + 1, h); }
    if (lv > 0x10) { n = std::min(lv - 0x11, 3); if (n > 0) blit(t, 0x50, 0, meterBmp, 0, 0x21, n * 5 + 1, h); }
    blit(out, meterX, meterY, t, 0, 0, w, h);
}

void Gui::paintKeyboard(Canvas& out)
{
    // FUN_0041b070 + the note dots of FUN_0041b160
    const int w = 0x17b, h = 0x30;
    blit(out, kbdX, kbdY, kbd, kbdOffset * 13, 0, w, h);
    static const int px[12] = {5, 0xc, 0x12, 0x19, 0x1f, 0x2c, 0x33, 0x39, 0x40, 0x46, 0x4d, 0x53};
    static const bool blk[12] = {false, true, false, true, false, false, true, false, true, false, true, false};
    for (int n = 0; n < 128; n++) {
        if (!kbdNotes[n] && !extNotes[n]) continue;
        const int pc = n % 12;
        const int x = (n / 12) * 0x5b + px[pc] - kbdOffset * 13;
        const int y = blk[pc] ? 0x15 : 0x26;
        const uint32_t col = tc(kTpKeyboard, blk[pc] ? 0xffffff : 0x000000);
        for (int i = 0; i < 20; i++) {
            const int dx = x + (i % 4), dy = y + i / 4;
            if (dx >= 0 && dx < w && dy >= 0 && dy < h) out.set(kbdX + dx, kbdY + dy, col);
        }
    }
}

void Gui::paintTabs(Canvas& out)
{
    // FUN_004123f0 with a single tab (polyphonic mode)
    const int x0 = L, y0 = kbdY + 0x30, W = kWidth - L - 20 + 3, H = 0x12;
    Canvas t(W, H, tc(kTpPanels, scheme.button));
    const int tabW = 200;
    blit(t, 0, 0, tabBmp, 0, 0, 0xb, 0x12);
    for (int x = 0xb; x < tabW; x += 0xb) blit(t, x, 0, tabBmp, 0, 0x48, 0xb, 0x12);
    blit(t, tabW, 0, tabBmp, 0, 0x36, 0xb, 0x12);
    blit(t, 10, 4, tabLed, 9, 0, 9, 9);
    std::string name = soundName;
    if (!status.empty()) name = status;
    const size_t slash = name.find_last_of("\\/");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    drawText(t, 0x16, (H - 13) / 2 + 1, name.c_str(), 0x000000, 0x16, 0x16 + tabW - 0x1f);
    blit(out, x0, y0, t, 0, 0, W, H);
}

void Gui::paintZoom(Canvas& out)
{
    // readout: a recessed field with a green LED that lights at whole zoom factors, and the zoom in percent
    const int pct = (int)std::lround(zoomNow * 100.0);
    const bool exact = std::fabs(zoomNow - std::round(zoomNow)) < 1e-6;
    const uint32_t field = tabLed.get(0, 9);                    // the LED bitmap's own background
    fillRect(out, kZoomX0, kZoomY0, kZoomX1, kZoomY1, field);
    const uint32_t sh = tc(kTpPanels, scheme.shadow), hi = tc(kTpPanels, scheme.light);
    gdiLine(out, kZoomX0, kZoomY1 - 1, kZoomX0, kZoomY0, sh);
    gdiLine(out, kZoomX0, kZoomY0, kZoomX1, kZoomY0, sh);
    gdiLine(out, kZoomX1 - 1, kZoomY0 + 1, kZoomX1 - 1, kZoomY1, hi);
    gdiLine(out, kZoomX0 + 1, kZoomY1 - 1, kZoomX1 - 1, kZoomY1 - 1, hi);
    blit(out, kZoomX0 + 3, kZoomY0 + 3, tabLed, exact ? 9 : 0, 9, 9, 9);   // green LED row
    char buf[16];
    snprintf(buf, sizeof buf, "%d%%", pct);
    drawText(out, kZoomX1 - 4 - textWidth(buf), kZoomY0 + 1, buf, 0x000000, kZoomX0 + 14, kZoomX1 - 2);
    // size grip (Windows 98 style ridges) in the corner of the tab bar
    for (int py = 0; py < kGripSize; py++)
        for (int px = 0; px < kGripSize; px++) {
            const int k = px + py - (kGripSize - 1);            // >= 0: lower-right triangle
            if (k < 0) continue;
            const int r = k % 4;
            if (r == 0) out.set(kGripDrawX + px, kGripDrawY + py, hi);
            else if (r < 3) out.set(kGripDrawX + px, kGripDrawY + py, sh);
        }
}

bool Gui::uncovered(int x, int y) const
{
    return menu == nullptr && dialog == nullptr && windowAt(x, y) == nullptr;
}

bool Gui::zoomGripAt(int x, int y, bool evenUnderMenu) const
{
    if (x < kGripX0 || y < kGripY0 || x >= kWidth || y >= kHeight) return false;
    if (evenUnderMenu && menu != nullptr && !menu->contains(x, y))
        return dialog == nullptr && windowAt(x, y) == nullptr;
    return uncovered(x, y);
}

void Gui::closeMenu()
{
    if (!menu) return;
    delete menu;
    menu = nullptr;
    dirty = true;
}

bool Gui::zoomReadoutAt(int x, int y) const
{
    return x >= kZoomX0 && y >= kZoomY0 - 2 && x < kZoomX1 && y < kZoomY1 + 2 && uncovered(x, y);
}

void Gui::setZoom(double z, double limit)
{
    if (!(z > 0.0)) return;
    if (std::fabs(z - zoomNow) > 1e-9 || limit != zoomLimit) {
        zoomNow = z;
        zoomLimit = limit;
        dirty = true;
    }
}

const Image& Gui::render(int width, int height, bool animate)
{
    if (themePending && captured < 0) {   // theme edits: one rebuild per frame
        themePending = false;
        build();
        for (FloatWindow* w : stack) w->rebuild();
    }
    Canvas o(kWidth, kHeight);
    // side strips (BitBlt 20px wide from a 17px bitmap: the extra columns come out black)
    blit(o, 0, 0, stripL, 0, 0, L, 0x1d2);
    blit(o, L + 0x2f3, 0, stripR, 0, 0, 0x14, 0x1d2);
    for (const Panel& p : panels) blit(o, p.x, p.y, p.img, 0, 0, p.w, p.h);
    for (size_t i = 0; i < ctls.size(); i++) {
        if (ctls[i].strip) continue;
        syncCtl(ctls[i]);
        paintCtl(o, ctls[i], ctlScheme, captured == (int)i);
    }
    paintLed(o, lfo1Led);
    paintLed(o, lfo2Led);
    paintLed(o, arpLed);
    paintLed(o, cpuLed);
    paintMeter(o);
    paintKeyboard(o);
    paintTabs(o);
    for (size_t i = 0; i < ctls.size(); i++) {
        if (!ctls[i].strip) continue;
        syncCtl(ctls[i]);
        paintCtl(o, ctls[i], ctlScheme, captured == (int)i);
    }
    paintZoom(o);
    motion.begin(animate,lastX,lastY,tc(kTpWindows,0x000080),tc(kTpWindows,0xffffff),
                 tc(kTpWindows,0xc0c0c0),tc(kTpWindows,0x404040));
    for (FloatWindow* w : stack) if (w->isOpen()) {
        const auto slot = w==additive ? WindowMotion::Additive : w==matrix ? WindowMotion::Matrix :
                          w==seqWin ? WindowMotion::Sequencer : WindowMotion::ThemePanel;
        if (motion.window(o,slot,w->bounds())) w->paint(o);
    }
    if (dialog && motion.window(o,WindowMotion::Modal,dialog->bounds(),dialogGeneration))
        dialog->paint(o);
    if (menu) {
        const size_t start=o.ops.size();
        menu->paint(o);
        motion.popup(o,start,menu->bounds(),menu->anchorX(),menu->anchorY(),menuGeneration);
    }
    motion.finish(o);
    dirty = false;
    return renderer.draw(o, width, height);
}

// ---------------------------------------------------------------------------------------------
// input (FUN_00410b40 mouse down, FUN_004110d0 move, FUN_00410e40 up, FUN_00411020 timer)

int Gui::keyboardNoteAt(int x, int y, int& vel) const
{
    // FUN_0041a9a0
    if (y <= 5) return -1;
    const int xb = x + kbdOffset * 13;
    int base = 3;
    for (int k = 0x16; k < 0x2ee; k += 0x5b, base += 12) {
        auto in = [&](int rx, int ry, int rw, int rh) {
            if (xb >= rx && xb < rx + rw && y >= ry && y < ry + rh) {
                vel = (int)(std::fabs((double)(y - ry) / (double)rh) * 127.0);
                return true;
            }
            return false;
        };
        if (in(k - 0xd, 7, 8, 0x19)) return base - 2;
        if (in(k, 7, 8, 0x19)) return base;
        if (in(k + 0x1a, 7, 8, 0x19)) return base + 3;
        if (in(k + 0x27, 7, 8, 0x19)) return base + 5;
        if (in(k + 0x34, 7, 8, 0x19)) return base + 7;
        if (in(k - 0x16, 7, 0xd, 0x28)) return base - 3;
        if (in(k - 9, 7, 0xd, 0x28)) return base - 1;
        if (in(k + 4, 7, 0xd, 0x28)) return base + 1;
        if (in(k + 0x11, 7, 0xd, 0x28)) return base + 2;
        if (in(k + 0x1e, 7, 0xd, 0x28)) return base + 4;
        if (in(k + 0x2b, 7, 0xd, 0x28)) return base + 6;
        if (in(k + 0x38, 7, 0xd, 0x28)) return base + 8;
    }
    return -1;
}

void Gui::commandButton(int idx)
{
    if (host) host->command(idx);
}

void Gui::mouseDown(int x, int y, int button, int mods)
{
    // A click can interrupt the reverse animation even on bare metal, where
    // no control would otherwise schedule the final repaint.
    if (motion.complete()) dirty = true;
    // a press while something still holds the mouse means its release never reached us
    // (focus stolen by the host, button released outside the window): finish that drag first
    if (button == 1 && dragActive()) mouseUp(lastX, lastY, 1, 0);
    endWheel();
    lastX = x; lastY = y;
    if (menu) {
        if (menu->contains(x, y)) { menu->mouseDown(x, y, button); finishMenu(); dirty = true; return; }
        // a click outside closes the menu and still acts on what is under the pointer (one click, not
        // two); a click on the control that opened the menu only closes it
        const bool owner = menu->ownerContains(x, y);
        delete menu;
        menu = nullptr;
        dirty = true;
        if (owner) return;
    }
    if (dialog) { dialog->mouseDown(x, y, button, mods); dirty = true; return; }
    if (FloatWindow* w = windowAt(x, y)) { raise(w); w->mouseDown(x, y, button, mods); finishMenu(); dirty = true; return; }
    if ((button == 1 || button == 2) && (zoomReadoutAt(x, y) || zoomGripAt(x, y))) {
        // The readout and grip open the size menu. The wrapper handles dragging the grip.
        if (button == 2 || zoomReadoutAt(x, y)) openZoomMenu(x, y);
        return;
    }
    if (button == 2) {                       // right button: the panel's menu (and the controls' with PARM)
        openContextMenu(x, y);
        return;
    }
    if (button != 1) return;
    // keyboard
    if (x >= kbdX && x < kbdX + 0x17b && y >= kbdY && y < kbdY + 0x30) {
        int vel = 0;
        const int n = keyboardNoteAt(x - kbdX, y - kbdY, vel);
        if (n >= 0 && n < 128) {
            kbdNote = n; kbdDownX = x; kbdDownY = y; kbdMod = 0; kbdBend = 0x2000; kbdOffsetAtDown = kbdOffset;
            if (vel < 1) vel = 1;
            if (host) host->sendMidi(0x90, (uint8_t)n, (uint8_t)std::min(vel, 127));
            noteDisplay(n, true);
        }
        return;
    }
    // tab: open the factory sound list
    if (y >= kbdY + 0x30 && y < kbdY + 0x30 + 0x12 && x >= L && x < L + 211) {
        if (host) host->command(kCmdBrowse);
        return;
    }
    for (size_t i = 0; i < ctls.size(); i++) {
        Ctl& c = ctls[i];
        if (x < c.x || y < c.y || x >= c.x + c.w || y >= c.y + c.h) continue;
        const int lx = x - c.x, ly = y - c.y;
        switch (c.type) {
        case 1: case 2: {
            // FUN_00410b40: right part = spin buttons (top / bottom) with the drag strip between them;
            // the display itself also starts a drag here (the original ignored clicks on it)
            if (lx < 0x2a) c.spin = 0;
            else c.spin = ly < 7 ? 1 : (ly > 10 ? -1 : 0);
            beginEdit(c.param);
            c.editing = true;
            if (c.spin == 0) {
                c.dragY = y; c.dragVal = ctlValue(c); c.dragFine = (mods & kModShift) != 0;
            } else {
                ctlSet(c, std::max(c.minV, std::min(c.maxV, stepValue(c, c.spin))));
                c.repeatMs = 400; c.repeatLeft = 400;
            }
            captured = (int)i;
            break;
        }
        case 3: case 7: {
            // FUN_00410b40 / FUN_004110d0: the value follows the vertical movement from where the
            // button went down. The original only reacted on the knob; here the whole slider grabs,
            // and a click never changes the value by itself.
            syncCtl(c);
            beginEdit(c.param);
            c.editing = true;
            c.dragY = y; c.dragVal = ctlValue(c); c.dragPix = ctlSliderPixel(c, c.dragVal);
            c.dragFine = (mods & kModShift) != 0;
            captured = (int)i;
            break;
        }
        case 4:
            captured = (int)i;
            break;
        case 5: {
            captured = (int)i;
            if (c.special == kSpPanic || c.special >= kSpCmd0) { c.localValue = 1; break; }
            if (c.special == kSpMatrix) break;      // acts on release, like the command buttons
            beginEdit(c.param);
            ctlSet(c, ctlValue(c) ? 0 : 1);
            endEdit(c.param);
            if (c.param == kParamPolyMode && host) host->command(kCmdEngineSettings);   // the default of new PROBEs
            break;
        }
        case 6:
            ledClick(c, std::max(0, std::min(c.count - 1, ly / 9)));
            break;
        case 12:
            captured = (int)i;
            break;
        }
        dirty = true;
        return;
    }
}

void Gui::mouseMove(int x, int y, int mods)
{
    lastX = x; lastY = y;
    if (menu) { menu->mouseMove(x, y); cursor = 0; dirty = true; return; }
    if (dialog) { dialog->mouseMove(x, y, mods); cursor = 0; dirty = true; return; }
    if (FloatWindow* w = capturingWindow()) { w->mouseMove(x, y, mods); cursor = w->cursorAt(x, y); dirty = true; return; }
    if (kbdNote >= 0) {
        if (mods & kModCtrl) {   // scroll the keyboard
            int off = (kbdDownX - x) / 13 + kbdOffsetAtDown;
            off = std::max(0, std::min(0x15, off));
            if (off != kbdOffset) { kbdOffset = off; dirty = true; }
            return;
        }
        int m = kbdDownY - y;
        m = std::max(0, std::min(127, m));
        if (m != kbdMod) { kbdMod = m; if (host) host->sendMidi(0xB0, 1, (uint8_t)m); }
        int b = ((std::abs(x - kbdDownX) * 0x80) / 0x5b) * 0x40;
        if (b > 0x1fff) b = 0x1fff;
        if (x < kbdDownX) b = -b;
        const int pb = b + 0x2000;
        if (pb != kbdBend) { kbdBend = pb; if (host) host->sendMidi(0xE0, (uint8_t)(pb & 0x7f), (uint8_t)((pb >> 7) & 0x7f)); }
        return;
    }
    if (captured < 0) {
        // FUN_004110d0 (not captured): cursor feedback
        cursor = 0;
        FloatWindow* const over = windowAt(x, y);
        if (over != hoverWin) {
            if (hoverWin) { hoverWin->mouseLeave(); dirty = true; }
            hoverWin = over;
        }
        if (over) { over->mouseMove(x, y, mods); cursor = over->cursorAt(x, y); dirty = true; return; }
        if (zoomGripAt(x, y)) { cursor = 5; return; }
        if (zoomReadoutAt(x, y)) { cursor = 1; return; }
        for (const Ctl& c : ctls) {
            if (!(x >= c.x && y >= c.y && x < c.x + c.w && y < c.y + c.h)) continue;
            const int lx = x - c.x, ly = y - c.y;
            if (c.type == 1 || c.type == 2) cursor = (lx >= 0x2a && (ly < 7 || ly > 10)) ? 1 : 2;   // spin buttons / drag
            else if (c.type == 3 || c.type == 7) cursor = 2;
            else if (c.type != 0) cursor = 1;
            break;
        }
        if (x >= kbdX && x < kbdX + 0x17b && y >= kbdY && y < kbdY + 0x30) cursor = 1;
        if (y >= kbdY + 0x30 && y < kbdY + 0x30 + 0x12 && x >= L && x < L + 211) cursor = 1;
        return;
    }
    Ctl& c = ctls[captured];
    // shift pressed or released during a drag: continue from the current value instead of jumping
    const bool fine = (mods & kModShift) != 0;
    if ((c.type == 1 || c.type == 2 || c.type == 3 || c.type == 7) && c.spin == 0 && fine != c.dragFine) {
        c.dragFine = fine;
        c.dragY = y; c.dragVal = ctlValue(c); c.dragPix = ctlSliderPixel(c, c.dragVal);
    }
    switch (c.type) {
    case 1: case 2:
        if (c.spin == 0) {
            const int range = c.maxV - c.minV;
            int v = c.dragVal - (range * (y - c.dragY)) / 100;
            if (fine && range > 100) v = c.dragVal - (y - c.dragY);   // fine adjustment
            if (arpDivMode(c)) {                                      // note values: one per 6 pixels
                const int i = arpDivisionIndex(c.dragVal) + (c.dragY - y) / 6;
                v = arpDivision(std::max(0, std::min(kArpDivCount - 1, i))).tempo;
                if (i == arpDivisionIndex(c.dragVal)) v = c.dragVal;
            }
            ctlSet(c, std::max(c.minV, std::min(c.maxV, v)));
        }
        break;
    case 3: case 7: {
        // FUN_004110d0 moved the value by (dy * range / track length) from where the drag started, so a
        // knob that looked at the bottom could still be a few steps above the minimum (a VCO "at 0"
        // still sounded faintly). The knob now follows the pointer in whole pixels and every pixel
        // stands for the value drawn there: the bottom is exactly the minimum, the top the maximum.
        int v;
        if (fine) v = (c.dragY - y) + c.dragVal;                                   // fine adjustment
        else {
            const int p = std::max(0, std::min(ctlTrackLength(c), c.dragPix + (c.dragY - y)));
            v = p == c.dragPix ? c.dragVal : ctlSliderValue(c, p);
        }
        ctlSet(c, std::max(c.minV, std::min(c.maxV, v)));
        if (v != c.dragVal || c.dragY != y) showValue(c);
        break;
    }
    default:
        break;
    }
}

void Gui::mouseUp(int x, int y, int button, int mods)
{
    lastX = x; lastY = y;
    if (menu) { menu->mouseUp(x, y, button); finishMenu(); dirty = true; return; }
    if (dialog) { dialog->mouseUp(x, y, button, mods); dirty = true; return; }
    if (FloatWindow* w = capturingWindow()) { w->mouseUp(x, y, button, mods); finishMenu(); dirty = true; return; }
    if (kbdNote >= 0) {
        if (host) {
            host->sendMidi(0x80, (uint8_t)kbdNote, 0);
            if (kbdBend != 0x2000) host->sendMidi(0xE0, 0, 0x40);
            if (kbdMod != 0) host->sendMidi(0xB0, 1, 0);
        }
        noteDisplay(kbdNote, false);
        kbdNote = -1;
        return;
    }
    if (captured < 0) return;
    Ctl& c = ctls[captured];
    const bool inside = x >= c.x && y >= c.y && x < c.x + c.w && y < c.y + c.h;
    captured = -1;
    switch (c.type) {
    case 1: case 2: case 3: case 7:
        if (c.editing) { endEdit(c.param); c.editing = false; }
        c.spin = 0;
        break;
    case 4:
        if (inside) {
            int block = c.special == kSpAsVco1 ? F::MWA_VCO1 : c.special == kSpAsVco2 ? F::MWA_VCO2
                      : c.special == kSpAsLfo1 ? F::MWA_LFO1 : F::MWA_LFO2;
            openAdditive(block);
        }
        break;
    case 5:
        if (c.special == kSpPanic) { c.localValue = 0; if (inside && host) host->command(kCmdPanic); }
        else if (c.special >= kSpCmd0) { c.localValue = 0; if (inside) commandButton(c.special - kSpCmd0); }
        else if (c.special == kSpMatrix) { if (inside) toggleMatrix(); }
        break;
    case 12:
        if (inside) { beginEdit(c.param); ctlSet(c, ctlValue(c) ? 0 : 1); endEdit(c.param); }
        break;
    }
    dirty = true;
}

void Gui::wheel(int x, int y, float dy, int mods)
{
    if (menu || dragActive() || dy == 0.f) return;
    if (dialog) { dialog->wheel(x, y, dy, mods); dirty = true; return; }
    if (FloatWindow* w = windowAt(x, y)) { w->wheel(x, y, dy, mods); dirty = true; return; }
    if (dy == 0.0f) return;
    for (Ctl& c : ctls) {
        if (x < c.x || y < c.y || x >= c.x + c.w || y >= c.y + c.h) continue;
        if (c.param < 0 || c.special >= 0) return;
        if (captured >= 0) return;                   // a drag holds the mouse
        const int dir = dy > 0 ? 1 : -1;
        // the notches of one wheel movement are one gesture; each step starts from the panel's own
        // last value (late host echoes of the previous steps are not shown, see setParamValue)
        if (wheelParam != c.param) {
            endWheel();
            beginEdit(c.param);
            wheelParam = c.param;
        }
        wheelIdleMs = 0;
        int v = ctlValue(c);
        const bool slider = c.type == 3 || c.type == 7;
        if (slider && !(mods & kModShift)) {
            // sliders: the knob moves to the next even pixel (two per notch), on the value drawn there,
            // so the wheel never stops one pixel above an end: the ends are reached exactly
            const int p = ctlSliderPixel(c, v);
            const int target = dir > 0 ? (p / 2) * 2 + 2 : ((p + 1) / 2) * 2 - 2;
            v = ctlSliderValue(c, target);
        } else if (arpDivMode(c)) {
            v = stepValue(c, dir);
        } else {
            int step = dir;
            if (c.type == 1 && !(mods & kModShift) && c.maxV - c.minV > 200) step *= 10;
            v += step;
        }
        ctlSet(c, std::max(c.minV, std::min(c.maxV, v)));
        if (slider) showValue(c);
        return;
    }
}

void Gui::idle(int ms)
{
    if (motion.advance(ms)) dirty = true;
    for (Dialog* d : retired) delete d;
    retired.clear();
    settleParams(ms);
    // auto-repeat of the LCD spin buttons (FUN_00411020)
    if (captured >= 0) {
        Ctl& c = ctls[captured];
        if ((c.type == 1 || c.type == 2) && c.spin != 0) {
            c.repeatLeft -= ms;
            while (c.repeatLeft <= 0) {
                if (c.repeatMs < 0x65) c.spin += c.spin > 0 ? 1 : -1;
                else c.repeatMs = std::max(100, c.repeatMs - 0x32);
                c.repeatLeft += c.repeatMs;
                ctlSet(c, std::max(c.minV, std::min(c.maxV, stepValue(c, arpDivMode(c) ? (c.spin > 0 ? 1 : -1) : c.spin))));
            }
        }
    }
    // meter (FUN_00401450: level = peak * 18)
    const int lv = (int)(peakHold * 18.0f);
    peakHold = 0.0f;
    if (lv != meterLevel) { meterLevel = lv; dirty = true; }
    if (statusMs > 0) {
        statusMs -= ms;
        if (statusMs <= 0) { status.clear(); dirty = true; }
    }
    for (FloatWindow* w : stack) if (w->isOpen()) w->idle(ms);
}

void Gui::openSettings()
{
    retireDialog();
    dialog = Dialog::settings(this);
    dirty = true;
}

void Gui::openMessage(const std::string& title, const std::string& text)
{
    retireDialog();
    dialog = Dialog::message(this, title, text);
    dirty = true;
}

void Gui::openSoundList()
{
    retireDialog();
    dialog = Dialog::list(this, "Sound bank", factoryNames, factoryCurrent, kCmdLoadFactory, false);
    dirty = true;
}

void Gui::openList(const std::string& title, const std::vector<std::string>& names, int current, int cmdBase, bool closeOnPick)
{
    retireDialog();
    dialog = Dialog::list(this, title, names, current, cmdBase, closeOnPick);
    dirty = true;
}

bool Gui::closeOverlays()
{
    bool any = false;
    if (menu) { delete menu; menu = nullptr; any = true; }
    if (dialog) { retireDialog(); any = true; }
    for (FloatWindow* w : stack) if (w->isOpen()) { w->close(); any = true; }
    dirty = true;
    return any;
}

bool Gui::additiveOpen() const { return additive && additive->isOpen(); }

std::string Gui::additiveTitle() const { return additive ? additive->windowTitle() : std::string(); }

bool Gui::additiveLoadPmf(const unsigned char* data, size_t size)
{
    if (!additive || !additive->isOpen()) return false;
    const bool ok = additive->loadPmf(data, size);
    dirty = true;
    return ok;
}

bool Gui::additiveFftIn(const int16_t* samples, size_t frames, int sampleRate)
{
    if (!additive || !additive->isOpen()) return false;
    const bool ok = additive->fftIn(samples, frames, sampleRate);
    dirty = true;
    return ok;
}

std::vector<uint8_t> Gui::additiveSavePmf() const
{
    if (!additive || !additive->isOpen()) return {};
    return additive->savePmf();
}

void Gui::openAdditive(int block)
{
    // the AS buttons (commands 0xfa1, 0xfa2, 0xfab, 0xfac)
    if (!additive) additive = new AdditiveEditor(this);
    additive->open(block);
    raise(additive);
    dirty = true;
}

void Gui::openSequencer(SeqHostIface* h, SeqDoc* d)
{
    if (!seqWin) seqWin = new SequencerWindow(this, h, d);
    seqWin->open();
    raise(seqWin);
}

void Gui::toggleSequencer(SeqHostIface* h, SeqDoc* d)
{
    if (sequencerOpen()) { seqWin->close(); dirty = true; }
    else openSequencer(h, d);
}

bool Gui::sequencerOpen() const { return seqWin != nullptr && seqWin->isOpen(); }

void Gui::setVcoPanUi(bool on)
{
    if (on == optVcoPan) return;
    optVcoPan = on;
    build();
    for (FloatWindow* w : stack) w->rebuild();
    dirty = true;
}

void Gui::setMatrixEnabled(bool on)
{
    if (on == optMatrix) return;
    optMatrix = on;
    if (!on && matrixOpen()) matrix->close();
    build();
    for (FloatWindow* w : stack) w->rebuild();
    dirty = true;
}

void Gui::openAbout()
{
    retireDialog();
    dialog = Dialog::about(this);
    dirty = true;
}

void Gui::openThemeEditor()
{
    if (!themeEd) themeEd = new ThemeEditor(this);
    themeEd->show();
    raise(themeEd);
}

void Gui::openMatrix()
{
    if (!optMatrix) return;                  // PARM "Enable matrix" is off
    if (!matrix) matrix = new RoutingMatrix(this);
    matrix->show();
    raise(matrix);
}

void Gui::toggleMatrix()
{
    if (matrixOpen()) { matrix->close(); dirty = true; }
    else openMatrix();
}

bool Gui::matrixOpen() const { return matrix != nullptr && matrix->isOpen(); }

void Gui::openMenu(int x, int y, std::vector<MenuItem> items, std::function<void(int)> onPick,
                   int ownerX0, int ownerY0, int ownerX1, int ownerY1)
{
    delete menu;
    ++menuGeneration;
    menu = new PopupMenu(this, x, y, std::move(items), std::move(onPick));
    menu->setOwner(ownerX0, ownerY0, ownerX1, ownerY1);
    dirty = true;
}

void Gui::openZoomMenu(int x, int y)
{
    std::vector<MenuItem> items;
    items.push_back(MenuItem::head("Window size"));
    int selected = 0;
    const int shown = std::clamp((int)zoomLimit, 4, 8);
    char buf[96];
    for (int p = 100; p <= shown * 100; p += p < 200 ? 25 : 100) {
        const double scale = p / 100.0;
        MenuItem m;
        // Match the aspect constraint that DPF applies to rounded window sizes.
        const double fit = std::min(std::round(kWidth * scale) / kWidth, std::round(kHeight * scale) / kHeight);
        const long w = std::lround(kWidth * fit), h = std::lround(kHeight * fit);
        snprintf(buf, sizeof buf, "%d%%     %ld x %ld", p, w, h);
        m.text = buf;
        m.id = kCmdZoom + p;
        m.checked = std::fabs(zoomNow - std::min(w / (double)kWidth, h / (double)kHeight)) < 1e-6;
        if (m.checked) selected = p;
        if (zoomLimit > 0 && scale > zoomLimit) { m.enabled = false; m.text += "  (larger than the screen)"; }
        items.push_back(m);
    }
    items.push_back(MenuItem::sep());
    MenuItem filter;
    filter.text = "Smart pixel scaling";
    filter.id = kCmdSmartPixels;
    filter.checked = smart;
    items.push_back(filter);
    items.push_back(MenuItem::sep());
    const char* mode = zoomNow==1 ? "pixel-exact" : smart ? "vector" : "nearest";
    if (selected) snprintf(buf, sizeof buf, "Now %d%% (%s)", selected, mode);
    else snprintf(buf, sizeof buf, "Now %.1f%% (%s)", zoomNow * 100, mode);
    MenuItem now; now.text = buf; now.enabled = false; items.push_back(now);
    MenuItem hint; hint.text = "Drag the corner grip for any size"; hint.enabled = false; items.push_back(hint);
    openMenu(x, y, std::move(items), [this](int id) {
        if (id == kCmdSmartPixels) setSmartPixels(!smart);
        if (host) host->command(id);
    },
             kZoomX0, kZoomY0 - 2, kZoomX1, kZoomY1 + 2);
}

void Gui::finishMenu()
{
    // runs the picked action after the menu is gone (the action may open another menu or window)
    if (!menu || !menu->closed()) return;
    int id = -1;
    std::function<void(int)> cb = menu->takePick(id);
    delete menu;
    menu = nullptr;
    dirty = true;
    if (cb && id >= 0) cb(id);
}

// ---------------------------------------------------------------------------------------------
// edits from the windows and menus

void Gui::editBegin(int param) { beginEdit(param); }
void Gui::editEnd(int param) { endEdit(param); }

void Gui::editSet(int param, int value)
{
    if (param < 0 || param >= paramCount()) return;
    const ParamInfo& pi = paramInfo(param);
    value = std::max(pi.minimum, std::min(pi.maximum, value));
    if (vals[param] == value) return;
    sendParam(param, value);
    if (pi.kind == kField || pi.kind == kLinkSource || pi.kind == kLinkMidi || pi.kind == kLinkDest)
        paramSet(patch, param, value);
    syncWindows();
    dirty = true;
}

void Gui::wheelValue(int param, int value)
{
    if (wheelParam != param) {
        endWheel();
        beginEdit(param);
        wheelParam = param;
    }
    wheelIdleMs = 0;
    editSet(param, value);
}

void Gui::editValue(int param, int value)
{
    beginEdit(param);
    editSet(param, value);
    endEdit(param);
}

// ---------------------------------------------------------------------------------------------
// right-click menus (PARM option): the choices of the control under the pointer

namespace {
enum : int { kMenuTheme = 100001, kMenuMatrix, kMenuParm, kMenuOpenAs, kMenuPanic, kMenuZoom, kMenuAbout,
              kMenuPan0 = 100100,      // + 0 master pan, 1..3 Pan 1 / 2 / 3 of a link
              kMenuMorph0 = 101000,
              kMenuValue = 200000 };   // + parameter value (values may be negative)
}

void Gui::openContextMenu(int x, int y)
{
    std::vector<MenuItem> items;
    std::function<void(int)> act;
    bool checkedOne = false;   // several entries can share the current value: tick the first
    auto item = [&](const std::string& t, int id, bool checked = false) {
        MenuItem m; m.text = t; m.id = id; m.checked = checked && !checkedOne; items.push_back(m);
        checkedOne = checkedOne || checked;
    };
    auto global = [this, x, y](int id) {
        switch (id) {
        case kMenuTheme: openThemeEditor(); break;
        case kMenuMatrix: openMatrix(); break;
        case kMenuZoom: openZoomMenu(x, y); break;
        case kMenuParm: if (host) host->command(kCmdParm); break;
        case kMenuPanic: if (host) host->command(kCmdPanic); break;
        case kMenuAbout: openAbout(); break;
        default: break;
        }
    };
    // the pan destinations of a link (PARM "Enable panning"): master pan (all VCOs) and Pan 1 / 2 / 3
    auto panParam = [](int l, int k) { return k == 0 ? linkPanParamIndex(l) : kParamLinkVPan + l * 3 + (k - 1); };
    auto panItems = [&](int l) {
        static const char* const names[4] = {"Master Pan (VCO Panning)", "Pan 1 (VCO I)", "Pan 2 (VCO II)", "Pan 3 (VCO III)"};
        for (int k = 0; k < 4; k++) { checkedOne = false; item(names[k], kMenuPan0 + k, vals[panParam(l, k)] != 0); }
    };
    auto matrixItem = [&]() {
        if (!optMatrix) return;
        items.push_back(MenuItem::sep());
        item("Routing matrix...", kMenuMatrix);
    };
    // menus of the controls with PARM "Right-click menus on controls"; the panel's menu always
    const Ctl* hit = nullptr;
    if (optContext)
        for (const Ctl& c : ctls)
            if (x >= c.x && y >= c.y && x < c.x + c.w && y < c.y + c.h) { hit = &c; break; }

    if (hit && hit->type == kCtlButton && hit->special >= kSpAsVco1 && hit->special <= kSpAsLfo2) {
        // AS buttons: the additive window and the factory harmonic sets
        static const char* const names[4] = {"VCO I", "VCO II", "LFO I", "LFO II"};
        const int k = hit->special - kSpAsVco1;
        const int block = k == 0 ? F::MWA_VCO1 : k == 1 ? F::MWA_VCO2 : k == 2 ? F::MWA_LFO1 : F::MWA_LFO2;
        items.push_back(MenuItem::head(std::string(names[k]) + " additive harmonics"));
        item("Open harmonics window", kMenuOpenAs);
        if (!morphNames.empty()) {
            items.push_back(MenuItem::sep());
            for (size_t i = 0; i < morphNames.size(); i++) item("Load set: " + morphNames[i], kMenuMorph0 + (int)i);
        }
        act = [this, block](int id) {
            openAdditive(block);
            if (id >= kMenuMorph0 && host) host->command(kCmdMorphPick + (id - kMenuMorph0));
        };
    } else if (hit && hit->special == kSpMatrix) {
        items.push_back(MenuItem::head("Routing matrix"));
        item(matrixOpen() ? "Close the routing matrix" : "Open the routing matrix", kMenuMatrix);
        act = [this](int) { toggleMatrix(); };
    } else if (hit && hit->type == kCtlLedMatrix && hit->ledKind == 3) {
        const int l = hit->link;
        char head[48];
        snprintf(head, sizeof head, "Link %d destination PAN", l + 1);
        items.push_back(MenuItem::head(head));
        panItems(l);
        matrixItem();
        act = [this, l, global, panParam](int id) {
            if (id == kMenuMatrix) { global(id); return; }
            const int p = panParam(l, id - kMenuPan0);
            editValue(p, vals[p] ? 0 : 1);
        };
    } else if (hit && hit->type == kCtlLedMatrix) {
        // link LEDs: source / MIDI modifier / destinations of the link
        const int l = hit->link;
        const int which = hit->ledKind == 0 ? 0 : hit->ledKind == 1 ? 1 : 2;
        char head[48];
        snprintf(head, sizeof head, "Link %d %s", l + 1, which == 0 ? "source" : which == 1 ? "MIDI modifier" : "destinations");
        items.push_back(MenuItem::head(head));
        const int p0 = linkParamIndex(l, which);
        if (which < 2) {
            const ParamInfo& pi = paramInfo(p0);
            for (int v = pi.minimum; v <= pi.maximum; v++) item(pi.labels[v - pi.minimum], v, vals[p0] == v);
        } else {
            static const char* const dst[6] = {"VCO I", "VCO II", "VCO III", "VCF I", "VCF II", "VCA"};
            for (int d = 0; d < 6; d++) { checkedOne = false; item(dst[d], d, vals[linkParamIndex(l, 2 + d)] != 0); }
            if (optVcoPan) { items.push_back(MenuItem::sep()); panItems(l); }
        }
        matrixItem();
        act = [this, l, which, global, panParam](int id) {
            if (id == kMenuMatrix) { global(id); return; }
            if (id >= kMenuPan0 && id < kMenuPan0 + 4) {
                const int p = panParam(l, id - kMenuPan0);
                editValue(p, vals[p] ? 0 : 1);
                return;
            }
            if (which < 2) editValue(linkParamIndex(l, which), id);
            else editValue(linkParamIndex(l, 2 + id), vals[linkParamIndex(l, 2 + id)] ? 0 : 1);
        };
    } else if (hit && arpDivMode(*hit)) {
        // TEMPO in note values of the host tempo
        const int param = hit->param;
        items.push_back(MenuItem::head("Arpeggiator TEMPO (host tempo)"));
        const int cur = arpDivisionIndex(vals[param]);
        for (int i = 0; i < kArpDivCount; i++) {
            const ArpDivision& d = arpDivision(i);
            char buf[48];
            const bool dotted = d.num == 3, triplet = d.den % 3 == 0;
            if (dotted) snprintf(buf, sizeof buf, "%d/%d  (dotted 1/%d)", d.num, d.den, d.den * 2 / 3);
            else if (triplet) snprintf(buf, sizeof buf, "1/%d  (1/%d triplet)", d.den, d.den * 2 / 3);
            else snprintf(buf, sizeof buf, "1/%d", d.den);
            item(buf, kMenuValue + d.tempo, i == cur);
        }
        act = [this, param](int id) { editValue(param, id - kMenuValue); };
    } else if (hit && hit->param >= 0 && hit->param < paramCount()) {
        const int param = hit->param;
        const ParamInfo& pi = paramInfo(param);
        items.push_back(MenuItem::head(pi.name));
        if (pi.labels) {
            for (int v = pi.minimum; v <= pi.maximum; v++) item(pi.labels[v - pi.minimum], kMenuValue + v, vals[param] == v);
        } else {
            char buf[64];
            const int def = defVals[param];
            snprintf(buf, sizeof buf, "Default (%d)", def); item(buf, kMenuValue + def, vals[param] == def);
            snprintf(buf, sizeof buf, "Minimum (%d)", pi.minimum); item(buf, kMenuValue + pi.minimum, vals[param] == pi.minimum);
            if (pi.minimum < 0 && pi.maximum > 0) item("Centre (0)", kMenuValue, vals[param] == 0);
            snprintf(buf, sizeof buf, "Maximum (%d)", pi.maximum); item(buf, kMenuValue + pi.maximum, vals[param] == pi.maximum);
            items.push_back(MenuItem::sep());
            for (int q = 1; q <= 3; q++) {
                const int v = pi.minimum + (pi.maximum - pi.minimum) * q / 4;
                snprintf(buf, sizeof buf, "%d%%  (%d)", q * 25, v);
                item(buf, kMenuValue + v, vals[param] == v);
            }
        }
        // One-shot calculator. Only the existing TIME value is sent to the host.
        if (param == 61 && host && vals[60] != 0) {
            const double bpm = host->delayTempo();
            if (bpm >= 1 && bpm <= 999) {
                char label[64];
                snprintf(label, sizeof label, "Set once at %.1f BPM", bpm);
                items.push_back(MenuItem::sep());
                items.push_back(MenuItem::head(label));
                const bool shortTime = vals[60] > 2;
                for (const int div : {4, 8, 16, 32, 64}) {
                    const int v = (int)std::lround((shortTime ? 2400000.0 : 240000.0) / (bpm * div));
                    if (v < pi.minimum || v > pi.maximum) continue;
                    snprintf(label, sizeof label, "1/%d   %.1f ms", div, shortTime ? v * .1 : (double)v);
                    item(label, kMenuValue + v, vals[param] == v);
                }
            }
        }
        const bool isLinkAmount = param >= linkParamIndex(0, 0) && param <= linkParamIndex(3, 8) && (param - linkParamIndex(0, 0)) % 9 == 8;
        if (isLinkAmount) matrixItem();
        act = [this, param, global](int id) {
            if (id == kMenuMatrix) { global(id); return; }
            editValue(param, id - kMenuValue);
        };
    } else {
        // the panel itself
        items.push_back(MenuItem::head(kVersionName));
        item("Theme editor...", kMenuTheme);
        if (optMatrix) item("Routing matrix...", kMenuMatrix);
        item("Preferences (PARM)...", kMenuParm);
        item("Window size...", kMenuZoom);
        items.push_back(MenuItem::sep());
        item("All notes off (PANIC)", kMenuPanic);
        items.push_back(MenuItem::sep());
        item("About PROBE...", kMenuAbout);
        act = global;
    }
    openMenu(x, y, std::move(items), act);
}

}} // namespace probe::gui

// PROBE GUI - additive synthesis window (LLDMorph) and modal dialogs
#include "Dialogs.h"
#include "Gui.h"
#include "../engine/dsp.h"
#include "../engine/tables.h"
#include "../engine/fftin.h"
#include "../../plugin/Params.h"
#include "../engine/synth.h"

#include <cstring>
#include <cmath>
#include <algorithm>

namespace probe { namespace gui {

namespace {
const int kLblPreset[] = {14, 0, 1, 2, 3, 4};

// FUN_0041da40: harmonic content of the basic waveforms (type = VCO wave + 1)
void presetHarmonics(int type, double* h, int n, double* level)
{
    for (int i = 0; i < n; i++) h[i] = 0.0;
    h[0] = 1.0;
    *level = 0.4;
    if (type == 2) {
        for (int k = 3; k - 1 < n; k += 2) h[k - 1] = 1.0 / (double)(k * k);
        *level = 0.4;
        return;
    }
    if (type == 5 || type == 3 || type == 4) {
        for (int k = 3; k - 1 < n; k += 2) h[k - 1] = 1.0 / (double)k;
        *level = 0.4;
    }
    if (type == 3 || type == 4) {
        for (int k = 2; k - 1 < n; k += 2) h[k - 1] = 1.0 / (double)k;
        *level = 0.3;
    }
}

inline double getD(const int32_t* p) { double d; memcpy(&d, p, 8); return d; }
inline void setD(int32_t* p, double d) { memcpy(p, &d, 8); }

void frame3d(Image& o, int x0, int y0, int x1, int y1, uint32_t tl, uint32_t br)
{
    gdiLine(o, x0, y1 - 1, x0, y0, tl);
    gdiLine(o, x0, y0, x1, y0, tl);
    gdiLine(o, x1 - 1, y0 + 1, x1 - 1, y1, br);
    gdiLine(o, x0, y1 - 1, x1 - 1, y1 - 1, br);
}

void drawCaption(const Gui* g, Image& o, int x, int y, int w, const std::string& title)
{
    // small caption bar, Windows 98 style (navy to blue)
    for (int i = 0; i < w; i++) {
        const int r = 0 + (16 - 0) * i / std::max(1, w - 1);
        const int gg = 0 + (132 - 0) * i / std::max(1, w - 1);
        const int b = 128 + (208 - 128) * i / std::max(1, w - 1);
        const uint32_t c = g->tc(kTpWindows, rgb(r, gg, b));
        for (int j = 0; j < 16; j++) o.set(x + i, y + j, c);
    }
    const uint32_t ink = g->tc(kTpWindows, 0xffffff);
    drawTextBold(o, x + 4, y + 2, title.c_str(), ink, x, x + w - 20);
}

void drawCloseBox(const Gui* g, Image& o, int x, int y)
{
    fillRect(o, x, y, x + 14, y + 12, g->tc(kTpWindows, 0xc0c0c0));
    frame3d(o, x, y, x + 14, y + 12, g->tc(kTpWindows, 0xffffff), g->tc(kTpWindows, 0x404040));
    const uint32_t ink = g->tc(kTpWindows, 0x000000);
    for (int i = 0; i < 6; i++) {
        o.set(x + 4 + i, y + 3 + i, ink); o.set(x + 5 + i, y + 3 + i, ink);
        o.set(x + 9 - i, y + 3 + i, ink); o.set(x + 10 - i, y + 3 + i, ink);
    }
}
} // namespace

void paintBevel(const Gui* g, Image& o, int x0, int y0, int x1, int y1, bool sunken)
{
    frame3d(o, x0, y0, x1, y1, g->tc(kTpWindows, sunken ? 0x808080 : 0xffffff), g->tc(kTpWindows, sunken ? 0xffffff : 0x404040));
}

void paintWindowFrame(const Gui* g, Image& out, int x, int y, int w, int h, const std::string& title, bool closeBox)
{
    fillRect(out, x, y, x + w, y + h, g->tc(kTpWindows, 0xc0c0c0));
    frame3d(out, x, y, x + w, y + h, g->tc(kTpWindows, 0xdfdfdf), g->tc(kTpWindows, 0x000000));
    frame3d(out, x + 1, y + 1, x + w - 1, y + h - 1, g->tc(kTpWindows, 0xffffff), g->tc(kTpWindows, 0x808080));
    drawCaption(g, out, x + 3, y + 3, w - 6, title);
    if (closeBox) drawCloseBox(g, out, x + w - 19, y + 5);
}

void paintPushButton(const Gui* g, Image& out, int x, int y, int w, int h, const char* text, bool down)
{
    fillRect(out, x, y, x + w, y + h, g->tc(kTpWindows, 0xc0c0c0));
    frame3d(out, x, y, x + w, y + h, g->tc(kTpWindows, down ? 0x404040 : 0xffffff), g->tc(kTpWindows, down ? 0xffffff : 0x404040));
    const int tw = textWidth(text);
    drawText(out, x + w / 2 - tw / 2 + (down ? 1 : 0), y + (h - 13) / 2 + (down ? 1 : 0), text, g->tc(kTpWindows, 0x000000));
}

// =============================================================================================
// AdditiveEditor
// =============================================================================================
AdditiveEditor::AdditiveEditor(Gui* g) : FloatWindow(g) {}

int32_t* AdditiveEditor::blk() { return &gui->patch.v[block]; }

void AdditiveEditor::buildControls()
{
    // FUN_00408f20 (OnCreate). The morph panel is composited against the lower half of the background
    // (y + 480), falling back to the top for the 475-line backgrounds.
    ctls.clear();
    const Scheme& s = gui->scheme;
    panel = mappedBitmap(0xa9, s.map, s.mapCount);
    uint32_t key = 0x008080 | 0x01000000;
    compositeOnBackground(panel, gui->bg, 0, 0x1e0, 1, 1, key);
    auto add = [&](int x, int y, int id, int type, int minV, int maxV, const int* labels = nullptr) -> Ctl& {
        Ctl c;
        c.type = type; c.id = id; c.x = x; c.y = y; c.minV = minV; c.maxV = maxV; c.labels = labels;
        buildCtl(c, s, gui->bg, x, y + 0x1e0);
        ctls.push_back(std::move(c));
        return ctls.back();
    };
    ctls.reserve(32);
    add(0xea, 0xb, 1000, kCtlLedButton, 0, 0).style = 7;          // MEM1
    add(0xea, 0x22, 0x3e9, kCtlLedButton, 0, 0).style = 8;        // MEM2
    add(0xea, 0x44, 0x3ec, kCtlSmallSlider, 0, 100);              // level
    for (int i = 0; i < 20; i++) add(0xf + 12 * i, 0x7e, 0x3fc + i, kCtlThinSlider, 0, 999);
    add(0x118, 0x16, 0x3f2, kCtlIcon, 0, 5, kLblPreset);         // PRESET
    {
        Ctl c;
        c.type = kCtlLedMatrix; c.id = 0x3eb; c.x = 0x117; c.y = 0x3b; c.count = 5; c.exclusive = true; c.maxV = 0;
        buildCtl(c, s, gui->bg, c.x, c.y + 0x1e0);
        ctls.push_back(std::move(c));
    }
    const int menuY[6] = {0x6d, 0x81, 0x95, 0xa9, 0xd1, 0xbd};
    const int menuStyle[6] = {0, 1, 2, 3, 4, 6};
    for (int i = 0; i < 6; i++) add(0x118, menuY[i], 0x3f3 + i, kCtlMenuButton, 0, 0).style = menuStyle[i];
    gui->theme.applyImage(panel, kTpPanels);
    for (Ctl& c : ctls) gui->themeCtl(c);
}

void AdditiveEditor::open(int b)
{
    block = b;
    title = b == F::MWA_VCO1 ? "Vco 1" : b == F::MWA_VCO2 ? "Vco 2" : b == F::MWA_LFO1 ? "Lfo 1" : "Lfo 2";
    // side effects of the AS buttons (commands 0xfa1/0xfa2: VCO -> additive, 0xfab/0xfac: LFO -> additive)
    if (b == F::MWA_VCO1 || b == F::MWA_VCO2) {
        const int waveParam = b == F::MWA_VCO1 ? 1 : 7;
        const int wave = gui->vals[waveParam];
        if (wave < 6) {
            int32_t* bl = blk();
            const int base = bl[MWA::CURSLOT] != 0 ? MWA::SLOT2_D : MWA::SLOT1_D;
            double h[20], lvl;
            presetHarmonics(wave + 1, h, 20, &lvl);
            for (int k = 0; k < 20; k++) setD(&bl[base + 2 * k], h[k]);
            setD(&bl[MWA::LEVEL_D], lvl);
            commit();
            gui->editValue(waveParam, 6);
        }
    } else {
        const int waveParam = b == F::MWA_LFO1 ? 33 : 37;
        if (gui->vals[waveParam] != 5) gui->editValue(waveParam, 5);
    }
    buildControls();
    selectSlot(blk()[MWA::CURSLOT] + 1);
}

void AdditiveEditor::close()
{
    block = -1;
    captured = -1;
    dragging = false;
    drawing = false;
}

void AdditiveEditor::rebuild()
{
    if (block >= 0) buildControls(), sync();
}

void AdditiveEditor::sync()
{
    if (block < 0 || ctls.empty()) return;
    int32_t* bl = blk();
    const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
    if (captured < 3 || captured > 22)
        for (int k = 0; k < 20; k++) ctls[3 + k].value = ftol(getD(&bl[base + 2 * k]) * 999.0);
    for (int i = 0; i < 5; i++) ctls[24].leds[i] = (bl[MWA::MODSRC] == i) ? 1 : 0;
    if (captured != 2) ctls[2].value = ftol(getD(&bl[MWA::LEVEL_D]) * 100.0);
}

void AdditiveEditor::selectSlot(int s)
{
    // FUN_0040a4f0
    slot = s;
    ctls[0].value = s == 1 ? 1 : 0;
    ctls[1].value = s == 2 ? 1 : 0;
    int32_t* bl = blk();
    bl[MWA::CURSLOT] = s - 1;
    sync();
    commit();
}

void AdditiveEditor::commit()
{
    if (block >= 0 && gui->host) gui->host->setMwaBlock(block, blk());
}

void AdditiveEditor::command(Ctl& c)
{
    // FUN_004094c0
    int32_t* bl = blk();
    switch (c.id) {
    case 1000: selectSlot(1); break;
    case 0x3e9: selectSlot(2); break;
    case 0x3eb:
        for (int i = 0; i < 5; i++) if (c.leds[i] == 1) bl[MWA::MODSRC] = i;
        commit();
        break;
    case 0x3ec:
        setD(&bl[MWA::LEVEL_D], (double)c.value * 0.01);
        commit();
        break;
    case 0x3f2: {
        const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
        if (c.value < 1) {
            for (int k = 0; k < 20; k++) setD(&bl[base + 2 * k], 0.0);
            setD(&bl[MWA::LEVEL_D], 0.5);
        } else {
            double h[20], lvl;
            presetHarmonics(c.value, h, 20, &lvl);
            for (int k = 0; k < 20; k++) setD(&bl[base + 2 * k], h[k]);
            setD(&bl[MWA::LEVEL_D], lvl);
        }
        selectSlot(slot);
        break;
    }
    case 0x3f3: if (gui->host) gui->host->command(kCmdMorphLoad); break;   // LOAD...
    case 0x3f4: if (gui->host) gui->host->command(kCmdMorphSave); break;   // SAVE...
    case 0x3f5: {   // COPY
        const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
        for (int k = 0; k < 20; k++) clip[k] = getD(&bl[base + 2 * k]);
        clip[20] = getD(&bl[MWA::LEVEL_D]);
        hasClip = true;
        break;
    }
    case 0x3f6:     // PASTE (harmonics only, like the original)
        if (hasClip) {
            const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
            for (int k = 0; k < 20; k++) setD(&bl[base + 2 * k], clip[k]);
            selectSlot(slot);
        }
        break;
    case 0x3f7: close(); break;      // CLOSE
    case 0x3f8:                      // FFT IN: harmonics from a .wav file (FUN_00409ee0)
        if (gui->host) gui->host->command(kCmdFftIn);
        break;
    default:
        if (c.id >= 0x3fc && c.id < 0x3fc + 20) {
            const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
            for (int k = 0; k < 20; k++) setD(&bl[base + 2 * k], (double)ctls[3 + k].value * 0.001001001001001001);
            commit();
        }
        break;
    }
}

bool AdditiveEditor::contains(int x, int y) const
{
    if (block < 0) return false;
    return x >= wx && y >= wy && x < wx + kClientW + 2 * kFrame && y < wy + kClientH + kCaption + 2 * kFrame;
}

void AdditiveEditor::mouseDown(int x, int y, int button, int mods)
{
    (void)mods;
    if (block < 0 || button != 1) return;
    const int cx = wx + kFrame, cy = wy + kFrame + kCaption;
    if (y < cy) {
        // close box or caption drag
        if (x >= wx + kFrame + kClientW - 18 && x < wx + kFrame + kClientW - 2) { close(); return; }
        dragging = true; dragDX = x - wx; dragDY = y - wy;
        return;
    }
    const int lx = x - cx, ly = y - cy;
    if (gui->drawHarmonics() && harmonicAt(lx, ly) >= 0) {
        drawing = true;
        drawK = -1;
        drawTo(lx, ly);
        return;
    }
    for (size_t i = 0; i < ctls.size(); i++) {
        Ctl& c = ctls[i];
        if (!c.hit(lx, ly)) continue;
        const int px = lx - c.x, py = ly - c.y;
        switch (c.type) {
        case kCtlIcon:
            if (px < 0x2a) { c.spin = 0; c.dragY = y; c.dragVal = c.value; }
            else {
                c.spin = py < 7 ? 1 : (py > 10 ? -1 : 0);
                if (c.spin != 0) {
                    c.value = std::max(c.minV, std::min(c.maxV, c.value + c.spin));
                    command(c);
                    c.repeatMs = 400; c.repeatLeft = 400;
                } else { c.dragY = y; c.dragVal = c.value; }
            }
            captured = (int)i;
            break;
        case kCtlSmallSlider: case kCtlThinSlider:
            // relative drag from wherever the button went down (no jump on the click itself)
            c.dragY = y; c.dragVal = c.value;
            captured = (int)i;
            break;
        case kCtlLedButton:
            c.value = c.value ? 0 : 1;
            captured = (int)i;
            break;
        case kCtlLedMatrix: {
            const int k = std::max(0, std::min(c.count - 1, py / 9));
            c.leds[k] = c.leds[k] != 1 ? 1 : 0;
            if (c.exclusive)
                for (int j = 0; j < c.count; j++) if (j != k) c.leds[j] = 0;
            command(c);
            break;
        }
        case kCtlMenuButton:
            captured = (int)i;
            break;
        default: break;
        }
        return;
    }
}

void AdditiveEditor::mouseMove(int x, int y, int mods)
{
    if (drawing) {
        drawTo(x - (wx + kFrame), y - (wy + kFrame + kCaption));
        return;
    }
    if (dragging) {
        wx = std::max(-kClientW + 40, std::min(Gui::kWidth - 40, x - dragDX));
        wy = std::max(0, std::min(Gui::kHeight - 30, y - dragDY));
        return;
    }
    if (captured < 0) return;
    Ctl& c = ctls[captured];
    switch (c.type) {
    case kCtlIcon:
        if (c.spin == 0) {
            const int v = c.dragVal - ((c.maxV - c.minV) * (y - c.dragY)) / 100;
            const int nv = std::max(c.minV, std::min(c.maxV, v));
            if (nv != c.value) { c.value = nv; command(c); }
        }
        break;
    case kCtlSmallSlider: case kCtlThinSlider: {
        int v = ((c.dragY - y) * (c.maxV - c.minV)) / ctlTrackLength(c) + c.dragVal;
        if (mods & Gui::kModShift) v = (c.dragY - y) + c.dragVal;
        v = std::max(c.minV, std::min(c.maxV, v));
        if (v != c.value) { c.value = v; command(c); }
        break;
    }
    default: break;
    }
}

void AdditiveEditor::mouseUp(int x, int y, int button, int mods)
{
    (void)button; (void)mods;
    if (drawing) { drawing = false; drawK = -1; return; }
    if (dragging) { dragging = false; return; }
    if (captured < 0) return;
    Ctl& c = ctls[captured];
    const int lx = x - (wx + kFrame), ly = y - (wy + kFrame + kCaption);
    const bool inside = c.hit(lx, ly);
    captured = -1;
    c.spin = 0;
    if (c.type == kCtlLedButton || (c.type == kCtlMenuButton && inside)) command(c);
}

int AdditiveEditor::harmonicAt(int lx, int ly) const
{
    // the 20 harmonic sliders (controls 3..22) sit 12 pixels apart; the gaps belong to the nearest one
    if (ctls.size() < 23) return -1;
    const Ctl& first = ctls[3];
    const Ctl& last = ctls[22];
    if (ly < first.y || ly >= first.y + first.h) return -1;
    if (lx < first.x - 2 || lx >= last.x + last.w + 2) return -1;
    const int pitch = ctls[4].x - ctls[3].x;
    int k = (lx - first.x + (pitch - first.w) / 2) / pitch;
    return std::max(0, std::min(19, k));
}

int AdditiveEditor::valueAtY(const Ctl& c, int ly) const
{
    // inverse of ctlKnobRect: the knob centre lands on the pointer
    int kx, ky, kw, kh;
    ctlKnobRect(c, kx, ky, kw, kh);
    const int Lr = ctlTrackLength(c);
    const int py = ly - c.y;
    const int v = c.minV + (int)std::lround((double)(Lr + 1 - (py - kh / 2)) * (c.maxV - c.minV) / (double)Lr);
    return std::max(c.minV, std::min(c.maxV, v));
}

void AdditiveEditor::drawTo(int lx, int ly)
{
    if (ctls.size() < 23) return;
    // clamp the pointer into the slider band so a fast stroke past the edges still lands on 0 / 999
    const Ctl& first = ctls[3];
    const Ctl& last = ctls[22];
    lx = std::max(first.x, std::min(last.x + last.w - 1, lx));
    ly = std::max(first.y, std::min(first.y + first.h - 1, ly));
    const int k = harmonicAt(lx, ly);
    if (k < 0) return;
    const int v = valueAtY(ctls[3 + k], ly);
    bool changed = false;
    auto put = [&](int idx, int val) {
        Ctl& c = ctls[3 + idx];
        if (c.value != val) { c.value = val; changed = true; }
    };
    if (drawK < 0 || drawK == k) {
        put(k, v);
    } else {
        // the pointer skipped sliders between two motion events: fill them along the stroke
        const int dir = k > drawK ? 1 : -1;
        for (int j = drawK + dir; j != k + dir; j += dir) {
            const double t = (double)(j - drawK) / (double)(k - drawK);
            put(j, (int)std::lround(drawV + (v - drawV) * t));
        }
    }
    drawK = k; drawV = v;
    if (changed) command(ctls[3 + k]);
}

int AdditiveEditor::cursorAt(int x, int y) const
{
    if (block < 0) return 0;
    const int lx = x - (wx + kFrame), ly = y - (wy + kFrame + kCaption);
    if (drawing || (gui->drawHarmonics() && harmonicAt(lx, ly) >= 0)) return 3;
    if (ly < 0) return 0;
    for (const Ctl& c : ctls) {
        if (!c.hit(lx, ly)) continue;
        if (c.type == kCtlSmallSlider || c.type == kCtlThinSlider) return 2;
        if (c.type == kCtlIcon) return (lx - c.x >= 0x2a && (ly - c.y < 7 || ly - c.y > 10)) ? 1 : 2;
        return 1;
    }
    return 0;
}

void AdditiveEditor::wheel(int x, int y, float dy, int mods)
{
    const int lx = x - (wx + kFrame), ly = y - (wy + kFrame + kCaption);
    for (Ctl& c : ctls) {
        if (!c.hit(lx, ly)) continue;
        if (c.type == kCtlSmallSlider || c.type == kCtlThinSlider || c.type == kCtlIcon) {
            int step = dy > 0 ? 1 : -1;
            if (c.type == kCtlThinSlider && !(mods & Gui::kModShift)) step *= 20;
            if (c.type == kCtlSmallSlider && !(mods & Gui::kModShift)) step *= 2;
            c.value = std::max(c.minV, std::min(c.maxV, c.value + step));
            command(c);
        }
        return;
    }
}

void AdditiveEditor::idle(int ms)
{
    if (captured < 0) return;
    Ctl& c = ctls[captured];
    if (c.type == kCtlIcon && c.spin != 0) {
        c.repeatLeft -= ms;
        while (c.repeatLeft <= 0) {
            if (c.repeatMs < 0x65) c.spin += c.spin > 0 ? 1 : -1;
            else c.repeatMs = std::max(100, c.repeatMs - 0x32);
            c.repeatLeft += c.repeatMs;
            const int v = std::max(c.minV, std::min(c.maxV, c.value + c.spin));
            if (v != c.value) { c.value = v; command(c); }
        }
    }
}

void AdditiveEditor::paintWave(Image& out, int ox, int oy)
{
    // FUN_004097f0 + FUN_0041dc40: 207 points of the current slot
    const int W = 0xcf, H = 0x6c;
    Image t(W, H, gui->tc(kTpDisplays, gui->scheme.led ? 0x000000 : gui->scheme.gray));   // FillSolidRect: LCD gray / LED black
    const Tables* T = Tables::get(44100).get();
    int32_t* bl = blk();
    const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
    int32_t amps[20];
    for (int k = 0; k < 20; k++) amps[k] = ftol(getD(&bl[base + 2 * k]) * 4096.0);
    const double level = getD(&bl[MWA::LEVEL_D]);
    const uint32_t waveInk = gui->tc(kTpDisplays, gui->scheme.led ? 0x00c000 : 0x000000);
    double x = 0.0;
    const double step = 2048.0 / (double)W;
    int px = 0, py = 0x36;
    for (int i = 0; i < W; i++) {
        const int32_t* row = T->addSin[ftol(x)];
        uint32_t sum = 0;
        for (int k = 19; k >= 0; k--) sum += (uint32_t)row[k] * (uint32_t)amps[k];
        const double v = (double)(int32_t)sum * 3.725290298461914e-09 * level;
        const int ny = ftol((v + 1.0) * 54.0);
        gdiLine(t, px, py, i, ny, waveInk);
        px = i; py = ny;
        x = x + step;
        if (x >= 2048.0) x -= 2048.0;
    }
    blit(out, ox + 0x11, oy + 0xd, t, 0, 0, W, H);
}

void AdditiveEditor::paint(Image& out)
{
    if (block < 0) return;
    const Scheme& s = gui->ctlScheme;
    const int W = kClientW + 2 * kFrame, H = kClientH + kCaption + 2 * kFrame;
    paintWindowFrame(gui, out, wx, wy, W, H, title, true);
    const int cx = wx + kFrame, cy = wy + kFrame + kCaption;
    Image client(kClientW, kClientH, 0);
    blit(client, 0, 0, panel, 0, 0, kClientW, kClientH);
    paintWave(client, 0, 0);
    for (size_t i = 0; i < ctls.size(); i++) paintCtl(client, ctls[i], s, captured == (int)i);
    blit(out, cx, cy, client, 0, 0, kClientW, kClientH);
}

bool AdditiveEditor::loadPmf(const unsigned char* data, size_t size)
{
    if (block < 0) return false;
    int32_t tmp[MWA::SIZE];
    memcpy(tmp, blk(), sizeof(tmp));
    if (!Patch::loadPMF(data, size, tmp)) {
        gui->openMessage("LOAD", "This file is not a PROBE additive (morphing) file.");
        return false;
    }
    memcpy(blk(), tmp, sizeof(tmp));
    selectSlot(1);
    return true;
}

bool AdditiveEditor::fftIn(const int16_t* samples, size_t frames, int sampleRate)
{
    // FUN_00409ee0 after the file has been read
    if (block < 0) return false;
    FftInResult r;
    if (fftInAnalyse(samples, frames, sampleRate, r) == kFftInTooSmall) {
        gui->openMessage("FFT IN", "File too small");
        return false;
    }
    int32_t* bl = blk();
    if (!r.twoSlots) {
        const int base = slot == 2 ? MWA::SLOT2_D : MWA::SLOT1_D;
        for (int k = 0; k < 20; k++) setD(&bl[base + 2 * k], r.single[k]);
        bl[MWA::MODSRC] = 0;
        selectSlot(slot);
    } else {
        // long sample: attack spectrum in MEM2, the spectrum before the end in MEM1, morphed by ADSR II
        for (int k = 0; k < 20; k++) setD(&bl[MWA::SLOT2_D + 2 * k], r.start[k]);
        selectSlot(2);
        for (int k = 0; k < 20; k++) setD(&bl[MWA::SLOT1_D + 2 * k], r.end[k]);
        bl[MWA::MODSRC] = 4;
        selectSlot(1);
    }
    return true;
}

std::vector<uint8_t> AdditiveEditor::savePmf() const
{
    if (block < 0) return {};
    return Patch::savePMF(&gui->patch.v[block]);
}

// =============================================================================================
// Dialog
// =============================================================================================
Dialog* Dialog::message(Gui* g, const std::string& t, const std::string& tx)
{
    Dialog* d = new Dialog(g, kMessage);
    d->title = t; d->text = tx;
    d->layout();
    return d;
}

Dialog* Dialog::settings(Gui* g)
{
    Dialog* d = new Dialog(g, kSettings);
    d->title = "Parameters";
    d->readSettings();
    d->layout();
    return d;
}

void Dialog::readSettings()
{
    poly = gui->paramValue(kParamPolyphony);
    lowLat = gui->paramValue(kParamLowLatency) != 0;
    clip = gui->paramValue(kParamOutputClip) != 0;
    glide = gui->paramValue(kParamDelayGlide) != 0;
    vcoPan = gui->paramValue(kParamVcoPanOn) != 0;
    dcBlock = gui->paramValue(kParamDcBlock) != 0;
    arpHost = gui->paramValue(kParamArpSync) != 0;
    matrixOn = gui->matrixEnabled();
    led = gui->ledDisplays(); draw = gui->drawHarmonics(); ctx = gui->contextMenus();
    const auto names = Gui::backgroundNames();
    bgIndex = 0;
    for (size_t i = 0; i < names.size(); i++) if (names[i] == gui->backgroundName()) bgIndex = (int)i;
}

Dialog* Dialog::about(Gui* g)
{
    Dialog* d = new Dialog(g, kAbout);
    d->title = std::string("About ") + kVersionName;
    d->layout();
    return d;
}

Dialog* Dialog::list(Gui* g, const std::string& t, const std::vector<std::string>& n, int cur, int base, bool closePick)
{
    Dialog* d = new Dialog(g, kSounds);
    d->title = t;
    d->names = n; d->current = cur;
    d->cmdBase = base; d->closeOnPick = closePick;
    d->layout();
    d->scroll = std::max(0, std::min(cur - d->rows / 2, (int)n.size() - d->rows));
    return d;
}

namespace {
enum { kActOk = 1, kActCancel, kActPolyDown, kActPolyUp, kActLowLat, kActClip, kActBgPrev, kActBgNext,
       kActScrollUp, kActScrollDown, kActGlide, kActLed, kActDraw, kActCtx, kActTheme, kActMatrix,
       kActVcoPan, kActDcBlock, kActArpHost, kActReset, kActClose, kActSound = 1000 };
inline bool isCheck(int a) { return a == kActLowLat || a == kActClip || a == kActGlide || a == kActLed || a == kActDraw ||
                                    a == kActCtx || a == kActVcoPan || a == kActDcBlock || a == kActArpHost || a == kActMatrix; }
// rows of the PARM dialog: engine, plugin additions, panel
constexpr int kSetPolyY = 30, kSetLowLatY = 54, kSetClipY = 76, kSetGlideY = 98, kSetDcY = 120, kSetArpY = 142,
              kSetVcoPanY = 172, kSetMatrixY = 194,
              kSetLedY = 224, kSetDrawY = 246, kSetCtxY = 268, kSetBgY = 294, kSetBtnY = 322;
constexpr int kMaxRows = 18, kRowH = 14;
}

void Dialog::close()
{
    if (gui->dialog == this) gui->retireDialog();
}

void Dialog::setSetting(int param, int value)
{
    // a host parameter like the panel's (with an automation gesture), and the user's default for the
    // next PROBE: the wrapper writes the settings file
    gui->editValue(param, value);
    if (gui->host) gui->host->command(kCmdEngineSettings);
}

void Dialog::setPref(int param, int value)
{
    // a preference of every PROBE: not a host parameter (projects do not change it); the wrapper hands
    // it to the plugin and writes the settings file
    gui->setParamValue(param, value, kFromWrapper);
    if (gui->host) gui->host->command(kCmdEngineSettings);
}

void Dialog::layout()
{
    items.clear();
    switch (kind) {
    case kMessage: {
        int lines = 1, maxw = textWidth(title.c_str()) + 40;
        size_t start = 0;
        while (true) {
            size_t e = text.find('\n', start);
            std::string l = text.substr(start, e == std::string::npos ? std::string::npos : e - start);
            maxw = std::max(maxw, textWidth(l.c_str()) + 30);
            if (e == std::string::npos) break;
            lines++; start = e + 1;
        }
        w = std::max(220, maxw); h = 16 + 20 + lines * 14 + 40;
        break;
    }
    case kSettings: w = 350; h = 398; break;
    case kAbout: {
        const Image& sp = rawBitmap(228);
        w = sp.w + 8; h = sp.h + 16 + 8 + 2;
        break;
    }
    case kSounds: {
        rows = std::min(kMaxRows, std::max(4, (int)names.size()));
        int maxw = 200;
        for (const std::string& n : names) maxw = std::max(maxw, textWidth(n.c_str()) + 20);
        w = std::min(maxw, 400) + 44; h = 16 + 20 + rows * kRowH + 36;
        break;
    }
    }
    x = (Gui::kWidth - w) / 2;
    y = (Gui::kHeight - h) / 2;
    auto btn = [&](int bx, int by, int bw, int bh, int act, const char* t) { items.push_back({x + bx, y + by, bw, bh, act, t}); };
    switch (kind) {
    case kMessage:
        btn(w / 2 - 35, h - 32, 70, 22, kActOk, "OK");
        break;
    case kSettings:
        btn(190, kSetPolyY, 20, 18, kActPolyDown, "-");
        btn(250, kSetPolyY, 20, 18, kActPolyUp, "+");
        btn(14, kSetLowLatY, 320, 18, kActLowLat, "");
        btn(14, kSetClipY, 320, 18, kActClip, "");
        btn(14, kSetGlideY, 320, 18, kActGlide, "");
        btn(14, kSetDcY, 320, 18, kActDcBlock, "");
        btn(14, kSetArpY, 320, 18, kActArpHost, "");
        btn(14, kSetVcoPanY, 320, 18, kActVcoPan, "");
        btn(14, kSetMatrixY, 320, 18, kActMatrix, "");
        btn(14, kSetLedY, 320, 18, kActLed, "");
        btn(14, kSetDrawY, 320, 18, kActDraw, "");
        btn(14, kSetCtxY, 320, 18, kActCtx, "");
        btn(150, kSetBgY - 2, 20, 18, kActBgPrev, "<");
        btn(314, kSetBgY - 2, 20, 18, kActBgNext, ">");
        btn(14, kSetBtnY, 156, 22, kActTheme, "Theme editor...");
        btn(178, kSetBtnY, 156, 22, kActReset, "Reset to defaults");
        btn(w / 2 - 35, h - 32, 70, 22, kActOk, "OK");
        break;
    case kAbout:
        items.push_back({x, y, w, h, kActClose, ""});     // a click anywhere closes it
        break;
    case kSounds:
        for (int r = 0; r < rows; r++) items.push_back({x + 10, y + 28 + r * kRowH, w - 44, kRowH, kActSound + r, ""});
        if ((int)names.size() > rows) {
            btn(w - 30, 28, 20, 20, kActScrollUp, "^");
            btn(w - 30, 28 + rows * kRowH - 20, 20, 20, kActScrollDown, "v");
        }
        btn(w / 2 - 35, h - 30, 70, 22, kActCancel, closeOnPick ? "Cancel" : "Close");
        break;
    }
}

void Dialog::paint(Image& out)
{
    // dim the panel behind
    for (int j = 0; j < out.h; j++)
        for (int i = 0; i < out.w; i++) {
            uint32_t& p = out.px[(size_t)j * out.w + i];
            p = ((p >> 1) & 0x7f7f7f);
        }
    auto W = [&](uint32_t c) { return gui->tc(kTpWindows, c); };
    paintWindowFrame(gui, out, x, y, w, h, title, false);
    const uint32_t ink = W(0x000000);
    switch (kind) {
    case kMessage: {
        int ty = y + 30;
        size_t start = 0;
        while (true) {
            size_t e = text.find('\n', start);
            std::string l = text.substr(start, e == std::string::npos ? std::string::npos : e - start);
            drawText(out, x + 15, ty, l.c_str(), ink);
            ty += 14;
            if (e == std::string::npos) break;
            start = e + 1;
        }
        break;
    }
    case kSettings: {
        char buf[64];
        drawText(out, x + 14, y + kSetPolyY + 2, "Polyphony (voices)", ink);
        fillRect(out, x + 212, y + kSetPolyY, x + 248, y + kSetPolyY + 18, W(0xffffff));
        frame3d(out, x + 212, y + kSetPolyY, x + 248, y + kSetPolyY + 18, W(0x808080), W(0xffffff));
        snprintf(buf, sizeof buf, "%d", poly);
        drawText(out, x + 230 - textWidth(buf) / 2, y + kSetPolyY + 3, buf, ink);
        auto check = [&](int cy, bool on, const char* label) {
            fillRect(out, x + 14, y + cy + 2, x + 27, y + cy + 15, W(0xffffff));
            frame3d(out, x + 14, y + cy + 2, x + 27, y + cy + 15, W(0x808080), W(0xffffff));
            if (on) for (int i = 0; i < 7; i++) { out.set(x + 17 + i, y + cy + 8 + (i < 3 ? i : 4 - (i - 2)), ink); out.set(x + 17 + i, y + cy + 9 + (i < 3 ? i : 4 - (i - 2)), ink); }
            drawText(out, x + 34, y + cy + 3, label, ink);
        };
        auto sep = [&](int sy) {
            gdiLine(out, x + 10, y + sy, x + w - 10, y + sy, W(0x808080));
            gdiLine(out, x + 10, y + sy + 1, x + w - 10, y + sy + 1, W(0xffffff));
        };
        check(kSetLowLatY, lowLat, "Follow host buffer (low latency)");
        check(kSetClipY, clip, "Original output clip (+/-0.99)");
        check(kSetGlideY, glide, "Smooth delay time changes (automation)");
        check(kSetDcY, dcBlock, "DC offset protection (after the effects)");
        check(kSetArpY, arpHost, "Arpeggiator TEMPO in note values of the host tempo");
        sep(kSetVcoPanY - 8);
        check(kSetVcoPanY, vcoPan, "Enable panning (PAN of VCO I / II / III)");
        check(kSetMatrixY, matrixOn, "Enable matrix (MATRIX button, routing matrix)");
        sep(kSetLedY - 8);
        check(kSetLedY, led, "LED displays (original \"Display types\")");
        check(kSetDrawY, draw, "Draw harmonics with the mouse (AS window)");
        check(kSetCtxY, ctx, "Right-click menus on controls");
        drawText(out, x + 14, y + kSetBgY, "Panel background", ink);
        const auto names = Gui::backgroundNames();
        const std::string bn = names.empty() ? "" : names[bgIndex % names.size()];
        drawText(out, x + 242 - textWidth(bn.c_str()) / 2, y + kSetBgY, bn.c_str(), ink);
        gdiLine(out, x + 10, y + kSetBtnY + 32, x + w - 10, y + kSetBtnY + 32, W(0x808080));
        gdiLine(out, x + 10, y + kSetBtnY + 33, x + w - 10, y + kSetBtnY + 33, W(0xffffff));
        drawText(out, x + 14, y + h - 28, kVersionName, W(0x404040));
        break;
    }
    case kAbout: {
        // the original's splash screen (bitmap 228, shown at start-up by FUN_00428280)
        const Image& sp = rawBitmap(228);
        blit(out, x + 4, y + 21, sp, 0, 0, sp.w, sp.h);
        break;
    }
    case kSounds: {
        const int listR = x + w - 34;
        fillRect(out, x + 10, y + 28, listR, y + 28 + rows * kRowH, W(0xffffff));
        frame3d(out, x + 9, y + 27, listR + 1, y + 29 + rows * kRowH, W(0x808080), W(0xffffff));
        for (int r = 0; r < rows; r++) {
            const int idx = scroll + r;
            if (idx >= (int)names.size()) break;
            const int ry = y + 28 + r * kRowH;
            const bool sel = idx == current;
            if (sel) fillRect(out, x + 10, ry, listR, ry + kRowH, W(0x000080));
            else if (idx == hover) fillRect(out, x + 10, ry, listR, ry + kRowH, W(0xe0e0e0));
            drawText(out, x + 14, ry, names[idx].c_str(), sel ? W(0xffffff) : ink, x + 10, listR - 2);
        }
        if ((int)names.size() > rows) {
            fillRect(out, x + w - 30, y + 48, x + w - 10, y + 28 + rows * kRowH - 20, W(0xd8d8d8));
            const int track = rows * kRowH - 40;
            const int maxScroll = std::max(1, (int)names.size() - rows);
            const int th = std::max(12, track * rows / std::max(rows, (int)names.size()));
            const int ty = y + 48 + (track - th) * scroll / maxScroll;
            fillRect(out, x + w - 30, ty, x + w - 10, ty + th, W(0xc0c0c0));
            frame3d(out, x + w - 30, ty, x + w - 10, ty + th, W(0xffffff), W(0x404040));
        }
        break;
    }
    }
    for (size_t i = 0; i < items.size(); i++) {
        const Item& it = items[i];
        if (it.action >= kActSound || isCheck(it.action) || it.action == kActClose) continue;
        paintPushButton(gui, out, it.x, it.y, it.w, it.h, it.text.c_str(), (int)i == pressed);
    }
}

void Dialog::act(int a)
{
    // NOTE: commands sent to the host may open another dialog, which retires this one; the object
    // stays alive until Gui::idle, but nothing may touch the Gui's dialog slot after such a call.
    switch (a) {
    case kActOk:
        if (kind == kSettings && gui->host) gui->host->command(kCmdSettingsOk);
        close();
        return;
    case kActCancel:
        close();
        return;
    case kActPolyDown: poly = std::max(1, poly - 1); setSetting(kParamPolyphony, poly); break;
    case kActPolyUp: poly = std::min(16, poly + 1); setSetting(kParamPolyphony, poly); break;
    case kActLowLat: lowLat = !lowLat; setPref(kParamLowLatency, lowLat ? 1 : 0); break;
    case kActClip: clip = !clip; setPref(kParamOutputClip, clip ? 1 : 0); break;
    case kActGlide: glide = !glide; setPref(kParamDelayGlide, glide ? 1 : 0); break;
    case kActDcBlock: dcBlock = !dcBlock; setPref(kParamDcBlock, dcBlock ? 1 : 0); break;
    case kActVcoPan: vcoPan = !vcoPan; setSetting(kParamVcoPanOn, vcoPan ? 1 : 0); gui->setVcoPanUi(vcoPan); break;
    case kActArpHost: arpHost = !arpHost; setSetting(kParamArpSync, arpHost ? 1 : 0); break;
    case kActMatrix:
        matrixOn = !matrixOn;
        gui->setMatrixEnabled(matrixOn);
        if (gui->host) gui->host->command(kCmdUiOptions);   // persist
        break;
    case kActReset:
        // every PARM setting back to a fresh installation's (the wrapper resets and saves them)
        if (gui->host) gui->host->command(kCmdResetSettings);
        readSettings();
        break;
    case kActClose:
        close();
        return;
    case kActLed: case kActDraw:
        if (a == kActLed) led = !led; else draw = !draw;
        gui->setOptions(led, draw);
        if (gui->host) gui->host->command(kCmdUiOptions);   // persist
        break;
    case kActCtx:
        ctx = !ctx;
        gui->setContextMenus(ctx);
        if (gui->host) gui->host->command(kCmdUiOptions);
        break;
    case kActTheme: {
        Gui* g = gui;
        close();
        g->openThemeEditor();
        return;
    }
    case kActBgPrev: case kActBgNext: {
        const auto names = Gui::backgroundNames();
        if (names.empty()) break;
        bgIndex = (bgIndex + (a == kActBgNext ? 1 : (int)names.size() - 1)) % (int)names.size();
        gui->setBackground(names[bgIndex]);
        if (gui->host) gui->host->command(kCmdBackground + bgIndex);   // persist
        break;
    }
    case kActScrollUp: scroll = std::max(0, scroll - 1); break;
    case kActScrollDown: scroll = std::min(std::max(0, (int)names.size() - rows), scroll + 1); break;
    default:
        if (a >= kActSound) {
            const int idx = scroll + (a - kActSound);
            if (idx < (int)names.size()) {
                current = idx;
                if (closeOnPick) close();
                if (gui->host) gui->host->command(cmdBase + idx);
            }
        }
        break;
    }
}

void Dialog::mouseDown(int mx, int my, int button, int mods)
{
    (void)mods;
    if (kind == kAbout) { close(); return; }      // any click closes the splash screen
    if (button != 1) return;
    pressed = -1;
    for (size_t i = 0; i < items.size(); i++) {
        const Item& it = items[i];
        if (mx >= it.x && my >= it.y && mx < it.x + it.w && my < it.y + it.h) {
            pressed = (int)i;
            if (it.action >= kActSound || isCheck(it.action) ||
                it.action == kActScrollUp || it.action == kActScrollDown || it.action == kActPolyDown ||
                it.action == kActPolyUp || it.action == kActBgPrev || it.action == kActBgNext) {
                const int a = it.action;
                pressed = -1;
                act(a);
            }
            return;
        }
    }
}

void Dialog::mouseMove(int mx, int my, int mods)
{
    (void)mods;
    hover = -1;
    if (kind == kSounds && mx >= x + 10 && mx < x + w - 34 && my >= y + 28 && my < y + 28 + rows * kRowH)
        hover = scroll + (my - y - 28) / kRowH;
}

void Dialog::mouseUp(int mx, int my, int button, int mods)
{
    (void)button; (void)mods;
    if (pressed < 0) return;
    const Item it = items[pressed];
    pressed = -1;
    if (mx >= it.x && my >= it.y && mx < it.x + it.w && my < it.y + it.h) act(it.action);
}

void Dialog::wheel(int mx, int my, float dy, int mods)
{
    (void)mx; (void)my; (void)mods;
    if (kind == kSounds) {
        scroll -= dy > 0 ? 3 : -3;
        scroll = std::max(0, std::min(std::max(0, (int)names.size() - rows), scroll));
    }
}

}} // namespace probe::gui

// PROBE GUI - additive synthesis window (LLDMorph) and small modal dialogs drawn inside the plugin window
#pragma once
#include "Controls.h"
#include <string>
#include <vector>

namespace probe { namespace gui {

class Gui;

// Floating window inside the plugin window (additive editor, theme editor, routing matrix): the
// panel keeps working around it; Gui keeps the open ones in a stacking order.
class FloatWindow {
public:
    explicit FloatWindow(Gui* g) : gui(g) {}
    virtual ~FloatWindow() {}
    virtual bool isOpen() const = 0;
    virtual Bounds bounds() const = 0;
    virtual void close() = 0;
    virtual bool contains(int x, int y) const = 0;
    virtual bool capturing() const = 0;
    virtual void mouseDown(int x, int y, int button, int mods) = 0;
    virtual void mouseMove(int x, int y, int mods) = 0;
    virtual void mouseUp(int x, int y, int button, int mods) = 0;
    virtual void wheel(int x, int y, float dy, int mods) = 0;
    virtual void idle(int ms) { (void)ms; }
    virtual void paint(Canvas& out) = 0;
    virtual int cursorAt(int x, int y) const = 0;
    virtual void mouseLeave() {}    // the pointer left the window (hover feedback)
    virtual void rebuild() {}       // background / theme changed
    virtual void sync() {}          // sound or parameters changed outside the window
protected:
    Gui* gui;
};

// window chrome shared by the floating windows and dialogs (Windows 98 style, themed as "Windows")
void paintWindowFrame(const Gui* g, Canvas& out, int x, int y, int w, int h, const std::string& title, bool closeBox);
void paintBevel(const Gui* g, Canvas& out, int x0, int y0, int x1, int y1, bool sunken);
void paintPushButton(const Gui* g, Canvas& out, int x, int y, int w, int h, const char* text, bool down);

// The "AS" window of the original (FUN_00408c70 / FUN_00408f20 / FUN_004094c0 / FUN_004097f0):
// 20 harmonic sliders for two morph slots, morph source, level, presets, copy/paste and PMF files.
class AdditiveEditor : public FloatWindow {
public:
    explicit AdditiveEditor(Gui* gui);
    void open(int block);          // F::MWA_VCO1 / MWA_VCO2 / MWA_LFO1 / MWA_LFO2
    void close() override;
    bool isOpen() const override { return block >= 0; }
    Bounds bounds() const override { return {wx,wy,wx+kClientW+2*kFrame,wy+kClientH+kCaption+2*kFrame}; }
    int currentBlock() const { return block; }
    void rebuild() override;       // background / theme changed
    void sync() override;          // sound changed outside the editor
    bool contains(int x, int y) const override;
    bool capturing() const override { return captured >= 0 || dragging || drawing; }
    int cursorAt(int x, int y) const override;   // Gui::cursorHint values
    void mouseDown(int x, int y, int button, int mods) override;
    void mouseMove(int x, int y, int mods) override;
    void mouseUp(int x, int y, int button, int mods) override;
    void wheel(int x, int y, float dy, int mods) override;
    void idle(int ms) override;
    void paint(Canvas& out) override;
    bool loadPmf(const unsigned char* data, size_t size);   // LOAD... result
    bool fftIn(const int16_t* samples, size_t frames, int sampleRate);   // FFT IN result (FUN_00409ee0)
    std::vector<uint8_t> savePmf() const;
    const std::string& windowTitle() const { return title; }

    static constexpr int kClientW = 349, kClientH = 237, kCaption = 18, kFrame = 3;

private:
    void commit();                 // push the edited block to the host
    void selectSlot(int slot);     // FUN_0040a4f0
    void command(Ctl& c);          // FUN_004094c0
    int32_t* blk();
    void buildControls();
    void paintWave(Canvas& out, int ox, int oy);
    // PARM "draw harmonics": the harmonic under the pointer takes the pointer's height
    int harmonicAt(int lx, int ly) const;           // -1 outside the harmonic sliders (client coordinates)
    int valueAtY(const Ctl& c, int ly) const;       // slider value whose knob centre is at client y
    void drawTo(int lx, int ly);

    int block = -1;
    std::string title;
    int wx = 20, wy = 24;          // window position (frame top-left) inside the plugin window
    Image panel;
    std::vector<Ctl> ctls;         // 0 MEM1, 1 MEM2, 2 level, 3..22 harmonics, 23 preset, 24 morph, 25.. menu
    int slot = 1;
    int captured = -1;
    bool dragging = false; int dragDX = 0, dragDY = 0;
    bool drawing = false; int drawK = -1, drawV = 0;
    double clip[21] = {0};
    bool hasClip = false;
};

// Generic modal dialog (message, settings, sound list) drawn with the panel colour scheme.
class Dialog {
public:
    static Dialog* message(Gui* g, const std::string& title, const std::string& text);
    static Dialog* settings(Gui* g);                 // PARM (values from the panel's parameters)
    static Dialog* about(Gui* g);                    // the original's splash screen
    bool isSettings() const { return kind == kSettings; }
    Bounds bounds() const { return {x,y,x+w,y+h}; }
    // list of names; a click sends command cmdBase + index (and closes the list when closeOnPick)
    static Dialog* list(Gui* g, const std::string& title, const std::vector<std::string>& names, int current,
                        int cmdBase, bool closeOnPick);

    void paint(Canvas& out);
    void mouseDown(int x, int y, int button, int mods);
    void mouseMove(int x, int y, int mods);
    void mouseUp(int x, int y, int button, int mods);
    void wheel(int x, int y, float dy, int mods);

private:
    enum Kind { kMessage, kSettings, kSounds, kAbout };
    struct Item { int x, y, w, h; int action; std::string text; };
    Dialog(Gui* g, Kind k) : gui(g), kind(k) {}
    void layout();
    void act(int action);

    Gui* gui;
    Kind kind;
    std::string title, text;
    int x = 0, y = 0, w = 300, h = 160;
    std::vector<Item> items;
    int pressed = -1;
    // settings
    int poly = 8; bool lowLat = true, clip = true, glide = true, led = false, draw = false, ctx = false; int bgIndex = 0;
    bool vcoPan = false, dcBlock = true, arpHost = true, matrixOn = false;
    void readSettings();                           // the values shown, from the panel
    void setSetting(int param, int value);         // gesture + value + remember as the user's default
    void setPref(int param, int value);            // preference of every PROBE (not a host parameter)
    // list
    std::vector<std::string> names; int current = -1, scroll = 0, hover = -1;
    int cmdBase = 0; bool closeOnPick = false; int rows = 18;
    void close();                  // hand the dialog back to the Gui (deleted later, outside our handlers)
};

}} // namespace probe::gui

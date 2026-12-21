// PROBE GUI - plugin-era windows in the panel's design language: theme editor, routing matrix,
// right-click menus
#pragma once
#include "Dialogs.h"
#include "Theme.h"
#include <functional>
#include <string>
#include <vector>

namespace probe { namespace gui {

// floating window with caption bar, close box and caption dragging; the content is client-relative
class ToolWindow : public FloatWindow {
public:
    ToolWindow(Gui* g, const std::string& title, int clientW, int clientH);
    bool isOpen() const override { return open_; }
    Bounds bounds() const override { return {wx,wy,wx+cw+2*kFrame,wy+ch+kCaption+2*kFrame}; }
    void close() override { open_ = false; dragging = false; endCapture(); }
    void show();                                   // open (centred the first time)
    bool contains(int x, int y) const override;
    bool capturing() const override { return dragging || captureId >= 0; }
    void mouseDown(int x, int y, int button, int mods) override;
    void mouseMove(int x, int y, int mods) override;
    void mouseUp(int x, int y, int button, int mods) override;
    void wheel(int x, int y, float dy, int mods) override;
    void paint(Canvas& out) override;
    int cursorAt(int x, int y) const override;

    static constexpr int kCaption = 18, kFrame = 3;

protected:
    // client coordinates (0,0 = top-left of the content area)
    virtual void clientDown(int cx, int cy, int button, int mods) = 0;
    virtual void clientMove(int cx, int cy, int mods) { (void)cx; (void)cy; (void)mods; }
    virtual void clientUp(int cx, int cy, int button, int mods) { (void)cx; (void)cy; (void)button; (void)mods; }
    virtual void clientWheel(int cx, int cy, float dy, int mods) { (void)cx; (void)cy; (void)dy; (void)mods; }
    virtual void paintClient(Canvas& client) = 0;
    virtual int clientCursor(int cx, int cy) const { (void)cx; (void)cy; return 0; }
    virtual void endCapture() { captureId = -1; }

    // helpers in the panel's style
    uint32_t W(uint32_t c) const;                  // window colour (theme part "Windows")
    void groupBox(Canvas& o, int x0, int y0, int x1, int y1, const char* title) const;
    void boldText(Canvas& o, int x, int y, const char* s, uint32_t c) const;

    std::string title;
    int cw, ch;
    int wx = 0, wy = 0;
    bool open_ = false, placed = false;
    bool dragging = false; int dragDX = 0, dragDY = 0;
    int captureId = -1;                            // control holding the mouse (window specific)
    int pressedId = -1;                            // push button shown pressed
};

// ---------------------------------------------------------------------------------------------
class ThemeEditor : public ToolWindow {
public:
    explicit ThemeEditor(Gui* g);
    void sync() override;

protected:
    void clientDown(int cx, int cy, int button, int mods) override;
    void clientMove(int cx, int cy, int mods) override;
    void clientUp(int cx, int cy, int button, int mods) override;
    void clientWheel(int cx, int cy, float dy, int mods) override;
    void paintClient(Canvas& client) override;
    int clientCursor(int cx, int cy) const override;

private:
    enum { kSliders = 4 };
    int sliderAt(int cx, int cy) const;            // -1 none
    int buttonAt(int cx, int cy) const;            // -1 none
    int partAt(int cx, int cy) const;              // -1 none
    int valueFromX(int s, int cx) const;
    void setValue(int s, int v, bool persist);
    int value(int s) const;
    void applyPreset(int i);
    void apply(bool persist);

    Theme theme;
    int sel = kTpAll;
};

// ---------------------------------------------------------------------------------------------
class RoutingMatrix : public ToolWindow {
public:
    explicit RoutingMatrix(Gui* g);
    void idle(int ms) override;
    void mouseLeave() override { hover = Hit(); }
    void rebuild() override;                       // VCO panning on / off: the PAN column

protected:
    void clientDown(int cx, int cy, int button, int mods) override;
    void clientMove(int cx, int cy, int mods) override;
    void clientUp(int cx, int cy, int button, int mods) override;
    void clientWheel(int cx, int cy, float dy, int mods) override;
    void paintClient(Canvas& client) override;
    int clientCursor(int cx, int cy) const override;
    void endCapture() override;

private:
    // kind: 1 source, 2 via, 3 amount, 4 destination (link = row), 5 overview cell (link = source row)
    struct Hit {
        int kind = 0, link = -1, idx = -1;
        bool operator==(const Hit& o) const { return kind == o.kind && link == o.link && idx == o.idx; }
    };
    Hit hitTest(int cx, int cy) const;
    int val(int link, int which) const;
    void set(int link, int which, int v);
    int dstCount() const;                          // 6, or 10 with the pan destinations (master, 1-3)
    int dval(int link, int d) const;               // destination d of a link (6 = PAN)
    void dset(int link, int d, int v);
    void amountFromX(int link, int cx);
    bool hasSource(int link) const;
    void destClick(int link, int dst);
    void overviewClick(int src, int dst);
    void setNote(const std::string& text, int ms);
    std::string help(const Hit& h) const;          // status line for the element under the pointer
    uint32_t amountColor(int amount) const;        // lit cell: green +, red -, yellow 0
    uint32_t offColor() const;

    Hit hover;                                     // element under the pointer
    std::string note;                              // status line message (replaces the help for a while)
    int noteMs = 0;
    int attnLink = -1, attnMs = 0;                 // SOURCE cell flashed after routing a link without source
};

// ---------------------------------------------------------------------------------------------
struct MenuItem {
    std::string text;
    int id = 0;                                    // passed to the callback
    bool checked = false, enabled = true, separator = false, header = false;
    static MenuItem sep() { MenuItem m; m.separator = true; m.enabled = false; return m; }
    static MenuItem head(const std::string& t) { MenuItem m; m.text = t; m.header = true; m.enabled = false; return m; }
};

class PopupMenu {
public:
    PopupMenu(Gui* g, int x, int y, std::vector<MenuItem> items, std::function<void(int)> onPick);
    bool contains(int x, int y) const;
    void mouseDown(int x, int y, int button);      // a click outside closes the menu
    void mouseMove(int x, int y);
    void mouseUp(int x, int y, int button);
    void paint(Canvas& out) const;
    Bounds bounds() const { return {x,y,x+w,y+h}; }
    int anchorX() const { return openX; }
    int anchorY() const { return openY; }
    bool closed() const { return done; }
    // the control that opened the menu (panel coordinates): a click there only closes the menu
    void setOwner(int x0, int y0, int x1, int y1) { ownX0 = x0; ownY0 = y0; ownX1 = x1; ownY1 = y1; }
    bool ownerContains(int px, int py) const { return px >= ownX0 && py >= ownY0 && px < ownX1 && py < ownY1; }
    std::function<void(int)> takePick(int& id);    // after a pick: the callback and the item id

private:
    int itemAt(int x, int y) const;
    Gui* gui;
    std::vector<MenuItem> items;
    std::function<void(int)> pick;
    int x = 0, y = 0, w = 0, h = 0, hover = -1, chosen = -1, pressed = -1, openX = 0, openY = 0;
    int ownX0 = 0, ownY0 = 0, ownX1 = 0, ownY1 = 0;
    bool done = false, armed = false;
    std::vector<int> itemY;
};

}} // namespace probe::gui

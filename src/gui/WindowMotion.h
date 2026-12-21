// Short, non-blocking Windows 95-style transitions. Only visual state lives
// here. The real menu, hit testing and command callback always change at once.
#pragma once
#include "Vector.h"
#include <array>

namespace probe { namespace gui {

class WindowMotion {
public:
    enum Slot { Additive, Matrix, ThemePanel, Sequencer, StepEditor, Modal, Menu, Count };
    static constexpr int openMs = 112, closeMs = 80;

    void begin(bool animate, int x, int y, uint32_t navy, uint32_t light, uint32_t face, uint32_t shadow);
    bool window(Canvas& out, Slot id, Bounds area, unsigned serial = 0);
    void popup(Canvas& out, size_t start, Bounds area, int x, int y, unsigned serial);
    void finish(Canvas& out);
    bool advance(int ms);
    bool complete() { return advance(std::max(openMs, closeMs)); }

private:
    struct Track {
        Bounds box;
        int fromX = 0, fromY = 0, ms = openMs;
        unsigned serial = 0;
        bool visible = false, seen = false;
        int duration() const { return visible ? openMs : closeMs; }
        bool moving() const { return ms < duration(); }
    };
    std::array<Track,Count> tracks{};
    std::vector<Canvas::Op> lastMenu;
    int originX=0, originY=0;
    uint32_t blue=0, white=0, grey=0, dark=0;
    bool enabled=false, opening=false;
    void touch(Track&, Bounds, int x, int y, unsigned serial);
    void caption(Canvas&, const Track&) const;
    static Bounds reveal(const Track& track);
};
}} // namespace probe::gui

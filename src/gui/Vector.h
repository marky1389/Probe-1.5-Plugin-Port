// Resolution-independent drawing in PROBE's original panel coordinates.
#pragma once
#include "Graphics.h"
#include <algorithm>
#include <memory>

namespace probe { namespace gui {

struct Bounds {
    int l = 0, t = 0, r = 0, b = 0;
    bool empty() const { return l >= r || t >= b; }
    Bounds offset(int x, int y) const { return {l+x, t+y, r+x, b+y}; }
    Bounds intersect(Bounds a) const
    {
        return {std::max(l,a.l), std::max(t,a.t), std::min(r,a.r), std::min(b,a.b)};
    }
    bool operator==(Bounds a) const { return l == a.l && t == a.t && r == a.r && b == a.b; }
};

// A local drawing list. Placing one list inside another translates and clips the
// vector operations without going through an intermediate picture.
class Canvas {
public:
    enum Kind { Solid, Stroke, Symbol, Glyph, Mask, Dim };
    struct Op {
        Kind kind;
        Bounds clip;
        uint32_t ink;
        int x = 0, y = 0, dx = 0, dy = 0;
        std::shared_ptr<const VectorArt> art;
        bool operator==(const Op& a) const;
    };
    const int w, h;
    std::vector<Op> ops;
    Canvas(int width, int height, uint32_t paper = 0);
    void set(int x, int y, uint32_t ink);
    void dim();
    void append(Op op);
    void clipSince(size_t first, Bounds area);
    void text(int x, int y, const char* s, uint32_t c, int left, int right, bool bold);
};

void blit(Canvas&, int x, int y, const Image&, int sx, int sy, int w, int h);
void blit(Canvas&, int x, int y, const Canvas&, int sx, int sy, int w, int h);
void mask(Canvas&, int x, int y, const Image&, int sx, int sy, int w, int h);
void fillRect(Canvas&, int x0, int y0, int x1, int y1, uint32_t ink);
void gdiLine(Canvas&, int x0, int y0, int x1, int y1, uint32_t ink);
void drawText(Canvas&, int x, int y, const char*, uint32_t c, int left = 0, int right = 1<<30);
void drawTextBold(Canvas&, int x, int y, const char*, uint32_t c, int left = 0, int right = 1<<30);
void tickMark(Canvas&, int x, int y, uint32_t ink);

class VectorRenderer {
public:
    // Only the final output is sampled. Width and height are actual backing pixels.
    const Image& draw(Canvas& scene, int width, int height);
private:
    Image frame;
    std::vector<Canvas::Op> previous;
    std::vector<uint32_t> samples;
    std::vector<std::vector<int>> lines;
    std::vector<int> xGrid;
    int oldWidth = 0, oldHeight = 0;
};
}} // namespace probe::gui

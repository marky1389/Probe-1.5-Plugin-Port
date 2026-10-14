// PROBE GUI - software raster helpers reproducing the original GDI drawing
#pragma once
#include <cstdint>
#include <vector>
#include <string>

namespace probe { namespace gui {

// pixels are 0x00RRGGBB
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    Image() = default;
    Image(int ww, int hh, uint32_t fill = 0) : w(ww), h(hh), px((size_t)ww * hh, fill) {}
    bool valid() const { return w > 0 && h > 0; }
    uint32_t get(int x, int y) const { return px[(size_t)y * w + x]; }
    void set(int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < w && y < h) px[(size_t)y * w + x] = c; }
};

// The background exactly as the original holds it in memory (bottom-up 24-bit DIB with row padding),
// because panel compositing reads it with raw byte offsets (including past the end of a row).
struct Background {
    std::string name;
    int w = 0, h = 0, stride = 0;
    std::vector<uint8_t> bits;     // bottom-up rows, BGR
    Image image;                   // top-down view for display
    bool load(int index);          // embedded asset
    bool loadBMP(const uint8_t* file, size_t size);
    // byte read used by the compositing (out-of-range -> 0)
    uint8_t byteAt(long long off) const { return (off >= 0 && off < (long long)bits.size()) ? bits[(size_t)off] : 0; }
};

struct ColorMapEntry { uint32_t from, to; };

struct Scheme {
    uint32_t gray = 0xc0c0c0, shadow = 0x808080, light = 0xffffff, button = 0xc0c0c0;
    ColorMapEntry map[5];
    int mapCount = 0;
    bool led = false;   // "Display types" setting (registry clr_digit = 0): LED instead of LCD displays
};

Image decodePNG(const unsigned char* data, size_t size);
const Image& rawBitmap(int id);                                  // embedded resource bitmap
Image mappedBitmap(int id, const ColorMapEntry* map, int n);     // CreateMappedBitmap
Image mapImage(Image img, const ColorMapEntry* map, int n);      // the same for a bitmap built here
Scheme computeScheme(const Background& bg);                      // FUN_0040eb60

// FUN_0040f1d0: key colour -> background pixels, then the emboss filter
void compositeOnBackground(Image& img, const Background& bg, int x, int y, int framesX, int framesY, uint32_t& key);
// FUN_0040f700: soft 3-tap smoothing used for bitmaps without background
void smoothImage(Image& img);

void blit(Image& dst, int dx, int dy, const Image& src, int sx, int sy, int w, int h);
void fillRect(Image& dst, int x0, int y0, int x1, int y1, uint32_t c);          // [x0,x1) x [y0,y1)
void gdiLine(Image& dst, int x0, int y0, int x1, int y1, uint32_t c);           // MoveTo/LineTo (end excluded)

// tiny proportional bitmap font approximating MS Sans Serif 8pt
int textWidth(const char* s);
void drawText(Image& dst, int x, int y, const char* s, uint32_t c, int clipX0 = 0, int clipX1 = 1 << 30);
// bold (window captions, menu headers): one pixel wider per letter
int textWidthBold(const char* s);
void drawTextBold(Image& dst, int x, int y, const char* s, uint32_t c, int clipX0 = 0, int clipX1 = 1 << 30);

inline uint32_t rgb(int r, int g, int b) { return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b; }
inline int cr(uint32_t c) { return (c >> 16) & 0xff; }
inline int cg(uint32_t c) { return (c >> 8) & 0xff; }
inline int cb(uint32_t c) { return c & 0xff; }

}} // namespace probe::gui

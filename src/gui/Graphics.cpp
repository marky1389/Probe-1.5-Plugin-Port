// PROBE GUI - software raster helpers reproducing the original GDI drawing
#include "Graphics.h"
#include "Assets.h"
#include "FontData.h"

#include <cstring>
#include <map>
#include <mutex>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#if defined(__GNUC__)
# pragma GCC diagnostic push
# pragma GCC diagnostic ignored "-Wunused-function"
# pragma GCC diagnostic ignored "-Wsign-compare"
# pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#include "../../dpf/dgl/src/nanovg/stb_image.h"
#if defined(__GNUC__)
# pragma GCC diagnostic pop
#endif

namespace probe { namespace gui {

Image decodePNG(const unsigned char* data, size_t size)
{
    Image img;
    int w = 0, h = 0, n = 0;
    unsigned char* p = stbi_load_from_memory(data, (int)size, &w, &h, &n, 3);
    if (!p) return img;
    img.w = w; img.h = h;
    img.px.resize((size_t)w * h);
    for (size_t i = 0; i < img.px.size(); i++)
        img.px[i] = rgb(p[i * 3], p[i * 3 + 1], p[i * 3 + 2]);
    stbi_image_free(p);
    return img;
}

const Image& rawBitmap(int id)
{
    static std::mutex m;
    static std::map<int, Image> cache;
    std::lock_guard<std::mutex> lk(m);
    auto it = cache.find(id);
    if (it != cache.end()) return it->second;
    Image img;
    for (int i = 0; i < bitmapAssetCount(); i++) {
        const BitmapAsset& a = bitmapAsset(i);
        if (a.id == id) { img = decodePNG(a.data, a.size); break; }
    }
    return cache[id] = img;
}

Image mappedBitmap(int id, const ColorMapEntry* map, int n)
{
    return mapImage(rawBitmap(id), map, n);
}

Image mapImage(Image img, const ColorMapEntry* map, int n)
{
    for (auto& p : img.px) {
        for (int k = 0; k < n; k++)
            if (p == map[k].from) { p = map[k].to; break; }
    }
    return img;
}

// ---------------------------------------------------------------------------------------------
bool Background::loadBMP(const uint8_t* f, size_t size)
{
    if (size < 54 || f[0] != 'B' || f[1] != 'M') return false;
    auto u32 = [&](size_t o) { return (uint32_t)f[o] | ((uint32_t)f[o + 1] << 8) | ((uint32_t)f[o + 2] << 16) | ((uint32_t)f[o + 3] << 24); };
    const uint32_t off = u32(10);
    const int32_t bw = (int32_t)u32(18), bh = (int32_t)u32(22);
    const int bpp = f[28] | (f[29] << 8);
    if (bpp != 24 || bw <= 0 || bh == 0) return false;
    w = bw; h = bh < 0 ? -bh : bh;
    stride = ((w * 3) + 3) & ~3;
    if (off + (size_t)stride * h > size) return false;
    bits.assign(f + off, f + off + (size_t)stride * h);
    if (bh < 0) {   // top-down file: store bottom-up like a normal DIB
        std::vector<uint8_t> flipped(bits.size());
        for (int r = 0; r < h; r++) memcpy(&flipped[(size_t)r * stride], &bits[(size_t)(h - 1 - r) * stride], stride);
        bits.swap(flipped);
    }
    image = Image(w, h);
    for (int y = 0; y < h; y++) {
        const uint8_t* row = &bits[(size_t)(h - 1 - y) * stride];
        for (int x = 0; x < w; x++) image.px[(size_t)y * w + x] = rgb(row[x * 3 + 2], row[x * 3 + 1], row[x * 3]);
    }
    return true;
}

bool Background::load(int index)
{
    if (index < 0 || index >= backgroundAssetCount()) return false;
    const BackgroundAsset& a = backgroundAsset(index);
    int outLen = 0;
    char* raw = stbi_zlib_decode_malloc((const char*)a.data, (int)a.size, &outLen);
    if (!raw) return false;
    const bool ok = loadBMP((const uint8_t*)raw, (size_t)outLen);
    STBI_FREE(raw);
    if (ok) name = a.name;
    return ok;
}

// ---------------------------------------------------------------------------------------------
Scheme computeScheme(const Background& bg)
{
    // FUN_0040eb60: average a diagonal band of the background (GetPixel outside -> CLR_INVALID = 255s)
    long long sr = 0, sg = 0, sb = 0;
    int count = 0;
    for (int y = 0; y < 500; y++) {
        count += 100;
        for (int x = y + 100; x < y + 200; x++) {
            if (x < bg.w && y < bg.h) {
                const uint32_t c = bg.image.get(x, y);
                sr += cr(c); sg += cg(c); sb += cb(c);
            } else {
                sr += 255; sg += 255; sb += 255;
            }
        }
    }
    const int gR = (int)(sr / count) * 6 / 7, gG = (int)(sg / count) * 6 / 7, gB = (int)(sb / count) * 6 / 7;
    Scheme s;
    s.gray = rgb(gR & 0xff, gG & 0xff, gB & 0xff);
    s.shadow = rgb((gR * 2 / 3) & 0xff, (gG * 2 / 3) & 0xff, (gB * 2 / 3) & 0xff);
    auto lim = [](int v) { return v > 0xfe ? 0xff : v; };
    s.light = rgb(lim(gR * 4 / 3) & 0xff, lim(gG * 4 / 3) & 0xff, lim(gB * 4 / 3) & 0xff);
    const int mean = (gR + gG + gB) / 3;
    s.button = rgb(lim((gR * 15 - mean * 10) / 6) & 0xff, lim((gG * 15 - mean * 10) / 6) & 0xff,
                   lim((gB * 15 - mean * 10) / 6) & 0xff);
    s.map[0] = {0xc0c0c0, s.gray};
    s.map[1] = {0x808080, s.shadow};
    s.map[2] = {0xffffff, s.light};
    s.map[3] = {0x800080, s.button};
    s.map[4] = {0xff00ff, 0xffffff};
    s.mapCount = 5;
    return s;
}

// ---------------------------------------------------------------------------------------------
void compositeOnBackground(Image& img, const Background& bg, int x, int y, int framesX, int framesY, uint32_t& key)
{
    // FUN_0040f1d0
    const int W = img.w, H = img.h;
    const int fw = W / framesX, fh = H / framesY;
    if (bg.h < fh + y) y -= 480;
    if (!bg.bits.empty()) {
        if (key == 0 && H >= 9 && W >= 3) key = img.get(2, H - 9) | 0x01000000;   // remember even if black
        const uint32_t k = key & 0xffffff;
        for (int r = 0; r < H; r++) {                 // r counts rows from the bottom
            const int py = H - 1 - r;
            const long long rowOff = (long long)((r % fh) - fh - y - 1 + bg.h) * bg.stride;
            for (int c = 0; c < W; c++) {
                uint32_t& p = img.px[(size_t)py * W + c];
                if (p == k) {
                    const long long o = rowOff + (long long)((c % fw) + x) * 3;
                    p = rgb(bg.byteAt(o + 2), bg.byteAt(o + 1), bg.byteAt(o));
                }
            }
        }
    }
    // emboss, bottom-up and in place: (below + (5P - aboveLeft) * 2) / 9
    for (int py = H - 2; py >= 1; py--) {
        for (int c = 1; c <= W - 2; c++) {
            const uint32_t P = img.px[(size_t)py * W + c];
            const uint32_t B = img.px[(size_t)(py + 1) * W + c];
            const uint32_t A = img.px[(size_t)(py - 1) * W + c - 1];
            int ch[3];
            for (int s = 0; s < 3; s++) {
                const int sh = s * 8;
                int v = (int)((B >> sh) & 0xff) + ((int)((P >> sh) & 0xff) * 5 - (int)((A >> sh) & 0xff)) * 2;
                if (v < 0) v = 0;
                v /= 9;
                ch[s] = v > 0xff ? 0xff : v;
            }
            img.px[(size_t)py * W + c] = ((uint32_t)ch[2] << 16) | ((uint32_t)ch[1] << 8) | (uint32_t)ch[0];
        }
    }
}

void smoothImage(Image& img)
{
    // FUN_0040f700: (aboveLeft + 12P + belowRight) / 14, bottom-up in place
    const int W = img.w, H = img.h;
    for (int py = H - 2; py >= 1; py--) {
        for (int c = 1; c <= W - 2; c++) {
            const uint32_t P = img.px[(size_t)py * W + c];
            const uint32_t A = img.px[(size_t)(py - 1) * W + c - 1];
            const uint32_t B = img.px[(size_t)(py + 1) * W + c + 1];
            int ch[3];
            for (int s = 0; s < 3; s++) {
                const int sh = s * 8;
                unsigned v = ((A >> sh) & 0xff) + ((P >> sh) & 0xff) * 12 + ((B >> sh) & 0xff);
                v /= 14;
                ch[s] = v > 0xff ? 0xff : (int)v;
            }
            img.px[(size_t)py * W + c] = ((uint32_t)ch[2] << 16) | ((uint32_t)ch[1] << 8) | (uint32_t)ch[0];
        }
    }
}

// ---------------------------------------------------------------------------------------------
void blit(Image& dst, int dx, int dy, const Image& src, int sx, int sy, int w, int h)
{
    for (int j = 0; j < h; j++) {
        const int ty = dy + j, fy = sy + j;
        if (ty < 0 || ty >= dst.h) continue;
        for (int i = 0; i < w; i++) {
            const int tx = dx + i, fx = sx + i;
            if (tx < 0 || tx >= dst.w) continue;
            // GDI BitBlt outside the source bitmap yields black
            const uint32_t c = (fx >= 0 && fy >= 0 && fx < src.w && fy < src.h) ? src.px[(size_t)fy * src.w + fx] : 0;
            dst.px[(size_t)ty * dst.w + tx] = c;
        }
    }
}

void fillRect(Image& dst, int x0, int y0, int x1, int y1, uint32_t c)
{
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dst.w) x1 = dst.w;
    if (y1 > dst.h) y1 = dst.h;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) dst.px[(size_t)y * dst.w + x] = c;
}

void gdiLine(Image& dst, int x0, int y0, int x1, int y1, uint32_t c)
{
    // horizontal / vertical / general Bresenham, last pixel excluded like LineTo
    int dx = x1 - x0 < 0 ? x0 - x1 : x1 - x0, sx = x0 < x1 ? 1 : -1;
    int dy = y1 - y0 < 0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int err = (dx > dy ? dx : -dy) / 2;
    int x = x0, y = y0;
    while (!(x == x1 && y == y1)) {
        dst.set(x, y, c);
        const int e2 = err;
        if (e2 > -dx) { err -= dy; x += sx; }
        if (e2 < dy) { err += dx; y += sy; }
    }
}

// ---------------------------------------------------------------------------------------------
static const FontGlyph* glyphFor(unsigned code)
{
    for (int i = 0; i < kFontGlyphCount; i++)
        if (kFontGlyphs[i].code == code) return &kFontGlyphs[i];
    return &kFontGlyphs['?' - 32];
}

int textWidth(const char* s)
{
    int w = 0;
    for (const unsigned char* p = (const unsigned char*)s; *p; p++) w += glyphFor(*p)->advance;
    return w;
}

void drawText(Image& dst, int x, int y, const char* s, uint32_t c, int clipX0, int clipX1)
{
    for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
        const FontGlyph* g = glyphFor(*p);
        for (int r = 0; r < kFontHeight; r++) {
            const uint16_t bits = g->rows[r];
            if (!bits) continue;
            for (int b = 0; b < 16; b++)
                if (bits & (1u << b)) {
                    const int px = x + b;
                    if (px >= clipX0 && px < clipX1) dst.set(px, y + r, c);
                }
        }
        x += g->advance;
    }
}

int textWidthBold(const char* s)
{
    int w = 0;
    for (const unsigned char* p = (const unsigned char*)s; *p; p++) w += glyphFor(*p)->advance + 1;
    return w;
}

void drawTextBold(Image& dst, int x, int y, const char* s, uint32_t c, int clipX0, int clipX1)
{
    // synthetic bold like GDI's: every glyph is drawn twice, one pixel apart, and advances one pixel
    // more, so neighbouring letters keep their gap (drawing the whole string twice merged them)
    for (const unsigned char* p = (const unsigned char*)s; *p; p++) {
        const FontGlyph* g = glyphFor(*p);
        for (int r = 0; r < kFontHeight; r++) {
            const uint16_t bits = g->rows[r];
            if (!bits) continue;
            for (int b = 0; b < 16; b++)
                if (bits & (1u << b)) {
                    for (int k = 0; k < 2; k++) {
                        const int px = x + b + k;
                        if (px >= clipX0 && px < clipX1) dst.set(px, y + r, c);
                    }
                }
        }
        x += g->advance + 1;
    }
}

}} // namespace probe::gui

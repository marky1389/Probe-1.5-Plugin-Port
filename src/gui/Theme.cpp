// PROBE GUI - theme editor model
#include "Theme.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace probe { namespace gui {

namespace {
inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

float hue2rgb(float p, float q, float t)
{
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}
} // namespace

uint32_t adjustColor(uint32_t c, const ThemeAdjust& a)
{
    if (a.identity()) return c & 0xffffff;
    float r = (float)((c >> 16) & 0xff) / 255.0f;
    float g = (float)((c >> 8) & 0xff) / 255.0f;
    float b = (float)(c & 0xff) / 255.0f;
    // RGB -> HSL
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    float h = 0.0f, s = 0.0f, l = (mx + mn) * 0.5f;
    const float d = mx - mn;
    if (d > 1e-6f) {
        s = l > 0.5f ? d / (2.0f - mx - mn) : d / (mx + mn);
        if (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f);
        else if (mx == g) h = (b - r) / d + 2.0f;
        else h = (r - g) / d + 4.0f;
        h /= 6.0f;
    }
    // hue shift, saturation scale, brightness (towards black / white)
    h += (float)a.hue / 360.0f;
    h -= std::floor(h);
    s = clamp01(s * (float)a.sat / 100.0f);
    const float br = (float)a.bright / 100.0f;
    l = br >= 0.0f ? l + (1.0f - l) * br : l * (1.0f + br);
    l = clamp01(l);
    // HSL -> RGB
    if (s <= 1e-6f) {
        r = g = b = l;
    } else {
        const float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
        const float p = 2.0f * l - q;
        r = hue2rgb(p, q, h + 1.0f / 3.0f);
        g = hue2rgb(p, q, h);
        b = hue2rgb(p, q, h - 1.0f / 3.0f);
    }
    // contrast around mid grey: -100 = flat grey, +100 = 3x
    if (a.contrast != 0) {
        const float k = a.contrast > 0 ? 1.0f + 2.0f * (float)a.contrast / 100.0f : 1.0f + (float)a.contrast / 100.0f;
        r = clamp01((r - 0.5f) * k + 0.5f);
        g = clamp01((g - 0.5f) * k + 0.5f);
        b = clamp01((b - 0.5f) * k + 0.5f);
    }
    const uint32_t R = (uint32_t)std::lround(r * 255.0f), G = (uint32_t)std::lround(g * 255.0f), B = (uint32_t)std::lround(b * 255.0f);
    return (R << 16) | (G << 8) | B;
}

bool Theme::identity() const
{
    for (const ThemeAdjust& a : part) if (!a.identity()) return false;
    return true;
}

bool Theme::operator==(const Theme& o) const
{
    for (int i = 0; i < kTpCount; i++) if (part[i] != o.part[i]) return false;
    return true;
}

uint32_t Theme::apply(int p, uint32_t c) const
{
    if (p > kTpAll && p < kTpCount) c = adjustColor(c, part[p]);
    return adjustColor(c, part[kTpAll]);
}

void Theme::applyRegion(Image& img, int p, int x0, int y0, int x1, int y1) const
{
    const bool partId = !(p > kTpAll && p < kTpCount) || part[p].identity();
    if (partId && part[kTpAll].identity()) return;
    img.geometry.reset();
    x0 = std::max(0, x0); y0 = std::max(0, y0);
    x1 = std::min(img.w, x1); y1 = std::min(img.h, y1);
    // bitmaps hold few distinct colours (and many repeats): memoise per call
    std::unordered_map<uint32_t, uint32_t> memo;
    memo.reserve(1024);
    for (int y = y0; y < y1; y++) {
        uint32_t* row = &img.px[(size_t)y * img.w];
        for (int x = x0; x < x1; x++) {
            const uint32_t c = row[x] & 0xffffff;
            auto it = memo.find(c);
            if (it != memo.end()) { row[x] = it->second; continue; }
            const uint32_t t = apply(p, c);
            memo.emplace(c, t);
            row[x] = t;
        }
    }
}

void Theme::applyImage(Image& img, int p) const
{
    applyRegion(img, p, 0, 0, img.w, img.h);
}

std::string Theme::serialize() const
{
    std::string s;
    char buf[64];
    for (int i = 0; i < kTpCount; i++) {
        snprintf(buf, sizeof buf, "%s%d,%d,%d,%d", i ? "/" : "", part[i].hue, part[i].sat, part[i].bright, part[i].contrast);
        s += buf;
    }
    return s;
}

bool Theme::parse(const std::string& s)
{
    Theme t;
    size_t pos = 0;
    for (int i = 0; i < kTpCount; i++) {
        int v[4];
        for (int k = 0; k < 4; k++) {
            if (pos >= s.size()) return false;
            const char* start = s.c_str() + pos;
            char* end = nullptr;
            const long n = std::strtol(start, &end, 10);
            if (end == start) return false;
            v[k] = (int)std::max(-1000L, std::min(1000L, n));
            pos += (size_t)(end - start);
            const char sep = k < 3 ? ',' : '/';
            if (k < 3 || i + 1 < kTpCount) {
                if (pos >= s.size() || s[pos] != sep) return false;
                pos++;
            }
        }
        t.part[i].hue = std::max(-180, std::min(180, v[0]));
        t.part[i].sat = std::max(0, std::min(300, v[1]));
        t.part[i].bright = std::max(-100, std::min(100, v[2]));
        t.part[i].contrast = std::max(-100, std::min(100, v[3]));
    }
    *this = t;
    return true;
}

const char* Theme::partName(int p)
{
    static const char* const n[kTpCount] = {"All", "Panels", "Controls", "Displays", "LEDs", "Keyboard", "Windows"};
    return (p >= 0 && p < kTpCount) ? n[p] : "";
}

namespace {
struct PresetDef { const char* name; ThemeAdjust a[kTpCount]; };
// {hue, sat, bright, contrast} for All, Panels, Controls, Displays, LEDs, Keyboard, Windows
const PresetDef kPresets[] = {
    {"Original (1998)", {}},
    {"Midnight", {{}, {205, 75, -60, 30}, {205, 55, -42, 12}, {0, 100, -5, 0}, {0, 100, 10, 0}, {205, 40, -40, 0}, {20, 100, -30, 0}}},
    {"Graphite", {{0, 0, -18, 10}, {}, {}, {}, {}, {}, {}}},
    {"Ocean", {{}, {185, 280, -8, 5}, {190, 180, 0, 0}, {170, 100, 0, 0}, {190, 100, 0, 0}, {}, {10, 100, 0, 0}}},
    {"Forest", {{}, {75, 260, -12, 5}, {80, 170, 0, 0}, {}, {110, 100, 0, 0}, {}, {-80, 100, 0, 0}}},
    {"Amber", {{}, {-10, 300, -10, 5}, {-5, 200, 0, 0}, {}, {25, 110, 0, 0}, {}, {150, 100, 0, 0}}},
    {"Crimson Night", {{}, {-40, 95, -52, 25}, {-35, 70, -32, 8}, {}, {}, {0, 100, -22, 0}, {130, 100, -25, 0}}},
    {"Lavender", {{0, 100, 5, 0}, {-110, 260, 5, 0}, {-100, 160, 0, 0}, {}, {-60, 100, 0, 0}, {}, {40, 100, 0, 0}}},
    {"High Contrast", {{0, 100, -8, 22}, {}, {}, {}, {}, {}, {}}},
    {"Faded Print", {{0, 45, 12, -25}, {}, {}, {}, {}, {}, {}}},
};
} // namespace

int Theme::presetCount() { return (int)(sizeof(kPresets) / sizeof(kPresets[0])); }
const char* Theme::presetName(int i) { return (i >= 0 && i < presetCount()) ? kPresets[i].name : "Custom"; }

Theme Theme::preset(int i)
{
    Theme t;
    if (i < 0 || i >= presetCount()) return t;
    for (int p = 0; p < kTpCount; p++) t.part[p] = kPresets[i].a[p];
    return t;
}

int Theme::matchingPreset() const
{
    for (int i = 0; i < presetCount(); i++) if (preset(i) == *this) return i;
    return -1;
}

}} // namespace probe::gui

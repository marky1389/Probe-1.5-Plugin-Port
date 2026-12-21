// PROBE vector artwork compiler and scan converter. No host, GPU or font dependencies.
#include "Vector.h"
#include "FontData.h"
#include "OutlineData.h"

#include <array>
#include <cmath>
#include <cstring>

namespace probe { namespace gui {

// A coloured drawing is a partition into trapezoids. Neighbouring fills share
// edges, so they stay watertight even under non-integral transforms. Coordinates
// are in half units. Straight runs and identical consecutive bands are coalesced.
struct VectorArt {
    struct Edge {
        int16_t top, bottom;
        uint32_t colour;
        bool operator==(const Edge& a) const
        { return top == a.top && bottom == a.bottom && colour == a.colour; }
    };
    struct Band { int y0, y1, start, end; };
    std::vector<Edge> edges;
    std::vector<Band> bands;
    std::vector<int> index;
    bool outlineFont=false;
    struct Segment { float x, y0, y1, slope; };
    std::array<std::vector<Segment>, kFontHeight> outlines;

    // Keep the original hinted advances. Fit the typeface's quadratic contours
    // inside those same cells so zoom never changes wrapping or menu width.
    void addOutline(const Outline& face, int advance)
    {
        if (!face.advance) return;
        outlineFont=true;
        constexpr double sy=11.5/2048.0;
        const double sx=std::min(11.0/2048.0,advance/double(face.advance));
        const double offset=(advance-face.advance*sx)*0.5;
        for (unsigned i=0;i<face.count;++i) {
            const auto& c=kCurves[face.start+i];
            const bool line=c.x==c.cx && c.y==c.cy;
            const int pieces=line?1:std::max(2,int(std::ceil(std::sqrt(
                std::max(std::abs(c.x-2*c.cx+c.endX),std::abs(c.y-2*c.cy+c.endY))*sy*32))));
            double x0=offset+c.x*sx, y0=kFontAscent-c.y*sy;
            for (int j=1;j<=pieces;++j) {
                const double t=double(j)/pieces, u=1-t;
                const double x1=offset+(u*u*c.x+2*t*u*c.cx+t*t*c.endX)*sx;
                const double y1=kFontAscent-(u*u*c.y+2*t*u*c.cy+t*t*c.endY)*sy;
                if (std::abs(y1-y0)>1e-7) {
                    const double lo=std::min(y0,y1), hi=std::max(y0,y1);
                    const Segment segment{float(y0<y1?x0:x1),float(lo),float(hi),float((x1-x0)/(y1-y0))};
                    for (int r=std::max(0,int(lo)); r<kFontHeight && r<hi; ++r)
                        outlines[r].push_back(segment);
                }
                x0=x1; y0=y1;
            }
        }
    }

    static int distance(uint32_t a, uint32_t b)
    {
        return std::max({std::abs(cr(a)-cr(b)), std::abs(cg(a)-cg(b)), std::abs(cb(a)-cb(b))});
    }

    // Find a continuation of the boundary between two colours in the
    // neighbouring row. A diagonal meets its partner halfway. A straight edge,
    // a stipple, a T junction or a low-contrast material grain stays square.
    static int join(const uint32_t* next, int x, int width, uint32_t a, uint32_t b, int tolerance)
    {
        if (!next) return 0;
        auto follows = [&](int i) {
            return distance(next[i-1], a) <= tolerance && distance(next[i], b) <= tolerance;
        };
        if (follows(x)) return 0;
        const bool left = x > 1 && follows(x-1);
        const bool right = x+1 < width && follows(x+1);
        return int(right) - int(left);
    }

    explicit VectorArt(const Image& source)
    {
        const int w = source.w, h = source.h;
        index.resize(h);
        std::vector<Edge> contour;
        contour.reserve(w+1);
        for (int y = 0; y < h; ++y) {
            const uint32_t* row = source.px.data() + size_t(y)*w;
            contour.clear();
            contour.push_back({0,0,row[0]});
            for (int x = 1; x < w; ++x) {
                const uint32_t a = row[x-1], b = row[x];
                if (a == b) continue;
                int top = 2*x, bottom = 2*x;
                const int d = distance(a, b);
                if (d >= 36) {
                    const int tolerance = std::min(78, d/3);
                    top += join(y ? row-w : nullptr, x,w,a,b,tolerance);
                    bottom += join(y+1<h ? row+w : nullptr, x,w,a,b,tolerance);
                    if (top == bottom) top = bottom = 2*x; // preserve an isolated point or serif
                }
                contour.push_back({int16_t(top),int16_t(bottom),b});
            }
            contour.push_back({int16_t(w*2),int16_t(w*2),0});
            if (!bands.empty()) {
                Band& last = bands.back();
                if (int(contour.size()) == last.end-last.start &&
                    std::equal(contour.begin(),contour.end(),edges.begin()+last.start) &&
                    std::all_of(contour.begin(),contour.end(),[](Edge e){ return e.top == e.bottom; })) {
                    ++last.y1;
                    index[y] = int(bands.size())-1;
                    continue;
                }
            }
            const int start = int(edges.size());
            edges.insert(edges.end(),contour.begin(),contour.end());
            index[y] = int(bands.size());
            bands.push_back({y,y+1,start,int(edges.size())});
        }
    }
};

namespace {
using Art = std::shared_ptr<const VectorArt>;
Art artwork(const Image& source)
{
    // Compilation happens after palette mapping, the original emboss and
    // theming. The About artwork can be shared by editors on different threads.
    Art art = std::atomic_load(&source.geometry);
    if (!art) {
        art = std::make_shared<VectorArt>(source);
        std::atomic_store(&source.geometry, art);
    }
    return art;
}

struct Alphabet {
    std::array<Art,256> outlines;
    std::array<int,256> advances{};
    explicit Alphabet(bool bold)
    {
        for (const auto& g : kFontGlyphs) {
            if (g.code >= outlines.size()) continue;
            Image stencil(17,kFontHeight);
            for (int y=0; y<kFontHeight; ++y)
                for (int x=0; x<16; ++x)
                    if (g.rows[y] & (1u<<x)) {
                        stencil.set(x,y,0xffffff);
                        if (bold) stencil.set(x+1,y,0xffffff);
                    }
            advances[g.code] = g.advance + int(bold);
            auto glyph=std::make_shared<VectorArt>(stencil);
            if (g.code!=45) glyph->addOutline(kOutlines[g.code+(bold?256:0)],advances[g.code]);
            outlines[g.code]=std::move(glyph);
        }
    }
};
} // namespace

bool Canvas::Op::operator==(const Op& a) const
{
    return kind==a.kind && clip==a.clip && ink==a.ink && x==a.x && y==a.y &&
           dx==a.dx && dy==a.dy && art==a.art;
}

Canvas::Canvas(int width, int height, uint32_t paper) : w(width), h(height)
{
    ops.reserve(w > 300 ? 512 : 8);
    fillRect(*this,0,0,w,h,paper);
}

void Canvas::append(Op op)
{
    op.clip = op.clip.intersect({0,0,w,h});
    if (!op.clip.empty()) ops.push_back(std::move(op));
}

void Canvas::clipSince(size_t first, Bounds area)
{
    for (size_t i=first; i<ops.size(); ++i) ops[i].clip = ops[i].clip.intersect(area);
    ops.erase(std::remove_if(ops.begin()+first,ops.end(),
        [](const Op& op) { return op.clip.empty(); }), ops.end());
}

void fillRect(Canvas& dst, int x0, int y0, int x1, int y1, uint32_t ink)
{
    dst.append({Canvas::Solid,{x0,y0,x1,y1},ink,0,0,0,0,{}});
}

void Canvas::set(int x, int y, uint32_t ink) { fillRect(*this,x,y,x+1,y+1,ink); }
void Canvas::dim() { append({Dim,{0,0,w,h},0,0,0,0,0,{}}); }

void gdiLine(Canvas& dst, int x, int y, int ex, int ey, uint32_t ink)
{
    // GDI excludes the last point, including when going backwards.
    if (y==ey) return fillRect(dst, x>ex?ex+1:x, y, x>ex?x+1:ex, y+1, ink);
    if (x==ex) return fillRect(dst, x, y>ey?ey+1:y, x+1, y>ey?y+1:ey, ink);
    Bounds box{std::min(x,ex),std::min(y,ey),std::max(x,ex)+1,std::max(y,ey)+1};
    dst.append({Canvas::Stroke,box,ink,x,y,ex-x,ey-y,{}});
}

void tickMark(Canvas& dst, int x, int y, uint32_t ink)
{
    for (int k=0; k<2; ++k) {
        gdiLine(dst,x,y+k,x+3,y+3+k,ink);
        gdiLine(dst,x+3,y+3+k,x+7,y-1+k,ink);
    }
}

void blit(Canvas& dst, int x, int y, const Canvas& src, int sx, int sy, int w, int h)
{
    const Bounds clip{x,y,x+w,y+h};
    for (auto op : src.ops) {
        op.clip = op.clip.offset(x-sx,y-sy).intersect(clip);
        op.x += x-sx;
        op.y += y-sy;
        dst.append(std::move(op));
    }
}

static void place(Canvas& dst, int x, int y, const Image& src, int sx, int sy, int w, int h, bool andMask)
{
    const Bounds box{x,y,x+w,y+h};
    const Bounds visible = box.intersect({x-sx,y-sy,x-sx+src.w,y-sy+src.h});
    // BitBlt outside the strip produced black. An AND mask leaves that area alone.
    if (!andMask && !(visible==box)) fillRect(dst,x,y,x+w,y+h,0);
    if (!visible.empty()) dst.append({andMask?Canvas::Mask:Canvas::Symbol,
                                      visible,0,x-sx,y-sy,0,0,artwork(src)});
}
void blit(Canvas& dst, int x, int y, const Image& src, int sx, int sy, int w, int h)
{ place(dst,x,y,src,sx,sy,w,h,false); }
void mask(Canvas& dst, int x, int y, const Image& src, int sx, int sy, int w, int h)
{ place(dst,x,y,src,sx,sy,w,h,true); }

void Canvas::text(int x, int y, const char* s, uint32_t ink, int left, int right, bool bold)
{
    static const Alphabet normal(false), heavy(true);
    const Alphabet& face = bold ? heavy : normal;
    for (const auto* p = (const unsigned char*)s; *p && x < right; ++p) {
        const int ch = face.advances[*p] ? *p : '?';
        if (ch != ' ')
            append({Glyph,{std::max(left,x),y,std::min(right,x+17),y+kFontHeight},
                    ink,x,y,0,0,face.outlines[ch]});
        x += face.advances[ch];
    }
}
void drawText(Canvas& dst, int x, int y, const char* s, uint32_t c, int left, int right)
{ dst.text(x,y,s,c,left,right,false); }
void drawTextBold(Canvas& dst, int x, int y, const char* s, uint32_t c, int left, int right)
{ dst.text(x,y,s,c,left,right,true); }

namespace {
using Op = Canvas::Op;
inline int grid(double x) { return int(std::floor(x+0.5)); }

void drawArt(const Op& op, int row, double y, double scale, const int* gridX,
             uint32_t* dst, int x0, int x1)
{
    const auto& art = *op.art;
    if (op.kind==Canvas::Glyph && scale>1 && art.outlineFont) {
        const double v=y-op.y;
        std::array<double,64> cuts;
        size_t count=0;
        for (auto s : art.outlines[row-op.y])
            if (s.y0<=v && v<s.y1 && count<cuts.size())
                cuts[count++]=s.x+(v-s.y0)*s.slope;
        std::sort(cuts.begin(),cuts.begin()+count);
        for (size_t i=1; i<count; i+=2) {
            const int l=std::max(x0,grid((op.x+cuts[i-1]-0.035)*scale));
            const int r=std::min(x1,grid((op.x+cuts[i]+0.035)*scale));
            if (r>l) std::fill(dst+l,dst+r,op.ink);
        }
        return;
    }
    const auto& band = art.bands[art.index[row-op.y]];
    const double v = (y-op.y-band.y0)/(band.y1-band.y0);
    const auto edge = [&](const VectorArt::Edge& e) {
        if (e.top == e.bottom && (e.top & 1)==0)
            return gridX[op.x+e.top/2];
        return grid((op.x + 0.5*(e.top+(e.bottom-e.top)*v))*scale);
    };
    // A cropped sprite can start partway through a strip. Locate the first
    // visible trapezoid without scanning the other animation frames.
    const auto* p = art.edges.data()+band.start;
    const auto* end = art.edges.data()+band.end-1;
    if (op.clip.l > op.x+6 && end-p>12) {
        const int start = 2*(op.clip.l-op.x)-1;
        const auto* it = std::lower_bound(p,end,start,
            [](const VectorArt::Edge& e,int k){ return e.top<k; });
        if (it!=p) p=it-1;
    }
    int x=x0;
    for (;p!=end && x<x1;++p) {
        const auto& next = p[1];
        const int limit = 2*(op.clip.r-op.x);
        const int stop = std::min(x1,std::min(next.top,next.bottom)>=limit ? x1 :
            (std::max(next.top,next.bottom)<=2*(op.clip.l-op.x) ? x0 : edge(next)));
        if (stop <= x) continue;
        if (op.kind==Canvas::Glyph) {
            if (p->colour) std::fill(dst+x,dst+stop,op.ink);
        } else if (op.kind==Canvas::Mask) {
            for (int i=x;i<stop;++i) dst[i] &= p->colour;
        } else std::fill(dst+x,dst+stop,p->colour);
        x = stop;
    }
}

void stroke(const Op& op, double y, double scale, uint32_t* dst, int x0, int x1)
{
    // The original pen is one unit wide along the minor axis. Use its centre
    // line for the waveform, checkmarks and diagonal strokes at every scale.
    const double midX = op.x+0.5, midY = op.y+0.5;
    const int dx=op.dx, dy=op.dy;
    if (scale==1) {
        // At native size the endpoint and tie rules are GDI's integer pen.
        const int ax=std::abs(dx), ay=std::abs(dy);
        int error=(ax>ay?ax:-ay)/2, px=op.x, py=op.y;
        while (px!=op.x+dx || py!=op.y+dy) {
            if (py==int(y) && px>=x0 && px<x1) dst[px]=op.ink;
            const int e=error;
            if (e>-ax) {error-=ay;px+=dx>0?1:-1;}
            if (e< ay) {error+=ax;py+=dy>0?1:-1;}
        }
        return;
    }
    double left, right;
    if (std::abs(dx) > std::abs(dy)) {
        const double a=midX+(y-midY-0.5)*dx/dy, b=midX+(y-midY+0.5)*dx/dy;
        left = std::max(std::min(a,b), double(op.x+(dx<0 ? dx+1 : 0)));
        right = std::min(std::max(a,b), double(op.x+(dx<0 ? 1 : dx)));
    } else {
        const int first = op.y+(dy<0 ? dy+1 : 0);
        if (y < first || y >= first+std::abs(dy)) return;
        left = op.x + (y-midY)*dx/dy;
        right = left+1;
    }
    x0=std::max(x0,grid(left*scale));
    x1=std::min(x1,grid(right*scale));
    if (x1>x0) std::fill(dst+x0,dst+x1,op.ink);
}

template<int N>
void resolve(const uint32_t* samples, int width, uint32_t* out)
{
    const int stride = width*N;
    for (int x=0; x<width; ++x) {
        uint32_t rb=0, g=0;
        for (int j=0; j<N; ++j)
            for (int k=0; k<N; ++k) {
                const uint32_t c = samples[j*stride+x*N+k];
                rb += c & 0xff00ff;
                g += c & 0x00ff00;
            }
        constexpr int div=N*N;
        out[x]=(((rb+0x010001*(div/2))/div)&0xff00ff) | (((g+0x000100*(div/2))/div)&0xff00);
    }
}
} // namespace

const Image& VectorRenderer::draw(Canvas& scene, int width, int height)
{
    // Render at the final device size. Keep only a single supersampled scanline
    // and the previous list, so large editor windows never need a 4x framebuffer.
    const double zoom=std::min(double(width)/scene.w,double(height)/scene.h);
    const int n = zoom==1 ? 1 : zoom>=3 ? 2 : 4;
    const double scale=zoom*n;
    const int stride=width*n;
    const bool reset = width!=frame.w || height!=frame.h || scene.w!=oldWidth || scene.h!=oldHeight;
    std::vector<uint8_t> changed(scene.h,reset);
    if (reset) {
        frame=Image(width,height);
        oldWidth=scene.w;
        oldHeight=scene.h;
        samples.resize(size_t(stride)*n);
        lines.resize(scene.h);
        xGrid.resize(scene.w+1);
        for (int x=0; x<=scene.w; ++x) xGrid[x]=std::min(stride,grid(x*scale));
    } else {
        auto mark = [&changed](Bounds b) { std::fill(changed.begin()+b.t,changed.begin()+b.b,1); };
        if (previous.size()==scene.ops.size()) {
            for (size_t i=0; i<previous.size(); ++i) if (!(previous[i]==scene.ops[i])) {
                mark(previous[i].clip);
                mark(scene.ops[i].clip);
            }
        } else {
            size_t a=0, b=previous.size(), c=scene.ops.size();
            while (a<b && a<c && previous[a]==scene.ops[a]) ++a;
            while (b>a && c>a && previous[b-1]==scene.ops[c-1]) { --b; --c; }
            for (size_t i=a;i<b;++i) mark(previous[i].clip);
            for (size_t i=a;i<c;++i) mark(scene.ops[i].clip);
        }
    }
    for (auto& row : lines) row.clear();
    for (size_t i=0;i<scene.ops.size();++i) {
        const auto& b=scene.ops[i].clip;
        for (int row=b.t;row<b.b;++row) lines[row].push_back(int(i));
    }
    for (int py=0;py<height;++py) {
        const int top=std::min(scene.h-1,int((py*n+0.5)/scale));
        const int bottom=std::min(scene.h-1,int((py*n+n-0.5)/scale));
        if (!changed[top] && !changed[bottom]) continue;
        uint32_t* output=frame.px.data()+size_t(py)*width;
        for (int sy=0; sy<n; ++sy) {
            const double y=(py*n+sy+0.5)/scale;
            const int row=std::min(scene.h-1,int(y));
            auto* dst = n==1 ? output : samples.data()+size_t(sy)*stride;
            for (int idx : lines[row]) {
                const auto& op=scene.ops[idx];
                const int l=xGrid[op.clip.l], r=xGrid[op.clip.r];
                if (op.kind==Canvas::Solid) std::fill(dst+l,dst+r,op.ink);
                else if (op.kind==Canvas::Dim) {
                    for (int i=l; i<r; ++i) dst[i]=(dst[i]>>1)&0x7f7f7f;
                } else if (op.kind==Canvas::Stroke) stroke(op,y,scale,dst,l,r);
                else drawArt(op,row,y,scale,xGrid.data(),dst,l,r);
            }
            // A subpixel aspect-ratio remainder belongs to the last screen column.
            std::fill(dst+xGrid.back(),dst+stride,dst[xGrid.back()-1]);
        }
        if (n==4) resolve<4>(samples.data(),width,output);
        if (n==2) resolve<2>(samples.data(),width,output);
    }
    previous.swap(scene.ops);
    return frame;
}

}} // namespace probe::gui

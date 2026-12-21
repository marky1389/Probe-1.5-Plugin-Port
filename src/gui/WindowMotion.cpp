#include "WindowMotion.h"

namespace probe { namespace gui {

void WindowMotion::begin(bool animate, int x, int y, uint32_t navy, uint32_t light,
                         uint32_t face, uint32_t shadow)
{
    for (auto& t : tracks) t.seen=false;
    enabled=animate;
    opening=false;
    originX=x; originY=y;
    blue=navy; white=light; grey=face; dark=shadow;
}

void WindowMotion::touch(Track& t, Bounds b, int x, int y, unsigned serial)
{
    if (!t.visible || serial!=t.serial) {
        t.fromX=x; t.fromY=y;
        t.serial=serial;
        t.ms=0;
        opening=true;
    }
    t.seen=t.visible=true;
    t.box=b;
    if (!enabled) t.ms=openMs;
}

bool WindowMotion::window(Canvas& out, Slot id, Bounds area, unsigned serial)
{
    Track& t=tracks[id];
    touch(t,area,originX,originY,serial);
    if (!t.moving()) return true;
    caption(out,t);
    return false;
}

void WindowMotion::caption(Canvas& out, const Track& t) const
{
    // Animate the raised blue caption from the invoking control to the title
    // position. Discrete steps reproduce the short classic minimize/maximize.
    const int step=std::min(6, t.ms*6/t.duration());
    const int progress=t.visible ? step : 6-step;
    auto mix=[progress](int a, int b){return a+(b-a)*progress/6;};
    const int w=mix(64,std::max(64,t.box.r-t.box.l));
    const int left=std::clamp(t.fromX-32,0,out.w-64);
    const int x=mix(left,t.box.l), y=mix(std::clamp(t.fromY-10,0,out.h-20),t.box.t);
    fillRect(out,x,y,x+w,y+20,dark);
    fillRect(out,x,y,x+w-1,y+19,white);
    fillRect(out,x+1,y+1,x+w-1,y+19,grey);
    fillRect(out,x+2,y+2,x+w-2,y+18,blue);
    for (int i=0;i<2;++i) {
        const int l=x+w-17-14*i;
        fillRect(out,l,y+4,l+13,y+16,dark);
        fillRect(out,l,y+4,l+12,y+15,white);
        fillRect(out,l+1,y+5,l+12,y+15,grey);
        if (i) fillRect(out,l+3,y+12,l+9,y+14,0);
        else {
            fillRect(out,l+2,y+6,l+10,y+13,0);
            fillRect(out,l+3,y+8,l+9,y+12,grey);
        }
    }
}

Bounds WindowMotion::reveal(const Track& t)
{
    Bounds b=t.box;
    const int full=b.b-b.t;
    const int amount=t.visible ? t.ms : t.duration()-t.ms;
    const int h=std::min(full, std::max(3,full*amount/t.duration()));
    if (t.fromY > (b.t+b.b)/2) b.t=b.b-h;
    else b.b=b.t+h;
    return b;
}

void WindowMotion::popup(Canvas& out, size_t start, Bounds area, int x, int y, unsigned serial)
{
    Track& t=tracks[Menu];
    touch(t,area,x,y,serial);
    if (!enabled) return;
    // Retain only the vector drawing for the reverse wipe. No references to
    // the menu owner or the callback survive dismissal.
    lastMenu.assign(out.ops.begin()+start,out.ops.end());
    if (t.moving()) out.clipSince(start,reveal(t));
}

void WindowMotion::finish(Canvas& out)
{
    for (int i=0;i<Count;++i) {
        auto& t=tracks[i];
        if (t.seen) continue;
        if (t.visible) {
            t.visible=false;
            t.ms=0;
        }
        // A replacement popup or dialog takes precedence over the outgoing
        // drawing. A child cannot outlive a closed sequencer.
        if (!enabled || opening || (i==StepEditor && !tracks[Sequencer].seen))
            t.ms=closeMs;
        if (!t.moving()) continue;
        if (i==Menu) {
            const auto start=out.ops.size();
            out.ops.insert(out.ops.end(),lastMenu.begin(),lastMenu.end());
            out.clipSince(start,reveal(t));
        } else caption(out,t);
    }
    if (!tracks[Menu].visible && !tracks[Menu].moving()) lastMenu.clear();
}

bool WindowMotion::advance(int ms)
{
    bool changed=false;
    for (auto& t : tracks) if (t.moving() && ms>0) {
        t.ms+=std::min(t.duration()-t.ms,ms);
        changed=true;
    }
    return changed;
}

}} // namespace probe::gui

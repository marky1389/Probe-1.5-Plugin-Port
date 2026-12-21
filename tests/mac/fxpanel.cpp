// Exercise the production panel at 1x, with the VST2 adapter used by editor.cpp.
// Calls the software GUI directly. No native window, audio device, or preference writes.
#define main probe_vst2_host_main
#include "tools/mac/host_vst2.cpp"
#undef main
#include "src/gui/Gui.h"
#include <algorithm>
#include <set>

using namespace probe;
using namespace probe::gui;

struct Control {
    int id, y, lo, hi, field;
    const char* symbol;
    bool menu;
};
static const Control controls[] = {
    {60,  30,   0,   4, F::DLY_TYPE,    "delay_type", true},
    {61,  50,   1, 999, F::DLY_TIME,    "delay_time", false},
    {62,  70,   0, 100, F::DLY_LEVEL,   "delay_level", false},
    {63,  90,   0, 100, F::DLY_MODLEV,  "delay_mod_level", false},
    {64, 110,   1, 999, F::DLY_MODFREQ, "delay_mod_freq", false},
    {65, 131,   0,   1, F::REV_ON,      "reverb_on", true},
    {66, 151,   1, 500, F::REV_TIME,    "reverb_time", false},
    {67, 171,   0, 100, F::REV_LEVEL,   "reverb_level", false},
    {68, 192,   0,   2, F::DIST_TYPE,   "dist_type", true},
    {69, 212, -20,  20, F::DIST_POS,    "dist_pos", false},
    {70, 232, -20,  20, F::DIST_NEG,    "dist_neg", false}
};

struct FXHost : HostIface {
    AEffect* fx = nullptr;
    double tempo = 0;
    double delayTempo() const override {return tempo;}
    int target = -1, starts = 0, ends = 0, writes = 0, bad = 0, prefs = 0;
    void track(int id) { target = id; starts = ends = writes = bad = prefs = 0; }
    void editParam(int i, bool start) override {
        if (i != target || starts - ends != (start ? 0 : 1)) ++bad;
        if (start) ++starts; else ++ends;
    }
    void hostWrite(int i, int v) {
        const auto& p = paramInfo(i);
        fx->setParameter(fx, i, float(v - p.minimum) / (p.maximum - p.minimum));
    }
    void setParam(int i, int v) override {
        ++writes;
        if (i != target || starts - ends != 1) { ++bad; return; }
        if (v < paramInfo(i).minimum || v > paramInfo(i).maximum) ++bad;
        hostWrite(i, v);
    }
    int engineParamValue(int i) const override {
        const auto& p = paramInfo(i);
        return p.minimum + int(std::lround(fx->getParameter(fx, i) * (p.maximum - p.minimum)));
    }
    void command(int cmd) override { if (cmd == kCmdEngineSettings) ++prefs; else ++bad; }
    void sendMidi(uint8_t, uint8_t, uint8_t) override { ++bad; }
    void setMwaBlock(int, const int32_t*) override { ++bad; }
    void setSoundName(const std::string&) override { ++bad; }
    bool balanced() const { return !bad && starts == ends && starts > 0; }
};

static void click(Gui& g, int x, int y, int button=1) {
    g.mouseDown(x,y,button,0);
    g.mouseUp(x,y,button,0);
}

static std::vector<uint32_t> crop(const Image& img, int x, int y, int w, int h) {
    std::vector<uint32_t> pixels;
    for (int j=0; j<h; ++j) for (int i=0; i<w; ++i)
        pixels.push_back(img.get(x+i,y+j));
    return pixels;
}

static int failures = 0, panelCount = 0, values = 0, menuCount = 0;
static int blackArrows = 0, missedAutomation = 0, requestedPaints = 0;
static const char* result(bool pass) {
    if (!pass) ++failures;
    return pass ? "PASS" : "FAIL";
}

static void testPanel(Gui& g, FXHost& host, int x, const Control& c, bool led) {
    const int id = c.id, y = c.y+8, n = c.hi-c.lo+1, def = g.paramValue(id);
    const ParamInfo& pi = paramInfo(id);
    bool ok = pi.minimum == c.lo && pi.maximum == c.hi && pi.field == c.field &&
              pi.kind == kField && pi.automatable && (pi.labels != nullptr) == c.menu &&
              !strcmp(pi.symbol,c.symbol) && paramIndexForField(c.field) == id;
    host.track(id);
    int others[kParamCount];
    for (int j=0; j<kParamCount; ++j) others[j]=g.paramValue(j);
    auto at = [&](int value) { return g.paramValue(id)==value && host.engineParamValue(id)==value; };
    auto fromHost = [&](int value) {
        host.hostWrite(id,value);
        g.setParamValue(id,host.engineParamValue(id),kFromHost);
    };

    // Sweep every legal integer, including signed values, and try stepping past both ends.
    fromHost(c.lo);
    std::set<std::vector<uint32_t>> seen;
    int matched=0, reverse=0;
    for (int v=c.lo; v<=c.hi; ++v) {
        if (v>c.lo) g.wheel(x+20,y,1,Gui::kModShift);
        matched += at(v);
        seen.insert(crop(g.render(),x,c.y,41,17));
    }
    g.wheel(x+20,y,1,Gui::kModShift);
    ok &= at(c.hi);
    for (int v=c.hi; v>=c.lo; --v) {
        if (v<c.hi) g.wheel(x+20,y,-1,Gui::kModShift);
        reverse += at(v);
    }
    g.wheel(x+20,y,-1,Gui::kModShift);
    g.idle(350);
    ok &= at(c.lo) && host.starts==1 && host.ends==1 && host.writes==2*(n-1);
    ok &= matched==n && reverse==n && int(seen.size())==n;
    values += n;

    // Normal wheel, upper and lower arrows, full travel by dragging the display.
    g.wheel(x+20,y,1,0);
    const int inc = (c.hi-c.lo>200 ? 10 : 1);
    ok &= at(c.lo+inc);
    g.wheel(x+20,y,-1,0);
    ok &= at(c.lo);
    g.idle(350);
    click(g,x+48,c.y+3); ok &= at(c.lo+1);
    click(g,x+48,c.y+14); ok &= at(c.lo);
    g.mouseDown(x+20,y,1,0);
    g.mouseMove(x+20,y-120,0); ok &= at(c.hi);
    g.mouseMove(x+20,y+120,0); ok &= at(c.lo);
    g.mouseUp(x+20,y+120,1,0);
    ok &= !g.dragActive() && host.starts==5 && host.ends==5;

    // Each context-menu choice, including signed centers and 25/50/75% positions.
    std::vector<int> items;
    if (c.menu) for (int v=c.lo; v<=c.hi; ++v) items.push_back(v);
    else {
        items={def,c.lo};
        if (c.lo<0) items.push_back(0);
        items.push_back(c.hi);
        items.push_back(-1000); // separator
        for (int i=1; i<=3; ++i) items.push_back(c.lo+(c.hi-c.lo)*i/4);
    }
    int rowY=y+28, menus=0;
    for (int v:items) {
        if (v==-1000) { rowY+=7; continue; }
        click(g,x+20,y,2);
        click(g,740,rowY);
        ok &= at(v);
        ++menus; rowY+=16;
    }
    menuCount+=menus;
    g.idle(700);
    ok &= host.balanced() && host.starts==5+menus;
    for (int j=0; j<kParamCount; ++j) if (j!=id) ok &= others[j]==g.paramValue(j);
    // A host write after the guard expires should be honored.
    fromHost(c.hi); ok &= at(c.hi);
    fromHost(c.lo); ok &= at(c.lo);
    printf("%s %s %d %-16s %4d..%3d up=%d down=%d unique_displays=%zu menus=%d gestures=%d/%d invalid_callbacks=%d\n",
           result(ok),led?"LED":"LCD",id,c.symbol,c.lo,c.hi,matched,reverse,seen.size(),
           menus,host.starts,host.ends,host.bad);
    ++panelCount;

    if (!led) {
        // Host automation arriving after the gesture, during the editor's echo guard.
        host.track(id);
        g.wheel(x+20,y,1,Gui::kModShift);
        for (int i=0; i<35; ++i) g.idle(10);
        const int wheel = host.engineParamValue(id);
        // Choose a third value when available so it cannot be the pre-gesture value.
        const int target = n==2 ? c.lo : c.hi;
        fromHost(target);
        const int automated = host.engineParamValue(id);
        for (int i=0; i<65; ++i) g.idle(10);
        if (wheel!=c.lo+1 || automated!=target || !at(target) || host.writes!=1) {
            ++missedAutomation;
            printf("  FAIL post-gesture automation id=%d wheel=%d host=%d settled=%d panel=%d UI_writes=%d\n",
                   id,wheel,automated,host.engineParamValue(id),g.paramValue(id),host.writes);
        }
    }

    // After 1.75 s auto-repeat accelerates. The 11x18 spin bitmap should still be visible.
    for (int dir:{1,-1}) {
        const int sy=c.y+(dir==1 ? 3 : 14);
        g.setParamValue(id,dir==1?c.lo:c.hi,kFromWrapper);
        g.mouseDown(x+48,sy,1,0);
        auto lit = [&]() {
            auto a=crop(g.render(),x+43,c.y,11,18);
            return std::count_if(a.begin(),a.end(),[](uint32_t px){return (px&0xffffff)!=0;});
        };
        const int start=lit();
        bool blackOnRepaint = false;
        for (int i=0; i<200; ++i) {
            g.idle(10);
            if (g.needsRepaint() && lit()==0) blackOnRepaint=true;
        }
        requestedPaints += blackOnRepaint;
        const int held=lit();
        g.mouseUp(x+48,sy,1,0);
        const int end=lit();
        if (start>0 && held==0 && end>0) {
            ++blackArrows;
            if (id==61) printf("  FAIL delay_time held arrow dir=%+d nonblack pixels at press=%d after 2s=%d release=%d\n",dir,start,held,end);
        }
    }
    host.hostWrite(id,def);
    g.setParamValue(id,def,kFromWrapper);
}

static void preferences(Gui& g, FXHost& h) {
    g.openSettings();
    for (auto [id,y]:{std::pair<int,int>{kParamLowLatency,54},{kParamOutputClip,76},{kParamDelayGlide,98},{kParamDcBlock,120}}) {
        h.track(id);
        const int x=239, py=34+y+8, before=g.paramValue(id);
        auto box=[&](){return crop(g.render(),x-6,py-6,13,13);};
        const auto first=box();
        click(g,x,py);
        bool ok=g.paramValue(id)==1-before && first!=box();
        click(g,x,py);
        ok &= g.paramValue(id)==before && first==box() && !h.bad && h.prefs==2 && !h.writes && !h.starts && !h.ends;
        printf("%s PARM %s toggled both ways, preference notifications=%d host writes=%d\n",result(ok),paramInfo(id).symbol,h.prefs,h.writes);
    }
}

int main() {
    void* lib=dlopen(bundleBinary("bin/PROBE.vst").c_str(), RTLD_NOW|RTLD_LOCAL);
    if (!lib) { fprintf(stderr,"%s\n",dlerror()); return 2; }
    gMain=(MainProc)dlsym(lib,"VSTPluginMain");
    FXHost host;
    if (!gMain || !(host.fx=openInstance())) return 2;
    // The effect column follows three VCO panels and VCF I, with shared borders.
    int x=17+53;
    for (int bmp:{141,142,143,149}) x+=rawBitmap(bmp).w-1;
    printf("Production Gui + VST2 adapter, 1x software rendering. FX x=%d. No native window.\n",x);
    {
        Gui g(&host);
        g.setContextMenus(true);
        for (bool led:{false,true}) {
            g.setOptions(led,false);
            for (const auto& c:controls) testPanel(g,host,x,c,led);
        }
        host.tempo=120;
        for(int mode : {2,4}){
            g.idle(700);
            host.track(61);
            host.hostWrite(60,mode);g.setParamValue(60,mode,kFromWrapper);
            host.hostWrite(61,3);g.setParamValue(61,3,kFromWrapper);
            // The first fitting division is 1/4 in Long and 1/32 in Short.
            click(g,x+20,58,2);
            click(g,740,58+28+6*16+7+7+16);
            g.idle(700);
            const int raw=mode==2?500:625;
            const bool correct=g.paramValue(61)==raw && host.engineParamValue(61)==raw;
            printf("%s delay calculator mode %d, 120 BPM, raw TIME %d expected %d\n",
                   result(correct && host.balanced() && host.writes==1),mode,g.paramValue(61),raw);
        }
        preferences(g,host);
    }
    closeInstance(host.fx);
    printf("Summary: %d controls x modes, %d values per direction across both modes, %d menu selections. Basic panel/PARM failures=%d.\n",panelCount,values,menuCount,failures);
    printf("Separate findings: post-gesture host value lost on %d/11 controls (LCD). Black spin bitmap on %d/44 forced repaints at 2 s (LCD+LED), %d/44 showed it on GUI-requested repaints during hold.\n",missedAutomation,blackArrows,requestedPaints);
    return failures || missedAutomation || blackArrows || requestedPaints;
}

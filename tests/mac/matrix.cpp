// Exercise the actual panel, dialogs and routing matrix without DPF or an OS window.
// Build from a temporary checkout after tools/mac/build.sh, using tests/mac/run.sh's flags.
#include "src/gui/Gui.h"
#include "src/engine/synth.h"
#include "plugin/FactoryData.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>

using namespace probe;
using namespace probe::gui;

namespace {
int passed = 0, failed = 0;
void check(bool ok, const char* description)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", description);
    ok ? ++passed : ++failed;
}

void frame(Gui& g, const char* label)
{
    const Image& img = g.render();
    const std::string file = std::string("out/renders/matrix-") + label + ".ppm";
    FILE* f = std::fopen(file.c_str(), "wb");
    if (!f) { std::perror(file.c_str()); std::exit(2); }
    std::fprintf(f, "P6\n%d %d\n255\n", img.w, img.h);
    for (const auto c : img.px) {
        const unsigned char bytes[] = {(unsigned char)(c >> 16), (unsigned char)(c >> 8), (unsigned char)c};
        if (std::fwrite(bytes, 1, 3, f) != 3) { std::perror(file.c_str()); std::exit(2); }
    }
    if (std::fclose(f)) { std::perror(file.c_str()); std::exit(2); }
}

struct Panel : HostIface {
    Gui gui;
    std::array<int, kParamCount> open{}, begins{}, ends{};
    std::vector<std::pair<int, int>> writes;
    bool nested = false;
    int savedPrefs = 0;

    Panel() : gui(this) {}
    void editParam(int index, bool start) override {
        if (start) { ++begins[index]; if (++open[index] != 1) nested = true; }
        else { ++ends[index]; if (--open[index] != 0) nested = true; }
    }
    void setParam(int index, int value) override { writes.emplace_back(index, value); }
    void command(int cmd) override {
        if (cmd == kCmdParm) gui.openSettings();
        if (cmd == kCmdUiOptions) ++savedPrefs;
    }
    void sendMidi(uint8_t, uint8_t, uint8_t) override {}
    void setMwaBlock(int, const int32_t*) override {}
    void setSoundName(const std::string&) override {}

    void click(int x, int y, int button = 1) {
        gui.mouseDown(x, y, button, 0);
        gui.mouseUp(x, y, button, 0);
    }
    void host(int id, int value) { gui.setParamValue(id, value, kFromWrapper); }
    int val(int id) const { return gui.paramValue(id); }
};

// Native panel pixels in the initial window placement (matrix client origin 15,92).
constexpr int srcX = 70, viaX = 170, amountX = 279;
int yOffset = 0;
int row(int l) { return yOffset + 142 + 24*l; }
int col(int d) { return 364 + 41*d; }
int ov(int src) { return yOffset + 282 + 19*(src-1); }
int idx(int l, int kind) { return Gui::linkParamIndex(l, kind); }
int dst(int l, int d) {
    if (d < 6) return idx(l, 2 + d);
    return d == 6 ? kParamLink1Pan + l : kParamLinkVPan + l * 3 + d - 7;
}
void emptyMatrix(Panel& p, bool pan = false) {
    yOffset = pan ? -71 : 0;
    for (int l = 0; l < 4; ++l) {
        for (int k = 0; k < 9; ++k) p.host(idx(l,k), 0);
        for (int d = 6; d < 10; ++d) p.host(dst(l,d), 0);
    }
    p.host(kParamVcoPanOn, pan);
    p.gui.setMatrixEnabled(true);
    p.gui.openMatrix();
}
void route(Panel& p, int link, int src, int via, int amt, int d) {
    p.host(idx(link,0), src);
    p.host(idx(link,1), via);
    p.host(idx(link,8), amt);
    p.host(dst(link,d), 1);
}
bool equalArea(const Image& a, const Image& b, int x, int y, int w, int h) {
    for (int j = y; j < y+h; ++j)
        for (int i = x; i < x+w; ++i)
            if (a.get(i,j) != b.get(i,j)) return false;
    return true;
}

void basicControls() {
    Panel p;
    p.gui.openMatrix();
    check(!p.gui.matrixOpen(), "Fresh editor keeps matrix disabled.");
    p.click(678,341); // PARM
    frame(p.gui,"settings");
    p.click(250,235); // Enable matrix
    p.click(394,411);
    p.click(623,337); // MATRIX in NOISE
    check(p.gui.matrixOpen() && p.savedPrefs == 1 && p.writes.empty(),
          "PARM enables MATRIX and requests UI preference save without parameter writes.");
    frame(p.gui,"initial");
    p.click(623,337);
    check(!p.gui.matrixOpen(), "Six-column matrix leaves its panel toggle accessible.");
    p.click(678,341); p.click(250,215); p.click(394,411); // Enable panning
    check(p.gui.vcoPanUi() && p.val(kParamVcoPanOn), "PARM panning updates the host parameter and panel.");
    frame(p.gui,"panel");
    p.click(623,337);
    frame(p.gui,"pan");
    p.click(623,337);
    check(!p.gui.matrixOpen(), "Ten-column matrix leaves its panel toggle accessible.");
    p.click(623,337);
    p.click(753,11);
    check(!p.gui.matrixOpen(), "Wide matrix closes via caption X.");
    p.click(623,337);
    p.gui.setMatrixEnabled(false);
    check(!p.gui.matrixOpen() && p.gui.vcoPanUi(), "Disabling the matrix closes it and leaves panning enabled.");
}

void interactions() {
    Panel p;
    emptyMatrix(p);
    p.click(srcX,row(0));
    frame(p.gui,"menu");
    p.click(srcX,181+16*1); // LFO I
    p.click(viaX,row(0),2);
    p.click(viaX,181+16*2); // VELO
    check(p.val(idx(0,0)) == 1 && p.val(idx(0,1)) == 2, "Left SOURCE menu and right VIA menu selection.");
    p.click(srcX,row(0));
    p.click(col(3),row(0));
    check(p.val(dst(0,3)) == 1, "Clicking a destination dismisses the menu and immediately sets that destination.");
    frame(p.gui,"zero");
    const Image before = p.gui.render();
    p.gui.mouseDown(225,row(0),1,0);
    const int minimum = p.val(idx(0,8));
    p.gui.mouseMove(332,row(0),0);
    p.gui.mouseUp(332,row(0),1,0);
    check(minimum == -100 && p.val(idx(0,8)) == 100 && p.begins[idx(0,8)] == 1 &&
          p.ends[idx(0,8)] == 1, "Bipolar drag reaches both extremes in one gesture.");
    frame(p.gui,"stale");
    check(!equalArea(before, p.gui.render(), 25,377,552,12),
          "Zero-amount warning should clear when the user drags to +100.");
    p.click(amountX,row(0),2);
    const int reset = p.val(idx(0,8));
    p.gui.wheel(amountX,row(0),1,0);
    const int coarse = p.val(idx(0,8));
    p.gui.wheel(amountX,row(0),-1,Gui::kModShift);
    check(reset == 0 && coarse == 5 && p.val(idx(0,8)) == 4, "Right-click zero, wheel +5 then Shift-wheel -1.");
    p.click(amountX,row(0));
    check(p.val(idx(0,8))==0, "Amount midpoint is zero.");
    std::printf("INFO  Clicking the drawn AMOUNT centre line sets %+d. Right-click sets exact zero.\n",
                p.val(idx(0,8)));
    const int prior = p.begins[idx(0,8)];
    for (int n = 0; n < 5; ++n) p.gui.wheel(amountX,row(0),1,0);
    check(p.begins[idx(0,8)]==prior+1, "Wheel notches share one gesture.");
    std::printf("INFO  Five matrix AMOUNT wheel notches emitted %d separate gestures.\n",
                p.begins[idx(0,8)]-prior);
    p.gui.mouseDown(240,row(0),1,0);
    p.gui.wheel(amountX,row(0),1,0);
    p.gui.mouseUp(240,row(0),1,0);
    check(!p.nested && p.open[idx(0,8)] == 0, "Wheel during amount drag must avoid nested edit gestures on the same parameter.");
}

void allDestinations() {
    Panel p;
    emptyMatrix(p,true);
    int verified = 0;
    for (int l = 0; l < 4; ++l) {
        p.host(idx(l,0),1);
        p.host(idx(l,8),50);
        for (int d = 0; d < 10; ++d) {
            const int id = dst(l,d);
            const size_t n = p.writes.size();
            p.click(col(d),row(l));
            const bool a = p.val(id) == 1 && p.writes.size() == n+1 && p.writes.back() == std::make_pair(id,1);
            p.click(col(d),row(l));
            const bool b = p.val(id) == 0 && p.writes.size() == n+2 && p.writes.back() == std::make_pair(id,0);
            if (a && b && p.begins[id] == 2 && p.ends[id] == 2) ++verified;
        }
    }
    std::printf("INFO  Verified %d/40 upper destination cells, including all 16 PAN switches.\n",verified);
    check(verified == 40 && !p.nested, "Every upper switch addresses the expected parameter, both directions, with paired gestures.");
    p.click(col(8),row(0)); // PAN 2
    p.host(kParamVcoPanOn,0);
    const bool hidden = p.val(dst(0,8)) == 1 && !p.gui.vcoPanUi();
    p.host(kParamVcoPanOn,1);
    check(hidden && p.val(dst(0,8)) == 1 && p.gui.vcoPanUi(), "Disabling and restoring VCO panning preserves hidden PAN 2.");
    p.click(753,11);
    const auto lit = p.gui.render().get(437,216);
    p.click(437,216); // LINKS combined PAN LED, row 1
    const auto dim = p.gui.render().get(437,216);
    check(lit != dim && p.val(dst(0,8)) == 0, "Matrix PAN 2 lights the LINKS PAN LED. Panel click clears it.");
    p.click(437,216);
    p.click(452,198); // LINKS VCF I
    p.click(378,180); // LINKS LFO II
    p.click(623,337);
    check(p.gui.matrixOpen() && p.val(dst(0,6)) == 1 && p.val(dst(0,3)) == 1 &&
          p.val(idx(0,0)) == 2 && p.gui.render().get(col(3),row(0)) != p.gui.render().get(col(2),row(0)),
          "LINKS edits appear in matrix, including source, filter and master PAN.");
    frame(p.gui,"links");
    p.gui.idle(1000);
    p.gui.setParamValue(idx(0,8),-40,kFromHost);
    p.gui.setParamValue(dst(0,3),0,kFromHost);
    check(p.val(idx(0,8)) == -40 && p.val(dst(0,3)) == 0 &&
          p.gui.render().get(col(3),row(0)) == p.gui.render().get(col(2),row(0)),
          "Host changes update amount and extinguish the corresponding matrix cell.");
}

void overview() {
    Panel p;
    emptyMatrix(p,true);
    p.click(col(0),ov(1)); // LFO I -> VCO I
    const bool first = p.val(idx(0,0)) == 1 && p.val(idx(0,8)) == 50 && p.val(dst(0,0));
    p.click(col(8),ov(1));
    check(first && p.val(dst(0,8)) && !p.val(idx(1,0)), "Overview creates a +50 link and reuses that source for another target.");
    p.click(col(0),ov(1));
    check(!p.val(dst(0,0)) && p.val(dst(0,8)), "Removing one target leaves unrelated targets intact.");
    p.click(col(8),ov(1));
    for (int src = 2; src <= 4; ++src) {
        p.click(col(0),ov(src));
        p.click(col(0),ov(src));
    }
    const size_t n = p.writes.size();
    p.click(col(0),ov(5));
    frame(p.gui,"full");
    std::printf("INFO  After adding and removing four distinct routes, overview reports full=%d with zero connected destinations.\n",
                int(n == p.writes.size()));
    Panel q;
    emptyMatrix(q,true);
    route(q,0,1,1,60,3); route(q,1,1,2,-60,3);
    q.gui.mouseMove(col(3),ov(1),0);
    frame(q.gui,"stack");
    q.click(col(3),ov(1));
    check(q.val(dst(0,3)) && q.val(dst(1,3)), "Opening stacked route menu keeps both routes.");
    std::printf("INFO  Clicking one stacked overview cell removed %d destinations.\n",
                2 - q.val(dst(0,3)) - q.val(dst(1,3)));
    Panel latent;
    emptyMatrix(latent,true);
    latent.click(col(7),row(0)); // no source, dormant PAN 1
    latent.host(kParamVcoPanOn,0);
    latent.click(col(3),ov(2)+71); // ask for LFO II -> VCF I only
    latent.host(kParamVcoPanOn,1);
    check(!latent.val(idx(0,0)) && !latent.val(dst(0,3)) && latent.val(dst(0,7)) && latent.val(dst(1,3)), "Hidden PAN assignment reserves the original row.");
    std::printf("INFO  Reusing a row while panning is disabled, then enabling it, leaves LFO II -> VCF I=%d PAN 1=%d.\n",
                latent.val(dst(0,3)),latent.val(dst(0,7)));
}

// Compare the real engine's stereo output for the same note under two settings.
// Nothing is written to an audio device. Link amounts and switches come from Gui.
std::vector<float> renderNote(const Patch& patch, bool pan, int via, int value) {
    Synth synth(44100);
    synth.setLookahead(false);
    synth.setVcoPan(pan);
    synth.loadPatch(patch);
    synth.midi(0x90,60,100);
    if (via == 1) synth.midi(0xB0,1,value);
    if (via == 3) synth.midi(0xD0,value,0);
    constexpr int samples = 8192;
    std::vector<float> output(2*samples);
    synth.render(output.data(), output.data()+samples, samples);
    return output;
}
int difference(const std::vector<float>& a, const std::vector<float>& b) {
    int changed = 0;
    for (size_t i=0; i<a.size(); ++i) if (a[i] != b[i]) ++changed;
    return changed;
}

void directMidi() {
    yOffset = 0;
    for (int via : {1,3}) {
        Panel p;
        p.gui.setMatrixEnabled(true);
        p.gui.openMatrix(); // fresh Init leaves row 4 available
        p.click(viaX,row(3));
        p.click(viaX,181 + 3*24 + 16*via);
        for (int i=0; i<10; ++i) p.gui.wheel(amountX,row(3),1,0);
        p.click(col(0),row(3)); // VCO I
        if (via == 1) frame(p.gui, "direct");
        const char* name = via == 1 ? "CTL1" : "AFTO";
        const int changed = difference(renderNote(p.gui.patch, false, via, 0),
                                       renderNote(p.gui.patch, false, via, 127));
        std::printf("INFO  Init Link 4, source=%d, VIA=%s, amount=%+d -> VCO I. Controller 0 vs 127 changes %d/16384 stereo values.\n",
                    p.val(idx(3,0)),name,p.val(idx(3,8)),changed);
        check(p.val(idx(3,0)) == 0 && p.val(idx(3,1)) == via && p.val(idx(3,8)) == 50 && changed > 0,
              "Source None can still produce controller-driven modulation.");
        p.click(col(4),ov(2)); // request a new LFO II -> VCF II
        if (via == 1) frame(p.gui, "reused");
        std::printf("INFO  Requested LFO II -> VCF II. Old %s -> VCO I switch=%d, new source=%d, VIA=%d.\n",
                    name,p.val(dst(3,0)),p.val(idx(3,0)),p.val(idx(3,1)));
        check(p.val(idx(3,0)) == 0 && p.val(dst(3,0)) == 1,
              "Overview must preserve an existing MIDI-only route when allocating a new source.");
    }
    int valid = 0, count = 0, conflicts = 0;
    for (int i=0; i<factorySoundCount(); ++i) {
        const auto& f = factorySound(i);
        Patch q;
        if (!q.loadPSF(f.data,f.size,nullptr)) continue;
        ++valid;
        for (int l=0; l<4; ++l) {
            const int via = paramGet(q,idx(l,1));
            bool any = false;
            for (int d=0; d<6; ++d) any |= paramGet(q,dst(l,d)) != 0;
            if (paramGet(q,idx(l,0)) == 0 && (via == 1 || via == 3) && paramGet(q,idx(l,8)) != 0 && any) {
                // Recreate the wrapper's patch refresh and click one source not yet used.
                Panel active;
                for (int j = 0; j < kParamCount; ++j)
                    if (!isGlobalKind(paramInfo(j).kind)) active.host(j,paramGet(q,j));
                q.name = f.name;
                active.gui.setPatch(q);
                active.gui.setMatrixEnabled(true);
                active.gui.openMatrix();
                int src = 1;
                while (src <= 5) {
                    bool used = false;
                    for (int j=0; j<4; ++j) if (active.val(idx(j,0)) == src) used = true;
                    if (!used) break;
                    ++src;
                }
                int target = 0;
                while (target < 5 && active.val(dst(l,target))) ++target;
                if (count == 0) frame(active.gui,"factory");
                active.click(col(target),ov(src));
                const bool replaced = active.val(idx(l,0)) != 0;
                int erased = 0;
                for (int d=0; d<6; ++d) erased += paramGet(q,dst(l,d)) && !active.val(dst(l,d));
                if (replaced) {
                    if (conflicts == 0) frame(active.gui,"factory-changed");
                    ++conflicts;
                }
                std::printf("INFO  Factory MIDI-only route: %s, link %d. Add %s -> %s, reuses this link=%d, original destinations erased=%d.\n",
                            f.name,l+1,paramInfo(idx(l,0)).labels[src],
                            std::strstr(paramInfo(dst(l,target)).name,"> ")+2,int(replaced),erased);
                ++count;
            }
        }
    }
    check(valid==72 && count==6 && !conflicts, "Preserve all six factory MIDI links.");
    std::printf("INFO  %d factory patches decoded, %d nonzero MIDI-only routes with a standard destination, %d reused.\n",
                valid,count,conflicts);
}

void ringAndStack() {
    yOffset = -71;
    Panel p;
    p.gui.setMatrixEnabled(true);
    p.host(kParamVcoPanOn,1);
    p.gui.openMatrix();
    const auto init = renderNote(p.gui.patch,true,0,0);
    for (int d : {2,6,7,8,9}) p.click(col(d),ov(3));
    frame(p.gui,"ring");
    const auto ring = renderNote(p.gui.patch,true,0,0);
    p.click(col(0),ov(3));
    const auto valid = renderNote(p.gui.patch,true,0,0);
    std::printf("INFO  Init + VCO III ring with VIA None to VCO III and all four PAN cells: %d/16384 changes. Adding VCO I: %d/16384.\n",
                difference(init,ring),difference(init,valid));
    check(difference(init,ring) == 0 && difference(init,valid) > 0 && p.val(idx(3,0)) == 3,
          "Reference behavior: VCO III ring does not feed VCO III or pan, but feeds VCO I.");

    Panel q;
    yOffset = 0;
    q.gui.setMatrixEnabled(true);
    q.gui.openMatrix();
    route(q,1,1,1,60,0); // Link 2 still has the default VCF I destination
    q.host(dst(1,3),0);
    route(q,2,1,2,-60,0);
    q.host(dst(2,1),0); q.host(dst(2,2),0);
    q.gui.mouseMove(col(0),ov(1),0);
    frame(q.gui,"sum");
    const int changed = difference(renderNote(q.gui.patch,false,1,0),renderNote(q.gui.patch,false,1,127));
    std::printf("INFO  Two overlapping links for +60 via CTL1 plus -60 via VELO on LFO I -> VCO I. CC1 sweep endpoints differ at %d/16384 values.\n",changed);
    check(changed > 0, "The raw sum of amounts does not represent the effective modulation with different VIA settings.");
    q.gui.setTheme(Theme::preset(2),false);
    q.gui.setOptions(true,false);
    frame(q.gui,"graphite");
}
} // namespace

int main() {
    basicControls();
    interactions();
    allDestinations();
    overview();
    directMidi();
    ringAndStack();
    std::printf("Matrix checks: %d passed, %d failed expectations.\n",passed,failed);
    return failed ? 1 : 0;
}

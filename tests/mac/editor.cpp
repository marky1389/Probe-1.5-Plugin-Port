// Headless tests of the production GUI objects. No native editor is opened.
// The automation case passes GUI callbacks to a live VST2 instance through an adapter.
#define main probe_vst2_host_main
#include "tools/mac/host_vst2.cpp"
#undef main

#include "src/gui/Gui.h"
#include "src/gui/SeqWindow.h"

using namespace probe;
using namespace probe::gui;

struct PanelHost : HostIface, SeqHostIface {
    int gestures = 0, on = 0, off = 0, bend = 8192, mod = 0;
    int writes = 0;
    AEffect* fx = nullptr;

    void editParam(int, bool starting) override { gestures += starting ? 1 : -1; }
    void setParam(int index, int value) override {
        if (fx && index == 5) {
            ++writes;
            fx->setParameter(fx, index, value / 999.f);
        }
    }
    void sendMidi(uint8_t type, uint8_t d1, uint8_t d2) override {
        if (type == 0x90) ++on;
        if (type == 0x80) ++off;
        if (type == 0xe0) bend = (int)d1 + ((int)d2 << 7);
        if (type == 0xb0 && d1 == 1) mod = d2;
    }
    int engineParamValue(int index) const override {
        return fx && index == 5 ? (int)std::lround(fx->getParameter(fx, index) * 999) : kParamUnknown;
    }
    void command(int) override {}
    void setMwaBlock(int, const int32_t*) override {}
    void setSoundName(const std::string&) override {}
    void seqEdited() override {}
    void seqCommand(int, int) override {}
    SeqStatus seqStatus() const override { return SeqStatus(); }
    void seqAction(int, int) override {}
};

static int failed = 0;
static const char* verdict(bool ok) {
    if (!ok) ++failed;
    return ok ? "PASS" : "FAIL";
}

static void closing(bool interrupted) {
    PanelHost host;
    const char* how = interrupted ? "editor closes mid-gesture" : "normal release";
    {
        Gui g(&host);
        g.mouseDown(200, 430, 1, 0);
        g.mouseMove(240, 400, 0);
        if (!interrupted) g.mouseUp(240, 400, 1, 0);
    }
    printf("%s keyboard (%s) note-on=%d note-off=%d pitch=%d CC1=%d\n",
           verdict(host.on == 1 && host.off == 1 && host.bend == 8192 && host.mod == 0), how,
           host.on, host.off, host.bend, host.mod);
    {
        Gui g(&host);
        g.wheel(140, 60, -1, 0);
        if (!interrupted) g.idle(350);
    }
    printf("%s wheel (%s) open gestures=%d\n", verdict(host.gestures == 0), how, host.gestures);
    host.gestures = 0;
    {
        Gui g(&host);
        g.mouseDown(140, 60, 1, 0);
        g.mouseMove(140, 80, 0);
        if (!interrupted) g.mouseUp(140, 80, 1, 0);
    }
    printf("%s drag (%s) open gestures=%d\n", verdict(host.gestures == 0), how, host.gestures);
}

static bool automation() {
    void* lib = dlopen(bundleBinary("bin/PROBE.vst").c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!lib) { fprintf(stderr, "%s\n", dlerror()); return false; }
    gMain = (MainProc)dlsym(lib, "VSTPluginMain");
    if (!gMain) return false;
    PanelHost host;
    host.fx = openInstance();
    if (!host.fx) return false;
    {
        Gui g(&host);
        g.setParamValue(5, host.engineParamValue(5), kFromWrapper);
        g.wheel(140, 60, -1, 0);
        for (int i = 0; i < 35; ++i) g.idle(10); // End wheel gesture.
        const int initial = host.engineParamValue(5);
        host.fx->setParameter(host.fx, 5, 132.f / 999.f);
        const int changed = host.engineParamValue(5);
        g.setParamValue(5, changed, kFromHost);
        for (int i = 0; i < 60; ++i) g.idle(10); // No more user input.
        const int final = host.engineParamValue(5);
        printf("%s VCO I Level (headless VST2 adapter) wheel=%d host=%d settled=%d panel=%d UI writes=%d\n",
               verdict(changed == 132 && final == changed && g.paramValue(5) == changed && host.writes == 1),
               initial, changed, final, g.paramValue(5), host.writes);
    }
    closeInstance(host.fx);
    return true;
}

static void sequence() {
    PanelHost host;
    SeqDoc doc;
    Gui g(&host);
    g.openSequencer(&host, &doc);
    doc.song.tracks[0].type = 1;
    doc.names[0] = "gm-set\\Cowbell.wav";
    doc.samples[0] = builtinSampleFor(doc.names[0]);
    const auto source = doc.samples[0];
    for (int y : {45, 55}) {
        g.mouseDown(64, 50, 1, 0);
        g.mouseMove(64, y, 0);
        g.mouseUp(64, y, 1, 0);
    }
    const auto data = doc.serialize();
    SeqDoc reload;
    const bool ok = reload.deserialize(data.data(), data.size(), nullptr);
    const size_t before = doc.samples[0] ? doc.samples[0]->frames : 0;
    const size_t after = reload.samples[0] ? reload.samples[0]->frames : 0;
    printf("%s Cowbell -> Tab 1 -> sample, state restore=%d name=%s frames=%zu -> %zu\n",
           verdict(ok && source && reload.samples[0] && source->data == reload.samples[0]->data), ok,
           reload.names[0].c_str(), before, after);

    doc.songStep = 100;
    doc.song.song[98].pattern = 2;
    doc.song.song[99].pattern = 0;
    g.mouseDown(151, 416, 1, Gui::kModCtrl);
    g.mouseUp(151, 416, 1, Gui::kModCtrl);
    printf("%s Ctrl/Cmd+P1 at step 100, step 99 P2 -> P%d, step 100 P%d\n",
           verdict(doc.song.song[98].pattern == 2), doc.song.song[98].pattern, doc.song.song[99].pattern);

    auto& first = doc.song.patterns[0].tracks[0].steps[0];
    auto& second = doc.song.patterns[1].tracks[0].steps[0];
    first.note = second.note = 1;
    SeqStatus status;
    status.running = true;
    status.mode = 2;
    status.pattern = 0;
    g.sequencer()->setStatus(status);
    g.mouseDown(160, 52, 1, 0);
    status.pattern = 1;
    g.sequencer()->setStatus(status);
    g.mouseUp(160, 52, 1, 0);
    printf("%s P1 click ends on P2, note on P1=%d P2=%d (P2 should remain)\n",
           verdict(second.note == 1), first.note, second.note);
    printf("Lookup only, /custom/Hand Clap.wav matches %s\n",
           seq::builtinSampleName(seq::findBuiltinSample("/custom/Hand Clap.wav")));
}

int main() {
    closing(false);
    closing(true);
    if (!automation()) { fprintf(stderr, "VST2 setup failed\n"); return 2; }
    sequence();
    printf("Headless editor, %d failed expectations\n", failed);
    return failed ? 1 : 0;
}

// Windowless regression checks for the actual PROBE drawers and event handlers.
#include <cmath>
#include "src/gui/Gui.h"
#include "src/gui/SeqWindow.h"
#include "src/gui/ToolWindows.h"
#include <cstdio>
#include <cassert>
#include <memory>
using namespace probe;
using namespace probe::gui;

struct Host : HostIface, SeqHostIface {
    int commandId=-1;
    void editParam(int,bool) override {}
    void setParam(int,int) override {}
    void sendMidi(uint8_t,uint8_t,uint8_t) override {}
    void command(int id) override {commandId=id;}
    void setMwaBlock(int,const int32_t*) override {}
    void setSoundName(const std::string&) override {}
    void seqEdited() override {}
    void seqCommand(int,int) override {}
    SeqStatus seqStatus() const override {return {};}
    void seqAction(int,int) override {}
};

static void save(const Image& img, const std::string& name)
{
    FILE* f=fopen(name.c_str(),"wb");
    assert(f);
    fprintf(f,"P6\n%d %d\n255\n",img.w,img.h);
    std::vector<unsigned char> bytes;
    for (auto p : img.px) {
        bytes.push_back(cr(p)); bytes.push_back(cg(p)); bytes.push_back(cb(p));
    }
    assert(fwrite(bytes.data(),1,bytes.size(),f)==bytes.size());
    assert(fclose(f)==0);
}

static void configure(Gui& g)
{
    g.setVcoPanUi(true);
    g.setContextMenus(true);
    g.setMatrixEnabled(true);
}

static void snapshots(const std::string& directory)
{
    Host host;
    Gui g(&host);
    configure(g);
    // Identical layout and preferences to the native Mac test host.
    for (auto size : {std::pair<int,int>{1182,698},{789,466},{986,582},{1184,699},{1381,816},{1578,932}}) {
        g.setZoom(std::min(size.first/789.0,size.second/466.0),0);
        save(g.render(size.first,size.second),directory+"/expected-"+std::to_string(size.first)+".ppm");
    }
}

static void nativeScreens(const std::string& directory)
{
    Host host;
    auto doc=std::make_unique<SeqDoc>();
    doc->clearAll();
    Gui g(&host);
    auto shot=[&](std::string name) {
        Image image=g.render();
        // Only the release digits in the three version labels vary with a build.
        auto omit=[&](int x,int y){
            for (int j=y; j<y+13; ++j)
                for (int i=x; i<x+21; ++i) image.set(i,j,0);
        };
        if (name=="settings") omit(309,404);
        if (name=="about") omit(229,24);
        if (name=="context") omit(198,165);
        save(image,directory+"/"+name+".ppm");
    };

    shot("initial");
    configure(g);
    shot("panel");
    g.openSettings();shot("settings");g.closeOverlays();
    g.openMessage("MIDI","A test of text on two lines\n0123456789 Aa Bb Qq 3/16");shot("message");g.closeOverlays();
    g.openAbout();shot("about");g.closeOverlays();
    g.openZoomMenu(716,456);shot("size");g.closeOverlays();
    g.mouseDown(100,160,2,0);g.mouseUp(100,160,2,0);shot("context");g.closeOverlays();
    g.openMatrix();shot("matrix");g.closeOverlays();
    g.openThemeEditor();shot("theme");g.closeOverlays();
    g.openAdditive(F::MWA_VCO1);shot("additive");g.closeOverlays();
    g.openAdditive(F::MWA_LFO2);shot("lfo");g.closeOverlays();
    g.setFactoryList({"Probe","Tyrannosaur","Organ","Aardvark","Fuzz! 123"},2);
    g.openSoundList();shot("bank");g.closeOverlays();
    doc->fileName="Example.psq";
    for(int t=0;t<seq::kTracks;t++) {
        doc->song.tracks[t].type=1;
        for(int i=0;i<seq::kSteps;i++) {
            auto& step=doc->song.patterns[0].tracks[t].steps[i];
            step.note=(i+t)%3==0;step.vel=(11*i+t)%128;step.transp=(i+t)%37-24;
        }
    }
    g.openSequencer(&host,doc.get());shot("seq");g.closeOverlays();
    g.setOptions(true,false); shot("led");
    g.setParamValue(0,1);g.setCommandLed(3,true); g.noteDisplay(60,true);g.setLeds(5,.87f);g.idle(20);
    shot("pressed");
    int i=0;
    for(auto& bg:g.backgroundNames()){g.setBackground(bg);shot("skin"+std::to_string(i++));}
    g.setBackground("default");
    for(int j=0;j<Theme::presetCount();j++){g.setTheme(Theme::preset(j),false);shot("preset"+std::to_string(j));}
}

static void click(Gui& g,int x,int y,int b=1)
{
    g.mouseDown(x,y,b,0);
    g.mouseUp(x,y,b,0);
}

static void transitions(int w,int h)
{
    Host host;
    auto doc=std::make_unique<SeqDoc>();
    doc->clearAll();
    Gui g(&host);
    configure(g);
    g.setZoom(std::min(w/789.,h/466.),0);
    auto paint=[&](int ms) {
        g.idle(ms);
        const Image& image=g.render(w,h,true);
        assert(image.w==w && image.h==h && image.px.size()==size_t(w)*h);
        return image.px;
    };
    auto openClose=[&](const char* name, auto open) {
        const auto initial=paint(500);
        open();
        const auto start=paint(0);
        const auto middle=paint(WindowMotion::openMs/2);
        const auto end=paint(WindowMotion::openMs/2);
        assert(initial!=end && start!=middle && middle!=end);
        assert(end==paint(50));
        assert(g.closeOverlays());
        const auto close=paint(0);
        const auto reverse=paint(WindowMotion::closeMs/2);
        const auto settled=paint(WindowMotion::closeMs/2);
        assert(close!=reverse && reverse!=settled && settled==paint(200));
        // A fresh drawing at the same scale must agree with the cached rows.
        g.render(789,466);
        assert(g.render(w,h).px==settled);
        printf("%dx%d %s open and close OK\n",w,h,name);
    };
    openClose("size menu",[&]{g.openZoomMenu(716,456);});
    openClose("context",[&]{click(g,100,160,2);});
    openClose("settings",[&]{g.openSettings();});
    openClose("about",[&]{g.openAbout();});
    openClose("message",[&]{g.openMessage("Test","UI");});
    openClose("list",[&]{g.openList("Program",{"One","Two"},0,kCmdLoadPick,true);});
    openClose("additive",[&]{g.openAdditive(F::MWA_VCO1);});
    openClose("theme",[&]{g.openThemeEditor();});
    openClose("matrix",[&]{g.openMatrix();});
    openClose("sequencer",[&]{g.openSequencer(&host,doc.get());});
    // An empty click must still remove an interrupted closing caption.
    const auto panel=paint(200);
    g.openSettings();
    paint(0); paint(120);
    assert(g.closeOverlays());
    paint(0);
    assert(paint(20)!=panel && !g.needsRepaint());
    g.mouseDown(0,0,1,0);
    assert(g.needsRepaint() && paint(0)==panel);
    g.mouseUp(0,0,1,0);
    // Pick while unfolding, then replace a closing menu with a dialog immediately.
    for (int i=0; i<12; ++i) {
        click(g,716,456);
        paint(i%4*16);
        click(g,683,416);
        assert(g.smartPixels()==(i%2==1) && host.commandId==kCmdSmartPixels);
        paint(0);
        g.openSettings();
        paint(10);
        click(g,394,411);
        paint(0);
        paint(250);
        assert(!g.closeOverlays());
    }
    g.openSequencer(&host,doc.get());
    paint(0);paint(120);
    const auto seq=paint(0);
    click(g,160,51,2);
    paint(0);paint(120);
    click(g,178,156); // first track's Note Velocity menu item
    auto animation=paint(0);
    auto edit=paint(120);
    assert(edit!=seq && animation!=edit);
    const auto before=doc->serialize();
    g.closeOverlays();paint(0);paint(180);
    assert(before==doc->serialize());
    // Moving a caption partly off either edge must clip the whole client.
    g.openAdditive(F::MWA_VCO1);
    paint(0);paint(120);
    g.mouseDown(45,32,1,0);
    for (int x : {-550,-22,790,1640,45}) {
        g.mouseMove(x,42,0);
        auto moved=paint(16);
        g.render(810,478);
        assert(g.render(w,h).px==moved);
    }
    g.mouseUp(45,42,1,0);
    g.closeOverlays();
}

int main(int argc,char** argv)
{
    if (argc==3 && !strcmp(argv[1],"--expected")) {snapshots(argv[2]);return 0;}
    if (argc==3 && !strcmp(argv[1],"--reference")) {nativeScreens(argv[2]);return 0;}
    for (auto size : {std::pair<int,int>{789,466},{986,582},{1184,699},{1381,816},{1578,932}})
        transitions(size.first,size.second);
    puts("All transition, clipping, replacement and rapid-input checks passed.");
}

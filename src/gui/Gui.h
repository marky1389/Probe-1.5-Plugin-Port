// PROBE GUI - the main panel, reproduced from the original CSyntheView (FUN_0042d700 and the LLDCtrl class)
#pragma once
#include "Graphics.h"
#include "WindowMotion.h"
#include "Controls.h"
#include "Theme.h"
#include "../engine/patch.h"
#include "../../plugin/Params.h"
#include <string>
#include <vector>
#include <functional>

namespace probe { struct SeqDoc; }
namespace probe { namespace gui {

constexpr const char* kVersionName = "PROBE 1.5 CLv10";

enum Command {
    kCmdNew = 0, kCmdLoad, kCmdSave, kCmdWave, kCmdSeq, kCmdSplit, kCmdParm, kCmdMidi, kCmdExit,
    kCmdPanic = 100, kCmdBrowse, kCmdCvIn,
    kCmdMorphLoad = 1000, kCmdMorphSave = 1001,   // additive window LOAD... / SAVE...
    kCmdFftIn = 1002,                              // additive window FFT IN (analyse a .wav file)
    kCmdBackground = 3000,                         // + background index (persist the choice)
    kCmdSettingsOk = 4000,
    kCmdUiOptions = 4001,                          // PARM display / drawing options changed (persist)
    kCmdEngineSettings = 4002,                     // PARM engine settings changed (persist as the user's defaults)
    kCmdResetSettings = 4003,                      // PARM "Reset to defaults"
    kCmdSmartPixels = 4004,                        // local display preference, never a host parameter
    kCmdLoadFactory = 5000,                        // + factory sound index (0 = Init)
    kCmdMorphPick = 6000,                          // + entry of the LOAD... list (factory sets, then "file")
    kCmdLoadPick = 7000,                           // + entry of the LOAD list (0 = file, then programs)
    kCmdZoom = 8000                                // + percent: requested window size
};

// what the GUI needs from the plugin
struct HostIface {
    virtual ~HostIface() {}
    virtual void editParam(int index, bool started) = 0;     // automation gesture
    virtual void setParam(int index, int value) = 0;
    virtual void sendMidi(uint8_t s, uint8_t d1, uint8_t d2) = 0;
    virtual void command(int cmd) = 0;
    virtual void setMwaBlock(int block, const int32_t* data) = 0;   // additive editor
    virtual void setSoundName(const std::string& name) = 0;
    // the value the sound engine really uses for a parameter (kParamUnknown when it cannot be read)
    static constexpr int kParamUnknown = -0x7fffffff;
    virtual double delayTempo() const { return 0.0; }
    virtual int engineParamValue(int /*index*/) const { return kParamUnknown; }
};

// where a parameter value given to the panel comes from
enum ValueSource {
    kFromHost = 0,     // the host reports a value (may be a late echo of the panel's own edits)
    kFromWrapper,      // the plugin's own value (project / program / state loaded): always shown
    kFromPanel         // the wrapper sent this value for the panel (sound loaded from PROBE's own lists)
};

class AdditiveEditor;
class SequencerWindow;
struct SeqHostIface;
class Dialog;
class FloatWindow;
class ThemeEditor;
class RoutingMatrix;
class PopupMenu;
struct MenuItem;

class Gui {
public:
    static constexpr int kWidth = 789, kHeight = 466;

    explicit Gui(HostIface* host);
    ~Gui();

    // background / colour scheme
    void setBackground(const std::string& name);
    const std::string& backgroundName() const { return bgName; }
    static std::vector<std::string> backgroundNames();

    // state from the host
    void setParamValue(int index, int value, ValueSource src = kFromWrapper);
    void finishGestures();                         // ends a wheel or drag gesture still open (editor closing)
    int paramValue(int index) const { return vals[index]; }
    void setPatch(const Patch& p);                 // non-parameter data (additive blocks, name)
    void setSoundName(const std::string& name);
    void setLeds(int leds, float peak);
    void noteDisplay(int note, bool on);
    void setFactoryList(const std::vector<std::string>& names, int current);
    void setStatus(const std::string& msg);       // transient message in the tab bar

    // input (window pixel coordinates of the 1x layout)
    void mouseDown(int x, int y, int button, int mods);
    void mouseMove(int x, int y, int mods);
    void mouseUp(int x, int y, int button, int mods);
    void wheel(int x, int y, float dy, int mods);
    void idle(int elapsedMs);                      // timers (auto-repeat, LED refresh)
    int cursorHint() const { return cursor; }      // 0 arrow, 1 hand, 2 vertical drag, 3 crosshair (drawing),
                                                   // 4 horizontal drag, 5 diagonal resize (size grip)
    bool dragActive() const;                       // a control, the keyboard or the additive window holds the mouse
    void cancelDrag();                             // the button was released where we could not see it

    // PARM options of the panel: LED displays (the original "Display types" setting) and drawing
    // the additive harmonics with the mouse
    void setOptions(bool ledDisplays, bool drawHarmonics);
    bool ledDisplays() const { return optLed; }
    bool drawHarmonics() const { return optDraw; }
    void setContextMenus(bool on) { optContext = on; }
    bool contextMenus() const { return optContext; }

    // theme (hue / saturation / brightness / contrast per part); persist = tell the host to save it
    void setTheme(const Theme& t, bool persist);
    uint32_t tc(int part, uint32_t c) const { return theme.apply(part, c); }
    void themeCtl(Ctl& c) const;              // recolour a control's bitmaps by part
    void requestRepaint() { dirty = true; }

    // plugin-era windows
    void openSequencer(SeqHostIface* h, SeqDoc* d);   // SEQ
    void toggleSequencer(SeqHostIface* h, SeqDoc* d);
    bool sequencerOpen() const;
    SequencerWindow* sequencer() const { return seqWin; }
    // PARM "Enable panning": a PAN row in each VCO panel, PAN LEDs in LINKS, pan columns in the matrix
    void setVcoPanUi(bool on);
    bool vcoPanUi() const { return optVcoPan; }
    // PARM "Enable matrix": the MATRIX button in the NOISE panel and the routing matrix
    void setMatrixEnabled(bool on);
    bool matrixEnabled() const { return optMatrix; }
    void openAbout();                              // the original's splash screen
    void openThemeEditor();
    void openMatrix();
    void toggleMatrix();                           // the MATRIX button
    bool matrixOpen() const;
    // a menu; a click on the owner rectangle (the control that opened it) only closes it again
    void openMenu(int x, int y, std::vector<MenuItem> items, std::function<void(int)> onPick,
                  int ownerX0 = 0, int ownerY0 = 0, int ownerX1 = 0, int ownerY1 = 0);

    // window size: the wrapper reports the zoom (window pixels per panel pixel) and the largest
    // zoom that fits the screen (0 = unknown). The readout and the size grip sit at the right end of the
    // tab bar; the wrapper performs the grip drag itself, because the window changes size under it.
    void setZoom(double zoom, double limit);
    double zoom() const { return zoomNow; }
    void setSmartPixels(bool on) { smart = on; dirty = true; }
    bool smartPixels() const { return smart; }
    bool zoomGripAt(int x, int y, bool evenUnderMenu = false) const;
    void openZoomMenu(int x, int y);
    void closeMenu();
    void setMorphNames(const std::vector<std::string>& names) { morphNames = names; }

    // parameter edits from the windows (automation gesture + value)
    static int linkParamIndex(int link, int which) { return 71 + link * 9 + which; }   // see Params.cpp
    static int linkPanParamIndex(int link) { return kParamLink1Pan + link; }
    void editBegin(int param);
    void editSet(int param, int value);
    void editEnd(int param);
    void editValue(int param, int value);
    void wheelValue(int param, int value);

    // drawing
    bool needsRepaint() const { return dirty; }
    const Image& render(int width = kWidth, int height = kHeight, bool animate = false);

    // dialogs opened by the plugin wrapper
    void openSettings();
    void openMessage(const std::string& title, const std::string& text);
    void openSoundList();
    void openList(const std::string& title, const std::vector<std::string>& names, int current,
                  int cmdBase, bool closeOnPick);
    void openAdditive(int block);
    bool closeOverlays();                          // closes the additive window and any dialog
    bool additiveOpen() const;
    std::string additiveTitle() const;
    bool additiveLoadPmf(const unsigned char* data, size_t size);
    bool additiveFftIn(const int16_t* samples, size_t frames, int sampleRate);
    std::vector<uint8_t> additiveSavePmf() const;

    // keys held on the synth (MIDI input), drawn as dots like the original
    void setExternalNotes(const uint32_t bits[4]);
    void clearKeyboard();
    // LED of a COMMAND button (0 NEW ... 8 EXIT), e.g. the flashing WAVE light while recording
    void setCommandLed(int idx, bool on);

    enum Mods { kModShift = 1, kModCtrl = 2, kModAlt = 4 };

    // published so the dialogs can use them
    Scheme scheme;
    Scheme ctlScheme;             // scheme colours as the "Controls" theme part shows them
    Theme theme;
    Background bg;
    HostIface* host;
    int vals[256];
    Patch patch;                  // mirror of the sound (non-param data authoritative)

private:
    struct Panel { int bmp, x, y, w, h; Image img; };
    struct Led { int x, y, w, h, kind; Image img; int state = 0; };

    void build();
    Panel makePanel(int bmp, int x, int y);
    Ctl& addCtl(const Panel* panel, int x, int y, int id, int type, int param, int minV, int maxV,
                const int* labels = nullptr, int count = 0);
    void buildKeyboard();
    int ctlValue(const Ctl& c) const;
    void ctlSet(Ctl& c, int v);
    int ledValue(const Ctl& c, int i) const;
    void ledClick(Ctl& c, int i);
    void syncCtl(Ctl& c) const;
    bool arpDivMode(const Ctl& c) const;           // TEMPO shown and set as a note value of the host tempo
    int stepValue(const Ctl& c, int dir) const;    // value one spin / wheel step away
    void paintKeyboard(Canvas& fb);
    void paintTabs(Canvas& fb);
    void paintMeter(Canvas& fb);
    void paintLed(Canvas& fb, const Led& l);
    void paintZoom(Canvas& fb);
    bool zoomReadoutAt(int x, int y) const;
    bool uncovered(int x, int y) const;            // no menu, dialog or floating window over this point
    int keyboardNoteAt(int x, int y, int& vel) const;
    void commandButton(int idx);
    void beginEdit(int param);
    void endEdit(int param);
    // Hold local values during an edit. Reconcile to the engine without writing on idle.
    void sendParam(int param, int v);
    void showValue(const Ctl& c);                  // slider value in the tab while it moves
    bool gestureOn(int param) const;               // a drag or wheel gesture of the panel holds this parameter
    void endWheel();
    void settleParams(int ms);
    static constexpr int kEchoGuardMs = 600;
    static constexpr int kWheelGestureMs = 350;
    int ownVal[256];
    int guardMs[256];
    int wheelParam = -1, wheelIdleMs = 0;

    std::string bgName = "default";
    bool optLed = false, optDraw = false, optContext = false, optVcoPan = false, optMatrix = false;
    bool themePending = false;
    int defVals[256];
    std::vector<std::string> morphNames;
    ThemeEditor* themeEd = nullptr;
    RoutingMatrix* matrix = nullptr;
    SequencerWindow* seqWin = nullptr;
    std::vector<FloatWindow*> stack;          // open floating windows, bottom to top
    FloatWindow* hoverWin = nullptr;          // window under the pointer (told when the pointer leaves)
    double zoomNow = 1.0;
    double zoomLimit = 0.0;
    bool smart = true;
    PopupMenu* menu = nullptr;
    void raise(FloatWindow* w);
    FloatWindow* windowAt(int x, int y) const;
    FloatWindow* capturingWindow() const;
    void syncWindows();
    void finishMenu();
    void openContextMenu(int x, int y);
    void applyThemeToPanel();
    void stripKeys();
    int lastX = 0, lastY = 0;
    bool built = false;
    std::vector<Panel> panels;
    std::vector<Ctl> ctls;
    Image stripL, stripR;
    Led lfo1Led, lfo2Led, arpLed, cpuLed;
    Image meterBmp; int meterX = 0, meterY = 0, meterLevel = 0;
    float peakHold = 0.0f;
    Image kbd; int kbdX = 112, kbdY = 400, kbdOffset = 14; bool kbdNotes[128] = {}; bool extNotes[128] = {};
    int kbdNote = -1, kbdDownX = 0, kbdDownY = 0, kbdMod = 0, kbdBend = 0x2000, kbdOffsetAtDown = 14;
    Image tabBmp, tabLed;
    std::string soundName = "Untitled", status;
    int statusMs = 0;
    std::vector<std::string> factoryNames; int factoryCurrent = -1;

    VectorRenderer renderer;
    WindowMotion motion;
    unsigned dialogGeneration = 0, menuGeneration = 0;
    bool dirty = true;
    int captured = -1;          // index of the control holding the mouse
    int cursor = 0;
    int leds = 0;
    AdditiveEditor* additive = nullptr;
    Dialog* dialog = nullptr;
    std::vector<Dialog*> retired;            // closed dialogs, deleted outside their own event handlers
    void retireDialog();
    friend class AdditiveEditor;
    friend class SequencerWindow;
    friend class Dialog;
};

}} // namespace probe::gui

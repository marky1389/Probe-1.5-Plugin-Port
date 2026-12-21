// PROBE GUI - the sequencer window of PROBE 1.5 (LLDSequence, FUN_00420080 .. FUN_00424fb0) and its
// parameter edit window (LLDParcan, FUN_0041e400 .. FUN_0041f680), drawn inside the plugin window
#pragma once
#include "Dialogs.h"
#include "../../plugin/SeqDoc.h"
#include "../engine/synth.h"

#include <string>
#include <vector>

namespace probe { namespace gui {

// what the sequencer window needs from the plugin editor
struct SeqHostIface {
    virtual ~SeqHostIface() {}
    virtual void seqEdited() = 0;                       // the document changed: send it to the DSP
    virtual void seqCommand(int cmd, int arg) = 0;      // kSeqCmd* below
    virtual SeqStatus seqStatus() const = 0;
    virtual void seqAction(int action, int track) = 0;  // kSeqAct* below (lists, file dialogs)
};
enum SeqCmd { kSeqCmdPlay = 0, kSeqCmdPattern, kSeqCmdSongStep };          // same values as the plugin's
enum SeqAct { kSeqActLoad = 1, kSeqActSave, kSeqActAssignSample, kSeqActAssignSound };

class SequencerWindow : public FloatWindow {
public:
    SequencerWindow(Gui* g, SeqHostIface* host, SeqDoc* doc);
    void open();
    void close() override;
    bool isOpen() const override { return open_; }
    Bounds bounds() const override { return {wx,wy,wx+clientW()+2*kFrame,wy+kClientH+kCaption+2*kFrame}; }
    bool contains(int x, int y) const override;
    bool capturing() const override { return drag != kDragNone || dragging || captured >= 0; }
    void mouseDown(int x, int y, int button, int mods) override;
    void mouseMove(int x, int y, int mods) override;
    void mouseUp(int x, int y, int button, int mods) override;
    void wheel(int x, int y, float dy, int mods) override;
    void idle(int ms) override;
    void paint(Canvas& out) override;
    int cursorAt(int x, int y) const override;
    void mouseLeave() override { hoverName = -1; }
    void rebuild() override;        // background / theme / LED displays changed
    void sync() override {}

    void docReplaced();             // the document was replaced (project load, song load)
    void setStatus(const SeqStatus& s);
    int selectedTrack() const { return selTrack; }

    static constexpr int kClientW = 684, kClientH = 414, kCaption = 18, kFrame = 3, kHiddenW = 100;

private:
    enum Drag { kDragNone = 0, kDragType, kDragLev, kDragPan, kDragNote, kDragCtl, kDragEditBars, kDragEditCtrl,
                kDragEditRoot };
    // geometry (client coordinates of the original)
    static int rowY(int t) { return 12 + 20 * t; }
    static int cellX(int s) { return 101 + 21 * s; }
    static int cellY(int t) { return 11 + 20 * t; }
    int trackAt(int cx, int cy) const;                  // track header row, -1 none
    bool cellAt(int cx, int cy, int& t, int& s) const;  // note cell
    int lightAt(int cx, int cy) const;                  // step light (pattern length), -1 none
    int clientW() const { return hidden ? kHiddenW : kClientW; }
    int pattern() const;                                // pattern shown
    bool hostTempo() const { return doc->song.sync != 0 && status.hostTempo > 0; }   // TEMPO shows the host's
    seq::TrackPattern& tp(int t) { return doc->song.patterns[pattern()].tracks[t]; }

    void buildControls();
    void syncControls();
    void ctlCommand(Ctl& c);
    void edited();                                      // document changed
    void trackMenu(int t, int x, int y);
    void clearMenu(int x, int y);
    void setType(int t, int type);
    void toggleMute(int t);
    void toggleSolo(int t);
    void openEdit(int t, int mode);
    void editBarAt(int ex, int ey, bool erase);
    void selectPattern(int p, bool ctrl);
    std::string trackLabel(int t) const;

    void paintTracks(Canvas& o);
    void paintGrid(Canvas& o);
    void paintLights(Canvas& o);
    void paintEdit(Canvas& o);

    SeqHostIface* host;
    SeqDoc* doc;
    bool open_ = false, hidden = false;
    int wx = 49, wy = 12;
    bool dragging = false; int dragDX = 0, dragDY = 0;
    SeqStatus status;

    // bitmaps
    Image bg;               // 175 composited on the background (y + 480), "MIDI" relabelled "HOST"
    Image cells, labels, icons, iconsSel, msIcons, leds;   // 176, 178, 177, 240, 209, 201
    Image editBg;           // 206 composited
    std::vector<Ctl> ctls;  // right panel, bottom row, edit window buttons
    int captured = -1;      // index into ctls

    // interaction
    int selTrack = 0;
    int hoverName = -1;
    Drag drag = kDragNone;
    int dragT = -1, dragS = -1, dragY0 = 0, dragV0 = 0;
    bool dragMoved = false, noteCreated = false;
    int lastMods = 0;

    // edit window
    bool editOpen = false;
    int editMode = 0;       // 0 controller and transpose, 1 velocity, 2 duration
    int editTrack = 0;
    int ex = 24, ey = 200;  // position in the client
    bool editErase = false;

    // clipboards
    bool hasPatClip = false, hasTrackClip = false, hasAllClip = false;
    seq::Pattern patClip;
    seq::TrackPattern trackClip;
    seq::TrackPattern allClip[seq::kPatterns];
};

}} // namespace probe::gui

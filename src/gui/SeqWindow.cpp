// PROBE GUI - sequencer window (see SeqWindow.h)
//
// Layout, bitmaps and mouse handling follow the original LLDSequence window: 17 track rows (type icon,
// file name, LEV, PAN, mute/solo), the 24-step grid of the current pattern, the row of step lights
// (pattern length and play position), the menu buttons, TEMPO, INT / HOST, SONG PLAY and LOOP, the
// STEP / PATTERN / LOOP displays of the song list, the WAVE and SYNTH levels, and HIDE, PLAY and P1..P16.
#include "SeqWindow.h"
#include "Gui.h"
#include "ToolWindows.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace probe { namespace gui {

namespace {
enum : int {
    kIdClear = 1, kIdLoad, kIdSave, kIdCopy, kIdPaste, kIdClose, kIdTempo, kIdSync, kIdSongPlay, kIdLoopBtn,
    kIdStep, kIdPatternLcd, kIdLoopLcd, kIdPlay, kIdHide, kIdWave, kIdSynth, kIdEditExit, kIdEditClear,
    kIdP0 = 100
};
constexpr uint32_t kKey = 0x008080;
constexpr int kEditW = 588, kEditH = 96;
constexpr int kBarX0 = 78, kBarY0 = 11, kBarY1 = 75, kBarDX = 21;

// the 6-row capitals of the bitmap's own "INT" / "SYNTH" labels, for relabelling "MIDI" as "HOST"
void drawHost(Image& im, int x, int y)
{
    static const char* const H[6] = {"#..#", "#..#", "####", "#..#", "#..#", "#..#"};
    static const char* const O[6] = {".##.", "#..#", "#..#", "#..#", "#..#", ".##."};
    static const char* const S[6] = {".##.", "#..#", ".#..", "..#.", "#..#", ".##."};
    static const char* const T[6] = {"#####", "..#..", "..#..", "..#..", "..#..", "..#.."};
    const char* const* glyphs[4] = {H, O, S, T};
    for (int g = 0; g < 4; g++) {
        const char* const* rows = glyphs[g];
        const int w = (int)std::strlen(rows[0]);
        for (int r = 0; r < 6; r++)
            for (int c = 0; c < w; c++)
                if (rows[r][c] == '#') im.set(x + c, y + r, 0x000000);
        x += w + 1;
    }
}

std::string stem(const std::string& path)
{
    const size_t s = path.find_last_of("/\\");
    std::string b = s == std::string::npos ? path : path.substr(s + 1);
    const size_t d = b.find_last_of('.');
    if (d != std::string::npos && d > 0) b = b.substr(0, d);
    return b;
}

void frame3(Canvas& o, int x0, int y0, int x1, int y1, uint32_t tl, uint32_t br)
{
    gdiLine(o, x0, y1 - 1, x0, y0, tl);
    gdiLine(o, x0, y0, x1, y0, tl);
    gdiLine(o, x1 - 1, y0 + 1, x1 - 1, y1, br);
    gdiLine(o, x0, y1 - 1, x1 - 1, y1 - 1, br);
}
} // namespace

SequencerWindow::SequencerWindow(Gui* g, SeqHostIface* h, SeqDoc* d) : FloatWindow(g), host(h), doc(d)
{
    buildControls();
}

void SequencerWindow::open()
{
    if (!open_) {
        // like the original: next to the panel's top left corner, the whole window on screen
        wx = std::max(0, (Gui::kWidth - (kClientW + 2 * kFrame)) / 2);
        wy = std::max(0, std::min(12, Gui::kHeight - (kClientH + kCaption + 2 * kFrame)));
    }
    open_ = true;
    if (host) status = host->seqStatus();
    syncControls();
}

void SequencerWindow::close()
{
    open_ = false;
    drag = kDragNone;
    dragging = false;
    captured = -1;
}

bool SequencerWindow::contains(int x, int y) const
{
    if (!open_) return false;
    return x >= wx && y >= wy && x < wx + clientW() + 2 * kFrame && y < wy + kClientH + kCaption + 2 * kFrame;
}

void SequencerWindow::rebuild()
{
    buildControls();
}

void SequencerWindow::docReplaced()
{
    editOpen = false;
    captured = -1;
    drag = kDragNone;
    selTrack = std::max(0, std::min(seq::kTracks - 1, selTrack));
    syncControls();
}

void SequencerWindow::setStatus(const SeqStatus& s)
{
    const bool changed = s.mode != status.mode || s.running != status.running || s.pattern != status.pattern ||
                         s.queued != status.queued || s.step != status.step || s.songStep != status.songStep ||
                         s.hostTempo != status.hostTempo;
    const int previous = pattern();
    status = s;
    if (previous != pattern() && (drag == kDragNote || drag == kDragEditBars ||
        drag == kDragEditCtrl || drag == kDragEditRoot)) drag = kDragNone;
    if (changed && open_) { syncControls(); gui->requestRepaint(); }
}

int SequencerWindow::pattern() const
{
    const int p = (status.running && status.mode != 0) ? status.pattern : doc->pattern;
    return std::max(0, std::min(seq::kPatterns - 1, p));
}

// ---------------------------------------------------------------------------------------------
// construction (FUN_00420080 / FUN_00421660)

void SequencerWindow::buildControls()
{
    const Scheme& s = gui->scheme;
    uint32_t key = kKey | 0x01000000;
    // background: bitmap 175 on the panel background (y + 480); the clock switch reads INT / HOST
    Image b = mappedBitmap(175, s.map, s.mapCount);
    for (int y = 179; y <= 184; y++)
        for (int x = 659; x <= 679; x++) if (b.get(x, y) == 0x000000) b.set(x, y, kKey);
    drawHost(b, 659, 179);
    compositeOnBackground(b, gui->bg, 0, 0x1e0, 1, 1, key);
    bg = std::move(b);
    cells = mappedBitmap(176, s.map, s.mapCount);
    labels = mappedBitmap(178, s.map, s.mapCount);
    icons = mappedBitmap(177, s.map, s.mapCount);
    iconsSel = mappedBitmap(240, s.map, s.mapCount);
    msIcons = mappedBitmap(209, s.map, s.mapCount);
    leds = mappedBitmap(201, s.map, s.mapCount);
    {
        Image e = mappedBitmap(206, s.map, s.mapCount);
        uint32_t k2 = kKey | 0x01000000;
        compositeOnBackground(e, gui->bg, 0, 0x1e0, 1, 1, k2);
        editBg = std::move(e);
    }
    ctls.clear();
    ctls.reserve(48);
    auto add = [&](int x, int y, int id, int type, int minV, int maxV, int style) -> Ctl& {
        Ctl c;
        c.type = type; c.id = id; c.x = x; c.y = y; c.minV = minV; c.maxV = maxV; c.style = style;
        buildCtl(c, s, gui->bg, x, y + 0x1e0);
        ctls.push_back(std::move(c));
        return ctls.back();
    };
    // menu buttons (bitmap 172 labels): CLEAR, LOAD..., SAVE..., COPY, PASTE, CLOSE
    add(0x26c, 0x04, kIdClear, kCtlMenuButton, 0, 0, 5);
    add(0x26c, 0x19, kIdLoad, kCtlMenuButton, 0, 0, 0);
    add(0x26c, 0x2e, kIdSave, kCtlMenuButton, 0, 0, 1);
    add(0x26c, 0x43, kIdCopy, kCtlMenuButton, 0, 0, 2);
    add(0x26c, 0x58, kIdPaste, kCtlMenuButton, 0, 0, 3);
    add(0x26c, 0x6d, kIdClose, kCtlMenuButton, 0, 0, 4);
    add(0x26c, 0x95, kIdTempo, kCtlLcd, 20, 360, 0);
    add(0x279, 0xaf, kIdSync, kCtlSwitch, 0, 1, 0);
    add(0x26c, 0xd1, kIdSongPlay, kCtlLedButton, 0, 0, 9);
    add(0x288, 0xd1, kIdLoopBtn, kCtlLedButton, 0, 0, 35);
    add(0x26c, 0xf4, kIdStep, kCtlLcd, 1, 100, 0);
    add(0x26c, 0x114, kIdPatternLcd, kCtlLcd, 0, 16, 0);
    add(0x26c, 0x134, kIdLoopLcd, kCtlLcd, 1, 100, 0);
    add(0x35, 0x17c, kIdPlay, kCtlLedButton, 0, 0, 9);
    for (int i = 0; i < seq::kPatterns; i++) add(94 + 32 * i, 0x17c, kIdP0 + i, kCtlLedButton, 0, 0, 19 + i);
    add(9, 0x17c, kIdHide, kCtlLedButton, 0, 0, 36);
    add(0x26b, 0x15a, kIdWave, kCtlSmallSlider, 0, 127, 0);
    add(0x28b, 0x15a, kIdSynth, kCtlSmallSlider, 0, 127, 0);
    // the edit window's EXIT and CLEAR (positions relative to the edit window)
    add(10, 0x3a, kIdEditExit, kCtlLedButton, 0, 0, 18);
    add(0x2a, 0x3a, kIdEditClear, kCtlLedButton, 0, 0, 37);
    // theme
    const Theme& th = gui->theme;
    if (!th.identity()) {
        th.applyImage(bg, kTpPanels);
        th.applyImage(editBg, kTpPanels);
        th.applyImage(cells, kTpControls);
        th.applyImage(labels, kTpControls);
        th.applyImage(icons, kTpControls);
        th.applyImage(iconsSel, kTpControls);
        th.applyImage(msIcons, kTpControls);
        th.applyImage(leds, kTpLeds);
        for (Ctl& c : ctls) gui->themeCtl(c);
    }
    captured = -1;
    syncControls();
}

void SequencerWindow::syncControls()
{
    const seq::Song& sg = doc->song;
    const bool songRunning = status.mode == 2 && status.running;
    const int step = std::max(1, std::min(seq::kSongSteps, songRunning ? status.songStep : doc->songStep));
    for (Ctl& c : ctls) {
        if (captured >= 0 && &c == &ctls[captured] && (c.type == kCtlLcd || c.type == kCtlSmallSlider)) continue;
        switch (c.id) {
        case kIdTempo: c.value = hostTempo() ? status.hostTempo : sg.tempo; break;   // HOST mode: the host's
        case kIdSync: c.value = sg.sync ? 1 : 0; break;
        case kIdSongPlay: c.value = status.mode == 2 ? 1 : 0; break;
        case kIdLoopBtn: c.value = sg.loop ? 1 : 0; break;
        case kIdStep: c.value = step; break;
        case kIdPatternLcd: c.value = sg.song[step - 1].pattern; break;
        case kIdLoopLcd: c.value = sg.song[step - 1].reps; break;
        case kIdPlay: c.value = status.mode == 1 ? 1 : 0; break;
        case kIdHide: c.value = hidden ? 1 : 0; break;
        case kIdWave: c.value = sg.wave; break;
        case kIdSynth: c.value = sg.synth; break;
        case kIdEditExit: case kIdEditClear: c.value = 0; break;
        default:
            if (c.id >= kIdP0 && c.id < kIdP0 + seq::kPatterns) {
                const int p = c.id - kIdP0;
                c.value = (p == pattern() || (status.queued == p && status.mode == 1)) ? 1 : 0;
            }
            break;
        }
    }
}

void SequencerWindow::edited()
{
    syncControls();
    if (host) host->seqEdited();
    gui->requestRepaint();
}

// ---------------------------------------------------------------------------------------------
// actions

void SequencerWindow::ctlCommand(Ctl& c)
{
    seq::Song& sg = doc->song;
    const bool songRunning = status.mode == 2 && status.running;
    const int step = std::max(1, std::min(seq::kSongSteps, songRunning ? status.songStep : doc->songStep));
    switch (c.id) {
    case kIdLoad: if (host) host->seqAction(kSeqActLoad, -1); break;
    case kIdSave: if (host) host->seqAction(kSeqActSave, -1); break;
    case kIdCopy:                                  // the events of the current pattern
        patClip = sg.patterns[pattern()];
        hasPatClip = true;
        break;
    case kIdPaste:
        if (!hasPatClip) break;
        sg.patterns[pattern()] = patClip;
        edited();
        break;
    case kIdClose: close(); break;
    case kIdTempo: sg.tempo = std::max(20, std::min(360, c.value)); edited(); break;
    case kIdSync: sg.sync = c.value ? 1 : 0; edited(); break;
    case kIdSongPlay:
        if (host) host->seqCommand(kSeqCmdPlay, status.mode == 2 ? 0 : 2);
        status.mode = status.mode == 2 ? 0 : 2;
        break;
    case kIdLoopBtn: sg.loop = sg.loop ? 0 : 1; edited(); break;
    case kIdStep:
        doc->songStep = std::max(1, std::min(seq::kSongSteps, c.value));
        if (host) host->seqCommand(kSeqCmdSongStep, doc->songStep);
        edited();
        break;
    case kIdPatternLcd: sg.song[step - 1].pattern = (int16_t)std::max(0, std::min(16, c.value)); edited(); break;
    case kIdLoopLcd: sg.song[step - 1].reps = (int16_t)std::max(1, std::min(100, c.value)); edited(); break;
    case kIdPlay:
        if (host) host->seqCommand(kSeqCmdPlay, status.mode == 1 ? 0 : 1);
        status.mode = status.mode == 1 ? 0 : 1;
        break;
    case kIdHide: hidden = !hidden; break;
    case kIdWave: sg.wave = std::max(0, std::min(127, c.value)); edited(); break;
    case kIdSynth: sg.synth = std::max(0, std::min(127, c.value)); edited(); break;
    case kIdEditExit: editOpen = false; break;
    case kIdEditClear: {                           // reset the curve of the edited parameter
        seq::TrackPattern& p = tp(editTrack);
        for (seq::Step& st : p.steps) {
            if (editMode == 0) st.cval = 0;
            else if (editMode == 1) st.vel = 100;
            else st.dur = 0;
        }
        edited();
        break;
    }
    default:
        if (c.id >= kIdP0 && c.id < kIdP0 + seq::kPatterns) selectPattern(c.id - kIdP0, (lastMods & Gui::kModCtrl) != 0);
        break;
    }
    syncControls();
    gui->requestRepaint();
}

void SequencerWindow::selectPattern(int p, bool ctrl)
{
    seq::Song& sg = doc->song;
    if (ctrl) {
        // FUN_004222a0: Ctrl + P button writes the song list (the same pattern again = one more repetition)
        int s = std::max(1, std::min(seq::kSongSteps, doc->songStep));
        seq::SongStep& cur = sg.song[s - 1];
        if (cur.pattern == p + 1) {
            cur.reps = (int16_t)std::min(100, cur.reps + 1);
        } else {
            if (cur.pattern != 0) s++;
            if (s > seq::kSongSteps || sg.song[s - 1].pattern != 0) {
                gui->openMessage("SONG", "This step is occupied or the song is full.\nSelect an empty STEP to add a pattern.");
                return;
            }
            sg.song[s - 1].pattern = (int16_t)(p + 1);
            sg.song[s - 1].reps = 1;
        }
        doc->songStep = s;
        if (host) host->seqCommand(kSeqCmdSongStep, s);
        edited();
        return;
    }
    if (status.mode == 2 && status.running) return;        // disabled while a song plays
    doc->pattern = p;
    if (host) host->seqCommand(kSeqCmdPattern, p);
    if (!(status.mode == 1 && status.running)) status.pattern = p;
    else status.queued = (p == status.pattern) ? -1 : p;
    edited();
}

void SequencerWindow::setType(int t, int type)
{
    type = std::max(0, std::min(seq::kTabs + 1, type));
    seq::Track& tr = doc->song.tracks[t];
    if (tr.type == type) return;
    if (tr.type == 1) doc->sampleNames[t] = doc->names[t];
    tr.type = (int16_t)type;
    if (type == 1) {
        doc->names[t] = doc->sampleNames[t];
        if (!doc->samples[t] && doc->samplePaths[t].empty())
            doc->samples[t] = builtinSampleFor(doc->sampleNames[t]);
    } else if (type >= 2) {
        const int tab = type - 1;
        if (tab == 1) doc->names[t] = gui->patch.name + ".psf";
        else if (doc->tabLoaded[tab]) doc->names[t] = doc->tabs[tab].name + ".psf";
        else doc->names[t].clear();
    }
    edited();
}

void SequencerWindow::toggleMute(int t)
{
    seq::Track& tr = doc->song.tracks[t];
    tr.flags ^= seq::kMute;
    edited();
}

void SequencerWindow::toggleSolo(int t)
{
    seq::Song& sg = doc->song;
    const bool was = (sg.tracks[t].flags & seq::kSolo) != 0;
    for (int k = 0; k < seq::kTracks; k++) {
        seq::Track& tr = sg.tracks[k];
        tr.flags &= ~(seq::kSolo | seq::kSoloMuted);
        if (!was) {
            if (k == t) tr.flags |= seq::kSolo;
            else tr.flags |= seq::kSoloMuted;
        }
    }
    edited();
}

void SequencerWindow::openEdit(int t, int mode)
{
    // FUN_0041e400: the window opens under the track (above it for the lower tracks)
    editOpen = true;
    editTrack = t;
    editMode = mode;
    ex = 0x18;
    ey = t < 11 ? t * 20 + 0x2b : t * 20 - kEditH - 10;
    ey = std::max(0, std::min(kClientH - kEditH, ey));
    selTrack = t;
    gui->requestRepaint();
}

void SequencerWindow::editBarAt(int lx, int ly, bool erase)
{
    // FUN_0041e6b0: a column per step; only its left 12 pixels take the mouse
    if (lx < kBarX0) return;
    const int col = (lx - kBarX0) / kBarDX;
    if (col < 0 || col >= seq::kSteps || lx - kBarX0 - col * kBarDX > 11) return;
    seq::TrackPattern& p = tp(editTrack);
    seq::Step& st = p.steps[col];
    const int len = doc->song.patterns[pattern()].length;
    bool changed = false;
    auto put = [&](auto& field, int v) { if ((int)field != v) { field = (std::remove_reference_t<decltype(field)>)v; changed = true; } };
    switch (editMode) {
    case 0:
        if (!erase && col < len) put(st.cval, std::max(0, std::min(128, ((kBarY1 - ly) * 128) / 64)));
        else put(st.cval, 0);
        break;
    case 1:
        if (st.note) put(st.vel, std::max(0, std::min(127, ((kBarY1 - ly) * 127) / 64)));
        break;
    default:
        if (erase) put(st.dur, 0);
        else if (st.note) put(st.dur, std::max(0, std::min(seq::kDurations - 1, ((kBarY1 - ly) * 39) / 64)));
        break;
    }
    if (changed) edited();
}

std::string SequencerWindow::trackLabel(int t) const
{
    return stem(doc->names[t]);
}

void SequencerWindow::trackMenu(int t, int x, int y)
{
    selTrack = t;
    const seq::Track& tr = doc->song.tracks[t];
    const bool synth = tr.type >= 2;
    std::vector<MenuItem> items;
    char head[96];
    std::snprintf(head, sizeof head, "Track %d%s%s", t + 1, trackLabel(t).empty() ? "" : ": ", trackLabel(t).c_str());
    items.push_back(MenuItem::head(head));
    auto item = [&](const char* text, int id, bool enabled = true, bool checked = false) {
        MenuItem m; m.text = text; m.id = id; m.enabled = enabled; m.checked = checked; items.push_back(m);
    };
    item("Assign Sample...", 1);
    item("Assign Sound...", 2);
    items.push_back(MenuItem::sep());
    item("Mute", 3, true, (tr.flags & seq::kMute) != 0);
    item("Solo", 4, true, (tr.flags & seq::kSolo) != 0);
    items.push_back(MenuItem::sep());
    item("Note Velocity...", 5);
    item("Note Duration...", 6, synth);
    item("Controller and transpose...", 7, synth);
    item("Fill", 8);
    items.push_back(MenuItem::sep());
    item("Cut notes from this track", 9);
    item("Copy notes from this track", 10);
    item("Paste notes to this track", 11, hasTrackClip);
    items.push_back(MenuItem::sep());
    item("Cut this track from all patterns", 12);
    item("Copy this track from all patterns", 13);
    item("Paste to this track", 14, hasAllClip);
    gui->openMenu(x, y, std::move(items), [this, t](int id) {
        seq::Song& sg = doc->song;
        const int pat = pattern();
        auto clearSteps = [](seq::TrackPattern& p) { for (seq::Step& st : p.steps) st = seq::Step(); };
        switch (id) {
        case 1: if (host) host->seqAction(kSeqActAssignSample, t); break;
        case 2: if (host) host->seqAction(kSeqActAssignSound, t); break;
        case 3: toggleMute(t); break;
        case 4: toggleSolo(t); break;
        case 5: openEdit(t, 1); break;
        case 6: openEdit(t, 2); break;
        case 7: openEdit(t, 0); break;
        case 8: {                                  // notes on every step of the pattern (velocity 100)
            seq::TrackPattern& p = sg.patterns[pat].tracks[t];
            for (int s = 0; s < sg.patterns[pat].length; s++)
                if (!p.steps[s].note) { p.steps[s].note = 1; p.steps[s].vel = 100; p.steps[s].transp = 0; }
            edited();
            break;
        }
        case 9: case 10:
            trackClip = sg.patterns[pat].tracks[t];
            hasTrackClip = true;
            if (id == 9) { clearSteps(sg.patterns[pat].tracks[t]); edited(); }
            break;
        case 11:
            if (hasTrackClip) { sg.patterns[pat].tracks[t] = trackClip; edited(); }
            break;
        case 12: case 13:
            for (int p = 0; p < seq::kPatterns; p++) allClip[p] = sg.patterns[p].tracks[t];
            hasAllClip = true;
            if (id == 12) { for (int p = 0; p < seq::kPatterns; p++) clearSteps(sg.patterns[p].tracks[t]); edited(); }
            break;
        case 14:
            if (hasAllClip) { for (int p = 0; p < seq::kPatterns; p++) sg.patterns[p].tracks[t] = allClip[p]; edited(); }
            break;
        default: break;
        }
    });
}

void SequencerWindow::clearMenu(int x, int y)
{
    std::vector<MenuItem> items;
    items.push_back(MenuItem::head("CLEAR"));
    MenuItem a; a.text = "Clear the current pattern"; a.id = 1; items.push_back(a);
    MenuItem b; b.text = "Clear all patterns (the instruments stay)"; b.id = 2; items.push_back(b);
    MenuItem c; c.text = "Clear all patterns, instruments and the song"; c.id = 3; items.push_back(c);
    gui->openMenu(x, y, std::move(items), [this](int id) {
        if (id == 1) doc->song.clearPattern(pattern());
        else if (id == 2) doc->song.clearPatterns();
        else if (id == 3) {
            if (host) host->seqCommand(kSeqCmdPlay, 0);
            status.mode = 0;
            doc->clearAll();
            editOpen = false;
        }
        edited();
    });
}

// ---------------------------------------------------------------------------------------------
// hit tests

int SequencerWindow::trackAt(int cx, int cy) const
{
    if (cx < 10 || cx >= 95) return -1;
    for (int t = 0; t < seq::kTracks; t++)
        if (cy >= rowY(t) && cy < rowY(t) + 13) return t;
    return -1;
}

bool SequencerWindow::cellAt(int cx, int cy, int& t, int& s) const
{
    if (cx < cellX(0) || cy < cellY(0)) return false;
    s = (cx - cellX(0)) / 21;
    t = (cy - cellY(0)) / 20;
    if (s < 0 || s >= seq::kSteps || t < 0 || t >= seq::kTracks) return false;
    return cx - cellX(s) < 19 && cy - cellY(t) < 17;
}

int SequencerWindow::lightAt(int cx, int cy) const
{
    if (cy < 346 || cy >= 361 || cx < 101) return -1;
    const int s = (cx - 101) / 21;
    return s >= 0 && s < seq::kSteps ? s : -1;
}

// ---------------------------------------------------------------------------------------------
// mouse

void SequencerWindow::mouseDown(int x, int y, int button, int mods)
{
    if (!open_) return;
    lastMods = mods;
    const int W = clientW() + 2 * kFrame;
    if (y < wy + kFrame + kCaption) {
        if (button != 1) return;
        if (x >= wx + W - 19 && x < wx + W - 5 && y >= wy + 5 && y < wy + 17) { close(); return; }
        dragging = true; dragDX = x - wx; dragDY = y - wy;
        return;
    }
    const int cx = x - (wx + kFrame), cy = y - (wy + kFrame + kCaption);
    if (cx < 0 || cy < 0 || cx >= clientW() || cy >= kClientH) return;

    // the parameter edit window (a child window of the original, over the grid)
    if (editOpen && cx >= ex && cy >= ey && cx < ex + kEditW && cy < ey + kEditH) {
        const int lx = cx - ex, ly = cy - ey;
        for (size_t i = 0; i < ctls.size(); i++) {
            Ctl& c = ctls[i];
            if (c.id != kIdEditExit && c.id != kIdEditClear) continue;
            if (c.hit(lx, ly) && button == 1) { captured = (int)i; return; }
        }
        seq::TrackPattern& p = tp(editTrack);
        if (editMode == 0 && lx >= 8 && ly >= 12 && lx < 0x45 && ly < 0x19 && button == 1) {
            drag = kDragEditCtrl; dragY0 = y; dragV0 = p.ctrl;
            return;
        }
        if (editMode == 0 && lx >= 0x13 && ly >= 0x23 && lx < 0x3a && ly < 0x30 && button == 1) {
            drag = kDragEditRoot; dragY0 = y; dragV0 = p.root;
            return;
        }
        if (lx >= kBarX0 && ly >= kBarY0 && lx < 0x23d && ly < kBarY1) {
            drag = kDragEditBars;
            editErase = button == 2;
            editBarAt(lx, ly, editErase);
        }
        return;
    }

    // controls of the right panel and the bottom row
    for (size_t i = 0; i < ctls.size(); i++) {
        Ctl& c = ctls[i];
        if (c.id == kIdEditExit || c.id == kIdEditClear) continue;
        if (!c.hit(cx, cy)) continue;
        if (button == 2) return;
        if (c.id == kIdTempo && hostTempo()) {         // the sequence plays at the host's tempo
            gui->setStatus("TEMPO follows the host");
            return;
        }
        const int px = cx - c.x, py = cy - c.y;
        switch (c.type) {
        case kCtlLcd:
            if (px < 0x2a) c.spin = 0;
            else c.spin = py < 7 ? 1 : (py > 10 ? -1 : 0);
            if (c.spin != 0) {
                c.value = std::max(c.minV, std::min(c.maxV, c.value + c.spin));
                ctlCommand(c);
                c.repeatMs = 400; c.repeatLeft = 400;
            } else {
                c.dragY = y; c.dragVal = c.value;
            }
            captured = (int)i;
            break;
        case kCtlSmallSlider:
            c.dragY = y; c.dragVal = c.value;
            captured = (int)i;
            break;
        case kCtlLedButton:                        // LED buttons act when pressed, like the panel's
            captured = (int)i;
            ctlCommand(c);
            break;
        case kCtlMenuButton:
        case kCtlSwitch:
            captured = (int)i;
            break;
        default: break;
        }
        gui->requestRepaint();
        return;
    }

    // track headers
    const int t = trackAt(cx, cy);
    if (t >= 0) {
        if (button == 2) { trackMenu(t, x, y); return; }
        if (button != 1) return;
        selTrack = t;
        if (cx < 23) {                             // type icon: drag up / down
            drag = kDragType; dragY0 = y; dragV0 = doc->song.tracks[t].type;
        } else if (cx < 51) {                      // file name: assign
            const int type = doc->song.tracks[t].type;
            if (type == 1) { if (host) host->seqAction(kSeqActAssignSample, t); }
            else if (type >= 2) { if (host) host->seqAction(kSeqActAssignSound, t); }
            else trackMenu(t, x, y);
        } else if (cx < 66) {
            drag = kDragLev; dragY0 = y; dragV0 = doc->song.tracks[t].vol;
        } else if (cx < 82) {
            drag = kDragPan; dragY0 = y; dragV0 = doc->song.tracks[t].pan;
        } else {
            toggleMute(t);
        }
        gui->requestRepaint();
        return;
    }

    // the grid
    int gt, gs;
    if (cellAt(cx, cy, gt, gs)) {
        if (button == 2) { trackMenu(gt, x, y); return; }
        if (button != 1) return;
        selTrack = gt;
        seq::Step& st = tp(gt).steps[gs];
        noteCreated = st.note == 0;
        if (noteCreated) { st.note = 1; st.transp = 0; edited(); }
        drag = kDragNote; dragT = gt; dragS = gs; dragY0 = y; dragMoved = false;
        dragV0 = (mods & Gui::kModCtrl) ? st.vel : st.transp;
        gui->requestRepaint();
        return;
    }

    // step lights: the pattern's length
    const int s = lightAt(cx, cy);
    if (s >= 0) {
        if (button == 2) { trackMenu(selTrack, x, y); return; }
        doc->song.patterns[pattern()].length = (int16_t)(s + 1);
        edited();
        return;
    }
    if (button == 2 && cx < 600 && cy < 370) {
        // between the rows: the menu of the track whose row band this is
        const int band = std::max(0, std::min(seq::kTracks - 1, (cy - 11) / 20));
        trackMenu(band, x, y);
    }
}

void SequencerWindow::mouseMove(int x, int y, int mods)
{
    if (dragging) {
        wx = std::max(-clientW() + 60, std::min(Gui::kWidth - 60, x - dragDX));
        wy = std::max(0, std::min(Gui::kHeight - 30, y - dragDY));
        gui->requestRepaint();
        return;
    }
    const int cx = x - (wx + kFrame), cy = y - (wy + kFrame + kCaption);
    switch (drag) {
    case kDragType:
        setType(selTrack, dragV0 + (dragY0 - y) / 5);
        return;
    case kDragLev: {
        const int v = std::max(0, std::min(99, dragV0 + (dragY0 - y)));
        if (v != doc->song.tracks[selTrack].vol) { doc->song.tracks[selTrack].vol = v; edited(); }
        return;
    }
    case kDragPan: {
        const int v = std::max(-10, std::min(10, dragV0 + (dragY0 - y) / 3));
        if (v != doc->song.tracks[selTrack].pan) { doc->song.tracks[selTrack].pan = v; edited(); }
        return;
    }
    case kDragNote: {
        if (std::abs(y - dragY0) > 2) dragMoved = true;
        if (!dragMoved) return;
        seq::Step& st = tp(dragT).steps[dragS];
        if (lastMods & Gui::kModCtrl) {
            const int v = std::max(0, std::min(127, dragV0 + (dragY0 - y)));
            if (v != st.vel) { st.vel = (uint8_t)v; edited(); }
        } else {
            const int v = std::max(-24, std::min(12, dragV0 + (dragY0 - y) / 3));
            if (v != st.transp) { st.transp = (int8_t)v; edited(); }
        }
        return;
    }
    case kDragEditBars:
        editBarAt(cx - ex, cy - ey, editErase);
        return;
    case kDragEditCtrl: {
        const int v = std::max(0, std::min(seq::kControllers - 1, dragV0 + (dragY0 - y) / 2));
        if (v != tp(editTrack).ctrl) { tp(editTrack).ctrl = (uint8_t)v; edited(); }
        return;
    }
    case kDragEditRoot: {
        const int v = std::max(24, std::min(72, dragV0 + (dragY0 - y) / 2));
        if (v != tp(editTrack).root) { tp(editTrack).root = (uint8_t)v; edited(); }
        return;
    }
    default: break;
    }
    if (captured >= 0) {
        Ctl& c = ctls[captured];
        if (c.type == kCtlLcd && c.spin == 0) {
            const int range = c.maxV - c.minV;
            int v = c.dragVal - (range * (y - c.dragY)) / 100;
            if ((mods & Gui::kModShift) && range > 100) v = c.dragVal - (y - c.dragY);
            v = std::max(c.minV, std::min(c.maxV, v));
            if (v != c.value) { c.value = v; ctlCommand(c); }
        } else if (c.type == kCtlSmallSlider) {
            int v = ((c.dragY - y) * (c.maxV - c.minV)) / ctlTrackLength(c) + c.dragVal;
            if (mods & Gui::kModShift) v = (c.dragY - y) + c.dragVal;
            v = std::max(c.minV, std::min(c.maxV, v));
            if (v != c.value) { c.value = v; ctlCommand(c); }
        }
        return;
    }
    // hover: the full file name over the name field
    const int t = trackAt(cx, cy);
    const int hn = (t >= 0 && cx >= 24 && cx < 51 && doc->song.tracks[t].type != 0) ? t : -1;
    if (hn != hoverName) { hoverName = hn; gui->requestRepaint(); }
}

void SequencerWindow::mouseUp(int x, int y, int button, int mods)
{
    (void)button; (void)mods;
    if (dragging) { dragging = false; return; }
    const int cx = x - (wx + kFrame), cy = y - (wy + kFrame + kCaption);
    if (drag != kDragNone) {
        if (drag == kDragNote && !dragMoved && !noteCreated) {
            tp(dragT).steps[dragS].note = 0;           // a click on a note removes it
            edited();
        }
        drag = kDragNone;
        gui->requestRepaint();
        return;
    }
    if (captured < 0) return;
    Ctl& c = ctls[captured];
    const bool edit = c.id == kIdEditExit || c.id == kIdEditClear;
    const bool inside = edit ? c.hit(cx - ex, cy - ey) : c.hit(cx, cy);
    captured = -1;
    c.spin = 0;
    if (c.type == kCtlMenuButton && inside) {
        if (c.id == kIdClear) clearMenu(x, y);
        else ctlCommand(c);
    } else if (c.type == kCtlSwitch && inside) {
        c.value = c.value ? 0 : 1;
        ctlCommand(c);
    } else if (edit && inside) {
        ctlCommand(c);
    }
    syncControls();
    gui->requestRepaint();
}

void SequencerWindow::wheel(int x, int y, float dy, int mods)
{
    if (!open_) return;
    const int cx = x - (wx + kFrame), cy = y - (wy + kFrame + kCaption);
    const int dir = dy > 0 ? 1 : -1;
    for (Ctl& c : ctls) {
        if (c.id == kIdEditExit || c.id == kIdEditClear || !c.hit(cx, cy)) continue;
        if (c.id == kIdTempo && hostTempo()) return;
        if (c.type == kCtlLcd || c.type == kCtlSmallSlider) {
            int step = dir;
            if (c.type == kCtlSmallSlider && !(mods & Gui::kModShift)) step *= 4;
            c.value = std::max(c.minV, std::min(c.maxV, c.value + step));
            ctlCommand(c);
        }
        return;
    }
    const int t = trackAt(cx, cy);
    if (t >= 0) {
        seq::Track& tr = doc->song.tracks[t];
        if (cx >= 51 && cx < 66) tr.vol = std::max(0, std::min(99, tr.vol + dir));
        else if (cx >= 66 && cx < 82) tr.pan = std::max(-10, std::min(10, tr.pan + dir));
        else return;
        edited();
        return;
    }
    int gt, gs;
    if (cellAt(cx, cy, gt, gs)) {
        seq::Step& st = tp(gt).steps[gs];
        if (!st.note) return;
        if (mods & Gui::kModCtrl) st.vel = (uint8_t)std::max(0, std::min(127, st.vel + dir * 5));
        else st.transp = (int8_t)std::max(-24, std::min(12, st.transp + dir));
        edited();
    }
}

void SequencerWindow::idle(int ms)
{
    if (captured < 0) return;
    Ctl& c = ctls[captured];
    if (c.type == kCtlLcd && c.spin != 0) {
        c.repeatLeft -= ms;
        while (c.repeatLeft <= 0) {
            if (c.repeatMs < 0x65) c.spin += c.spin > 0 ? 1 : -1;
            else c.repeatMs = std::max(100, c.repeatMs - 0x32);
            c.repeatLeft += c.repeatMs;
            const int v = std::max(c.minV, std::min(c.maxV, c.value + c.spin));
            if (v != c.value) { c.value = v; ctlCommand(c); }
        }
    }
}

int SequencerWindow::cursorAt(int x, int y) const
{
    if (!open_) return 0;
    const int cx = x - (wx + kFrame), cy = y - (wy + kFrame + kCaption);
    if (cy < 0) return 0;
    if (drag == kDragType || drag == kDragLev || drag == kDragPan || drag == kDragEditCtrl || drag == kDragEditRoot) return 2;
    if (drag == kDragEditBars) return 3;
    if (editOpen && cx >= ex && cy >= ey && cx < ex + kEditW && cy < ey + kEditH) {
        const int lx = cx - ex, ly = cy - ey;
        if (lx >= kBarX0 && ly >= kBarY0 && lx < 0x23d && ly < kBarY1) return 3;
        if (editMode == 0 && ((lx >= 8 && ly >= 12 && lx < 0x45 && ly < 0x19) || (lx >= 0x13 && ly >= 0x23 && lx < 0x3a && ly < 0x30))) return 2;
        for (const Ctl& c : ctls)
            if ((c.id == kIdEditExit || c.id == kIdEditClear) && c.hit(lx, ly)) return 1;
        return 0;
    }
    for (const Ctl& c : ctls) {
        if (c.id == kIdEditExit || c.id == kIdEditClear || !c.hit(cx, cy)) continue;
        if (c.type == kCtlSmallSlider) return 2;
        if (c.type == kCtlLcd) return (cx - c.x >= 0x2a && (cy - c.y < 7 || cy - c.y > 10)) ? 1 : 2;
        return 1;
    }
    const int t = trackAt(cx, cy);
    if (t >= 0) return (cx < 23 || (cx >= 51 && cx < 82)) ? 2 : 1;
    int gt, gs;
    if (cellAt(cx, cy, gt, gs) || lightAt(cx, cy) >= 0) return 1;
    return 0;
}

// ---------------------------------------------------------------------------------------------
// painting

void SequencerWindow::paintTracks(Canvas& o)
{
    // FUN_00422f30 / FUN_00422d80 / FUN_00422e30
    auto W = [&](uint32_t c) { return gui->tc(kTpWindows, c); };
    const uint32_t ink = W(0x000000), face = W(0xc0c0c0);
    for (int t = 0; t < seq::kTracks; t++) {
        const seq::Track& tr = doc->song.tracks[t];
        const int y = rowY(t);
        // type icon (the selected track's in red)
        blit(o, 10, y, t == selTrack ? iconsSel : icons, 0, std::max(0, std::min(9, (int)tr.type)) * 14, 14, 13);
        const bool missing = (tr.type == 1 && !doc->samples[t]) ||
                             (tr.type >= 3 && !doc->tabLoaded[tr.type - 1]);
        const uint32_t nameInk = missing ? W(0x800000) : ink;
        const std::string name = trackLabel(t);
        if (t == hoverName && tr.type != 0) {
            fillRect(o, 24, y, 83, y + 13, W(0xffffc0));             // the whole name over LEV / PAN
            drawText(o, 26, y, name.c_str(), nameInk, 24, 82);
        } else {
            fillRect(o, 24, y, 51, y + 13, tr.type == 0 ? face : W(0xffffff));
            drawText(o, 26, y, name.c_str(), nameInk, 24, 50);
            gdiLine(o, 51, y, 51, y + 13, ink);
            char buf[16];
            std::snprintf(buf, sizeof buf, "%d", tr.vol);
            fillRect(o, 52, y, 66, y + 13, tr.type == 0 ? face : W(0x00ffff));
            drawText(o, 59 - textWidth(buf) / 2, y, buf, ink, 52, 66);
            gdiLine(o, 66, y, 66, y + 13, ink);
            std::snprintf(buf, sizeof buf, tr.pan > 0 ? "%+d" : "%d", tr.pan);
            fillRect(o, 67, y, 82, y + 13, tr.type == 0 ? face : W(0xffff00));
            drawText(o, 75 - textWidth(buf) / 2, y, buf, ink, 67, 82);
        }
        // mute / solo: none, arrow (plays), mute, solo
        int my = 0;
        if (tr.type != 0) my = (tr.flags & seq::kSolo) ? 0x2a : (tr.flags & seq::kMute) ? 0x1c : 0x0e;
        blit(o, 0x53, y, msIcons, 0, my, 12, 13);
    }
}

void SequencerWindow::paintGrid(Canvas& o)
{
    // FUN_00423650: the notes of the current pattern (velocity bar, transposition label ANDed on)
    const seq::Pattern& pt = doc->song.patterns[pattern()];
    for (int t = 0; t < seq::kTracks; t++) {
        for (int s = 0; s < seq::kSteps; s++) {
            const seq::Step& st = pt.tracks[t].steps[s];
            if (st.note != 1) continue;
            const int x = cellX(s), y = cellY(t);
            blit(o, x, y, cells, 0, std::max(0, std::min(12, st.vel / 10)) * 17, 19, 17);
            const int ly = std::max(-24, std::min(12, (int)st.transp)) * 9 + 0xd9;
            mask(o, x + 1, y + 2, labels, 0, ly, 16, 8);
        }
    }
}

void SequencerWindow::paintLights(Canvas& o)
{
    // FUN_00422cb0 / FUN_00422b90: green = the pattern's last step, red = the step playing
    const int len = doc->song.patterns[pattern()].length;
    if (len >= 1 && len <= seq::kSteps) blit(o, len * 21 + 0x56, 0x15e, leds, 10, 10, 7, 7);
    if (status.running && status.step >= 0 && status.step < seq::kSteps)
        blit(o, status.step * 21 + 0x6b, 0x15e, leds, 10, 1, 7, 7);
}

void SequencerWindow::paintEdit(Canvas& o)
{
    // FUN_0041f190: background, parameter name, root note, bars, centre line
    auto W = [&](uint32_t c) { return gui->tc(kTpWindows, c); };
    Canvas e(kEditW, kEditH, 0);
    blit(e, 0, 0, editBg, 0, 0, kEditW, kEditH);
    const uint32_t face = W(0xc0c0c0), ink = W(0x000000), bar = W(0xffff00);
    const seq::TrackPattern& p = doc->song.patterns[pattern()].tracks[editTrack];
    fillRect(e, 8, 12, 0x45, 0x19, face);
    const char* name = editMode == 0 ? seq::controller(p.ctrl).name : editMode == 1 ? "Level" : "Duration";
    drawText(e, 8 + (0x45 - 8) / 2 - textWidth(name) / 2, 12, name, ink, 8, 0x45);
    if (editMode == 0) {
        char buf[32];
        std::snprintf(buf, sizeof buf, "%d (%s)", (int)p.root, seq::noteName(p.root).c_str());
        fillRect(e, 0x13, 0x23, 0x3a, 0x30, face);
        drawText(e, 0x13 + (0x3a - 0x13) / 2 - textWidth(buf) / 2, 0x23, buf, ink, 0x13, 0x3a);
    }
    for (int s = 0; s < seq::kSteps; s++) {
        const int x = kBarX0 + kBarDX * s;
        const seq::Step& st = p.steps[s];
        int h = 0;
        if (editMode == 0) h = (st.cval * 0x40) >> 7;
        else if (editMode == 1) h = st.note ? (st.vel * 0x40) / 0x7f : 0;
        else h = st.note ? (st.dur * 0x40) / 0x27 : 0;
        const bool on = editMode == 0 ? st.cval != 0 : st.note != 0;
        fillRect(e, x, kBarY0, x + 10, kBarY1, face);
        if (on && h > 0) fillRect(e, x, kBarY1 - h, x + 10, kBarY1, bar);
    }
    gdiLine(e, kBarX0, 0x2b, 0x23d, 0x2b, ink);
    for (size_t i = 0; i < ctls.size(); i++) {
        const Ctl& c = ctls[i];
        if (c.id == kIdEditExit || c.id == kIdEditClear) paintCtl(e, c, gui->ctlScheme, captured == (int)i);
    }
    // "Track n" for orientation (the original showed the edit window next to its track)
    char tb[24];
    std::snprintf(tb, sizeof tb, "Track %d", editTrack + 1);
    drawText(e, 10, 82, tb, W(0x404040));
    blit(o, ex, ey, e, 0, 0, kEditW, kEditH);
    frame3(o, ex - 1, ey - 1, ex + kEditW + 1, ey + kEditH + 1, W(0xffffff), W(0x404040));
}

void SequencerWindow::paint(Canvas& out)
{
    if (!open_) return;
    const int cw = clientW();
    std::string title = doc->fileName.empty() ? std::string("Sequencer") : doc->fileName + " - Sequencer";
    paintWindowFrame(gui, out, wx, wy, cw + 2 * kFrame, kClientH + kCaption + 2 * kFrame, title, true);
    Canvas client(kClientW, kClientH, 0);
    blit(client, 0, 0, bg, 0, 0, kClientW, kClientH);
    paintTracks(client);
    paintGrid(client);
    paintLights(client);
    syncControls();
    for (size_t i = 0; i < ctls.size(); i++) {
        const Ctl& c = ctls[i];
        if (c.id == kIdEditExit || c.id == kIdEditClear) continue;
        paintCtl(client, c, gui->ctlScheme, captured == (int)i);
    }
    blit(out, wx + kFrame, wy + kFrame + kCaption, client, 0, 0, cw, kClientH);
    if (editOpen && !hidden) {
        const int x=wx+kFrame+ex, y=wy+kFrame+kCaption+ey;
        if (gui->motion.window(out,WindowMotion::StepEditor,{x,y,x+kEditW,y+kEditH})) {
            client.ops.clear();
            paintEdit(client);
            blit(out, wx + kFrame, wy + kFrame + kCaption, client, 0, 0, cw, kClientH);
        }
    }
}

}} // namespace probe::gui

// PROBE 1.5 engine port - sequencer playback (the original's sequencer thread FUN_004255f0, run on the
// audio thread's sample clock instead of a Windows timer)
//
// INT mode plays at the sequence's own TEMPO from the moment PLAY / SONG PLAY is pressed, like the
// original. HOST mode (the default) follows the host transport: while the host plays, the step under
// the host's song position is played (one step = a sixteenth note of the host tempo), so the sequence
// starts, stops, loops and jumps with the host. Pressing PLAY while the host is stopped previews the
// sequence at the host tempo until the host starts.
#include "synth.h"
#include <cmath>
#include <algorithm>

namespace probe {

namespace {
constexpr double k12  = 0.08333333333333333;
constexpr double k127 = 0.007874015748031496;
constexpr double kTrackVolume = 7.953551260637875e-05;    // DAT_004684d8: 1 / (99 * 127)
}

bool Synth::seqUsesTab(int tab) const
{
    if (!songLoaded) return false;
    for (const seq::Track& t : song.tracks)
        if (t.type == tab + 1) return true;
    return false;
}

void Synth::seqSetSong(const seq::Song& s)
{
    song = s;
    songLoaded = true;
    if (seqPattern < 0 || seqPattern >= seq::kPatterns) seqPattern = 0;
    if (seqStepIdx >= song.patterns[seqPattern].length) seqStepIdx = 0;
    if (seqSongStep < 1 || seqSongStep > seq::kSongSteps) seqSongStep = 1;
    seqDirtyTracks = true;
}

void Synth::seqSetSample(int track, const seq::Sample* s)
{
    if (track < 0 || track >= seq::kTracks) return;
    SamplePlay& sp = samples[track];
    sp.s = s;
    if (sp.cur != s) sp.cur = nullptr;          // never keep playing a sample the plugin may free
    if (sp.tail != s) { sp.tail = nullptr; sp.tailLeft = 0; }
}

void Synth::seqReleaseSamples()
{
    for (SamplePlay& sp : samples) { sp.s = nullptr; sp.cur = nullptr; sp.tail = nullptr; sp.tailLeft = 0; }
}

void Synth::seqSetTabSound(int tab, const int32_t* fields)
{
    if (tab < 2 || tab > seq::kTabs) return;
    TabInst& tb = tabs[tab - 1];
    if (fields == nullptr) {                    // the tab has no sound any more
        tb.loaded = false;
        tb.v.forceOff(msNow);
        return;
    }
    memcpy(tb.p.v, fields, sizeof(tb.p.v));
    tb.p[F::ARP_PLAYING] = 0;
    tb.p[F::ARP_STEP] = -1;
    tb.fx.glideTime = -1;
    tb.loaded = true;
    seqDirtyTracks = true;
}

void Synth::seqPlay(int mode, bool preview)
{
    if (mode < 0 || mode > 2) mode = 0;
    if (mode == seqMode) return;
    if (seqRunning) seqStopNotes();
    seqRunning = false;
    seqPreview = false;
    seqEnded = false;
    seqLastG = INT64_MIN;
    seqClock = 0;
    seqMode = mode;
    seqArmFrame = hostPos;
    if (mode == 1) {
        seqStepIdx = 0;
        seqQueued = -1;
    } else if (mode == 2) {
        // FUN_004222a0 (SONG PLAY): from the current STEP; an end marker there plays from step 1
        int s = seqSongStep;
        if (s < 1 || s > seq::kSongSteps || song.song[s - 1].pattern == 0) s = 1;
        const seq::SongStep& e = song.song[s - 1];
        if (e.pattern < 1 || e.pattern > seq::kPatterns) { seqMode = 0; seqPublish(); return; }   // empty song
        seqSongStep = s;
        seqPattern = e.pattern - 1;
        seqReps = e.reps;
        seqStepIdx = 0;
        seqQueued = -1;
    }
    // HOST mode: PLAY previews the sequence until the transport runs (not when a project restores it)
    if (mode != 0) seqPreview = preview && song.sync != 0;
    seqPublish();
}

void Synth::seqSelectPattern(int p)
{
    if (p < 0 || p >= seq::kPatterns) return;
    if (seqMode == 2) return;                       // the P buttons are disabled while a song plays
    if (seqMode == 1 && seqRunning) {
        seqQueued = (p == seqPattern) ? -1 : p;     // switches at the end of the playing pattern
    } else {
        seqPattern = p;
        seqQueued = -1;
        seqStepIdx = 0;
    }
    seqPublish();
}

void Synth::seqSetSongStep(int s)
{
    if (seqMode == 2 && seqRunning) return;
    seqSongStep = std::max(1, std::min(seq::kSongSteps, s));
    seqPublish();
}

void Synth::seqPublish()
{
    seqStat.mode = seqMode;
    seqStat.running = seqRunning && !seqEnded;
    seqStat.pattern = seqPattern;
    seqStat.queued = seqQueued;
    seqStat.songStep = seqSongStep;
    if (!seqStat.running) seqStat.step = -1;
}

double Synth::seqTempo(const TransportAt& tr) const
{
    if (song.sync != 0 && tr.valid) return tr.bpm;
    return (double)std::max(20, std::min(360, song.tempo));
}

void Synth::seqStopNotes()
{
    // FUN_004255f0 on stop: every synth tab is released (samples ring out)
    for (int k = 1; k < seq::kTabs; k++) tabs[k].v.forceOff(msNow);
    for (int k = 0; k < numVoices; k++) {
        if (slots[k].seqTrack < 0) continue;
        voices[k].forceOff(msNow);
        slots[k].seqTrack = -1;
        slots[k].time = 0;
    }
}

void Synth::seqStartTracks(bool start)
{
    // FUN_004255f0 prologue: the volume of each synth tab follows its track's LEV and the SYNTH
    // level, and its pan the track's PAN (stereo mode). Tab 1 is the panel's sound: its PAN is a
    // host parameter, so it is only set when the sequence starts or the track's PAN changes.
    for (int t = 0; t < seq::kTracks; t++) {
        const seq::Track& tr = song.tracks[t];
        if (tr.type < 2 || tr.type > seq::kTabs + 1) continue;
        const int tab = tr.type - 1;
        const int pan = std::max(-100, std::min(100, tr.pan * 10));
        if (tab == 1) {
            if (start || seqTrackPanSent[t] != pan) {
                seqTrackPanSent[t] = pan;
                if (snd[F::PAN] != pan) { snd[F::PAN] = pan; pushFieldChange(F::PAN, pan); }
            }
        } else {
            TabInst& tb = tabs[tab - 1];
            tb.volume = (double)tr.vol * (double)song.synth * kTrackVolume;
            tb.v.volume = tb.volume;
            tb.p[F::PAN] = pan;
            seqTrackPanSent[t] = pan;
        }
    }
}

void Synth::seqApplyController(int tab, int ctrl, int value)
{
    const seq::Controller& c = seq::controller(ctrl);
    const int v = seq::controllerValue(ctrl, value);
    if (tab == 1) {
        if (snd[c.field] != v) { snd[c.field] = v; pushFieldChange(c.field, v); }
    } else if (tab >= 2 && tab <= seq::kTabs) {
        tabs[tab - 1].p[c.field] = v;
    }
}

void Synth::seqNoteMain(int track, int note, int vel, uint32_t durMs)
{
    // a synth track on tab 1 plays the panel's sound; like the original's tab voice it is
    // monophonic per track (the track's previous note is released first)
    for (int k = 0; k < numVoices; k++) {
        if (slots[k].seqTrack != track) continue;
        voices[k].forceOff(msNow);
        slots[k].seqTrack = -1;
        slots[k].time = 0;
    }
    const int k = allocVoice();
    VoiceSlot& sl = slots[k];
    sl = VoiceSlot();
    sl.note = note;
    if (++slotClock == 0) slotClock = 1;
    sl.time = slotClock;
    sl.keyDown = false;
    sl.seqTrack = track;
    sl.velocity = (double)vel * k127;
    Voice& v = voices[k];
    v.velocity = sl.velocity;
    v.aftertouch = 0.0;
    v.pitch = (double)note * k12;
    v.note = note;
    v.volume = (double)song.tracks[track].vol * (double)song.synth * kTrackVolume;
    v.noteOffTime = durMs ? msNow + durMs : 0;
    v.trigger(*this, snd, msNow);
}

void Synth::seqTriggerSample(int track, const seq::Step& st)
{
    // FUN_00423b90: stop, rewind, rate = file rate * 2^(transpose / 12),
    // DirectSound volume (log10(9x + 1) - 1) * 6000 (1/100 dB), x = LEV * velocity * WAVE level
    SamplePlay& sp = samples[track];
    const seq::Sample* s = sp.s;
    if (!s || s->frames == 0) return;
    if (sp.cur && (size_t)sp.pos < sp.cur->frames) {     // the cut-off hit fades out in 1.5 ms
        sp.tail = sp.cur; sp.tpos = sp.pos; sp.tinc = sp.inc; sp.tgL = sp.gL; sp.tgR = sp.gR;
        sp.tailLen = sp.tailLeft = std::max(8, fs * 3 / 2000);
    }
    const seq::Track& tr = song.tracks[track];
    const double x = (double)song.wave * k127 * (double)st.vel * k127 * (double)tr.vol * 0.01;
    double cdb = (std::log10(9.0 * std::max(0.0, std::min(1.0, x)) + 1.0) - 1.0) * 6000.0;
    if (cdb < -10000.0) cdb = -10000.0;
    const double g = std::pow(10.0, cdb / 2000.0);
    const int dsPan = (tr.pan * 10000) / 40;                // IDirectSoundBuffer::SetPan, 1/100 dB
    const double gl = dsPan > 0 ? std::pow(10.0, -(double)dsPan / 2000.0) : 1.0;
    const double gr = dsPan < 0 ? std::pow(10.0, (double)dsPan / 2000.0) : 1.0;
    sp.cur = s;
    sp.pos = 0.0;
    sp.inc = (double)s->rate * std::pow(2.0, (double)st.transp * k12) / (double)fs;
    sp.gL = (float)(g * gl);
    sp.gR = (float)(g * gr);
}

void Synth::seqPlayStep()
{
    if (seqPattern < 0 || seqPattern >= seq::kPatterns) return;
    const seq::Pattern& pt = song.patterns[seqPattern];
    const int si = seqStepIdx;
    if (si < 0 || si >= pt.length || si >= seq::kSteps) return;
    const double tempo = seqTempo(transportAt(intPos));
    for (int t = 0; t < seq::kTracks; t++) {
        const seq::Track& tr = song.tracks[t];
        if (seq::trackSilent(tr)) continue;
        const seq::TrackPattern& tp = pt.tracks[t];
        const seq::Step& st = tp.steps[si];
        if (tr.type == 1) {
            if (st.note == 1) seqTriggerSample(t, st);
        } else if (tr.type >= 2 && tr.type <= seq::kTabs + 1) {
            const int tab = tr.type - 1;
            if (st.cval != 0) seqApplyController(tab, tp.ctrl, st.cval - 1);
            if (st.note != 1) continue;
            const int note = std::max(0, std::min(127, (int)tp.root + (int)st.transp));
            const int d = std::max(0, std::min(seq::kDurations - 1, (int)st.dur));
            const uint32_t durMs = d > 0 ? (uint32_t)ftol(seq::kDuration[d] * 15000.0 / tempo) : 0;
            if (tab == 1) {
                seqNoteMain(t, note, st.vel, durMs);
            } else {
                TabInst& tb = tabs[tab - 1];
                if (!tb.loaded) continue;
                // FUN_00402a10 + FUN_004024c0: release, then the timed note-on
                Voice& v = tb.v;
                v.forceOff(msNow);
                v.aftertouch = 0.0;
                v.modwheel = 0.0;
                v.pitch = (double)note * k12;
                v.note = note;
                v.velocity = (double)st.vel * k127;
                v.volume = tb.volume;
                v.noteOffTime = durMs ? msNow + durMs : 0;   // (the original left an older off time pending)
                v.trigger(*this, tb.p, msNow);
            }
        }
    }
    seqStat.step = si;
}

void Synth::seqSongEnd()
{
    seqStopNotes();
    if (seqClock == 2) {                 // HOST mode: silent until the host goes back into the song
        seqEnded = true;
    } else {                             // INT mode / preview: SONG PLAY pops up
        seqMode = 0;
        seqRunning = false;
        seqPreview = false;
    }
}

void Synth::seqAdvance()
{
    if (seqEnded || seqMode == 0) return;
    seqStepIdx++;
    const int len = std::max(1, (int)song.patterns[seqPattern].length);
    if (seqStepIdx < len) return;
    seqStepIdx = 0;
    if (seqMode == 1) {
        if (seqQueued >= 0) { seqPattern = seqQueued; seqQueued = -1; }
        return;
    }
    if (--seqReps >= 1) return;
    int s = seqSongStep + 1;
    if (s > seq::kSongSteps || song.song[s - 1].pattern == 0) {
        // end of the song: with LOOP on, the end marker's LOOP value is the step to continue at
        const int target = s > seq::kSongSteps ? 1 : song.song[s - 1].reps;
        if (!song.loop) { seqSongEnd(); return; }
        s = target;
        if (s < 1 || s > seq::kSongSteps || song.song[s - 1].pattern == 0) { seqSongEnd(); return; }
    }
    const seq::SongStep& e = song.song[s - 1];
    if (e.pattern < 1 || e.pattern > seq::kPatterns) { seqSongEnd(); return; }
    seqSongStep = s;
    seqPattern = e.pattern - 1;
    seqReps = e.reps;
}

void Synth::seqLocate(int64_t g)
{
    // HOST mode: the state the sequence would have at sixteenth g, counted from the host's start
    seqEnded = false;
    if (seqMode == 1) {
        const int len = std::max(1, (int)song.patterns[seqPattern].length);
        seqStepIdx = (int)(g % len);
        return;
    }
    auto entryOk = [&](int s) { return s >= 1 && s <= seq::kSongSteps && song.song[s - 1].pattern >= 1 &&
                                       song.song[s - 1].pattern <= seq::kPatterns; };
    auto span = [&](int s) -> int64_t {
        const seq::SongStep& e = song.song[s - 1];
        return (int64_t)std::max(1, (int)e.reps) * std::max(1, (int)song.patterns[e.pattern - 1].length);
    };
    int last = 0;                                           // last playable step before the end marker
    while (last < seq::kSongSteps && entryOk(last + 1)) last++;
    if (last == 0) { seqEnded = true; return; }
    int64_t total = 0;
    for (int s = 1; s <= last; s++) total += span(s);
    int64_t pos = g;
    int s = 1;
    if (pos >= total) {
        const int target = last < seq::kSongSteps ? song.song[last].reps : 1;
        if (!song.loop || target < 1 || target > last) { seqEnded = true; return; }
        int64_t loopLen = 0;
        for (int k = target; k <= last; k++) loopLen += span(k);
        if (loopLen <= 0) { seqEnded = true; return; }
        pos = (pos - total) % loopLen;
        s = target;
    }
    for (; s < last; s++) {
        const int64_t sp = span(s);
        if (pos < sp) break;
        pos -= sp;
    }
    const seq::SongStep& e = song.song[s - 1];
    const int len = std::max(1, (int)song.patterns[e.pattern - 1].length);
    seqSongStep = s;
    seqPattern = e.pattern - 1;
    seqReps = std::max(1, (int)e.reps - (int)(pos / len));
    seqStepIdx = (int)(pos % len);
}

uint64_t Synth::seqTick(const TransportAt& tr)
{
    if (!songLoaded || seqMode == 0) {
        if (seqRunning) { seqStopNotes(); seqRunning = false; }
        seqPublish();
        return UINT64_MAX;
    }
    if (seqDirtyTracks) {
        if (seqRunning) seqStartTracks(false);
        seqDirtyTracks = false;
    }
    if (!seqRunning && intPos < seqArmFrame) {
        // PLAY was pressed (or a project restored) at the host's current position; in lookahead mode
        // the internal timeline gets there one block later, and the transport before it is history
        seqPublish();
        return seqArmFrame - intPos;
    }
    const bool hostMode = song.sync != 0;
    const bool hostPlaying = tr.valid && tr.playing;
    uint64_t next = UINT64_MAX;
    if (hostMode && hostPlaying) {
        if (!seqRunning || seqClock != 2) {
            if (seqRunning) seqStopNotes();
            seqRunning = true;
            seqClock = 2;
            seqPreview = false;
            seqLastG = INT64_MIN;
            seqStartTracks(true);
        }
        const double q = tr.ppq * 4.0;                      // sixteenths
        const int64_t g = (int64_t)std::floor(q + 1e-7);
        double frac = q - (double)g;
        if (frac < 0.0) frac = 0.0;
        const double sp16 = 15.0 / tr.bpm * (double)fs;     // samples per sixteenth
        if (g != seqLastG) {
            if (g >= 0) {
                const bool sequential = seqLastG >= 0 && g == seqLastG + 1;
                if (sequential) {
                    if (!seqEnded) { seqPlayStep(); seqAdvance(); }
                } else {
                    // start, jump or loop: locate; a step is only played when we are on its boundary
                    seqStopNotes();
                    seqLocate(g);
                    if (!seqEnded) {
                        if (frac * sp16 < 0.002 * (double)fs) seqPlayStep();
                        seqAdvance();
                    }
                }
            }
            seqLastG = g;
        }
        next = (uint64_t)std::max(1.0, std::ceil((1.0 - frac) * sp16 - 1e-6));
    } else if (hostMode && !seqPreview) {
        if (seqRunning) {                                   // the host stopped: so does the sequence
            seqStopNotes();
            seqRunning = false;
            seqEnded = false;
            seqClock = 0;
            // the next host start locates again; a song starts over from its step 1 position
            if (seqMode == 1) seqStepIdx = 0;
        }
    } else {
        // free clock: INT mode, or the HOST mode preview while the transport is stopped
        const double len = std::max(1.0, 15.0 / seqTempo(tr) * (double)fs);
        if (!seqRunning || seqClock != 1) {
            seqRunning = true;
            seqClock = 1;
            seqNextTick = (double)intPos;
            seqStartTracks(true);
        }
        int guard = 0;
        while ((double)intPos >= seqNextTick - 0.5 && guard++ < 4 && seqMode != 0) {
            seqPlayStep();
            seqAdvance();
            seqNextTick += len;
        }
        if (seqMode != 0 && seqRunning) {
            if (seqNextTick < (double)intPos) seqNextTick = (double)intPos + len;
            next = (uint64_t)std::max(1.0, std::ceil(seqNextTick - (double)intPos - 1e-6));
        }
    }
    seqPublish();
    return next;
}

} // namespace probe

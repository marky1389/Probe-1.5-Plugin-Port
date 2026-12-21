// PROBE 1.5 plugin - editor: hosts the reproduced PROBE panel (src/gui) in a DPF window
//
// The panel is drawn by the software renderer in src/gui (a pixel copy of the original GDI drawing)
// into a 789x466 frame buffer. Whole zooms always copy the original pixels exactly.
#include "DistrhoUI.hpp"
#include "DistrhoPluginUtils.hpp"
#include "OpenGL.hpp"
#include "PixelFilter.hpp"
#include "ProbePlugin.hpp"
#include "FactoryData.h"
#include "Params.h"
#include "Settings.h"
#include "SeqDoc.h"
#include "../src/gui/Gui.h"
#include "../src/gui/ToolWindows.h"
#include "../src/gui/SeqWindow.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#ifdef DISTRHO_OS_WINDOWS
# include <windows.h>
# include <commdlg.h>
# include <objbase.h>
# include <thread>
#else
# include <sys/stat.h>
# include <sys/types.h>
#endif

#ifndef GL_CLAMP_TO_EDGE
# define GL_CLAMP_TO_EDGE 0x812F
#endif

START_NAMESPACE_DISTRHO

using namespace probe;
using probe::gui::Gui;

namespace {

// ---------------------------------------------------------------------------------------------------------------------
// files (paths are UTF-8)

#ifdef DISTRHO_OS_WINDOWS
std::wstring widen(const std::string& s)
{
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w((size_t)n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}

std::string narrow(const std::wstring& w)
{
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}
#endif

std::string baseName(const std::string& path, bool stripExtension)
{
    const size_t s = path.find_last_of("/\\");
    std::string b = s == std::string::npos ? path : path.substr(s + 1);
    if (stripExtension) {
        const size_t d = b.find_last_of('.');
        if (d != std::string::npos && d > 0) b = b.substr(0, d);
    }
    return b;
}

std::string dirName(const std::string& path)
{
    const size_t s = path.find_last_of("/\\");
    return s == std::string::npos ? std::string() : path.substr(0, s);
}

bool hasExtension(const std::string& path, const char* ext)
{
    const std::string e = std::string(".") + ext;
    if (path.size() < e.size()) return false;
    for (size_t i = 0; i < e.size(); i++) {
        char a = path[path.size() - e.size() + i], b = e[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}

std::string withExtension(const std::string& path, const char* ext)
{
    return hasExtension(path, ext) ? path : path + "." + ext;
}

std::string safeFileName(const std::string& name)
{
    std::string s;
    for (char c : name) s += std::strchr("\\/:*?\"<>|", c) != nullptr || (unsigned char)c < 32 ? '_' : c;
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    return s.empty() ? std::string("Untitled") : s;
}

// ---------------------------------------------------------------------------------------------------------------------
// FFT IN: .wav reader. The original accepted 16-bit mono files only; other PCM and float files are
// converted here (channels mixed to mono), 16-bit mono data passes through unchanged.

uint32_t rd32(const uint8_t* p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

bool readWavMono16(const std::vector<uint8_t>& d, std::vector<int16_t>& out, int& rate, std::string& err)
{
    if (d.size() < 12 || std::memcmp(d.data(), "RIFF", 4) != 0 || std::memcmp(d.data() + 8, "WAVE", 4) != 0) {
        err = "This is not a .WAV file.";
        return false;
    }
    int tag = 0, channels = 0, bits = 0;
    rate = 0;
    bool haveFmt = false;
    const uint8_t* data = nullptr;
    size_t bytes = 0;
    size_t pos = 12;
    while (pos + 8 <= d.size()) {
        const uint8_t* c = &d[pos];
        const uint32_t sz = rd32(c + 4);
        const size_t body = pos + 8;
        const size_t avail = std::min<size_t>(sz, d.size() - body);
        if (std::memcmp(c, "fmt ", 4) == 0 && avail >= 16) {
            tag = rd16(c + 8); channels = rd16(c + 10); rate = (int)rd32(c + 12); bits = rd16(c + 22);
            if (tag == 0xFFFE && avail >= 26) tag = rd16(c + 8 + 24);   // WAVE_FORMAT_EXTENSIBLE sub-format
            haveFmt = true;
        } else if (std::memcmp(c, "data", 4) == 0) {
            data = &d[body];
            bytes = avail;
        }
        if ((uint64_t)body + sz + (sz & 1) > d.size()) break;
        pos = body + sz + (sz & 1);
    }
    if (!haveFmt || data == nullptr || channels < 1 || rate <= 0) { err = "This .WAV file could not be read."; return false; }
    const bool pcm = tag == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool flt = tag == 3 && bits == 32;
    if (!pcm && !flt) { err = ".WAV file must be 16-bit mono."; return false; }
    const int bps = bits / 8;
    const size_t frames = bytes / ((size_t)bps * channels);
    out.resize(frames);
    for (size_t i = 0; i < frames; i++) {
        double acc = 0.0;
        for (int ch = 0; ch < channels; ch++) {
            const uint8_t* p = data + (i * channels + ch) * bps;
            double v;
            if (flt) { float f; std::memcpy(&f, p, 4); v = (double)f * 32768.0; }
            else if (bits == 8) v = (double)((int)p[0] - 128) * 256.0;
            else if (bits == 16) v = (double)(int16_t)rd16(p);
            else if (bits == 24) v = (double)((int32_t)(((uint32_t)p[0] << 8) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 24)) >> 8) / 256.0;
            else v = (double)(int32_t)rd32(p) / 65536.0;
            acc += v;
        }
        double m = channels == 1 ? acc : acc / channels;
        if (!(m == m)) m = 0.0;
        m = std::max(-32768.0, std::min(32767.0, m));
        out[i] = (int16_t)std::lround(m);   // exact for 16-bit mono files
    }
    return true;
}

// ---------------------------------------------------------------------------------------------------------------------
// WAVE button: 16-bit stereo PCM file

class WavWriter {
public:
    ~WavWriter() { close(); }

    bool open(const std::string& path, int sampleRate, bool allowReplace)
    {
        close();
        destination = path;
        replace = allowReplace;
        failed = false;
        f = openTemporary(path, temporary);
        if (f == nullptr) return false;
        rate = sampleRate;
        nFrames = 0;
        uint8_t h[44];
        header(h);
        if (std::fwrite(h, 1, 44, f) != 44) { failed = true; close(); return false; }
        return true;
    }

    void write(const float* lr, uint32_t frames)
    {
        if (f == nullptr || frames == 0 || failed) return;
        constexpr uint64_t kMaxFrames = (0xFFFFFFFFull - 44) / 4;
        if (nFrames + frames > kMaxFrames) { failed = true; return; }
        tmp.resize((size_t)frames * 4);
        for (uint32_t i = 0; i < frames * 2; i++) {
            float x = lr[i];
            if (!std::isfinite(x)) x = 0.0f;
            x = std::max(-1.0f, std::min(1.0f, x));
            const int v = (int)std::lrint(x * 32767.0f);
            tmp[2 * i] = (uint8_t)(v & 0xff);
            tmp[2 * i + 1] = (uint8_t)((v >> 8) & 0xff);
        }
        if (std::fwrite(tmp.data(), 1, tmp.size(), f) == tmp.size()) nFrames += frames;
        else failed = true;
    }

    bool close()
    {
        if (f == nullptr) return !failed;
        uint8_t h[44];
        header(h);
        if (std::fseek(f, 0, SEEK_SET) != 0 || std::fwrite(h, 1, 44, f) != 44) failed = true;
        if (std::fclose(f) != 0) failed = true;
        f = nullptr;
        failed = !finishTemporary(temporary, destination, !failed, replace);
        return !failed;
    }

    bool hasFailed() const { return failed; }
    bool isOpen() const { return f != nullptr; }
    uint64_t frames() const { return nFrames; }
    int sampleRate() const { return rate; }

private:
    static void put32(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
    static void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
    void header(uint8_t* h) const
    {
        const uint32_t data = (uint32_t)(nFrames * 4);
        std::memcpy(h, "RIFF", 4); put32(h + 4, 36 + data);
        std::memcpy(h + 8, "WAVEfmt ", 8); put32(h + 16, 16);
        put16(h + 20, 1); put16(h + 22, 2); put32(h + 24, (uint32_t)rate); put32(h + 28, (uint32_t)rate * 4);
        put16(h + 32, 4); put16(h + 34, 16);
        std::memcpy(h + 36, "data", 4); put32(h + 40, data);
    }

    FILE* f = nullptr;
    std::string destination, temporary;
    bool replace = false, failed = false;
    int rate = 44100;
    uint64_t nFrames = 0;
    std::vector<uint8_t> tmp;
};

#ifdef DISTRHO_OS_WINDOWS
// ---------------------------------------------------------------------------------------------------------------------
// native file dialogs, run on a worker thread like DPF's own browser (the host's UI thread keeps running)

struct NativeDialog {
    std::atomic<bool> done{false};
    bool ok = false;
    std::wstring result;
};

std::shared_ptr<NativeDialog> runNativeDialog(HWND owner, bool saving, const std::string& title,
                                              const std::string& filterName, const std::string& ext,
                                              const std::string& defaultName, const std::string& startDir)
{
    std::shared_ptr<NativeDialog> st = std::make_shared<NativeDialog>();
    std::wstring filter = widen(filterName + " (*." + ext + ")");
    filter.push_back(L'\0');
    filter += widen("*." + ext);
    filter.push_back(L'\0');
    filter += L"All files (*.*)";
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');
    const std::wstring wtitle = widen(title), wext = widen(ext), wname = widen(defaultName), wdir = widen(startDir);

    std::thread([st, owner, saving, filter, wtitle, wext, wname, wdir]() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        std::vector<wchar_t> buf(32768, L'\0');
        if (!wname.empty()) wcsncpy(buf.data(), wname.c_str(), buf.size() - 1);
        OPENFILENAMEW ofn;
        std::memset(&ofn, 0, sizeof(ofn));
        ofn.lStructSize = sizeof(ofn);
        ofn.hwndOwner = owner;
        ofn.lpstrFilter = filter.c_str();
        ofn.nFilterIndex = 1;
        ofn.lpstrFile = buf.data();
        ofn.nMaxFile = (DWORD)buf.size();
        ofn.lpstrInitialDir = wdir.empty() ? nullptr : wdir.c_str();
        ofn.lpstrTitle = wtitle.c_str();
        ofn.lpstrDefExt = wext.c_str();
        ofn.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY
                  | (saving ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
        const BOOL ok = saving ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
        if (ok) st->result = buf.data();
        st->ok = ok != FALSE;
        if (SUCCEEDED(hr)) CoUninitialize();
        st->done.store(true, std::memory_order_release);
    }).detach();
    return st;
}
#endif

int nextPow2(int v)
{
    int p = 1;
    while (p < v) p <<= 1;
    return p;
}

// ---------------------------------------------------------------------------------------------------------------------
// panel preferences: LED displays, drawing, right-click menus, background and theme. They are kept in a
// small file in the user's settings folder (so every new PROBE starts with the last look) and are also
// stored with the project as a fallback.

struct UiPrefs {
    bool led = false, draw = false, ctx = false, matrix = false;
    std::string bg, theme;
    int zoom = 0;            // window zoom in 1/1000 (0 = not set); kept in the settings file only
};

constexpr int kZoomMin = 1000, kZoomMax = 8000;

std::string prefsString(const UiPrefs& p, bool withZoom)
{
    std::string s = std::string("led=") + (p.led ? "1" : "0") + ";draw=" + (p.draw ? "1" : "0") + ";ctx=" +
                    (p.ctx ? "1" : "0") + ";matrix=" + (p.matrix ? "1" : "0") + ";bg=" + p.bg + ";theme=" + p.theme;
    if (withZoom && p.zoom > 0) s += ";zoom=" + std::to_string(p.zoom);
    return s;
}

bool parsePrefs(const std::string& str, UiPrefs& p)
{
    bool any = false;
    size_t pos = 0;
    while (pos < str.size()) {
        size_t end = str.find_first_of(";\r\n", pos);
        if (end == std::string::npos) end = str.size();
        const std::string kv = str.substr(pos, end - pos);
        pos = end + 1;
        const size_t eq = kv.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = kv.substr(0, eq), v = kv.substr(eq + 1);
        if (k == "led") p.led = v == "1";
        else if (k == "draw") p.draw = v == "1";
        else if (k == "ctx") p.ctx = v == "1";
        else if (k == "matrix") p.matrix = v == "1";
        else if (k == "bg") p.bg = v;
        else if (k == "theme") p.theme = v;
        else if (k == "zoom") {
            const int z = std::atoi(v.c_str());
            if (z < kZoomMin || z > kZoomMax) continue;
            p.zoom = z;
        }
        else continue;
        any = true;
    }
    return any;
}

bool readGlobalPrefs(UiPrefs& p, Gui& gui)
{
    // the settings file also holds the PARM engine settings (Settings.h); only the panel keys count here
    SettingsMap m;
    if (!readSettings(m)) return false;
    // The filter belongs to the display. Never read it from a song, or write it
    // back from a stale editor when another window changes size or theme.
    const auto it = m.find("smartpixels");
    if (it != m.end()) gui.setSmartPixels(it->second != "0");
    return parsePrefs(formatSettings(m), p);
}

bool writeGlobalPrefs(const UiPrefs& p)
{
    return mergeSettings(parseSettings(prefsString(p, true)));
}

bool isPatchParam(int i)
{
    const ParamKind k = paramInfo(i).kind;
    return k == kField || k == kLinkSource || k == kLinkMidi || k == kLinkDest;
}

enum Purpose { kPurposeNone = 0, kPurposeLoadSound, kPurposeSaveSound, kPurposeLoadPmf, kPurposeSavePmf, kPurposeWave,
               kPurposeFftIn, kPurposeLoadSong, kPurposeSaveSong, kPurposeAssignSample, kPurposeAssignSound };

// sequencer lists (command ranges of the list dialogs)
constexpr int kCmdSeqSongPick = 9000, kCmdSeqSamplePick = 9200, kCmdSeqSoundPick = 9400, kCmdSeqPickEnd = 9600;

std::string toNativeSeparators(std::string p)
{
#ifndef DISTRHO_OS_WINDOWS
    for (char& c : p) if (c == '\\') c = '/';
#endif
    return p;
}

bool isAbsolutePath(const std::string& p)
{
    return (!p.empty() && (p[0] == '/' || p[0] == '\\')) || (p.size() > 2 && p[1] == ':');
}

const char* const kTextSplit =
    "SPLIT works in the multi-monophonic mode of the stand-alone\n"
    "program. The plugin is polyphonic: for split sounds, use one\n"
    "PROBE per part and route the key ranges in your host.";
const char* const kTextMidi =
    "PROBE receives MIDI from the host on all channels:\n"
    "  note on/off, polyphonic and channel aftertouch,\n"
    "  pitch wheel (range set with RPN 0, default 2 semitones),\n"
    "  CC1 modulation wheel (CTL1), CC5 portamento time,\n"
    "  CC7 volume, CC10 pan, CC64 sustain pedal,\n"
    "  CC120 all sound off, CC121 reset controllers, CC123 all notes off.\n"
    "Every control of the panel is also a host automation parameter.";
const char* const kTextExit =
    "PROBE is running inside your host.\n"
    "Close the plugin window to leave the editor.";

} // namespace

// =====================================================================================================================

class ProbeUI : public UI, public probe::gui::HostIface, public probe::gui::SeqHostIface
{
public:
    ProbeUI()
        // DPF already creates the window at the screen's scale; its "automatically scale" option would
        // scale it a second time (225 % instead of 150 % on a 150 % screen), so the constraints are set below
        : UI(Gui::kWidth, Gui::kHeight, false),
          fPlugin(static_cast<ProbePlugin*>(getPluginInstancePointer()))
    {
        fGui = new Gui(this);

        fProgramNames.push_back("Init (new sound)");
        for (int i = 0; i < factorySoundCount(); i++) fProgramNames.push_back(factorySound(i).name);

        {
            std::vector<std::string> morphs;
            for (int i = 0; i < factoryMorphCount(); i++) morphs.push_back(factoryMorph(i).name);
            fGui->setMorphNames(morphs);
        }
        // look of the panel: the user's saved preferences, else what the project stored
        UiPrefs prefs;
        fGlobalPrefs = readGlobalPrefs(prefs, *fGui);
        if (!fGlobalPrefs && fPlugin != nullptr) {
            parsePrefs(fPlugin->uiGetOptions(), prefs);
            if (prefs.bg.empty()) prefs.bg = fPlugin->uiGetBackground().buffer();
        }
        applyPrefs(prefs);

        // Window size: the panel's aspect ratio, and 1:1 as the smallest size (also on scaled screens), so
        // every pixel-exact zoom of the size menu can be reached.
        setGeometryConstraints(Gui::kWidth, Gui::kHeight, true, false, false);
        // The remembered size is requested once the editor runs: hosts ask for the size before the editor
        // exists (DPF answers with the default), so it has to go through a normal resize request.
        fZoomRestore = prefs.zoom;
        fZoomLimit = screenZoomLimit();
        fGui->setZoom(layoutScale(), fZoomLimit);

        if (fPlugin != nullptr) {
            fSerial = fPlugin->uiPatchSerial();
            refreshPatch();
            for (int i = 0; i < kParamCount; i++)
                if (!isPatchParam(i)) fGui->setParamValue(i, (int)std::lround(fPlugin->uiParamValue(i)));
            fSeqSerialSeen = fPlugin->uiSeqSerial();
            fSeqDoc = fPlugin->uiSeqDoc();
            reportMissingSamples();
        }
        fLastTick = std::chrono::steady_clock::now();
    }

    ~ProbeUI() override
    {
        if (fZoomSavePending) saveZoom();
        if (fWav.isOpen()) stopRecording(false);
        delete fGui;
        if (fTexture != 0) glDeleteTextures(1, &fTexture);
    }

protected:
    // -----------------------------------------------------------------------------------------------------------------
    // host -> UI

    void uiFocus(bool focus, DGL_NAMESPACE::CrossingMode) override
    {
        if (!focus && fGui) fGui->finishGestures();
    }

    void parameterChanged(uint32_t index, float value) override
    {
        if (index >= (uint32_t)kParamCount || !std::isfinite(value)) return;
        // the PARM preferences are not host-settable: the panel shows the plugin's own value
        if (isGlobalPrefKind(paramInfo((int)index).kind)) {
            if (fPlugin != nullptr) fGui->setParamValue((int)index, (int)std::lround(fPlugin->uiParamValue((int)index)), probe::gui::kFromWrapper);
            if (fGui->needsRepaint()) repaint();
            return;
        }
        fGui->setParamValue((int)index, (int)std::lround(value), probe::gui::kFromHost);
        if (fGui->needsRepaint()) repaint();
    }

    void programLoaded(uint32_t index) override
    {
        fCurrentProgram = (int)index;
        if (fPlugin != nullptr) {
            fSerial = fPlugin->uiPatchSerial();
            refreshPatch();
        }
        repaint();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (std::strcmp(key, "name") == 0) {
            fGui->setSoundName(value);
            repaint();
            return;
        }
        // panel look stored in a project: only used while the user has no saved preferences
        if (fGlobalPrefs) return;
        if (std::strcmp(key, "ui_background") == 0) {
            if (value[0] != 0 && fGui->backgroundName() != value) { fGui->setBackground(value); repaint(); }
        } else if (std::strcmp(key, "ui_options") == 0) {
            UiPrefs p = currentPrefs();
            if (parsePrefs(value, p)) { applyPrefs(p); repaint(); }
        }
    }

    UiPrefs currentPrefs() const
    {
        UiPrefs p;
        p.led = fGui->ledDisplays();
        p.draw = fGui->drawHarmonics();
        p.ctx = fGui->contextMenus();
        p.matrix = fGui->matrixEnabled();
        p.bg = fGui->backgroundName();
        p.theme = fGui->theme.serialize();
        // Remember the requested zoom if the host only rounded its dimensions.
        // Recomputing from a rounded 125% window on every open gradually shrinks it.
        p.zoom = atRequestedSize(getWindow().getSize()) ? fRequestedZoom
            : std::clamp((int)std::lround(layoutScale() * 1000.0), kZoomMin, kZoomMax);
        return p;
    }

    void applyPrefs(const UiPrefs& p)
    {
        fGui->setContextMenus(p.ctx);
        fGui->setMatrixEnabled(p.matrix);
        fGui->setOptions(p.led, p.draw);
        probe::gui::Theme t;
        if (!p.theme.empty() && t.parse(p.theme)) fGui->setTheme(t, false);
        else fGui->setTheme(probe::gui::Theme(), false);
        if (!p.bg.empty() && p.bg != fGui->backgroundName()) fGui->setBackground(p.bg);
    }

    void applyEngineSettings(const EngineSettings& es)
    {
        if (!writeEngineSettings(es)) fGui->setStatus("The settings could not be saved");
        publishGlobalPrefs(es);
        if (fPlugin != nullptr) fPlugin->uiSetGlobalPrefs(es);
    }

    void savePrefs()
    {
        const UiPrefs p = currentPrefs();
        setState("ui_options", prefsString(p, false).c_str());
        setState("ui_background", p.bg.c_str());
        if (writeGlobalPrefs(p)) fGlobalPrefs = true;
        fZoomSavePending = false;
    }

    // the window size only goes to the settings file (it belongs to the screen, not to the project)
    void saveZoom()
    {
        fZoomSavePending = false;
        if (writeGlobalPrefs(currentPrefs())) fGlobalPrefs = true;
    }

    // -----------------------------------------------------------------------------------------------------------------
    // window size: zoom = window pixels per panel pixel. Whole zooms are pixel-exact.

    static constexpr double kMaxZoomAny = 8.0;

    // Largest zoom whose window fits the screen, including partial steps (0 = unknown).
    double screenZoomLimit() const
    {
#ifdef DISTRHO_OS_WINDOWS
        int w = 0, h = 0;
        if (workArea(w, h))
            return std::max(1.0, std::min(kMaxZoomAny, std::min((w - 16) / (double)Gui::kWidth, (h - 64) / (double)Gui::kHeight)));
#endif
        return 0.0;
    }

#ifdef DISTRHO_OS_WINDOWS
    bool workArea(int& w, int& h) const
    {
        HWND view = (HWND)getWindow().getNativeWindowHandle();
        HMONITOR mon = view != nullptr ? MonitorFromWindow(view, MONITOR_DEFAULTTONEAREST)
                                       : MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (mon == nullptr || !GetMonitorInfoW(mon, &mi)) return false;
        w = mi.rcWork.right - mi.rcWork.left;
        h = mi.rcWork.bottom - mi.rcWork.top;
        return w > 0 && h > 0;
    }
#endif

    bool atRequestedSize(const Size<uint>& size) const
    {
        if (!fRequestedZoom) return false;
        const double z = fRequestedZoom / 1000.0;
        // DPF fits the rounded dimensions back to the original aspect ratio.
        const int tolerance = fRequestedZoom % 1000 ? 1 : 0;
        return std::abs((long)size.getWidth() - std::lround(Gui::kWidth * z)) <= tolerance &&
               std::abs((long)size.getHeight() - std::lround(Gui::kHeight * z)) <= tolerance;
    }

    void requestZoom(double z)
    {
        const double limit = screenZoomLimit();
        z = std::clamp(z, 1.0, limit > 0 ? limit : kMaxZoomAny);
        const uint w = (uint)std::lround(Gui::kWidth * z), h = (uint)std::lround(Gui::kHeight * z);
        if (fSizing) {                                              // nothing new during a drag
            const Size<uint> cur = getWindow().getSize();
            if ((w == fZoomReqW && h == fZoomReqH) || (fZoomReqW == 0 && w == cur.getWidth() && h == cur.getHeight())) return;
        }
        fRequestedZoom = (int)std::lround(z * 1000.0);
        fZoomReqW = w;
        fZoomReqH = h;
        fZoomRetries = 3;
        fZoomRetryMs = 0;
        setSize(w, h);
    }

    // the grip: the panel's corner follows the pointer along the panel's diagonal (least squares onto the
    // aspect ratio); whole zooms catch the corner within a few pixels so the exact sizes are easy to hit
    void sizeDragTo(double px, double py)
    {
        const double cw = Gui::kWidth * fSizeZ0 + (px - fSizeX0), chh = Gui::kHeight * fSizeZ0 + (py - fSizeY0);
        double z = (cw * Gui::kWidth + chh * Gui::kHeight) / (double)(Gui::kWidth * Gui::kWidth + Gui::kHeight * Gui::kHeight);
        const double k = std::round(z);
        if (k >= 1.0 && std::fabs(z - k) * Gui::kWidth <= 8.0) z = k;
        requestZoom(z);
    }

    void endSizing()
    {
        fSizing = false;
        fZoomSavePending = true;
        fSettleMs = 0;
        fCursor = -1;   // let the panel choose the cursor again
    }

    void uiIdle() override
    {
        const auto now = std::chrono::steady_clock::now();
        int ms = (int)std::chrono::duration_cast<std::chrono::milliseconds>(now - fLastTick).count();
        if (ms > 0) fLastTick += std::chrono::milliseconds(ms);
        ms = std::max(0, std::min(ms, 1000));

        if (fPlugin != nullptr) {
            const uint32_t serial = fPlugin->uiPatchSerial();
            if (serial != fSerial) { fSerial = serial; refreshPatch(); }
            const uint32_t seqSerial = fPlugin->uiSeqSerial();
            if (seqSerial != fSeqSerialSeen) {             // a project was loaded: its sequence
                fSeqSerialSeen = seqSerial;
                fSeqDoc = fPlugin->uiSeqDoc();
                reportMissingSamples();
                if (fGui->sequencer() != nullptr) fGui->sequencer()->docReplaced();
                fGui->requestRepaint();
            }
            if (fGui->sequencer() != nullptr) fGui->sequencer()->setStatus(fPlugin->uiSeqStatus());
            // PARM preferences changed in another PROBE of this process
            for (const int i : {(int)kParamLowLatency, (int)kParamOutputClip, (int)kParamDelayGlide, (int)kParamDcBlock}) {
                const int v = (int)std::lround(fPlugin->uiParamValue(i));
                if (v != fGui->paramValue(i)) fGui->setParamValue(i, v, probe::gui::kFromWrapper);
            }
            fGui->setCommandLed(4, fGui->sequencerOpen());
            fGui->setLeds(fPlugin->uiLeds(), fPlugin->uiTakePeak());
            uint32_t held[4];
            fPlugin->uiHeldNotes(held);
            fGui->setExternalNotes(held);
        }
#ifdef DISTRHO_OS_WINDOWS
        if (fNative != nullptr && fNative->done.load(std::memory_order_acquire)) {
            const std::shared_ptr<NativeDialog> st = fNative;
            fNative.reset();
            const int purpose = fPurpose;
            fPurpose = kPurposeNone;
            if (st->ok && !st->result.empty()) fileChosen(purpose, narrow(st->result));
        }
#endif
#ifdef DISTRHO_OS_WINDOWS
        // a drag whose button-up went to another window (focus taken by the host, capture lost):
        // without this the control would keep following the pointer
        if (fGui->dragActive() || fSizing) {
            const int vk = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
            if ((GetAsyncKeyState(vk) & 0x8000) == 0) {
                if (fSizing) endSizing();
                else fGui->cancelDrag();
            }
        }
#endif
        idleZoom(ms);
        if (fWav.isOpen()) {
            drainRecording();
            if (fWav.hasFailed()) { stopRecording(true); repaint(); return; }
            fFlashMs += ms;
            fGui->setCommandLed(3, (fFlashMs / 350) % 2 == 0);
        }
        fGui->idle(ms);
        if (fGui->needsRepaint()) repaint();
    }

    void idleZoom(int ms)
    {
        fUptimeMs = std::min(fUptimeMs + ms, 1 << 30);
        if (fZoomRestore >= kZoomMin) {
            requestZoom(fZoomRestore / 1000.0);
            fZoomRetries = 8;            // VST3 hosts ignore a request made while they set the first size
            fZoomRestore = 0;
            fFirstIdle = false;
        } else if (fFirstIdle) {
            // On a scaled screen the window is larger than the 789 x 466 that DPF reports to CLAP hosts before
            // the editor exists: ask once for the real size so the host's window matches.
            fFirstIdle = false;
            const Size<uint> sz0 = getWindow().getSize();
            if (sz0.getWidth() != (uint)Gui::kWidth || sz0.getHeight() != (uint)Gui::kHeight) setSize(sz0.getWidth(), sz0.getHeight());
        }
        const Size<uint> sz = getWindow().getSize();
        const bool changed = sz.getWidth() != fLastW || sz.getHeight() != fLastH;
        if (changed) {
            fLastW = sz.getWidth();
            fLastH = sz.getHeight();
            fSettleMs = 0;
            // the user resized the host's window frame (after the editor has opened): remember it
            if (fUptimeMs > 1500 && !fSizing) fZoomSavePending = true;
        }
        // a size request the host did not apply (VST3 hosts ignore one made while they resize): ask again
        if (fZoomReqW != 0) {
            fZoomRetryMs += ms;
            if (atRequestedSize(sz)) fZoomReqW = fZoomReqH = 0;
            else if (fSizing || fZoomRetryMs < 600) {}           // give the host time to apply it
            else if (fZoomRetries > 0) { fZoomRetries--; fZoomRetryMs = 0; setSize(fZoomReqW, fZoomReqH); }
            else fZoomReqW = fZoomReqH = 0;
        }
        fScreenMs += ms;
        if (changed || fScreenMs >= 2000) { fScreenMs = 0; fZoomLimit = screenZoomLimit(); }
        fGui->setZoom(layoutScale(), fZoomLimit);
        if (fZoomSavePending && !fSizing && !changed) {
            fSettleMs += ms;
            if (fSettleMs >= 400) saveZoom();
        }
    }

    void uiFileBrowserSelected(const char* filename) override
    {
        const int purpose = fPurpose;
        fPurpose = kPurposeNone;
        if (filename != nullptr && filename[0] != '\0') fileChosen(purpose, filename);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // drawing

    void onDisplay() override
    {
        GLint vp[4] = {0, 0, 0, 0};
        glGetIntegerv(GL_VIEWPORT, vp);
        const int vw = vp[2], vh = vp[3];
        if (vw <= 0 || vh <= 0) return;
        const double s = std::min(vw / (double)Gui::kWidth, vh / (double)Gui::kHeight);
        fGui->setZoom(s, fZoomLimit);

        if (fMaxTexture == 0) {
            GLint m = 0;
            glGetIntegerv(GL_MAX_TEXTURE_SIZE, &m);
            fMaxTexture = m >= 1024 ? m : 1024;
        }
        const bool smart = fGui->smartPixels() && s > 1.0 && std::fabs(s - std::round(s)) >= 1e-6;
        const bool filtered = smart && fPixelFilter.available();
        // Older fixed-function drivers can approximate the same effect by first
        // doubling the bitmap, then interpolating. Bound this fallback to 2x.
        const int k = smart && !filtered && fMaxTexture >= 2048 ? 2 : 1;
        if (fGui->needsRepaint() || !fTextureValid || k != fTextureScale) upload(fGui->render(), k);

        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0.0, (double)vw, (double)vh, 0.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        const GLboolean blend = glIsEnabled(GL_BLEND);
        glDisable(GL_BLEND);
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, fTexture);
        const GLint filter = smart ? GL_LINEAR : GL_NEAREST;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        if (filtered) fPixelFilter.begin(fTextureW, fTextureH, s);
        const double dw = Gui::kWidth * s, dh = Gui::kHeight * s;
        const double u = (double)fImageW / fTextureW, v = (double)fImageH / fTextureH;
        glBegin(GL_QUADS);
        glTexCoord2d(0.0, 0.0); glVertex2d(0.0, 0.0);
        glTexCoord2d(u, 0.0);   glVertex2d(dw, 0.0);
        glTexCoord2d(u, v);     glVertex2d(dw, dh);
        glTexCoord2d(0.0, v);   glVertex2d(0.0, dh);
        glEnd();
        if (filtered) fPixelFilter.end();
        glBindTexture(GL_TEXTURE_2D, 0);
        glDisable(GL_TEXTURE_2D);

        if (blend) glEnable(GL_BLEND);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
#ifdef PROBE_TEST_HOOKS
        testDumpFrame(vw, vh);
#endif
    }

#ifdef PROBE_TEST_HOOKS
    // automated tests: the OpenGL renderer once, and every drawn frame read back from the GL back buffer into
    // $PROBE_TEST_GLDUMP.ppm (what the window shows, independent of how a test captures the screen)
    int fTestFrames = 0;
    void testDumpFrame(int vw, int vh)
    {
        const char* const prefix = std::getenv("PROBE_TEST_GLDUMP");
        if (prefix == nullptr || prefix[0] == '\0') return;
        if (fTestFrames++ == 0) {
            const GLubyte* vendor = glGetString(GL_VENDOR);
            const GLubyte* renderer = glGetString(GL_RENDERER);
            const GLubyte* version = glGetString(GL_VERSION);
            std::printf("[gl] %s | %s | %s | viewport %d x %d, window %u x %u, scale %.2f\n",
                        vendor ? (const char*)vendor : "?", renderer ? (const char*)renderer : "?",
                        version ? (const char*)version : "?", vw, vh, getWindow().getWidth(), getWindow().getHeight(),
                        getWindow().getScaleFactor());
            std::fflush(stdout);
        }
        std::vector<uint8_t> px((size_t)vw * vh * 4);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, vw, vh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        const std::string tmp = std::string(prefix) + ".tmp", path = std::string(prefix) + ".ppm";
        if (FILE* const f = std::fopen(tmp.c_str(), "wb")) {
            std::fprintf(f, "P6\n%d %d\n255\n", vw, vh);
            std::vector<uint8_t> row((size_t)vw * 3);
            for (int y = vh - 1; y >= 0; y--) {   // GL rows run bottom-up
                const uint8_t* src = &px[(size_t)y * vw * 4];
                for (int x = 0; x < vw; x++) { row[3 * x] = src[4 * x]; row[3 * x + 1] = src[4 * x + 1]; row[3 * x + 2] = src[4 * x + 2]; }
                std::fwrite(row.data(), 1, row.size(), f);
            }
            std::fclose(f);
            std::rename(tmp.c_str(), path.c_str());
        }
    }
#endif

    // -----------------------------------------------------------------------------------------------------------------
    // input: the top-level widget receives window pixels (DGL only rescales events for sub-widgets),
    // so positions are mapped back to the 789x466 layout with the same factor used for drawing

    double layoutScale() const
    {
        const Size<uint> sz = getWindow().getSize();
        const double s = std::min(sz.getWidth() / (double)Gui::kWidth, sz.getHeight() / (double)Gui::kHeight);
        return s > 0.05 ? s : 1.0;
    }

    // The panel pixel under the centre of this screen pixel, independent of the filter.
    static int toLayout(double v, double s) { return (int)std::floor((std::floor(v) + 0.5) / s); }

    bool onMouse(const MouseEvent& ev) override
    {
#ifdef DISTRHO_OS_MAC
        // Control-click is the Mac's right click (one-button mice, trackpads set to a one-finger click):
        // the press and its release go to the panel as the right button
        uint button = ev.button;
        if (ev.press && button == 1) fCtrlClick = (ev.mod & kModifierControl) != 0;
        if (button == 1 && fCtrlClick) {
            button = 2;
            if (!ev.press) fCtrlClick = false;
        }
#else
        const uint button = ev.button;
#endif
        const double s = layoutScale();
        const int x = toLayout(ev.pos.getX(), s), y = toLayout(ev.pos.getY(), s);
        if (fSizing) {
            // the grip holds the mouse until its button comes up (any other press also ends it)
            if (button == 1 || ev.press) { endSizing(); afterInput(); }
            if (ev.press || button == 1) return true;
        }
        if (ev.press && button == 1 && fGui->zoomGripAt(x, y, true)) {
            fGui->closeMenu();           // a press on the grip also dismisses an open menu
            if (fGui->dragActive()) fGui->cancelDrag();
            fSizing = true;
            fSizeX0 = ev.pos.getX();
            fSizeY0 = ev.pos.getY();
            fSizeZ0 = s;
            fZoomReqW = fZoomReqH = 0;
            setCursor(kMouseCursorUpLeftDownRight);
            fCursor = 5;
            return true;
        }
        if (ev.press) fGui->mouseDown(x, y, (int)button, mods(ev.mod));
        else fGui->mouseUp(x, y, (int)button, mods(ev.mod));
        afterInput();
        return true;
    }

    bool onMotion(const MotionEvent& ev) override
    {
        if (fSizing) { sizeDragTo(ev.pos.getX(), ev.pos.getY()); return true; }
        const double s = layoutScale();
        fGui->mouseMove(toLayout(ev.pos.getX(), s), toLayout(ev.pos.getY(), s), mods(ev.mod));
        afterInput();
        return true;
    }

    bool onScroll(const ScrollEvent& ev) override
    {
        int steps = 0;
        switch (ev.direction) {
        case kScrollUp: steps = 1; break;
        case kScrollDown: steps = -1; break;
        case kScrollSmooth:
            fScrollAcc += ev.delta.getY();
            while (fScrollAcc >= 1.0) { steps++; fScrollAcc -= 1.0; }
            while (fScrollAcc <= -1.0) { steps--; fScrollAcc += 1.0; }
            break;
        default: break;
        }
        const double s = layoutScale();
        const int x = toLayout(ev.pos.getX(), s), y = toLayout(ev.pos.getY(), s);
        for (int i = 0; i < std::abs(steps); i++) fGui->wheel(x, y, steps > 0 ? 1.0f : -1.0f, mods(ev.mod));
        afterInput();
        return steps != 0 || ev.direction == kScrollSmooth;
    }

    // -----------------------------------------------------------------------------------------------------------------
    // probe::gui::HostIface

    void editParam(int index, bool started) override
    {
        if (index >= 0 && index < kParamCount) editParameter((uint32_t)index, started);
    }

    void setParam(int index, int value) override
    {
        if (index >= 0 && index < kParamCount) setParameterValue((uint32_t)index, (float)value);
    }

    // VST2 / VST3 hand the editor's values to the plugin directly (and to the host, which passes them on
    // to the plugin again later); the plugin's value is the one the engine uses. CLAP queues the editor's
    // values for the audio thread, so there the plugin's value can still be the previous one.
    double delayTempo() const override { return fPlugin ? fPlugin->uiHostTempo() : 0.0; }

    int engineParamValue(int index) const override
    {
        if (fPlugin == nullptr || index < 0 || index >= kParamCount || fClap) return kParamUnknown;
        return (int)std::lround(fPlugin->uiParamValue(index));
    }

    void sendMidi(uint8_t s, uint8_t d1, uint8_t d2) override
    {
        if (fPlugin != nullptr) fPlugin->uiSendMidi(s, d1, d2);
    }

    void setMwaBlock(int block, const int32_t* data) override
    {
        if (fPlugin != nullptr) fPlugin->uiSetMwaBlock(block, data);
    }

    void setSoundName(const std::string& name) override
    {
        setState("name", name.c_str());
        fGui->setSoundName(name);
    }

    void command(int cmd) override
    {
        using namespace probe::gui;
        switch (cmd) {
        case kCmdNew: {
            Patch p;
            p.setDefault();
            p.name = "Untitled";
            loadPatchFromUi(p, 0, true);
            break;
        }
        case kCmdLoad: {
            std::vector<std::string> items;
            items.push_back("Open a sound file (.psf)...");
            for (const std::string& n : fProgramNames) items.push_back(n);
            fGui->openList("LOAD", items, -1, kCmdLoadPick, true);
            break;
        }
        case kCmdSave:
            startFileDialog(kPurposeSaveSound, true, "SAVE sound", "PROBE sound", "psf",
                            safeFileName(fPlugin ? fPlugin->uiGetName() : std::string("Untitled")) + ".psf");
            break;
        case kCmdWave:
            if (fWav.isOpen()) stopRecording(true);
            else startFileDialog(kPurposeWave, true, "WAVE - record the output", "Wave file", "wav", "probe.wav");
            break;
        case kCmdSeq: fGui->toggleSequencer(this, &fSeqDoc); break;
        case kCmdSplit: fGui->openMessage("SPLIT", kTextSplit); break;
        case kCmdParm:
            fGui->openSettings();
            break;
        case kCmdEngineSettings: {
            // the PARM settings chosen here are the defaults of every new PROBE; the preferences (host
            // buffer, clip, delay smoothing, DC protection) apply to every PROBE at once
            EngineSettings es;
            es.polyphony = fGui->paramValue(kParamPolyphony);
            es.lowLatency = fGui->paramValue(kParamLowLatency) != 0;
            es.outputClip = fGui->paramValue(kParamOutputClip) != 0;
            es.delayGlide = fGui->paramValue(kParamDelayGlide) != 0;
            es.vcoPan = fGui->paramValue(kParamVcoPanOn) != 0;
            es.dcBlock = fGui->paramValue(kParamDcBlock) != 0;
            es.arpHost = fGui->paramValue(kParamArpSync) != 0;
            es.polyMode = fGui->paramValue(kParamPolyMode) != 0;
            applyEngineSettings(es);
            break;
        }
        case kCmdResetSettings: {
            // PARM "Reset to defaults": a fresh installation's settings and panel options (the theme and
            // the window size stay)
            const EngineSettings es;
            const int perInstance[4][2] = {{kParamPolyphony, es.polyphony}, {kParamVcoPanOn, es.vcoPan ? 1 : 0},
                                           {kParamArpSync, es.arpHost ? 1 : 0}, {kParamPolyMode, es.polyMode ? 1 : 0}};
            for (const auto& pv : perInstance) {
                if (fGui->paramValue(pv[0]) == pv[1]) continue;
                fGui->editValue(pv[0], pv[1]);
            }
            fGui->setVcoPanUi(es.vcoPan);
            for (const int i : {(int)kParamLowLatency, (int)kParamOutputClip, (int)kParamDelayGlide, (int)kParamDcBlock}) {
                const int v = i == kParamLowLatency ? es.lowLatency : i == kParamOutputClip ? es.outputClip
                            : i == kParamDelayGlide ? es.delayGlide : es.dcBlock;
                fGui->setParamValue(i, v ? 1 : 0, kFromWrapper);
            }
            applyEngineSettings(es);
            UiPrefs p = currentPrefs();
            p.led = false; p.draw = false; p.ctx = false; p.matrix = false; p.bg = "default";
            applyPrefs(p);
            savePrefs();
            break;
        }
        case kCmdUiOptions:
            savePrefs();
            break;
        case kCmdSmartPixels:
            if (!mergeSettings({{"smartpixels", fGui->smartPixels() ? "1" : "0"}}))
                fGui->setStatus("Pixel scaling changed, but could not be saved");
            break;
        case kCmdMidi: fGui->openMessage("MIDI", kTextMidi); break;
        case kCmdExit:
            if (!fGui->closeOverlays()) fGui->openMessage("EXIT", kTextExit);
            break;
        case kCmdPanic:
            if (fPlugin != nullptr) fPlugin->uiPanic();
            fGui->clearKeyboard();
            break;
        case kCmdBrowse:
            fGui->setFactoryList(fProgramNames, fCurrentProgram);
            fGui->openSoundList();
            break;
        case kCmdMorphLoad: {
            std::vector<std::string> items;
            for (int i = 0; i < factoryMorphCount(); i++) items.push_back(factoryMorph(i).name);
            items.push_back("Open a harmonics file (.pmf)...");
            fGui->openList("LOAD harmonics", items, -1, kCmdMorphPick, true);
            break;
        }
        case kCmdFftIn:
            if (fGui->additiveOpen())
                startFileDialog(kPurposeFftIn, false, "FFT IN - analyse a sample", "Waves Files", "wav", "");
            break;
        case kCmdMorphSave:
            if (fGui->additiveOpen())
                startFileDialog(kPurposeSavePmf, true, "SAVE harmonics", "PROBE harmonics", "pmf",
                                safeFileName(fGui->additiveTitle()) + ".pmf");
            break;
        case kCmdSettingsOk:
            break;
        default:
            if (cmd > kCmdZoom && cmd <= kCmdZoom + 800) {
                requestZoom((cmd - kCmdZoom) / 100.0);
                fZoomSavePending = true;
                fSettleMs = 0;
            } else if (cmd >= kCmdBackground && cmd < kCmdBackground + 1000) {
                savePrefs();   // the background is already set on the panel
            } else if (cmd >= kCmdLoadFactory && cmd < kCmdLoadFactory + 1000) {
                loadProgramFromUi(cmd - kCmdLoadFactory);
            } else if (cmd >= kCmdMorphPick && cmd < kCmdMorphPick + 1000) {
                const int i = cmd - kCmdMorphPick;
                if (i < factoryMorphCount()) fGui->additiveLoadPmf(factoryMorph(i).data, factoryMorph(i).size);
                else startFileDialog(kPurposeLoadPmf, false, "LOAD harmonics", "PROBE harmonics", "pmf", "");
            } else if (cmd >= kCmdLoadPick && cmd < kCmdLoadPick + 1000) {
                const int i = cmd - kCmdLoadPick;
                if (i == 0) startFileDialog(kPurposeLoadSound, false, "LOAD sound", "PROBE sound", "psf", "");
                else loadProgramFromUi(i - 1);
            } else if (cmd >= kCmdSeqSongPick && cmd < kCmdSeqPickEnd) {
                seqPick(cmd);
            }
            break;
        }
        if (fGui->needsRepaint()) repaint();
    }

    // -----------------------------------------------------------------------------------------------------------------
    // probe::gui::SeqHostIface (the sequencer window)

    void reportMissingSamples()
    {
        for (int t = 0; t < seq::kTracks; ++t)
            if (fSeqDoc.song.tracks[t].type == 1 && !fSeqDoc.samples[t] && !fSeqDoc.names[t].empty()) {
                fGui->setStatus("Missing WAV on track " + std::to_string(t + 1) + " - right-click in SEQ to reassign");
                return;
            }
    }

    void seqEdited() override
    {
        if (fPlugin != nullptr) fPlugin->uiSeqSet(fSeqDoc);
    }

    void seqCommand(int cmd, int arg) override
    {
        if (fPlugin != nullptr) fPlugin->uiSeqCommand(cmd, arg);
    }

    SeqStatus seqStatus() const override
    {
        return fPlugin != nullptr ? fPlugin->uiSeqStatus() : SeqStatus();
    }

    void seqAction(int action, int track) override
    {
        using namespace probe::gui;
        fSeqTrack = track;
        switch (action) {
        case kSeqActLoad: {
            std::vector<std::string> items;
            items.push_back("Open a song file (.psq)...");
            for (int i = 0; i < demoSongCount(); i++) items.push_back(std::string("Demo: ") + demoSongName(i));
            fGui->openList("LOAD song", items, -1, kCmdSeqSongPick, true);
            break;
        }
        case kSeqActSave:
            startFileDialog(kPurposeSaveSong, true, "SAVE song", "PROBE song", "psq",
                            safeFileName(fSeqDoc.fileName.empty() ? std::string("song") : baseName(fSeqDoc.fileName, true)) + ".psq");
            break;
        case kSeqActAssignSample: {
            std::vector<std::string> items;
            items.push_back("Open a sample file (.wav)...");
            for (int i = 0; i < seq::builtinSampleCount(); i++) items.push_back(seq::builtinSampleName(i));
            int cur = -1;
            if (track >= 0 && track < seq::kTracks) {
                const int b = seq::findBuiltinSample(fSeqDoc.names[track]);
                if (b >= 0 && !fSeqDoc.sampleFiles[track]) cur = b + 1;
            }
            fGui->openList("Assign sample", items, cur, kCmdSeqSamplePick, true);
            break;
        }
        case kSeqActAssignSound: {
            std::vector<std::string> items;
            items.push_back("Open a sound file (.psf)...");
            for (int i = 0; i < factorySoundCount(); i++) items.push_back(factorySound(i).name);
            fGui->openList("Assign sound", items, -1, kCmdSeqSoundPick, true);
            break;
        }
        default: break;
        }
        if (fGui->needsRepaint()) repaint();
    }

    void seqPick(int cmd)
    {
        if (cmd >= kCmdSeqSongPick && cmd < kCmdSeqSamplePick) {
            const int i = cmd - kCmdSeqSongPick;
            if (i == 0) { startFileDialog(kPurposeLoadSong, false, "LOAD song", "PROBE song", "psq", ""); return; }
            const uint8_t* data = nullptr;
            size_t size = 0;
            if (demoSongData(i - 1, data, size)) loadSong(data, size, std::string(), std::string(demoSongName(i - 1)) + ".psq");
        } else if (cmd >= kCmdSeqSamplePick && cmd < kCmdSeqSoundPick) {
            const int i = cmd - kCmdSeqSamplePick;
            if (i == 0) { startFileDialog(kPurposeAssignSample, false, "Assign sample", "Waves Files", "wav", ""); return; }
            const int t = fSeqTrack;
            if (t < 0 || t >= seq::kTracks) return;
            const std::string name = seq::builtinSampleName(i - 1);
            std::shared_ptr<const seq::Sample> smp = builtinSampleFor(name);
            if (!smp) { fGui->openMessage("Assign sample", "The sample could not be read."); return; }
            fSeqDoc.names[t] = fSeqDoc.sampleNames[t] = name;
            fSeqDoc.samples[t] = smp;
            fSeqDoc.sampleFiles[t].reset();
            fSeqDoc.samplePaths[t].clear();
            fSeqDoc.song.tracks[t].type = 1;
            seqEdited();
        } else {
            const int i = cmd - kCmdSeqSoundPick;
            if (i == 0) { startFileDialog(kPurposeAssignSound, false, "Assign sound", "PROBE sound", "psf", ""); return; }
            if (i - 1 >= factorySoundCount()) return;
            const FactoryItem& it = factorySound(i - 1);
            Patch p;
            if (!p.loadPSF(it.data, it.size, nullptr)) return;
            p.name = it.name;
            assignSound(fSeqTrack, p);
        }
        fGui->requestRepaint();
    }

    // a sound for a synth track: tab 1 is the panel's sound; a track without a tab gets a free one
    void assignSound(int t, const Patch& p, bool confirmed = false)
    {
        if (t < 0 || t >= seq::kTracks) return;
        seq::Song& sg = fSeqDoc.song;
        if (sg.tracks[t].type < 2) {
            int tab = 0;
            for (int k = 2; k <= seq::kTabs && tab == 0; k++) {
                bool used = false;
                for (int u = 0; u < seq::kTracks; u++) used = used || sg.tracks[u].type == k + 1;
                if (!used) tab = k;
            }
            if (tab == 0) {
                fGui->openMessage("Assign sound", "All synth tabs are assigned.\nChoose an existing tab on the track first.");
                return;
            }
            if (sg.tracks[t].type == 1) fSeqDoc.sampleNames[t] = fSeqDoc.names[t];
            sg.tracks[t].type = (int16_t)(tab + 1);
        }
        const int tab = sg.tracks[t].type - 1;
        if (!confirmed) {
            std::string other;
            for (int u = 0; u < seq::kTracks; ++u)
                if (u != t && sg.tracks[u].type == tab + 1)
                    other += " " + std::to_string(u + 1);
            if (!other.empty()) {
                using probe::gui::MenuItem;
                MenuItem yes, no;
                yes.text = "Replace sound on tab " + std::to_string(tab); yes.id = 1;
                no.text = "Cancel"; no.id = 0;
                fGui->openMenu(150, 130, {MenuItem::head("Also used by tracks" + other), yes, no},
                               [this, t, p, tab, serial = fSeqSerialSeen](int id) {
                    if (id == 1 && fPlugin && fPlugin->uiSeqSerial() == serial &&
                        fSeqDoc.song.tracks[t].type == tab + 1) assignSound(t, p, true);
                });
                return;
            }
        }
        const std::string fileName = p.name + ".psf";
        for (int u = 0; u < seq::kTracks; u++)
            if (sg.tracks[u].type == tab + 1) fSeqDoc.names[u] = fileName;
        if (tab == 1) {
            seqEdited();
            loadPatchFromUi(p, -1);                   // tab 1 plays the panel: the sound goes there
        } else {
            fSeqDoc.tabs[tab] = p;
            fSeqDoc.tabLoaded[tab] = true;
            fSeqDoc.tabGen[tab]++;
            seqEdited();
        }
    }

    // a .psq: the song, its samples (built-in kits, else files next to the song) and its sounds
    void loadSong(const uint8_t* data, size_t size, const std::string& path, const std::string& displayName)
    {
        if (fPlugin == nullptr) return;
        seq::Song song;
        std::string names[seq::kTracks], err;
        if (!seq::loadPSQ(data, size, song, names, &err)) {
            fGui->openMessage("LOAD", "This file is not a PROBE song (.psq)." + (err.empty() ? std::string() : "\n" + err));
            return;
        }
        fPlugin->uiSeqCommand(kSeqCmdPlay, 0);
        SeqDoc d = fSeqDoc;
        d.clearAll();                                   // (keeps counting the tab generations)
        d.song = song;
        for (int t = 0; t < seq::kTracks; t++) d.names[t] = names[t];
        const std::string dir = dirName(path);
        std::string found;                              // the path findFile read
        auto findFile = [&](const std::string& name, const char* folder, std::vector<uint8_t>& out) {
            if (name.empty()) return false;
            const std::string n = toNativeSeparators(name);
            std::vector<std::string> tries;
            if (isNetworkPath(n)) return false;         // (a song file never makes PROBE contact a server)
            if (isAbsolutePath(n)) tries.push_back(n);
            if (!dir.empty()) {
                const std::string sep = dir.find('\\') != std::string::npos ? "\\" : "/";
                tries.push_back(dir + sep + n);
                tries.push_back(dir + sep + ".." + sep + folder + sep + n);
                tries.push_back(dir + sep + folder + sep + n);
                tries.push_back(dir + sep + baseName(n, false));
            }
            for (const std::string& f : tries)
                if (readFile(f, out)) { found = f; return true; }
            return false;
        };
        std::vector<std::string> missing;
        Patch tab1;
        bool haveTab1 = false;
        for (int t = 0; t < seq::kTracks; t++) {
            const int type = song.tracks[t].type;
            const std::string& name = names[t];
            if (type == 1) {
                d.sampleNames[t] = name;
                // A qualified user path must never resolve to a kit by leaf name alone.
                const int kit = seq::findBuiltinSample(name);
                const bool qualified = name.find_first_of("/\\") != std::string::npos;
                if (kit >= 0 && (path.empty() || !qualified || toNativeSeparators(name) == toNativeSeparators(seq::builtinSampleName(kit))))
                    d.samples[t] = builtinSampleFor(name);
                if (!d.samples[t]) {
                    std::vector<uint8_t> file;
                    std::shared_ptr<seq::Sample> smp = std::make_shared<seq::Sample>();
                    if (findFile(name, "Wave", file) && seq::decodeWav(file.data(), file.size(), *smp, nullptr)) {
                        d.samples[t] = smp;
                        d.sampleFiles[t] = std::make_shared<const std::vector<uint8_t>>(std::move(file));
                        d.samplePaths[t] = found;
                    }
                }
                if (!d.samples[t]) { d.samplePaths[t] = name; missing.push_back(name); }
            } else if (type >= 2) {
                const int tab = type - 1;
                Patch p;
                bool ok = (path.empty() || name.find_first_of("/\\") == std::string::npos) && factorySoundFor(name, p);
                if (!ok) {
                    std::vector<uint8_t> file;
                    if (findFile(name, "Sound", file) && p.loadPSF(file.data(), file.size(), nullptr)) {
                        p.name = baseName(name, true);
                        ok = true;
                    }
                }
                if (!ok) { if (!name.empty()) missing.push_back(name); continue; }
                if (tab == 1) { tab1 = p; haveTab1 = true; }
                else { d.tabs[tab] = p; d.tabLoaded[tab] = true; d.tabGen[tab]++; }
            }
        }
        d.fileName = displayName;
        d.pattern = 0;
        d.songStep = 1;
        fSeqDoc = d;
        fPlugin->uiSeqSet(fSeqDoc);
        fPlugin->uiSeqCommand(kSeqCmdPattern, 0);
        fPlugin->uiSeqCommand(kSeqCmdSongStep, 1);
        if (haveTab1) loadPatchFromUi(tab1, -1);       // tab 1 is the panel's sound
        if (fGui->sequencer() != nullptr) fGui->sequencer()->docReplaced();
        if (!missing.empty()) {
            std::string text = "These files of the song were not found:\n";
            for (size_t i = 0; i < missing.size() && i < 8; i++) text += "  " + missing[i] + "\n";
            if (missing.size() > 8) text += "  ...\n";
            text += "Assign them with a right-click on the track.";
            fGui->openMessage("LOAD", text);
        }
        repaint();
    }

private:
    static int mods(uint m)
    {
        int r = 0;
        if (m & kModifierShift) r |= Gui::kModShift;
#ifdef DISTRHO_OS_MAC
        // on the Mac, Command does what Ctrl does on Windows and Linux (Control-click is the right click)
        if (m & kModifierSuper) r |= Gui::kModCtrl;
#else
        if (m & kModifierControl) r |= Gui::kModCtrl;
#endif
        if (m & kModifierAlt) r |= Gui::kModAlt;
        return r;
    }

    void afterInput()
    {
        const int c = fSizing ? 5 : fGui->cursorHint();
        if (c != fCursor) {
            fCursor = c;
            setCursor(c == 1 ? kMouseCursorHand : c == 2 ? kMouseCursorUpDown : c == 3 ? kMouseCursorCrosshair
                      : c == 4 ? kMouseCursorLeftRight : c == 5 ? kMouseCursorUpLeftDownRight : kMouseCursorArrow);
        }
        if (fGui->needsRepaint()) repaint();
    }

    void upload(const probe::gui::Image& img, int k)
    {
        const int iw = img.w * k, ih = img.h * k;
        const int tw = nextPow2(iw + 1), th = nextPow2(ih + 1);
        const int rw = iw + 1, rh = ih + 1;   // one duplicated column/row so filtering never reads past the edge
        fPixels.resize((size_t)rw * rh * 4);
        for (int y = 0; y < rh; y++) {
            const uint32_t* src = &img.px[(size_t)(std::min(y, ih - 1) / k) * img.w];
            uint8_t* row = &fPixels[(size_t)y * rw * 4];
            for (int x = 0; x < rw; x++) {
                const uint32_t p = src[std::min(x, iw - 1) / k];
                row[4 * x + 0] = (uint8_t)(p >> 16);
                row[4 * x + 1] = (uint8_t)(p >> 8);
                row[4 * x + 2] = (uint8_t)p;
                row[4 * x + 3] = 255;
            }
        }
        if (fTexture == 0) glGenTextures(1, &fTexture);
        glBindTexture(GL_TEXTURE_2D, fTexture);
        if (tw != fTextureW || th != fTextureH) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tw, th, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            fTextureW = tw;
            fTextureH = th;
        }
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, fPixels.data());
        glBindTexture(GL_TEXTURE_2D, 0);
        fImageW = iw;
        fImageH = ih;
        fTextureScale = k;
        fTextureValid = true;
    }

    // -----------------------------------------------------------------------------------------------------------------
    // sounds

    void refreshPatch()
    {
        if (fPlugin == nullptr) return;
        const Patch p = fPlugin->currentPatch();
        for (int i = 0; i < kParamCount; i++)
            if (isPatchParam(i)) fGui->setParamValue(i, paramGet(p, i));
        fGui->setPatch(p);
    }

    // NEW / LOAD / bank: the sound goes to the DSP directly and every changed parameter is reported to the host
    void loadPatchFromUi(const Patch& p, int program, bool fullReset = false)
    {
        if (fPlugin == nullptr) return;
        // the values the host knows (the plugin's) and the panel's, before the load
        std::vector<int> before((size_t)kParamCount);
        for (int i = 0; i < kParamCount; i++) before[(size_t)i] = (int)std::lround(fPlugin->uiParamValue(i));
        fPlugin->uiLoadPatch(p, fullReset);
        for (int i = 0; i < kParamCount; i++) {
            if (!isPatchParam(i)) continue;
            const int v = paramGet(p, i);
            // tell the host about every value that changes, so its view never keeps an old one
            bool sent = false;
            if (fGui->paramValue(i) != v || before[(size_t)i] != v) {
                editParameter((uint32_t)i, true);
                setParameterValue((uint32_t)i, (float)v);
                editParameter((uint32_t)i, false);
                sent = true;
            }
            fGui->setParamValue(i, v, sent ? probe::gui::kFromPanel : probe::gui::kFromWrapper);
        }
        setState("name", p.name.c_str());
        fSerial = fPlugin->uiPatchSerial();
        fGui->setPatch(fPlugin->currentPatch());
        if (program >= 0) fCurrentProgram = program;
        repaint();
    }

    void loadProgramFromUi(int program)
    {
        Patch p;
        if (program <= 0) {
            p.setDefault();
            p.name = "Untitled";
            program = 0;
        } else {
            if (program - 1 >= factorySoundCount()) return;
            const FactoryItem& it = factorySound(program - 1);
            std::string err;
            if (!p.loadPSF(it.data, it.size, &err)) return;
            p.name = it.name;
        }
        loadPatchFromUi(p, program);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // files

    void startFileDialog(int purpose, bool saving, const char* title, const char* filterName, const char* ext,
                         const std::string& defaultName)
    {
        if (fPurpose != kPurposeNone) return;   // one dialog at a time
#ifdef PROBE_TEST_HOOKS
        // automated tests: answers for the file dialogs, ';'-separated, consumed in order
        if (const char* const answers = std::getenv("PROBE_TEST_FILES")) {
            std::string all(answers);
            size_t start = 0;
            for (int i = 0; i < fTestAnswer && start != std::string::npos; i++) {
                start = all.find(';', start);
                if (start != std::string::npos) start++;
            }
            fTestAnswer++;
            if (start != std::string::npos) {
                const std::string a = all.substr(start, all.find(';', start) - start);
                if (!a.empty()) fileChosen(purpose, a);
            }
            return;
        }
#endif
#ifdef DISTRHO_OS_WINDOWS
        HWND view = (HWND)getWindow().getNativeWindowHandle();
        HWND owner = view != nullptr ? GetAncestor(view, GA_ROOT) : nullptr;
        fNative = runNativeDialog(owner, saving, title, filterName, ext, defaultName, fLastDir);
        fPurpose = purpose;
#else
        (void)filterName; (void)ext;
        fDefaultName = defaultName;
        FileBrowserOptions opts;
        opts.saving = saving;
        opts.defaultName = fDefaultName.c_str();
        opts.startDir = fLastDir.empty() ? nullptr : fLastDir.c_str();
        opts.title = title;
        if (openFileBrowser(opts)) fPurpose = purpose;
        else fGui->openMessage(title, saving ? "No file dialog for saving is available on this system."
                                             : "The file browser could not be opened.");
#endif
    }

    void fileChosen(int purpose, const std::string& path)
    {
        fLastDir = dirName(path);
        switch (purpose) {
        case kPurposeLoadSound: {
            std::vector<uint8_t> data;
            Patch p;
            std::string err;
            if (!readFile(path, data)) { fGui->openMessage("LOAD", "The file could not be read."); break; }
            if (!p.loadPSF(data.data(), data.size(), &err)) {
                fGui->openMessage("LOAD", "This file is not a PROBE sound (.psf)." + (err.empty() ? std::string() : "\n" + err));
                break;
            }
            p.name = baseName(path, true);
            loadPatchFromUi(p, -1);
            break;
        }
        case kPurposeSaveSound: {
            if (fPlugin == nullptr) break;
            const std::string out = withExtension(path, "psf");
            if (!writeFileReplace(out, fPlugin->currentPatch().savePSF(), out == path)) {
                fGui->openMessage("SAVE", "The sound could not be written to\n" + out);
                break;
            }
            setSoundName(baseName(out, true));
            break;
        }
        case kPurposeLoadPmf: {
            std::vector<uint8_t> data;
            if (!readFile(path, data)) { fGui->openMessage("LOAD", "The file could not be read."); break; }
            fGui->additiveLoadPmf(data.data(), data.size());
            break;
        }
        case kPurposeSavePmf: {
            const std::vector<uint8_t> data = fGui->additiveSavePmf();
            if (data.empty()) break;
            const std::string out = withExtension(path, "pmf");
            if (!writeFileReplace(out, data, out == path)) fGui->openMessage("SAVE", "The harmonics could not be written to\n" + out);
            break;
        }
        case kPurposeWave:
            startRecording(withExtension(path, "wav"), hasExtension(path, "wav"));
            break;
        case kPurposeLoadSong: {
            std::vector<uint8_t> data;
            if (!readFile(path, data)) { fGui->openMessage("LOAD", "The file could not be read."); break; }
            loadSong(data.data(), data.size(), path, baseName(path, false));
            break;
        }
        case kPurposeSaveSong: {
            const std::string out = withExtension(path, "psq");
            if (!writeFileReplace(out, seq::savePSQ(fSeqDoc.song, fSeqDoc.names), out == path)) {
                fGui->openMessage("SAVE", "The song could not be written to\n" + out);
                break;
            }
            fSeqDoc.fileName = baseName(out, false);
            seqEdited();
            break;
        }
        case kPurposeAssignSample: {
            const int t = fSeqTrack;
            if (t < 0 || t >= seq::kTracks) break;
            std::vector<uint8_t> data;
            std::string err;
            if (!readFile(path, data)) { fGui->openMessage("Assign sample", "The file could not be read."); break; }
            std::shared_ptr<seq::Sample> smp = std::make_shared<seq::Sample>();
            if (!seq::decodeWav(data.data(), data.size(), *smp, &err)) {
                fGui->openMessage("Assign sample", "This sample could not be used:\n" + err);
                break;
            }
            fSeqDoc.names[t] = fSeqDoc.sampleNames[t] = path;
            fSeqDoc.samples[t] = smp;
            fSeqDoc.sampleFiles[t] = std::make_shared<const std::vector<uint8_t>>(std::move(data));
            fSeqDoc.samplePaths[t] = path;
            fSeqDoc.song.tracks[t].type = 1;
            seqEdited();
            break;
        }
        case kPurposeAssignSound: {
            std::vector<uint8_t> data;
            Patch p;
            std::string err;
            if (!readFile(path, data)) { fGui->openMessage("Assign sound", "The file could not be read."); break; }
            if (!p.loadPSF(data.data(), data.size(), &err)) {
                fGui->openMessage("Assign sound", "This file is not a PROBE sound (.psf).");
                break;
            }
            p.name = baseName(path, true);
            assignSound(fSeqTrack, p);
            break;
        }
        case kPurposeFftIn: {
            std::vector<uint8_t> data;
            std::vector<int16_t> samples;
            std::string err;
            int rate = 0;
            if (!readFile(path, data)) { fGui->openMessage("FFT IN", "The file could not be read."); break; }
            if (!readWavMono16(data, samples, rate, err)) { fGui->openMessage("FFT IN", err); break; }
            fGui->additiveFftIn(samples.data(), samples.size(), rate);
            break;
        }
        default:
            break;
        }
        if (fGui->needsRepaint()) repaint();
    }

    // -----------------------------------------------------------------------------------------------------------------
    // WAVE recording

    void startRecording(const std::string& path, bool replace)
    {
        if (fPlugin == nullptr) return;
        const int fs = (int)std::lround(fPlugin->uiSampleRate());
        if (!fWav.open(path, fs > 0 ? fs : 44100, replace)) {
            fGui->openMessage("WAVE", "The file could not be created:\n" + path);
            return;
        }
        fWavName = baseName(path, false);
        fFlashMs = 0;
        fRecordDropped = false;
        fPlugin->uiRecordStart();
        fGui->setStatus("Recording " + fWavName);
    }

    void drainRecording()
    {
        if (fPlugin == nullptr) return;
        float buf[2048 * 2];
        for (int guard = 0; guard < 4096; guard++) {
            const uint32_t n = fPlugin->uiRecordRead(buf, 2048);
            if (n == 0) break;
            fWav.write(buf, n);
        }
        if (fPlugin->uiRecordOverflowed()) fRecordDropped = true;
    }

    void stopRecording(bool report)
    {
        if (fPlugin != nullptr) fPlugin->uiRecordStop();
        drainRecording();
        const double secs = fWav.sampleRate() > 0 ? (double)fWav.frames() / fWav.sampleRate() : 0.0;
        const bool saved = fWav.close();
        fGui->setCommandLed(3, false);
        if (report && !saved) {
            fGui->setStatus("Recording was not saved");
            fGui->openMessage("WAVE", "Could not finish " + fWavName + ".\nCheck disk space, the WAV size limit and the final file name.");
        } else if (report) {
            char buf[64];
            std::snprintf(buf, sizeof(buf), " (%.1f s)", secs);
            fGui->setStatus("Saved " + fWavName + buf);
            if (fRecordDropped)
                fGui->openMessage("WAVE", "The editor could not keep up with the audio:\nsome samples are missing in " + fWavName + ".");
        }
        fRecordDropped = false;
    }

    // -----------------------------------------------------------------------------------------------------------------

    ProbePlugin* const fPlugin;
    const bool fClap = std::strcmp(getPluginFormatName(), "CLAP") == 0;
    Gui* fGui = nullptr;
    std::vector<std::string> fProgramNames;
    int fCurrentProgram = -1;
    uint32_t fSerial = 0;
    std::chrono::steady_clock::time_point fLastTick;
    int fCursor = 0;
    double fScrollAcc = 0.0;

    // window size
    bool fSizing = false;               // the size grip holds the mouse
    double fSizeX0 = 0.0, fSizeY0 = 0.0, fSizeZ0 = 1.0;
    uint fZoomReqW = 0, fZoomReqH = 0;  // size asked from the host, until it is applied
    int fRequestedZoom = 0;            // last requested factor in thousandths, before aspect fitting
    int fZoomRetries = 0, fZoomRetryMs = 0;
    uint fLastW = 0, fLastH = 0;
    int fSettleMs = 0, fUptimeMs = 0, fScreenMs = 0;
    double fZoomLimit = 0.0;
    bool fZoomSavePending = false;      // remember the size once it has settled
    int fZoomRestore = 0;               // remembered zoom (1/1000) to request on the first idle
    bool fFirstIdle = true;

    // texture
    probe::gui::PixelFilter fPixelFilter;
    GLuint fTexture = 0;
    int fTextureW = 0, fTextureH = 0, fImageW = 0, fImageH = 0, fTextureScale = 0, fMaxTexture = 0;
#ifdef DISTRHO_OS_MAC
    bool fCtrlClick = false;            // the left button went down with Control: the right click
#endif
    bool fGlobalPrefs = false;          // the user has saved panel preferences (they win over project state)
    bool fTextureValid = false;
    std::vector<uint8_t> fPixels;

    // file dialogs
    int fPurpose = kPurposeNone;
#ifdef PROBE_TEST_HOOKS
    int fTestAnswer = 0;
#endif
    std::string fLastDir, fDefaultName;
#ifdef DISTRHO_OS_WINDOWS
    std::shared_ptr<NativeDialog> fNative;
#endif

    // sequencer: the editor's copy of the document (sent to the plugin after every edit)
    SeqDoc fSeqDoc;
    uint32_t fSeqSerialSeen = 0;
    int fSeqTrack = -1;                 // track of an open sample / sound list or dialog

    // WAVE
    WavWriter fWav;
    std::string fWavName;
    int fFlashMs = 0;
    bool fRecordDropped = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProbeUI)
};

// ---------------------------------------------------------------------------------------------------------------------

UI* createUI()
{
    return new ProbeUI();
}

END_NAMESPACE_DISTRHO

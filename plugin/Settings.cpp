// PROBE 1.5 plugin - the user's settings file (see Settings.h)
#include "Settings.h"
#include "../src/engine/synth.h"

#include <atomic>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
# include <windows.h>
#else
# include <sys/stat.h>
# include <sys/types.h>
# include <unistd.h>
#endif

namespace probe {

#if defined(_WIN32)
static std::wstring widenUtf8(const std::string& s)
{
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w((size_t)n - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
    return w;
}
static std::string narrowUtf8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return std::string();
    std::string s((size_t)n - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, &s[0], n, nullptr, nullptr);
    return s;
}
#endif

FILE* openUtf8(const std::string& path, const char* mode)
{
#if defined(_WIN32)
    return _wfopen(widenUtf8(path).c_str(), widenUtf8(mode).c_str());
#else
    return std::fopen(path.c_str(), mode);
#endif
}

bool readFile(const std::string& path, std::vector<uint8_t>& out, size_t maxBytes)
{
    FILE* const f = openUtf8(path, "rb");
    if (f == nullptr) return false;
    bool ok = std::fseek(f, 0, SEEK_END) == 0;
    const long n = ok ? std::ftell(f) : -1;
    ok = ok && n >= 0 && (size_t)n <= maxBytes && std::fseek(f, 0, SEEK_SET) == 0;
    if (ok) {
        out.resize((size_t)n);
        ok = n == 0 || std::fread(out.data(), 1, (size_t)n, f) == (size_t)n;
    }
    std::fclose(f);
    return ok;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& data)
{
    FILE* const f = openUtf8(path, "wb");
    if (f == nullptr) return false;
    bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = (std::fclose(f) == 0) && ok;
    return ok;
}

FILE* openTemporary(const std::string& path, std::string& temp)
{
    // another PROBE may read the file at any moment: it sees the old or the new contents, never a part
    static std::atomic<unsigned> counter{0};
#if defined(_WIN32)
    const unsigned long pid = (unsigned long)GetCurrentProcessId();
#else
    const unsigned long pid = (unsigned long)getpid();
#endif
    for (int n = 0; n < 4; ++n) {
        temp = path + "." + std::to_string(pid) + "-" + std::to_string(counter.fetch_add(1)) + ".tmp";
        if (FILE* f = openUtf8(temp, "wbx")) return f;
    }
    temp.clear();
    return nullptr;
}

bool finishTemporary(const std::string& temp, const std::string& path, bool ok, bool replace)
{
    if (temp.empty()) return false;
#if defined(_WIN32)
    const DWORD flags = MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0);
    if (ok && MoveFileExW(widenUtf8(temp).c_str(), widenUtf8(path).c_str(), flags)) return true;
    DeleteFileW(widenUtf8(temp).c_str());
#else
    if (ok && replace && std::rename(temp.c_str(), path.c_str()) == 0) return true;
    if (ok && !replace && ::link(temp.c_str(), path.c_str()) == 0) {
        std::remove(temp.c_str());
        return true;
    }
    std::remove(temp.c_str());
#endif
    return false;
}

bool writeFileReplace(const std::string& path, const std::vector<uint8_t>& data, bool replace)
{
    std::string temp;
    FILE* const f = openTemporary(path, temp);
    if (!f) return false;
    const bool ok = data.empty() || std::fwrite(data.data(), 1, data.size(), f) == data.size();
    return finishTemporary(temp, path, std::fclose(f) == 0 && ok, replace);
}

bool makeDirsFor(const std::string& path)
{
    for (size_t i = 1; i < path.size(); i++) {
        if (path[i] != '/' && path[i] != '\\') continue;
        const std::string dir = path.substr(0, i);
#if defined(_WIN32)
        if (dir.size() > 2) CreateDirectoryW(widenUtf8(dir).c_str(), nullptr);
#else
        mkdir(dir.c_str(), 0755);
#endif
    }
    return true;
}

std::string settingsPath()
{
#if defined(_WIN32)
    const wchar_t* appdata = _wgetenv(L"APPDATA");
    if (appdata == nullptr || appdata[0] == 0) return std::string();
    return narrowUtf8(appdata) + "\\PROBE\\PROBE-ui.cfg";
#elif defined(__APPLE__)
    // ~/Library/Application Support (a sandboxed host's HOME is its container, which works the same way)
    const char* home = std::getenv("HOME");
    if (home == nullptr || home[0] == 0) return std::string();
    return std::string(home) + "/Library/Application Support/PROBE/PROBE-ui.cfg";
#else
    std::string base;
    if (const char* x = std::getenv("XDG_CONFIG_HOME")) base = x;
    if (base.empty()) {
        const char* home = std::getenv("HOME");
        if (home == nullptr || home[0] == 0) return std::string();
        base = std::string(home) + "/.config";
    }
    return base + "/PROBE/PROBE-ui.cfg";
#endif
}

SettingsMap parseSettings(const std::string& str)
{
    SettingsMap m;
    size_t pos = 0;
    while (pos < str.size()) {
        size_t end = str.find_first_of(";\r\n", pos);
        if (end == std::string::npos) end = str.size();
        const std::string kv = str.substr(pos, end - pos);
        pos = end + 1;
        const size_t eq = kv.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        m[kv.substr(0, eq)] = kv.substr(eq + 1);
    }
    return m;
}

std::string formatSettings(const SettingsMap& m)
{
    std::string s;
    for (const auto& kv : m) {
        if (!s.empty()) s += ';';
        s += kv.first + "=" + kv.second;
    }
    return s;
}

bool readSettings(SettingsMap& out)
{
    const std::string path = settingsPath();
    std::vector<uint8_t> data;
    if (path.empty() || !readFile(path, data, 16384) || data.empty()) return false;
    out = parseSettings(std::string(data.begin(), data.end()));
    return !out.empty();
}

bool mergeSettings(const SettingsMap& changes)
{
    const std::string path = settingsPath();
    if (path.empty()) return false;
    SettingsMap m;
    readSettings(m);
    for (const auto& kv : changes) m[kv.first] = kv.second;
    makeDirsFor(path);
    const std::string text = formatSettings(m) + "\n";
    return writeFileReplace(path, std::vector<uint8_t>(text.begin(), text.end()));
}

EngineSettings readEngineSettings()
{
    EngineSettings s;
    SettingsMap m;
    if (!readSettings(m)) return s;
    auto num = [&](const char* k, int lo, int hi, int& v) {
        const auto it = m.find(k);
        if (it == m.end() || it->second.empty()) return;
        char* end = nullptr;
        const long x = std::strtol(it->second.c_str(), &end, 10);
        if (end != nullptr && *end == 0 && x >= lo && x <= hi) v = (int)x;
    };
    auto flag = [&](const char* k, bool& v) { int x = v ? 1 : 0; num(k, 0, 1, x); v = x != 0; };
    num("poly", 1, kMaxVoices, s.polyphony);
    // CLv5 wrote "lowlat" with every settings change while its default was the lookahead; that value is
    // not taken over: following the host buffer is the default from CLv6 on (key "hostbuf")
    flag("hostbuf", s.lowLatency);
    flag("clip", s.outputClip);
    flag("glide", s.delayGlide);
    flag("vcopan", s.vcoPan);
    flag("dcblock", s.dcBlock);
    flag("polymode", s.polyMode);
    // CLv5 kept a division of the host tempo ("arpsync", 0 = the panel's TEMPO); from CLv6 on the TEMPO
    // display chooses the division and the setting only says whether the host tempo is followed
    {
        int old = -1;
        num("arpsync", 0, 99, old);
        if (old >= 0) s.arpHost = old != 0;
        flag("arphost", s.arpHost);
    }
    return s;
}

bool writeEngineSettings(const EngineSettings& s)
{
    SettingsMap m;
    m["poly"] = std::to_string(s.polyphony);
    m["hostbuf"] = s.lowLatency ? "1" : "0";
    m["clip"] = s.outputClip ? "1" : "0";
    m["glide"] = s.delayGlide ? "1" : "0";
    m["vcopan"] = s.vcoPan ? "1" : "0";
    m["dcblock"] = s.dcBlock ? "1" : "0";
    m["arphost"] = s.arpHost ? "1" : "0";
    m["polymode"] = s.polyMode ? "1" : "0";
    return mergeSettings(m);
}

namespace {
std::atomic<uint32_t> gPrefsGen{0};
std::atomic<bool> gLowLat{true}, gClip{true}, gGlide{true}, gDc{true};
}

void publishGlobalPrefs(const EngineSettings& s)
{
    gLowLat.store(s.lowLatency, std::memory_order_relaxed);
    gClip.store(s.outputClip, std::memory_order_relaxed);
    gGlide.store(s.delayGlide, std::memory_order_relaxed);
    gDc.store(s.dcBlock, std::memory_order_relaxed);
    gPrefsGen.fetch_add(1, std::memory_order_release);
}

uint32_t globalPrefsGeneration() { return gPrefsGen.load(std::memory_order_acquire); }

GlobalPrefs globalPrefs()
{
    return GlobalPrefs{gLowLat.load(std::memory_order_relaxed), gClip.load(std::memory_order_relaxed),
                       gGlide.load(std::memory_order_relaxed), gDc.load(std::memory_order_relaxed)};
}

} // namespace probe

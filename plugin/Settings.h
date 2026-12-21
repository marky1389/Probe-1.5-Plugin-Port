// PROBE 1.5 plugin - the user's settings file (shared by the DSP and the editor)
//
// One small text file of key=value pairs (Windows: %APPDATA%\PROBE\PROBE-ui.cfg, macOS:
// ~/Library/Application Support/PROBE/PROBE-ui.cfg, Linux: ~/.config/PROBE/PROBE-ui.cfg). The editor keeps the panel look and window size there; the PARM
// engine settings are kept there too, so a new PROBE (or one in a new project) starts with the
// settings the user chose last. Writers merge their keys into the file, so neither side drops the
// other's.
#pragma once
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace probe {

// files with UTF-8 paths
FILE* openUtf8(const std::string& path, const char* mode);
bool readFile(const std::string& path, std::vector<uint8_t>& out, size_t maxBytes = (size_t)64 << 20);
bool writeFile(const std::string& path, const std::vector<uint8_t>& data);
// Commit a complete sibling file, never truncate the destination on a failed write.
// Set replace=false when the editor added an extension after the system save dialog.
FILE* openTemporary(const std::string& path, std::string& temp);
bool finishTemporary(const std::string& temp, const std::string& path, bool ok, bool replace);
bool writeFileReplace(const std::string& path, const std::vector<uint8_t>& data, bool replace = true);   // via a temporary file
bool makeDirsFor(const std::string& filePath);       // creates the folders of a file path
// "\\server\share\..." or "//server/...": a path from a song or project file that would make the
// system contact another computer (and on Windows send the user's credentials) is never opened
inline bool isNetworkPath(const std::string& p)
{
    return p.size() >= 2 && (p[0] == '\\' || p[0] == '/') && (p[1] == '\\' || p[1] == '/');
}

std::string settingsPath();                            // empty when there is no user folder
using SettingsMap = std::map<std::string, std::string>;
SettingsMap parseSettings(const std::string& text);    // "k=v;k=v" or one pair per line
std::string formatSettings(const SettingsMap& m);
bool readSettings(SettingsMap& out);                   // false: no file (or unreadable)
bool mergeSettings(const SettingsMap& changes);        // read, overlay, write back

// PARM engine settings; defaults of a fresh installation (and of "Reset to defaults").
// Polyphony, panning, POLY and the arpeggiator clock are host parameters stored with each project; these
// settings are the values a new PROBE starts with. The technical settings (host buffer, output clip,
// delay smoothing, DC protection) are the user's preferences for every PROBE: projects do not change them.
struct EngineSettings {
    int polyphony = 8;
    bool lowLatency = true;     // follow the host buffer (CLv6: on by default; key "hostbuf")
    bool outputClip = true;
    bool delayGlide = true;
    bool vcoPan = false;        // plugin addition: off by default (not part of the 1998 PROBE)
    bool dcBlock = true;        // plugin addition: on by default
    bool arpHost = true;        // arpeggiator TEMPO as a division of the host tempo (key "arphost")
    bool polyMode = false;      // POLY button: one voice per key (off: the original voice sharing)
};
EngineSettings readEngineSettings();
bool writeEngineSettings(const EngineSettings& s);

// The preferences above that every PROBE of this process follows at once when one of them changes them
// (the others pick them up from the file when they start).
struct GlobalPrefs { bool lowLatency, outputClip, delayGlide, dcBlock; };
void publishGlobalPrefs(const EngineSettings& s);
uint32_t globalPrefsGeneration();
GlobalPrefs globalPrefs();

} // namespace probe

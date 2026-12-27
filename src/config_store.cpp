#include "config_store.h"
#include "ipc_security.h"

#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace hydrax::config_store {
namespace {

std::mutex s_ioMutex;

std::string WideToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    const int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()),
                        out.data(), needed, nullptr, nullptr);
    return out;
}

std::string Trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return std::string(s.substr(a, b - a));
}

bool ParseInt(std::string_view s, int& out) noexcept {
    const std::string t = Trim(s);
    if (t.empty()) return false;
    int val = 0;
    const auto res = std::from_chars(t.data(), t.data() + t.size(), val);
    if (res.ec != std::errc{} || res.ptr != t.data() + t.size()) return false;
    out = val;
    return true;
}

bool ParseBoolInt(std::string_view s, bool fallback) noexcept {
    const std::string t = security::ToLowerAscii(Trim(s));
    if (t == "1" || t == "true" || t == "yes") return true;
    if (t == "0" || t == "false" || t == "no") return false;
    return fallback;
}

// Escape newlines/carriage returns in INI values without touching UTF-8.
std::string CleanIniValue(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c == '\r' || c == '\n') continue;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

std::vector<std::string_view> Split(std::string_view s, char delim) {
    std::vector<std::string_view> parts;
    size_t start = 0;
    while (true) {
        const size_t idx = s.find(delim, start);
        if (idx == std::string_view::npos) {
            parts.push_back(s.substr(start));
            break;
        }
        parts.push_back(s.substr(start, idx - start));
        start = idx + 1;
    }
    return parts;
}

bool ParseStepEntry(std::string_view val, ComboStep& out) {
    const auto parts = Split(val, ':');
    if (parts.size() < 4) return false;
    if (!ParseStepType(parts[0], out.type)) return false;
    out.key = std::string(parts[1]);
    int hold = 50;
    int delay = 100;
    if (!ParseInt(parts[2], hold)) hold = 50;
    if (!ParseInt(parts[3], delay)) delay = 100;
    out.holdMs = std::clamp(hold, 0, kMaxTimingMs);
    out.delayMs = std::clamp(delay, 0, kMaxTimingMs);
    return true;
}

} // namespace

std::wstring GetExeDirectoryW() {
    wchar_t buf[MAX_PATH]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".\\";
    std::wstring path(buf, len);
    const size_t slash = path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return L".\\";
    return path.substr(0, slash + 1);
}

std::wstring GetConfigPathW() {
    return GetExeDirectoryW() + L"hydrax.ini";
}

std::string GetConfigPathUtf8() {
    return WideToUtf8(GetConfigPathW());
}

std::string SerializeIni(const HydraxConfig& cfg) {
    std::string out;
    out.reserve(1024 + cfg.combos.size() * 256);
    out += "; Hydrax - Blox Fruits Macro Configuration (UTF-8)\r\n";
    out += "[General]\r\n";
    out += std::string("AllowAnyWindow=") + (cfg.allowAnyWindow ? "1" : "0") + "\r\n";
    out += "Theme=" + CleanIniValue(cfg.theme) + "\r\n";
    out += "Lang=" + CleanIniValue(cfg.lang) + "\r\n";
    out += "ActiveComboId=" + CleanIniValue(cfg.activeComboId) + "\r\n\r\n";

    out += "[Hotkeys]\r\n";
    out += "LockRmb=" + CleanIniValue(cfg.hotkeys.lockRmb) + "\r\n";
    out += "SpamKey=" + CleanIniValue(cfg.hotkeys.spamKey) + "\r\n";
    out += "Combo=" + CleanIniValue(cfg.hotkeys.combo) + "\r\n";
    out += "EmergencyStop=" + CleanIniValue(cfg.hotkeys.emergencyStop) + "\r\n";
    out += "RecordCombo=" + CleanIniValue(cfg.hotkeys.recordCombo) + "\r\n\r\n";

    out += "[LockMouse]\r\n";
    out += std::string("Enabled=") + (cfg.lockMouse.enabled ? "1" : "0") + "\r\n";
    out += std::string("LockImmediately=") + (cfg.lockMouse.lockImmediately ? "1" : "0") + "\r\n\r\n";

    out += "[Spam]\r\n";
    out += std::string("Enabled=") + (cfg.spam.enabled ? "1" : "0") + "\r\n";
    out += "Key=" + CleanIniValue(cfg.spam.key) + "\r\n";
    out += "DownMs=" + std::to_string(cfg.spam.downMs) + "\r\n";
    out += "UpMs=" + std::to_string(cfg.spam.upMs) + "\r\n";
    out += std::string("Mode=") + SpamModeToString(cfg.spam.mode) + "\r\n\r\n";

    out += "[Combos]\r\n";
    out += "Count=" + std::to_string(cfg.combos.size()) + "\r\n\r\n";

    for (size_t i = 0; i < cfg.combos.size(); ++i) {
        const auto& c = cfg.combos[i];
        out += "[Combo_" + std::to_string(i) + "]\r\n";
        out += "Id=" + CleanIniValue(c.id) + "\r\n";
        out += "Name=" + CleanIniValue(c.name) + "\r\n";
        out += "DefaultDelayMs=" + std::to_string(c.defaultDelayMs) + "\r\n";
        out += "DefaultHoldMs=" + std::to_string(c.defaultHoldMs) + "\r\n";
        out += std::string("OverrideAll=") + (c.overrideAll ? "1" : "0") + "\r\n";
        out += "StepCount=" + std::to_string(c.steps.size()) + "\r\n";
        for (size_t s = 0; s < c.steps.size(); ++s) {
            const auto& st = c.steps[s];
            out += "Step_" + std::to_string(s) + "=" + StepTypeToString(st.type) + ":" +
                   CleanIniValue(st.key) + ":" + std::to_string(st.holdMs) + ":" +
                   std::to_string(st.delayMs) + "\r\n";
        }
        out += "\r\n";
    }
    return out;
}

HydraxConfig ParseIni(std::string_view text) {
    HydraxConfig cfg = MakeDefaultConfig();

    // Strip optional UTF-8 BOM.
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) {
        text.remove_prefix(3);
    }

    int comboCount = -1;
    std::vector<ComboProfile> parsedCombos;
    std::vector<int> parsedStepCounts;
    std::string section;

    size_t pos = 0;
    while (pos < text.size()) {
        const size_t nl = text.find('\n', pos);
        const std::string_view rawLine = (nl == std::string_view::npos)
            ? text.substr(pos)
            : text.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() : nl + 1;

        const std::string line = Trim(rawLine);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;

        if (line.front() == '[' && line.back() == ']') {
            section = Trim(std::string_view(line).substr(1, line.size() - 2));
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = Trim(std::string_view(line).substr(0, eq));
        const std::string val = Trim(std::string_view(line).substr(eq + 1));

        if (section == "General") {
            if (key == "AllowAnyWindow") cfg.allowAnyWindow = ParseBoolInt(val, cfg.allowAnyWindow);
            else if (key == "Theme") cfg.theme = val;
            else if (key == "Lang") cfg.lang = val;
            else if (key == "ActiveComboId") cfg.activeComboId = val;
        } else if (section == "Hotkeys") {
            if (key == "LockRmb") cfg.hotkeys.lockRmb = val;
            else if (key == "SpamKey") cfg.hotkeys.spamKey = val;
            else if (key == "Combo") cfg.hotkeys.combo = val;
            else if (key == "EmergencyStop") cfg.hotkeys.emergencyStop = val;
            else if (key == "RecordCombo") cfg.hotkeys.recordCombo = val;
        } else if (section == "LockMouse") {
            if (key == "Enabled") cfg.lockMouse.enabled = ParseBoolInt(val, cfg.lockMouse.enabled);
            else if (key == "LockImmediately") cfg.lockMouse.lockImmediately = ParseBoolInt(val, cfg.lockMouse.lockImmediately);
        } else if (section == "Spam") {
            if (key == "Enabled") cfg.spam.enabled = ParseBoolInt(val, cfg.spam.enabled);
            else if (key == "Key") cfg.spam.key = val;
            else if (key == "DownMs") { int v = 5; if (ParseInt(val, v)) cfg.spam.downMs = v; }
            else if (key == "UpMs") { int v = 5; if (ParseInt(val, v)) cfg.spam.upMs = v; }
            else if (key == "Mode") { SpamMode m = SpamMode::Toggle; if (ParseSpamMode(val, m)) cfg.spam.mode = m; }
        } else if (section == "Combos") {
            if (key == "Count") {
                int cnt = 0;
                if (ParseInt(val, cnt) && cnt >= 0 && cnt <= kMaxCombos) {
                    comboCount = cnt;
                    parsedCombos.resize(static_cast<size_t>(cnt));
                    parsedStepCounts.assign(static_cast<size_t>(cnt), -1);
                }
            }
        } else if (section.rfind("Combo_", 0) == 0 && comboCount >= 0) {
            int idx = -1;
            if (!ParseInt(std::string_view(section).substr(6), idx) ||
                idx < 0 || idx >= comboCount) {
                continue;
            }
            auto& c = parsedCombos[static_cast<size_t>(idx)];
            if (key == "Id") c.id = val;
            else if (key == "Name") c.name = val;
            else if (key == "DefaultDelayMs") { int v = 100; if (ParseInt(val, v)) c.defaultDelayMs = v; }
            else if (key == "DefaultHoldMs") { int v = 50; if (ParseInt(val, v)) c.defaultHoldMs = v; }
            else if (key == "OverrideAll") c.overrideAll = ParseBoolInt(val, c.overrideAll);
            else if (key == "StepCount") {
                int sc = 0;
                if (ParseInt(val, sc) && sc >= 0 && sc <= kMaxStepsPerCombo) {
                    parsedStepCounts[static_cast<size_t>(idx)] = sc;
                    c.steps.resize(static_cast<size_t>(sc));
                }
            } else if (key.rfind("Step_", 0) == 0) {
                int sIdx = -1;
                if (ParseInt(std::string_view(key).substr(5), sIdx) &&
                    sIdx >= 0 && sIdx < kMaxStepsPerCombo) {
                    if (static_cast<size_t>(sIdx) >= c.steps.size()) {
                        if (parsedStepCounts[static_cast<size_t>(idx)] >= 0) continue;
                        c.steps.resize(static_cast<size_t>(sIdx + 1));
                    }
                    ComboStep parsed;
                    if (ParseStepEntry(val, parsed)) {
                        c.steps[static_cast<size_t>(sIdx)] = std::move(parsed);
                    }
                }
            }
        }
    }

    if (comboCount > 0) {
        cfg.combos = std::move(parsedCombos);
    }
    NormalizeConfig(cfg);
    return cfg;
}

bool LoadFromPath(const std::wstring& path, HydraxConfig& outCfg) {
    std::lock_guard<std::mutex> lock(s_ioMutex);
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 4 * 1024 * 1024) {
        CloseHandle(file);
        return false;
    }

    std::string data(static_cast<size_t>(size.QuadPart), '\0');
    DWORD readBytes = 0;
    const bool ok = (size.QuadPart == 0) ||
        (ReadFile(file, data.data(), static_cast<DWORD>(data.size()), &readBytes, nullptr) &&
         readBytes == data.size());
    CloseHandle(file);
    if (!ok) return false;

    outCfg = ParseIni(data);
    return true;
}

bool SaveToPath(const std::wstring& path, const HydraxConfig& cfg) {
    std::lock_guard<std::mutex> lock(s_ioMutex);
    const std::string data = SerializeIni(cfg);
    const std::wstring tempPath = path + L".tmp";

    HANDLE file = CreateFileW(tempPath.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    const bool writeOk =
        WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
        written == data.size() &&
        FlushFileBuffers(file);
    CloseHandle(file);
    if (!writeOk) {
        DeleteFileW(tempPath.c_str());
        return false;
    }

    const DWORD attrs = GetFileAttributesW(path.c_str());
    bool replaced = false;
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        replaced = MoveFileExW(tempPath.c_str(), path.c_str(),
                               MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    } else {
        replaced = ReplaceFileW(path.c_str(), tempPath.c_str(), nullptr,
                                REPLACEFILE_WRITE_THROUGH, nullptr, nullptr) != FALSE;
    }
    if (!replaced) DeleteFileW(tempPath.c_str());
    return replaced;
}

bool Load(HydraxConfig& outCfg) {
    return LoadFromPath(GetConfigPathW(), outCfg);
}

bool Save(const HydraxConfig& cfg) {
    return SaveToPath(GetConfigPathW(), cfg);
}

std::string StepsToJson(const std::vector<ComboStep>& steps) {
    std::string out = "[";
    for (size_t i = 0; i < steps.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& s = steps[i];
        out += "{\"type\":\"";
        out += StepTypeToString(s.type);
        out += "\",\"key\":\"";
        out += security::JsonEscape(s.key);
        out += "\",\"holdMs\":";
        out += std::to_string(s.holdMs);
        out += ",\"delayMs\":";
        out += std::to_string(s.delayMs);
        out.push_back('}');
    }
    out.push_back(']');
    return out;
}

std::string ConfigToJson(const HydraxConfig& cfg) {
    std::string out;
    out.reserve(1024 + cfg.combos.size() * 256);
    out += "{";
    out += "\"allowAnyWindow\":" + std::string(cfg.allowAnyWindow ? "true" : "false");
    out += ",\"theme\":\"" + security::JsonEscape(cfg.theme) + "\"";
    out += ",\"lang\":\"" + security::JsonEscape(cfg.lang) + "\"";
    out += ",\"activeComboId\":\"" + security::JsonEscape(cfg.activeComboId) + "\"";
    out += ",\"configPath\":\"" + security::JsonEscape(GetConfigPathUtf8()) + "\"";
    out += ",\"hotkeys\":{";
    out += "\"lockRmb\":\"" + security::JsonEscape(cfg.hotkeys.lockRmb) + "\"";
    out += ",\"spamKey\":\"" + security::JsonEscape(cfg.hotkeys.spamKey) + "\"";
    out += ",\"combo\":\"" + security::JsonEscape(cfg.hotkeys.combo) + "\"";
    out += ",\"emergencyStop\":\"" + security::JsonEscape(cfg.hotkeys.emergencyStop) + "\"";
    out += ",\"recordCombo\":\"" + security::JsonEscape(cfg.hotkeys.recordCombo) + "\"";
    out += "}";
    out += ",\"lockMouse\":{";
    out += "\"enabled\":" + std::string(cfg.lockMouse.enabled ? "true" : "false");
    out += ",\"lockImmediately\":" + std::string(cfg.lockMouse.lockImmediately ? "true" : "false");
    out += "}";
    out += ",\"spam\":{";
    out += "\"enabled\":" + std::string(cfg.spam.enabled ? "true" : "false");
    out += ",\"key\":\"" + security::JsonEscape(cfg.spam.key) + "\"";
    out += ",\"downMs\":" + std::to_string(cfg.spam.downMs);
    out += ",\"upMs\":" + std::to_string(cfg.spam.upMs);
    out += ",\"mode\":\"" + std::string(SpamModeToString(cfg.spam.mode)) + "\"";
    out += "}";
    out += ",\"combos\":[";
    for (size_t i = 0; i < cfg.combos.size(); ++i) {
        if (i > 0) out.push_back(',');
        const auto& c = cfg.combos[i];
        out += "{";
        out += "\"id\":\"" + security::JsonEscape(c.id) + "\"";
        out += ",\"name\":\"" + security::JsonEscape(c.name) + "\"";
        out += ",\"defaultDelayMs\":" + std::to_string(c.defaultDelayMs);
        out += ",\"defaultHoldMs\":" + std::to_string(c.defaultHoldMs);
        out += ",\"overrideAll\":" + std::string(c.overrideAll ? "true" : "false");
        out += ",\"steps\":" + StepsToJson(c.steps);
        out += "}";
    }
    out += "]}";
    return out;
}

std::string TelemetryToJson(const LiveTelemetry& t) {
    std::string out;
    out.reserve(384);
    out += "{";
    out += "\"paused\":" + std::string(t.paused ? "true" : "false");
    out += ",\"targetActive\":" + std::string(t.targetActive ? "true" : "false");
    out += ",\"robloxRunning\":" + std::string(t.robloxRunning ? "true" : "false");
    out += ",\"targetName\":\"" + security::JsonEscape(t.targetName) + "\"";
    out += ",\"allowAnyWindow\":" + std::string(t.allowAnyWindow ? "true" : "false");
    out += ",\"lockState\":\"" + std::string(LockStateToString(t.lockState)) + "\"";
    out += ",\"spamActive\":" + std::string(t.spamActive ? "true" : "false");
    out += ",\"comboRunning\":" + std::string(t.comboRunning ? "true" : "false");
    out += ",\"comboStepIndex\":" + std::to_string(t.comboStepIndex);
    out += ",\"comboStepCount\":" + std::to_string(t.comboStepCount);
    out += ",\"comboTotalMs\":" + std::to_string(t.comboTotalMs);
    out += ",\"activeComboId\":\"" + security::JsonEscape(t.activeComboId) + "\"";
    out += ",\"recording\":" + std::string(t.recording ? "true" : "false");
    out += ",\"recordingSteps\":" + std::to_string(t.recordingSteps);
    out += ",\"recordingElapsedMs\":" + std::to_string(t.recordingElapsedMs);
    out += ",\"capturing\":" + std::string(t.capturing ? "true" : "false");
    out += ",\"captureMode\":\"" + security::JsonEscape(t.captureMode) + "\"";
    out += "}";
    return out;
}

namespace {

bool ParseStepJson(std::string_view obj, ComboStep& out) {
    return security::ForEachJsonObjectField(obj, [&](std::string_view k, std::string_view v) {
        if (k == "type") {
            std::string s;
            if (!security::ParseStrictJsonString(v, s) || !ParseStepType(s, out.type)) return false;
        } else if (k == "key") {
            if (!security::ParseStrictJsonString(v, out.key)) return false;
        } else if (k == "holdMs") {
            int n = 0;
            if (!security::ParseStrictJsonInt(v, n) || n < 0 || n > kMaxTimingMs) return false;
            out.holdMs = n;
        } else if (k == "delayMs") {
            int n = 0;
            if (!security::ParseStrictJsonInt(v, n) || n < 0 || n > kMaxTimingMs) return false;
            out.delayMs = n;
        }
        return true;
    });
}

bool ParseComboJson(std::string_view obj, ComboProfile& out) {
    return security::ForEachJsonObjectField(obj, [&](std::string_view k, std::string_view v) {
        if (k == "id") {
            return security::ParseStrictJsonString(v, out.id);
        } else if (k == "name") {
            return security::ParseStrictJsonString(v, out.name);
        } else if (k == "defaultDelayMs") {
            int n = 0;
            if (!security::ParseStrictJsonInt(v, n) || n < 0 || n > kMaxTimingMs) return false;
            out.defaultDelayMs = n;
        } else if (k == "defaultHoldMs") {
            int n = 0;
            if (!security::ParseStrictJsonInt(v, n) || n < 0 || n > kMaxTimingMs) return false;
            out.defaultHoldMs = n;
        } else if (k == "overrideAll") {
            return security::ParseStrictJsonBool(v, out.overrideAll);
        } else if (k == "steps") {
            out.steps.clear();
            return security::ForEachJsonArrayElement(v, [&](std::string_view elem) {
                if (out.steps.size() >= kMaxStepsPerCombo) return false;
                ComboStep st;
                if (!ParseStepJson(elem, st)) return false;
                out.steps.push_back(std::move(st));
                return true;
            });
        }
        return true;
    });
}

} // namespace

bool ParseConfigJson(std::string_view json, HydraxConfig& outCfg, std::string& outError) {
    outError.clear();
    HydraxConfig next = outCfg;
    const bool ok = security::ForEachJsonObjectField(json, [&](std::string_view k, std::string_view v) {
        if (k == "allowAnyWindow") {
            return security::ParseStrictJsonBool(v, next.allowAnyWindow);
        } else if (k == "theme") {
            if (!security::ParseStrictJsonString(v, next.theme)) return false;
            if (next.theme != "light" && next.theme != "dark") return false;
        } else if (k == "lang") {
            if (!security::ParseStrictJsonString(v, next.lang)) return false;
            if (next.lang != "vi" && next.lang != "en") return false;
        } else if (k == "activeComboId") {
            return security::ParseStrictJsonString(v, next.activeComboId);
        } else if (k == "hotkeys") {
            return security::ForEachJsonObjectField(v, [&](std::string_view hk, std::string_view hv) {
                std::string s;
                if (!security::ParseStrictJsonString(hv, s)) return false;
                if (!s.empty() && CanonicalizeKeyName(s).empty()) return false;
                if (hk == "lockRmb") next.hotkeys.lockRmb = s;
                else if (hk == "spamKey") next.hotkeys.spamKey = s;
                else if (hk == "combo") next.hotkeys.combo = s;
                else if (hk == "emergencyStop") next.hotkeys.emergencyStop = s;
                else if (hk == "recordCombo") next.hotkeys.recordCombo = s;
                return true;
            });
        } else if (k == "lockMouse") {
            return security::ForEachJsonObjectField(v, [&](std::string_view lk, std::string_view lv) {
                if (lk == "enabled") return security::ParseStrictJsonBool(lv, next.lockMouse.enabled);
                if (lk == "lockImmediately") return security::ParseStrictJsonBool(lv, next.lockMouse.lockImmediately);
                return true;
            });
        } else if (k == "spam") {
            return security::ForEachJsonObjectField(v, [&](std::string_view sk, std::string_view sv) {
                if (sk == "enabled") return security::ParseStrictJsonBool(sv, next.spam.enabled);
                if (sk == "key") {
                    std::string s;
                    if (!security::ParseStrictJsonString(sv, s) || CanonicalizeKeyName(s).empty()) return false;
                    next.spam.key = s;
                } else if (sk == "downMs") {
                    int n = 0;
                    if (!security::ParseStrictJsonInt(sv, n) || n < 1 || n > kMaxTimingMs) return false;
                    next.spam.downMs = n;
                } else if (sk == "upMs") {
                    int n = 0;
                    if (!security::ParseStrictJsonInt(sv, n) || n < 1 || n > kMaxTimingMs) return false;
                    next.spam.upMs = n;
                } else if (sk == "mode") {
                    std::string s;
                    if (!security::ParseStrictJsonString(sv, s) || !ParseSpamMode(s, next.spam.mode)) return false;
                }
                return true;
            });
        } else if (k == "combos") {
            std::vector<ComboProfile> parsed;
            const bool arrOk = security::ForEachJsonArrayElement(v, [&](std::string_view elem) {
                if (parsed.size() >= kMaxCombos) return false;
                ComboProfile c;
                if (!ParseComboJson(elem, c)) return false;
                parsed.push_back(std::move(c));
                return true;
            });
            if (!arrOk || parsed.empty()) return false;
            next.combos = std::move(parsed);
        }
        return true;
    });
    if (!ok) {
        outError = "Invalid configuration payload";
        return false;
    }
    NormalizeConfig(next);
    outCfg = std::move(next);
    return true;
}

} // namespace hydrax::config_store

#include "types.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
// Allow pure unit testing without Windows headers if ever compiled elsewhere.
constexpr uint32_t VK_LBUTTON = 0x01;
constexpr uint32_t VK_RBUTTON = 0x02;
constexpr uint32_t VK_MBUTTON = 0x04;
constexpr uint32_t VK_XBUTTON1 = 0x05;
constexpr uint32_t VK_XBUTTON2 = 0x06;
constexpr uint32_t VK_BACK = 0x08;
constexpr uint32_t VK_TAB = 0x09;
constexpr uint32_t VK_RETURN = 0x0D;
constexpr uint32_t VK_PAUSE = 0x13;
constexpr uint32_t VK_CAPITAL = 0x14;
constexpr uint32_t VK_ESCAPE = 0x1B;
constexpr uint32_t VK_SPACE = 0x20;
constexpr uint32_t VK_PRIOR = 0x21;
constexpr uint32_t VK_NEXT = 0x22;
constexpr uint32_t VK_END = 0x23;
constexpr uint32_t VK_HOME = 0x24;
constexpr uint32_t VK_LEFT = 0x25;
constexpr uint32_t VK_UP = 0x26;
constexpr uint32_t VK_RIGHT = 0x27;
constexpr uint32_t VK_DOWN = 0x28;
constexpr uint32_t VK_SNAPSHOT = 0x2C;
constexpr uint32_t VK_INSERT = 0x2D;
constexpr uint32_t VK_DELETE = 0x2E;
constexpr uint32_t VK_LWIN = 0x5B;
constexpr uint32_t VK_RWIN = 0x5C;
constexpr uint32_t VK_NUMPAD0 = 0x60;
constexpr uint32_t VK_MULTIPLY = 0x6A;
constexpr uint32_t VK_ADD = 0x6B;
constexpr uint32_t VK_SUBTRACT = 0x6D;
constexpr uint32_t VK_DECIMAL = 0x6E;
constexpr uint32_t VK_DIVIDE = 0x6F;
constexpr uint32_t VK_F1 = 0x70;
constexpr uint32_t VK_NUMLOCK = 0x90;
constexpr uint32_t VK_SCROLL = 0x91;
constexpr uint32_t VK_LSHIFT = 0xA0;
constexpr uint32_t VK_RSHIFT = 0xA1;
constexpr uint32_t VK_LCONTROL = 0xA2;
constexpr uint32_t VK_RCONTROL = 0xA3;
constexpr uint32_t VK_LMENU = 0xA4;
constexpr uint32_t VK_RMENU = 0xA5;
constexpr uint32_t VK_OEM_1 = 0xBA;
constexpr uint32_t VK_OEM_PLUS = 0xBB;
constexpr uint32_t VK_OEM_COMMA = 0xBC;
constexpr uint32_t VK_OEM_MINUS = 0xBD;
constexpr uint32_t VK_OEM_PERIOD = 0xBE;
constexpr uint32_t VK_OEM_2 = 0xBF;
constexpr uint32_t VK_OEM_3 = 0xC0;
constexpr uint32_t VK_OEM_4 = 0xDB;
constexpr uint32_t VK_OEM_5 = 0xDC;
constexpr uint32_t VK_OEM_6 = 0xDD;
constexpr uint32_t VK_OEM_7 = 0xDE;
#endif

namespace hydrax {
namespace {

struct KeyEntry {
    const char* name;
    const char* alias;
    KeyKind kind;
    uint32_t vk;
    bool extended;
};

constexpr KeyEntry kKeyTable[] = {
    // Mouse buttons
    {"LButton", "lmb", KeyKind::Mouse, VK_LBUTTON, false},
    {"RButton", "rmb", KeyKind::Mouse, VK_RBUTTON, false},
    {"MButton", "mmb", KeyKind::Mouse, VK_MBUTTON, false},
    {"XButton1", "mb4", KeyKind::Mouse, VK_XBUTTON1, false},
    {"XButton2", "mb5", KeyKind::Mouse, VK_XBUTTON2, false},

    // Function keys
    {"F1", nullptr, KeyKind::Keyboard, VK_F1 + 0, false},
    {"F2", nullptr, KeyKind::Keyboard, VK_F1 + 1, false},
    {"F3", nullptr, KeyKind::Keyboard, VK_F1 + 2, false},
    {"F4", nullptr, KeyKind::Keyboard, VK_F1 + 3, false},
    {"F5", nullptr, KeyKind::Keyboard, VK_F1 + 4, false},
    {"F6", nullptr, KeyKind::Keyboard, VK_F1 + 5, false},
    {"F7", nullptr, KeyKind::Keyboard, VK_F1 + 6, false},
    {"F8", nullptr, KeyKind::Keyboard, VK_F1 + 7, false},
    {"F9", nullptr, KeyKind::Keyboard, VK_F1 + 8, false},
    {"F10", nullptr, KeyKind::Keyboard, VK_F1 + 9, false},
    {"F11", nullptr, KeyKind::Keyboard, VK_F1 + 10, false},
    {"F12", nullptr, KeyKind::Keyboard, VK_F1 + 11, false},
    {"F13", nullptr, KeyKind::Keyboard, VK_F1 + 12, false},
    {"F14", nullptr, KeyKind::Keyboard, VK_F1 + 13, false},
    {"F15", nullptr, KeyKind::Keyboard, VK_F1 + 14, false},
    {"F16", nullptr, KeyKind::Keyboard, VK_F1 + 15, false},
    {"F17", nullptr, KeyKind::Keyboard, VK_F1 + 16, false},
    {"F18", nullptr, KeyKind::Keyboard, VK_F1 + 17, false},
    {"F19", nullptr, KeyKind::Keyboard, VK_F1 + 18, false},
    {"F20", nullptr, KeyKind::Keyboard, VK_F1 + 19, false},
    {"F21", nullptr, KeyKind::Keyboard, VK_F1 + 20, false},
    {"F22", nullptr, KeyKind::Keyboard, VK_F1 + 21, false},
    {"F23", nullptr, KeyKind::Keyboard, VK_F1 + 22, false},
    {"F24", nullptr, KeyKind::Keyboard, VK_F1 + 23, false},

    // Modifiers & control keys
    {"Space", " ", KeyKind::Keyboard, VK_SPACE, false},
    {"Enter", "return", KeyKind::Keyboard, VK_RETURN, false},
    {"Tab", nullptr, KeyKind::Keyboard, VK_TAB, false},
    {"Backspace", "bs", KeyKind::Keyboard, VK_BACK, false},
    {"Escape", "esc", KeyKind::Keyboard, VK_ESCAPE, false},
    {"CapsLock", "caps", KeyKind::Keyboard, VK_CAPITAL, false},
    {"LShift", "shift", KeyKind::Keyboard, VK_LSHIFT, false},
    {"RShift", nullptr, KeyKind::Keyboard, VK_RSHIFT, false},
    {"LCtrl", "ctrl", KeyKind::Keyboard, VK_LCONTROL, false},
    {"RCtrl", nullptr, KeyKind::Keyboard, VK_RCONTROL, true},
    {"LAlt", "alt", KeyKind::Keyboard, VK_LMENU, false},
    {"RAlt", nullptr, KeyKind::Keyboard, VK_RMENU, true},
    {"LWin", "win", KeyKind::Keyboard, VK_LWIN, true},
    {"RWin", nullptr, KeyKind::Keyboard, VK_RWIN, true},
    {"Pause", nullptr, KeyKind::Keyboard, VK_PAUSE, false},
    {"PrintScreen", "prtsc", KeyKind::Keyboard, VK_SNAPSHOT, true},
    {"ScrollLock", "scroll", KeyKind::Keyboard, VK_SCROLL, false},

    // Navigation
    {"Insert", "ins", KeyKind::Keyboard, VK_INSERT, true},
    {"Delete", "del", KeyKind::Keyboard, VK_DELETE, true},
    {"Home", nullptr, KeyKind::Keyboard, VK_HOME, true},
    {"End", nullptr, KeyKind::Keyboard, VK_END, true},
    {"PgUp", "pageup", KeyKind::Keyboard, VK_PRIOR, true},
    {"PgDn", "pagedown", KeyKind::Keyboard, VK_NEXT, true},
    {"Up", nullptr, KeyKind::Keyboard, VK_UP, true},
    {"Down", nullptr, KeyKind::Keyboard, VK_DOWN, true},
    {"Left", nullptr, KeyKind::Keyboard, VK_LEFT, true},
    {"Right", nullptr, KeyKind::Keyboard, VK_RIGHT, true},

    // Numpad
    {"Num0", "numpad0", KeyKind::Keyboard, VK_NUMPAD0 + 0, false},
    {"Num1", "numpad1", KeyKind::Keyboard, VK_NUMPAD0 + 1, false},
    {"Num2", "numpad2", KeyKind::Keyboard, VK_NUMPAD0 + 2, false},
    {"Num3", "numpad3", KeyKind::Keyboard, VK_NUMPAD0 + 3, false},
    {"Num4", "numpad4", KeyKind::Keyboard, VK_NUMPAD0 + 4, false},
    {"Num5", "numpad5", KeyKind::Keyboard, VK_NUMPAD0 + 5, false},
    {"Num6", "numpad6", KeyKind::Keyboard, VK_NUMPAD0 + 6, false},
    {"Num7", "numpad7", KeyKind::Keyboard, VK_NUMPAD0 + 7, false},
    {"Num8", "numpad8", KeyKind::Keyboard, VK_NUMPAD0 + 8, false},
    {"Num9", "numpad9", KeyKind::Keyboard, VK_NUMPAD0 + 9, false},
    {"NumLock", nullptr, KeyKind::Keyboard, VK_NUMLOCK, true},
    {"NumAdd", nullptr, KeyKind::Keyboard, VK_ADD, false},
    {"NumSub", nullptr, KeyKind::Keyboard, VK_SUBTRACT, false},
    {"NumMul", nullptr, KeyKind::Keyboard, VK_MULTIPLY, false},
    {"NumDiv", nullptr, KeyKind::Keyboard, VK_DIVIDE, true},
    {"NumDot", nullptr, KeyKind::Keyboard, VK_DECIMAL, false},

    // Punctuation
    {"Minus", "-", KeyKind::Keyboard, VK_OEM_MINUS, false},
    {"Equal", "=", KeyKind::Keyboard, VK_OEM_PLUS, false},
    {"LBracket", "[", KeyKind::Keyboard, VK_OEM_4, false},
    {"RBracket", "]", KeyKind::Keyboard, VK_OEM_6, false},
    {"Backslash", "\\", KeyKind::Keyboard, VK_OEM_5, false},
    {"Semicolon", ";", KeyKind::Keyboard, VK_OEM_1, false},
    {"Quote", "'", KeyKind::Keyboard, VK_OEM_7, false},
    {"Comma", ",", KeyKind::Keyboard, VK_OEM_COMMA, false},
    {"Period", ".", KeyKind::Keyboard, VK_OEM_PERIOD, false},
    {"Slash", "/", KeyKind::Keyboard, VK_OEM_2, false},
    {"Backtick", "`", KeyKind::Keyboard, VK_OEM_3, false},
};

std::string ToLower(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string Trim(std::string_view s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return std::string(s.substr(a, b - a));
}

int ClampTiming(int v, int fallback) noexcept {
    if (v < 0) return fallback;
    if (v > kMaxTimingMs) return kMaxTimingMs;
    return v;
}

} // namespace

const char* StepTypeToString(StepType t) noexcept {
    switch (t) {
        case StepType::Key: return "key";
        case StepType::Lmb: return "lmb";
        case StepType::Rmb: return "rmb";
        case StepType::Wait: return "wait";
    }
    return "key";
}

bool ParseStepType(std::string_view s, StepType& out) noexcept {
    const std::string low = ToLower(Trim(s));
    if (low == "key") { out = StepType::Key; return true; }
    if (low == "lmb") { out = StepType::Lmb; return true; }
    if (low == "rmb") { out = StepType::Rmb; return true; }
    if (low == "wait") { out = StepType::Wait; return true; }
    return false;
}

const char* SpamModeToString(SpamMode m) noexcept {
    return m == SpamMode::Hold ? "hold" : "toggle";
}

bool ParseSpamMode(std::string_view s, SpamMode& out) noexcept {
    const std::string low = ToLower(Trim(s));
    if (low == "toggle") { out = SpamMode::Toggle; return true; }
    if (low == "hold") { out = SpamMode::Hold; return true; }
    return false;
}

const char* LockStateToString(LockState s) noexcept {
    switch (s) {
        case LockState::Off: return "off";
        case LockState::Wait: return "wait";
        case LockState::Lock: return "lock";
    }
    return "off";
}

std::string CanonicalizeKeyName(std::string_view raw) {
    const std::string trimmed = Trim(raw);
    if (trimmed.empty()) return {};
    if (trimmed.size() == 1) {
        const unsigned char ch = static_cast<unsigned char>(trimmed[0]);
        if (ch >= 'A' && ch <= 'Z') return std::string(1, static_cast<char>(ch - 'A' + 'a'));
        if (ch >= 'a' && ch <= 'z') return std::string(1, static_cast<char>(ch));
        if (ch >= '0' && ch <= '9') return std::string(1, static_cast<char>(ch));
    }
    const std::string low = ToLower(trimmed);
    for (const auto& entry : kKeyTable) {
        if (low == ToLower(entry.name)) return entry.name;
        if (entry.alias && low == ToLower(entry.alias)) return entry.name;
    }
    return {};
}

ResolvedKey ResolveKey(std::string_view name) noexcept {
    const std::string canonical = CanonicalizeKeyName(name);
    if (canonical.empty()) return {};
    if (canonical.size() == 1) {
        const unsigned char ch = static_cast<unsigned char>(canonical[0]);
        if (ch >= 'a' && ch <= 'z') {
            return {KeyKind::Keyboard, static_cast<uint32_t>(ch - 'a' + 'A'), false};
        }
        if (ch >= '0' && ch <= '9') {
            return {KeyKind::Keyboard, static_cast<uint32_t>(ch), false};
        }
    }
    for (const auto& entry : kKeyTable) {
        if (canonical == entry.name) {
            return {entry.kind, entry.vk, entry.extended};
        }
    }
    return {};
}

std::string KeyNameFromVk(uint32_t vk, uint32_t scanCode, bool extended) {
    // Disambiguate generic Shift/Ctrl/Alt when LL hook provides specific VK or scan code.
    if (vk == 0x10) vk = (scanCode == 0x36) ? VK_RSHIFT : VK_LSHIFT;
    else if (vk == 0x11) vk = extended ? VK_RCONTROL : VK_LCONTROL;
    else if (vk == 0x12) vk = extended ? VK_RMENU : VK_LMENU;
    else if (vk == VK_RETURN && extended) return "Enter";

    if (vk >= 'A' && vk <= 'Z') {
        return std::string(1, static_cast<char>(vk - 'A' + 'a'));
    }
    if (vk >= '0' && vk <= '9') {
        return std::string(1, static_cast<char>(vk));
    }
    for (const auto& entry : kKeyTable) {
        if (entry.vk == vk) return entry.name;
    }
    return {};
}

bool IsMouseKeyName(std::string_view name) noexcept {
    return ResolveKey(name).kind == KeyKind::Mouse;
}

int ComputeComboTotalMs(const ComboProfile& profile) noexcept {
    if (profile.steps.empty()) return 0;
    int64_t total = 0;
    const size_t n = profile.steps.size();
    for (size_t i = 0; i < n; ++i) {
        const auto& step = profile.steps[i];
        const int hold = ClampTiming(profile.overrideAll ? profile.defaultHoldMs : step.holdMs, 0);
        const int delay = ClampTiming(profile.overrideAll ? profile.defaultDelayMs : step.delayMs, 0);
        if (step.type == StepType::Wait) {
            total += delay;
        } else {
            total += hold;
            if (i + 1 < n) total += delay;
        }
    }
    return static_cast<int>(std::min<int64_t>(total, 3600000));
}

HydraxConfig MakeDefaultConfig() {
    HydraxConfig cfg;
    cfg.allowAnyWindow = false;
    cfg.theme = "light";
    cfg.lang = "vi";
    cfg.activeComboId = "default-blox";

    cfg.hotkeys.lockRmb = "F1";
    cfg.hotkeys.spamKey = "XButton1";
    cfg.hotkeys.combo = "XButton2";
    cfg.hotkeys.emergencyStop = "F10";
    cfg.hotkeys.recordCombo = "F9";

    cfg.lockMouse.enabled = true;
    cfg.lockMouse.lockImmediately = false;

    cfg.spam.enabled = true;
    cfg.spam.key = "r";
    cfg.spam.downMs = 5;
    cfg.spam.upMs = 5;
    cfg.spam.mode = SpamMode::Toggle;

    // Exact default sequence from roblox_macro.ahk:
    // ["3", "x", "z", "1", "c", "x", "z"]
    // holds: [50, 50, 50, 50, 50, 50, 50]
    // gaps:  [0, 500, 0, 300, 500, 500]
    ComboProfile blox;
    blox.id = "default-blox";
    blox.name = "Blox Fruit (M\xe1\xba\xb7" "c \xc4\x91\xe1\xbb\x8b" "nh)"; // "Blox Fruit (Mặc định)"
    blox.defaultDelayMs = 100;
    blox.defaultHoldMs = 50;
    blox.overrideAll = false;
    blox.steps = {
        {StepType::Key, "3", 50, 0},
        {StepType::Key, "x", 50, 500},
        {StepType::Key, "z", 50, 0},
        {StepType::Key, "1", 50, 300},
        {StepType::Key, "c", 50, 500},
        {StepType::Key, "x", 50, 500},
        {StepType::Key, "z", 50, 0},
    };
    cfg.combos.push_back(std::move(blox));
    return cfg;
}

void NormalizeConfig(HydraxConfig& cfg) {
    if (cfg.theme != "dark" && cfg.theme != "light") cfg.theme = "light";
    if (cfg.lang != "en" && cfg.lang != "vi") cfg.lang = "vi";

    auto fixHotkey = [](std::string& key, const char* fallback) {
        if (key.empty()) return; // allow intentionally unbound hotkey
        const std::string c = CanonicalizeKeyName(key);
        key = c.empty() ? std::string(fallback) : c;
    };
    fixHotkey(cfg.hotkeys.lockRmb, "F1");
    fixHotkey(cfg.hotkeys.spamKey, "XButton1");
    fixHotkey(cfg.hotkeys.combo, "XButton2");
    fixHotkey(cfg.hotkeys.emergencyStop, "F10");
    fixHotkey(cfg.hotkeys.recordCombo, "F9");

    const std::string spamCanon = CanonicalizeKeyName(cfg.spam.key);
    cfg.spam.key = spamCanon.empty() ? "r" : spamCanon;
    cfg.spam.downMs = std::clamp(cfg.spam.downMs, 1, kMaxTimingMs);
    cfg.spam.upMs = std::clamp(cfg.spam.upMs, 1, kMaxTimingMs);

    if (cfg.combos.size() > kMaxCombos) {
        cfg.combos.resize(kMaxCombos);
    }

    int autoIdx = 1;
    for (auto& combo : cfg.combos) {
        if (combo.id.empty()) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "combo-%d", autoIdx++);
            combo.id = buf;
        }
        // Keep ids simple & safe.
        std::string safeId;
        safeId.reserve(combo.id.size());
        for (unsigned char ch : combo.id) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                (ch >= '0' && ch <= '9') || ch == '-' || ch == '_') {
                safeId.push_back(static_cast<char>(ch));
            }
        }
        if (safeId.empty()) {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "combo-%d", autoIdx++);
            safeId = buf;
        }
        combo.id = std::move(safeId);

        if (combo.name.empty()) combo.name = "Combo";
        if (combo.name.size() > 64) combo.name.resize(64);
        combo.defaultDelayMs = std::clamp(combo.defaultDelayMs, 0, kMaxTimingMs);
        combo.defaultHoldMs = std::clamp(combo.defaultHoldMs, 0, kMaxTimingMs);

        if (combo.steps.size() > kMaxStepsPerCombo) {
            combo.steps.resize(kMaxStepsPerCombo);
        }
        for (auto& step : combo.steps) {
            step.holdMs = std::clamp(step.holdMs, 0, kMaxTimingMs);
            step.delayMs = std::clamp(step.delayMs, 0, kMaxTimingMs);
            if (step.type == StepType::Key) {
                const std::string kc = CanonicalizeKeyName(step.key);
                if (kc.empty()) {
                    step.type = StepType::Wait;
                    step.key.clear();
                } else if (kc == "LButton") {
                    step.type = StepType::Lmb;
                    step.key.clear();
                } else if (kc == "RButton") {
                    step.type = StepType::Rmb;
                    step.key.clear();
                } else {
                    step.key = kc;
                }
            } else {
                step.key.clear();
            }
        }
    }

    if (cfg.combos.empty()) {
        auto def = MakeDefaultConfig();
        cfg.combos = std::move(def.combos);
        cfg.activeComboId = cfg.combos.front().id;
    }

    // Deduplicate combo IDs if any collision occurred.
    for (size_t i = 0; i < cfg.combos.size(); ++i) {
        for (size_t j = 0; j < i; ++j) {
            if (cfg.combos[i].id == cfg.combos[j].id) {
                char buf[32];
                std::snprintf(buf, sizeof(buf), "-%zu", i + 1);
                cfg.combos[i].id += buf;
            }
        }
    }

    const bool activeExists = std::any_of(cfg.combos.begin(), cfg.combos.end(),
        [&](const ComboProfile& p) { return p.id == cfg.activeComboId; });
    if (!activeExists) {
        cfg.activeComboId = cfg.combos.front().id;
    }
}

} // namespace hydrax

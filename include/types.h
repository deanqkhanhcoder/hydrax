#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hydrax {

constexpr uint16_t kDefaultPort = 47750;
constexpr const char* kAppVersion = "v1.0.0";
constexpr int kMaxCombos = 32;
constexpr int kMaxStepsPerCombo = 128;
constexpr int kMaxTimingMs = 60000;

enum class StepType : uint8_t {
    Key = 0,
    Lmb = 1,
    Rmb = 2,
    Wait = 3,
};

enum class SpamMode : uint8_t {
    Toggle = 0,
    Hold = 1,
};

enum class LockState : uint8_t {
    Off = 0,
    Wait = 1,
    Lock = 2,
};

struct ComboStep {
    StepType type = StepType::Key;
    std::string key = "1";
    int holdMs = 50;
    int delayMs = 100;
};

struct ComboProfile {
    std::string id;
    std::string name;
    int defaultDelayMs = 100;
    int defaultHoldMs = 50;
    bool overrideAll = false;
    std::vector<ComboStep> steps;
};

struct HotkeyConfig {
    std::string lockRmb = "F1";
    std::string spamKey = "XButton1";
    std::string combo = "XButton2";
    std::string emergencyStop = "F10";
    std::string recordCombo = "F9";
};

struct LockMouseConfig {
    bool enabled = true;
    bool lockImmediately = false;
};

struct SpamConfig {
    bool enabled = true;
    std::string key = "r";
    int downMs = 5;
    int upMs = 5;
    SpamMode mode = SpamMode::Toggle;
};

struct HydraxConfig {
    bool allowAnyWindow = false;
    std::string theme = "light"; // "light" | "dark"
    std::string lang = "en";     // "vi" | "en"
    std::string activeComboId = "default-blox";
    HotkeyConfig hotkeys;
    LockMouseConfig lockMouse;
    SpamConfig spam;
    std::vector<ComboProfile> combos;
};

struct LiveTelemetry {
    bool paused = false;
    bool targetActive = false;
    bool robloxRunning = false;
    std::string targetName;
    bool allowAnyWindow = false;
    LockState lockState = LockState::Off;
    bool spamActive = false;
    bool comboRunning = false;
    int comboStepIndex = -1;
    int comboStepCount = 0;
    int comboTotalMs = 0;
    std::string activeComboId;
    bool recording = false;
    int recordingSteps = 0;
    int recordingElapsedMs = 0;
    bool capturing = false;
    std::string captureMode;
};

enum class KeyKind : uint8_t {
    None = 0,
    Keyboard = 1,
    Mouse = 2,
};

struct ResolvedKey {
    KeyKind kind = KeyKind::None;
    uint32_t code = 0; // VK_* for keyboard, virtual mouse code (VK_LBUTTON etc.) for mouse
    bool extended = false;
};

const char* StepTypeToString(StepType t) noexcept;
bool ParseStepType(std::string_view s, StepType& out) noexcept;

const char* SpamModeToString(SpamMode m) noexcept;
bool ParseSpamMode(std::string_view s, SpamMode& out) noexcept;

const char* LockStateToString(LockState s) noexcept;

// Canonical key <-> VK mapping (case-insensitive lookup on input).
std::string CanonicalizeKeyName(std::string_view raw);
ResolvedKey ResolveKey(std::string_view name) noexcept;
std::string KeyNameFromVk(uint32_t vk, uint32_t scanCode = 0, bool extended = false);
bool IsMouseKeyName(std::string_view name) noexcept;

int ComputeComboTotalMs(const ComboProfile& profile) noexcept;
HydraxConfig MakeDefaultConfig();
void NormalizeConfig(HydraxConfig& cfg);

} // namespace hydrax

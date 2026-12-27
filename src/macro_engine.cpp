#include "macro_engine.h"
#include "input_sender.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <tlhelp32.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cwchar>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace hydrax::engine {
namespace {

using SteadyClock = std::chrono::steady_clock;
using TimePoint = SteadyClock::time_point;

enum class PendingOpKind : uint8_t {
    RmbDown,
    RmbUp,
    KeyDown,
    KeyUp,
};

struct PendingOp {
    PendingOpKind kind = PendingOpKind::RmbUp;
    std::string key;
};

struct ResolvedHotkeys {
    ResolvedKey lockRmb;
    ResolvedKey spamKey;
    ResolvedKey combo;
    ResolvedKey emergencyStop;
    ResolvedKey recordCombo;
};

struct RecordPress {
    std::string key;
    bool isLmb = false;
    bool isRmb = false;
    TimePoint downAt;
};

// Synchronized engine state. Never hold s_mutex across SendInput or callbacks!
std::mutex s_mutex;
std::condition_variable s_cv;
std::atomic<bool> s_running{false};
std::atomic<bool> s_timerPeriodActive{false};

Callbacks s_callbacks;
HydraxConfig s_cfg;
ResolvedHotkeys s_hk;

bool s_paused = false;
bool s_robloxFocused = false;
bool s_robloxRunning = false;
std::string s_focusedExeName;

// Debounce flags for held physical hotkeys (prevent OS auto-repeat).
bool s_lockHkDown = false;
bool s_spamHkDown = false;
bool s_comboHkDown = false;
bool s_stopHkDown = false;
bool s_recordHkDown = false;

// Lock Mouse (RMB) state machine (mirrors roblox_macro.ahk).
bool s_lockArmed = false;
bool s_userHoldingRmb = false;
bool s_macroHoldingRmb = false;

// Spam Key state.
bool s_spamActive = false;
bool s_spamSentDown = false;
std::string s_spamRunningKey;
int s_spamDownMs = 5;
int s_spamUpMs = 5;
TimePoint s_spamNextAt{};

// Combo Runner state.
bool s_comboRunning = false;
bool s_comboSentDown = false;
int s_comboStepIdx = -1;
std::string s_comboActiveKey;
StepType s_comboActiveType = StepType::Key;
std::string s_comboRunningId;
std::vector<ComboStep> s_comboSnapshot;
int s_comboDefaultHoldMs = 50;
int s_comboDefaultDelayMs = 100;
bool s_comboOverrideAll = false;
TimePoint s_comboNextAt{};

// Key Capture state.
bool s_capturing = false;
std::string s_captureMode;
TimePoint s_captureDeadline{};

// Combo Recorder state.
bool s_recording = false;
std::string s_recordComboId;
TimePoint s_recordStartAt{};
TimePoint s_recordIgnoreUntil{};
bool s_recordIgnoreInitialLmbUp = false;
TimePoint s_recordLastUpAt{};
bool s_recordHasPrevious = false;
std::map<std::string, RecordPress> s_recordActive;
std::vector<ComboStep> s_recordSteps;

// Ordered input queue drained on the worker thread (keeps hooks lock-tiny & fast).
std::deque<PendingOp> s_pendingOps;
bool s_telemetryDirty = true;

// Threads & hooks.
std::thread s_hookThread;
std::atomic<DWORD> s_hookThreadId{0};
HHOOK s_kbHook = nullptr;
HHOOK s_msHook = nullptr;
HWINEVENTHOOK s_winEventHook = nullptr;
std::thread s_workerThread;

// Notifications queued outside s_mutex.
struct OutgoingEvents {
    bool sendTelemetry = false;
    LiveTelemetry telemetry;
    bool sendCapture = false;
    std::string captureKey;
    bool captureCancelled = false;
    bool sendRecordDone = false;
    std::string recordComboId;
    std::vector<ComboStep> recordedSteps;
};

int64_t MsBetween(TimePoint a, TimePoint b) noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(b - a).count();
}

void UpdateTimerResolutionLocked() {
    const bool needHighRes = s_spamActive || s_comboRunning;
    if (needHighRes && !s_timerPeriodActive.load(std::memory_order_relaxed)) {
        timeBeginPeriod(1);
        s_timerPeriodActive.store(true, std::memory_order_relaxed);
    } else if (!needHighRes && s_timerPeriodActive.load(std::memory_order_relaxed)) {
        timeEndPeriod(1);
        s_timerPeriodActive.store(false, std::memory_order_relaxed);
    }
}

void RebuildHotkeysLocked() {
    s_hk.lockRmb = ResolveKey(s_cfg.hotkeys.lockRmb);
    s_hk.spamKey = ResolveKey(s_cfg.hotkeys.spamKey);
    s_hk.combo = ResolveKey(s_cfg.hotkeys.combo);
    s_hk.emergencyStop = ResolveKey(s_cfg.hotkeys.emergencyStop);
    s_hk.recordCombo = ResolveKey(s_cfg.hotkeys.recordCombo);
}

bool IsTargetActiveLocked() noexcept {
    return s_cfg.allowAnyWindow || s_robloxFocused;
}

LockState ComputeLockStateLocked() noexcept {
    if (!s_lockArmed) return LockState::Off;
    if (s_macroHoldingRmb) return LockState::Lock;
    return LockState::Wait;
}

const ComboProfile* FindActiveComboLocked() noexcept {
    for (const auto& c : s_cfg.combos) {
        if (c.id == s_cfg.activeComboId) return &c;
    }
    return s_cfg.combos.empty() ? nullptr : &s_cfg.combos.front();
}

LiveTelemetry BuildTelemetryLocked() {
    LiveTelemetry t;
    t.paused = s_paused;
    t.targetActive = IsTargetActiveLocked();
    t.robloxRunning = s_robloxRunning || s_robloxFocused;
    t.targetName = s_focusedExeName;
    t.allowAnyWindow = s_cfg.allowAnyWindow;
    t.lockState = ComputeLockStateLocked();
    t.spamActive = s_spamActive;
    t.comboRunning = s_comboRunning;
    t.comboStepIndex = s_comboStepIdx;
    if (s_comboRunning) {
        t.comboStepCount = static_cast<int>(s_comboSnapshot.size());
        t.activeComboId = s_comboRunningId;
    } else if (const auto* active = FindActiveComboLocked()) {
        t.comboStepCount = static_cast<int>(active->steps.size());
        t.comboTotalMs = ComputeComboTotalMs(*active);
        t.activeComboId = active->id;
    }
    if (s_comboRunning) {
        ComboProfile tmp;
        tmp.steps = s_comboSnapshot;
        tmp.overrideAll = s_comboOverrideAll;
        tmp.defaultHoldMs = s_comboDefaultHoldMs;
        tmp.defaultDelayMs = s_comboDefaultDelayMs;
        t.comboTotalMs = ComputeComboTotalMs(tmp);
    }
    t.recording = s_recording;
    t.recordingSteps = static_cast<int>(s_recordSteps.size());
    t.recordingElapsedMs = s_recording
        ? static_cast<int>(std::max<int64_t>(0, MsBetween(s_recordStartAt, SteadyClock::now())))
        : 0;
    t.capturing = s_capturing;
    t.captureMode = s_captureMode;
    return t;
}

void EnqueueRmbLocked(bool down) {
    if (down && !s_macroHoldingRmb) {
        s_macroHoldingRmb = true;
        s_pendingOps.push_back({PendingOpKind::RmbDown, {}});
        s_telemetryDirty = true;
    } else if (!down && s_macroHoldingRmb) {
        s_macroHoldingRmb = false;
        s_pendingOps.push_back({PendingOpKind::RmbUp, {}});
        s_telemetryDirty = true;
    }
}

void StopSpamLocked() {
    const bool wasActive = s_spamActive;
    s_spamActive = false;
    if (s_spamSentDown && !s_spamRunningKey.empty()) {
        s_pendingOps.push_back({PendingOpKind::KeyUp, s_spamRunningKey});
        s_spamSentDown = false;
    }
    s_spamRunningKey.clear();
    if (wasActive) s_telemetryDirty = true;
    UpdateTimerResolutionLocked();
}

void StopComboLocked() {
    const bool wasRunning = s_comboRunning;
    s_comboRunning = false;
    s_comboStepIdx = -1;
    if (s_comboSentDown) {
        if (s_comboActiveType == StepType::Lmb) {
            s_pendingOps.push_back({PendingOpKind::KeyUp, "LButton"});
        } else if (s_comboActiveType == StepType::Rmb) {
            s_pendingOps.push_back({PendingOpKind::KeyUp, "RButton"});
        } else if (!s_comboActiveKey.empty()) {
            s_pendingOps.push_back({PendingOpKind::KeyUp, s_comboActiveKey});
        }
        s_comboSentDown = false;
    }
    s_comboActiveKey.clear();
    s_comboSnapshot.clear();
    s_comboRunningId.clear();
    if (wasRunning) s_telemetryDirty = true;
    UpdateTimerResolutionLocked();
}

// Mirrors PauseOnLeave() in roblox_macro.ahk: keeps lockArmed ON, releases active holds/spam/combo.
void PauseOnLeaveLocked() {
    EnqueueRmbLocked(false);
    StopSpamLocked();
    StopComboLocked();
}

void DisarmAllLocked() {
    s_lockArmed = false;
    s_userHoldingRmb = false;
    EnqueueRmbLocked(false);
    StopSpamLocked();
    StopComboLocked();
    s_telemetryDirty = true;
}

void StartSpamLocked() {
    if (!s_cfg.spam.enabled || s_paused || !IsTargetActiveLocked()) return;
    if (s_spamActive) return;
    s_spamActive = true;
    s_spamSentDown = false;
    s_spamRunningKey = s_cfg.spam.key;
    s_spamDownMs = std::max(1, s_cfg.spam.downMs);
    s_spamUpMs = std::max(1, s_cfg.spam.upMs);
    s_spamNextAt = SteadyClock::now(); // Fire down immediately on next worker tick.
    s_telemetryDirty = true;
    UpdateTimerResolutionLocked();
}

void ToggleLockLocked() {
    if (!s_cfg.lockMouse.enabled || s_paused) return;
    if (!s_lockArmed) {
        s_lockArmed = true;
        if (s_cfg.lockMouse.lockImmediately && IsTargetActiveLocked()) {
            s_userHoldingRmb = false;
            EnqueueRmbLocked(true);
        } else {
            s_userHoldingRmb = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
        }
    } else {
        s_lockArmed = false;
        s_userHoldingRmb = false;
        EnqueueRmbLocked(false);
    }
    s_telemetryDirty = true;
}

void StartComboLocked() {
    if (s_paused || !IsTargetActiveLocked()) return;
    if (s_comboRunning) return; // Exact AHK behavior: ignore re-press while running.
    const ComboProfile* active = FindActiveComboLocked();
    if (!active || active->steps.empty()) return;

    s_comboRunning = true;
    s_comboSentDown = false;
    s_comboStepIdx = 0;
    s_comboActiveKey.clear();
    s_comboRunningId = active->id;
    s_comboSnapshot = active->steps;
    s_comboDefaultHoldMs = active->defaultHoldMs;
    s_comboDefaultDelayMs = active->defaultDelayMs;
    s_comboOverrideAll = active->overrideAll;
    s_comboNextAt = SteadyClock::now();
    s_telemetryDirty = true;
    UpdateTimerResolutionLocked();
}

bool MatchesKey(const ResolvedKey& target, KeyKind kind, uint32_t vk) noexcept {
    if (target.kind == KeyKind::None || target.kind != kind) return false;
    if (target.code == vk) return true;
    // Match left/right variants if a user ever stored a generic modifier.
    return false;
}

bool IsModifierLeaveKey(uint32_t vk) noexcept {
    return vk == VK_LWIN || vk == VK_RWIN;
}

bool IsAltTabDown(uint32_t vk) noexcept {
    return vk == VK_TAB && ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0);
}

void FinishRecordingLocked(bool trimTrailingLmb, OutgoingEvents& out) {
    if (!s_recording) return;
    s_recording = false;
    s_recordActive.clear();

    if (trimTrailingLmb && !s_recordSteps.empty() && s_recordSteps.back().type == StepType::Lmb) {
        s_recordSteps.pop_back();
    }
    if (!s_recordSteps.empty()) {
        s_recordSteps.back().delayMs = 0;
    }

    // Apply recorded steps into the target combo profile.
    for (auto& c : s_cfg.combos) {
        if (c.id == s_recordComboId) {
            c.steps = s_recordSteps;
            if (c.steps.size() > kMaxStepsPerCombo) c.steps.resize(kMaxStepsPerCombo);
            break;
        }
    }

    out.sendRecordDone = true;
    out.recordComboId = s_recordComboId;
    out.recordedSteps = s_recordSteps;
    s_recordSteps.clear();
    s_recordHasPrevious = false;
    s_recordIgnoreInitialLmbUp = false;
    // Clear record hotkey latch so releasing F9 after stopping never leaves it stuck.
    s_recordHkDown = false;
    s_telemetryDirty = true;
}

void HandleRecordEventLocked(KeyKind kind, uint32_t vk, uint32_t scanCode, bool extended,
                             bool isDown, TimePoint now, OutgoingEvents& out, bool& swallow) {
    // Always keep record hotkey latch consistent when released during recording.
    if (!isDown && MatchesKey(s_hk.recordCombo, kind, vk) && s_recordHkDown) {
        s_recordHkDown = false;
        swallow = true;
        return;
    }
    // Stop recording globally via Record hotkey or Escape.
    if (isDown && (MatchesKey(s_hk.recordCombo, kind, vk) ||
                   (kind == KeyKind::Keyboard && vk == VK_ESCAPE))) {
        swallow = true;
        FinishRecordingLocked(false, out);
        return;
    }

    if (now < s_recordIgnoreUntil) {
        if (!isDown && kind == KeyKind::Mouse && vk == VK_LBUTTON && s_recordIgnoreInitialLmbUp) {
            s_recordIgnoreInitialLmbUp = false;
        }
        return;
    }
    if (!isDown && kind == KeyKind::Mouse && vk == VK_LBUTTON && s_recordIgnoreInitialLmbUp) {
        s_recordIgnoreInitialLmbUp = false;
        return;
    }

    // Ignore Alt+Tab and Windows keys during recording.
    if (kind == KeyKind::Keyboard && (vk == VK_LWIN || vk == VK_RWIN || IsAltTabDown(vk))) {
        return;
    }

    std::string keyName;
    bool isLmb = false;
    bool isRmb = false;
    if (kind == KeyKind::Mouse) {
        if (vk == VK_LBUTTON) { keyName = "LButton"; isLmb = true; }
        else if (vk == VK_RBUTTON) { keyName = "RButton"; isRmb = true; }
        else return; // Ignore MMB/MB4/MB5 during combo record.
    } else {
        keyName = KeyNameFromVk(vk, scanCode, extended);
        if (keyName.empty()) return;
    }

    if (isDown) {
        if (s_recordActive.count(keyName)) return; // ignore auto-repeat
        if (s_recordSteps.size() >= kMaxStepsPerCombo) {
            FinishRecordingLocked(false, out);
            return;
        }
        s_recordActive[keyName] = {keyName, isLmb, isRmb, now};
    } else {
        auto it = s_recordActive.find(keyName);
        if (it == s_recordActive.end()) return;
        const RecordPress press = it->second;
        s_recordActive.erase(it);

        const int holdMs = static_cast<int>(std::clamp<int64_t>(MsBetween(press.downAt, now), 1, kMaxTimingMs));
        if (s_recordHasPrevious && !s_recordSteps.empty()) {
            const int gapMs = static_cast<int>(std::clamp<int64_t>(MsBetween(s_recordLastUpAt, press.downAt), 0, kMaxTimingMs));
            s_recordSteps.back().delayMs = gapMs;
        }

        ComboStep step;
        if (press.isLmb) step.type = StepType::Lmb;
        else if (press.isRmb) step.type = StepType::Rmb;
        else { step.type = StepType::Key; step.key = press.key; }
        step.holdMs = holdMs;
        step.delayMs = 0;
        s_recordSteps.push_back(std::move(step));
        s_recordLastUpAt = now;
        s_recordHasPrevious = true;
        s_telemetryDirty = true;
    }
}

void DispatchEvents(const OutgoingEvents& ev) {
    if (ev.sendCapture && s_callbacks.onCaptureResult) {
        s_callbacks.onCaptureResult(ev.captureKey, ev.captureCancelled);
    }
    if (ev.sendRecordDone && s_callbacks.onRecordDone) {
        s_callbacks.onRecordDone(ev.recordComboId, ev.recordedSteps);
    }
    if (ev.sendTelemetry && s_callbacks.onTelemetry) {
        s_callbacks.onTelemetry(ev.telemetry);
    }
}

bool ProcessInputEvent(KeyKind kind, uint32_t vk, uint32_t scanCode, bool extended, bool isDown) {
    bool swallow = false;
    OutgoingEvents out;
    const TimePoint now = SteadyClock::now();

    {
        std::lock_guard<std::mutex> lock(s_mutex);

        // 1. Key capture takes top priority (swallows pressed key so browser doesn't navigate/open help).
        if (s_capturing) {
            if (!isDown) {
                return true;
            }
            if (kind == KeyKind::Keyboard && vk == VK_ESCAPE) {
                s_capturing = false;
                s_captureMode.clear();
                s_telemetryDirty = true;
                out.sendCapture = true;
                out.captureCancelled = true;
                swallow = true;
            } else {
                const bool allowMouse = (s_captureMode == "hotkey");
                if (kind == KeyKind::Mouse && (!allowMouse || vk == VK_LBUTTON)) {
                    return false;
                }
                const std::string name = KeyNameFromVk(vk, scanCode, extended);
                if (!name.empty()) {
                    s_capturing = false;
                    s_captureMode.clear();
                    s_telemetryDirty = true;
                    out.sendCapture = true;
                    out.captureKey = name;
                    swallow = true;
                }
            }
            // Push live elapsed time while recording.
            if (s_recording) {
                s_telemetryDirty = true;
            }
            if (s_telemetryDirty) {
                out.sendTelemetry = true;
                out.telemetry = BuildTelemetryLocked();
                s_telemetryDirty = false;
            }
            s_cv.notify_one();
            goto dispatch;
        }

        // 2. Combo recording mode (observes real keys without swallowing them).
        if (s_recording) {
            HandleRecordEventLocked(kind, vk, scanCode, extended, isDown, now, out, swallow);
            // Push live elapsed time while recording.
            if (s_recording) {
                s_telemetryDirty = true;
            }
            if (s_telemetryDirty) {
                out.sendTelemetry = true;
                out.telemetry = BuildTelemetryLocked();
                s_telemetryDirty = false;
            }
            s_cv.notify_one();
            goto dispatch;
        }

        // 3. Alt+Tab / Win key release safety (mirrors roblox_macro.ahk ~*!Tab / ~*LWin / ~*RWin).
        if (kind == KeyKind::Keyboard && isDown && (IsModifierLeaveKey(vk) || IsAltTabDown(vk))) {
            if (s_macroHoldingRmb || s_spamActive || s_comboRunning) {
                PauseOnLeaveLocked();
                s_cv.notify_one();
            }
            // Do NOT swallow Alt+Tab or Win!
        }

        // 4. Record hotkey (works globally so user can hit F9 while in Roblox).
        if (MatchesKey(s_hk.recordCombo, kind, vk)) {
            if (isDown) {
                if (!s_recordHkDown) {
                    s_recordHkDown = true;
                    if (IsTargetActiveLocked() && !s_paused) {
                        const auto* active = FindActiveComboLocked();
                        if (active) {
                            PauseOnLeaveLocked();
                            s_recording = true;
                            s_recordComboId = active->id;
                            s_recordStartAt = now;
                            s_recordIgnoreUntil = now + std::chrono::milliseconds(50);
                            s_recordIgnoreInitialLmbUp = false;
                            s_recordHasPrevious = false;
                            s_recordActive.clear();
                            s_recordSteps.clear();
                            s_telemetryDirty = true;
                            swallow = true;
                        }
                    }
                } else {
                    swallow = true;
                }
            } else {
                if (s_recordHkDown) {
                    s_recordHkDown = false;
                    swallow = true;
                }
            }
            goto finalize;
        }

        // 5. Emergency Stop hotkey (always active globally when pressed).
        if (MatchesKey(s_hk.emergencyStop, kind, vk)) {
            if (isDown) {
                if (!s_stopHkDown) {
                    s_stopHkDown = true;
                    DisarmAllLocked();
                }
                swallow = true;
            } else if (s_stopHkDown) {
                s_stopHkDown = false;
                swallow = true;
            }
            goto finalize;
        }

        // 6. Hotkey UP handling even if focus switched while held.
        if (!isDown) {
            if (MatchesKey(s_hk.lockRmb, kind, vk) && s_lockHkDown) {
                s_lockHkDown = false;
                swallow = true;
                goto finalize;
            }
            if (MatchesKey(s_hk.spamKey, kind, vk) && s_spamHkDown) {
                s_spamHkDown = false;
                if (s_cfg.spam.mode == SpamMode::Hold) StopSpamLocked();
                swallow = true;
                goto finalize;
            }
            if (MatchesKey(s_hk.combo, kind, vk) && s_comboHkDown) {
                s_comboHkDown = false;
                swallow = true;
                goto finalize;
            }
            if (kind == KeyKind::Mouse && vk == VK_RBUTTON && s_userHoldingRmb) {
                s_userHoldingRmb = false;
                if (s_lockArmed && s_cfg.lockMouse.enabled && IsTargetActiveLocked() && !s_paused) {
                    EnqueueRmbLocked(true);
                }
                swallow = true;
                goto finalize;
            }
        }

        // 7. Active target & not paused gates for triggering hotkeys.
        if (s_paused || !IsTargetActiveLocked()) {
            goto finalize;
        }

        if (isDown && MatchesKey(s_hk.lockRmb, kind, vk)) {
            if (!s_lockHkDown) {
                s_lockHkDown = true;
                ToggleLockLocked();
            }
            swallow = true;
            goto finalize;
        }

        if (isDown && MatchesKey(s_hk.spamKey, kind, vk)) {
            if (!s_spamHkDown) {
                s_spamHkDown = true;
                if (s_cfg.spam.enabled) {
                    if (s_cfg.spam.mode == SpamMode::Toggle) {
                        if (s_spamActive) StopSpamLocked();
                        else StartSpamLocked();
                    } else {
                        StartSpamLocked();
                    }
                }
            }
            swallow = true;
            goto finalize;
        }

        if (isDown && MatchesKey(s_hk.combo, kind, vk)) {
            if (!s_comboHkDown) {
                s_comboHkDown = true;
                StartComboLocked();
            }
            swallow = true;
            goto finalize;
        }

        if (isDown && kind == KeyKind::Mouse && vk == VK_RBUTTON && s_lockArmed && s_cfg.lockMouse.enabled) {
            if (!s_userHoldingRmb) {
                s_userHoldingRmb = true;
                EnqueueRmbLocked(false);
            }
            swallow = true;
            goto finalize;
        }

    finalize:
        if (s_telemetryDirty) {
            out.sendTelemetry = true;
            out.telemetry = BuildTelemetryLocked();
            s_telemetryDirty = false;
        }
        if (!s_pendingOps.empty() || s_spamActive || s_comboRunning || s_capturing) {
            s_cv.notify_one();
        }
    }

dispatch:
    DispatchEvents(out);
    return swallow;
}

LRESULT CALLBACK LowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && lParam != 0) {
        const auto* kb = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        const bool isInjected = (kb->flags & LLKHF_INJECTED) != 0 ||
                                kb->dwExtraInfo == input_sender::kHydraxExtraInfo;
        if (!isInjected) {
            const bool isDown = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
            const bool isUp = (wParam == WM_KEYUP || wParam == WM_SYSKEYUP);
            if (isDown || isUp) {
                const bool extended = (kb->flags & LLKHF_EXTENDED) != 0;
                if (ProcessInputEvent(KeyKind::Keyboard, kb->vkCode, kb->scanCode, extended, isDown)) {
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(s_kbHook, code, wParam, lParam);
}

LRESULT CALLBACK LowLevelMouseProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && lParam != 0) {
        const auto* ms = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        const bool isInjected = (ms->flags & LLMHF_INJECTED) != 0 ||
                                ms->dwExtraInfo == input_sender::kHydraxExtraInfo;
        if (!isInjected) {
            uint32_t vk = 0;
            bool isDown = false;
            switch (wParam) {
                case WM_LBUTTONDOWN: vk = VK_LBUTTON; isDown = true; break;
                case WM_LBUTTONUP:   vk = VK_LBUTTON; isDown = false; break;
                case WM_RBUTTONDOWN: vk = VK_RBUTTON; isDown = true; break;
                case WM_RBUTTONUP:   vk = VK_RBUTTON; isDown = false; break;
                case WM_MBUTTONDOWN: vk = VK_MBUTTON; isDown = true; break;
                case WM_MBUTTONUP:   vk = VK_MBUTTON; isDown = false; break;
                case WM_XBUTTONDOWN:
                    vk = (HIWORD(ms->mouseData) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
                    isDown = true;
                    break;
                case WM_XBUTTONUP:
                    vk = (HIWORD(ms->mouseData) == XBUTTON1) ? VK_XBUTTON1 : VK_XBUTTON2;
                    isDown = false;
                    break;
                default: break;
            }
            if (vk != 0) {
                if (ProcessInputEvent(KeyKind::Mouse, vk, 0, false, isDown)) {
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(s_msHook, code, wParam, lParam);
}

std::string QueryProcessBaseName(DWORD pid) {
    if (pid == 0) return {};
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return {};
    wchar_t path[MAX_PATH * 2]{};
    DWORD size = static_cast<DWORD>(std::size(path));
    std::string result;
    if (QueryFullProcessImageNameW(proc, 0, path, &size) && size > 0) {
        const wchar_t* slash = wcsrchr(path, L'\\');
        const wchar_t* nameW = slash ? (slash + 1) : path;
        const int needed = WideCharToMultiByte(CP_UTF8, 0, nameW, -1, nullptr, 0, nullptr, nullptr);
        if (needed > 1) {
            result.resize(static_cast<size_t>(needed - 1));
            WideCharToMultiByte(CP_UTF8, 0, nameW, -1, result.data(), needed, nullptr, nullptr);
        }
    }
    CloseHandle(proc);
    return result;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) noexcept {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return true;
}

struct UwpSearchCtx {
    DWORD parentPid = 0;
    bool found = false;
    std::string foundName;
};

BOOL CALLBACK EnumChildCheckUwp(HWND hwnd, LPARAM lParam) {
    auto* ctx = reinterpret_cast<UwpSearchCtx*>(lParam);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != 0 && pid != ctx->parentPid) {
        const std::string name = QueryProcessBaseName(pid);
        if (EqualsIgnoreCase(name, "Windows10Universal.exe")) {
            ctx->found = true;
            ctx->foundName = name;
            return FALSE;
        }
    }
    return TRUE;
}

void CheckForeground(std::string& outName, bool& outIsRoblox) {
    outName.clear();
    outIsRoblox = false;
    HWND fg = GetForegroundWindow();
    if (!fg) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    outName = QueryProcessBaseName(pid);
    if (EqualsIgnoreCase(outName, "RobloxPlayerBeta.exe") ||
        EqualsIgnoreCase(outName, "Windows10Universal.exe")) {
        outIsRoblox = true;
        return;
    }
    // UWP Roblox can be hosted inside ApplicationFrameHost.exe.
    if (EqualsIgnoreCase(outName, "ApplicationFrameHost.exe")) {
        UwpSearchCtx ctx{pid, false, {}};
        EnumChildWindows(fg, EnumChildCheckUwp, reinterpret_cast<LPARAM>(&ctx));
        if (ctx.found) {
            outName = ctx.foundName;
            outIsRoblox = true;
        }
    }
}

bool IsRobloxProcessRunning() noexcept {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return false;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    bool found = false;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"RobloxPlayerBeta.exe") == 0 ||
                _wcsicmp(pe.szExeFile, L"Windows10Universal.exe") == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return found;
}

void CALLBACK WinEventProc(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    SyncForegroundWindow();
}

void HookThreadMain() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    MSG msg{};
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    s_hookThreadId.store(GetCurrentThreadId(), std::memory_order_release);

    HINSTANCE mod = GetModuleHandleW(nullptr);
    s_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, mod, 0);
    s_msHook = SetWindowsHookExW(WH_MOUSE_LL, LowLevelMouseProc, mod, 0);

    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (s_kbHook) { UnhookWindowsHookEx(s_kbHook); s_kbHook = nullptr; }
    if (s_msHook) { UnhookWindowsHookEx(s_msHook); s_msHook = nullptr; }
    s_hookThreadId.store(0, std::memory_order_release);
}

void WorkerThreadMain() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    TimePoint nextProcCheck = SteadyClock::now() + std::chrono::milliseconds(1500);

    while (true) {
        if (SteadyClock::now() >= nextProcCheck) {
            const bool running = IsRobloxProcessRunning();
            nextProcCheck = SteadyClock::now() + std::chrono::milliseconds(1500);
            std::lock_guard<std::mutex> lock(s_mutex);
            if (running != s_robloxRunning) {
                s_robloxRunning = running;
                s_telemetryDirty = true;
            }
        }

        std::deque<PendingOp> ops;
        OutgoingEvents out;

        {
            std::unique_lock<std::mutex> lock(s_mutex);

            auto computeNextWake = [&]() -> TimePoint {
                TimePoint wake = SteadyClock::now() + std::chrono::milliseconds(200);
                if (s_spamActive && s_spamNextAt < wake) wake = s_spamNextAt;
                if (s_comboRunning && s_comboNextAt < wake) wake = s_comboNextAt;
                if (s_capturing && s_captureDeadline < wake) wake = s_captureDeadline;
                return wake;
            };

            while (s_running.load(std::memory_order_acquire) && s_pendingOps.empty()) {
                const TimePoint now = SteadyClock::now();
                const bool due =
                    (s_spamActive && now >= s_spamNextAt) ||
                    (s_comboRunning && now >= s_comboNextAt) ||
                    (s_capturing && now >= s_captureDeadline);
                if (due) break;

                if (s_recording && s_telemetryDirty) break;
                if (s_telemetryDirty) break;

                const TimePoint wake = computeNextWake();
                s_cv.wait_until(lock, wake);
            }

            if (!s_running.load(std::memory_order_acquire) && s_pendingOps.empty()) {
                break;
            }

            const TimePoint now = SteadyClock::now();

            // Capture timeout safety (never trap user's keyboard if UI closed).
            if (s_capturing && now >= s_captureDeadline) {
                s_capturing = false;
                s_captureMode.clear();
                s_telemetryDirty = true;
                out.sendCapture = true;
                out.captureCancelled = true;
            }

            // Drain ordered pending operations first.
            if (!s_pendingOps.empty()) {
                ops.swap(s_pendingOps);
            }

            // Abort guards for spam/combo if focus lost or Alt/Win held.
            const bool leaveModHeld =
                ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0 && (GetAsyncKeyState(VK_TAB) & 0x8000) != 0) ||
                ((GetAsyncKeyState(VK_LWIN) & 0x8000) != 0) ||
                ((GetAsyncKeyState(VK_RWIN) & 0x8000) != 0);

            if ((s_spamActive || s_comboRunning) && (s_paused || !IsTargetActiveLocked() || leaveModHeld)) {
                PauseOnLeaveLocked();
                while (!s_pendingOps.empty()) {
                    ops.push_back(std::move(s_pendingOps.front()));
                    s_pendingOps.pop_front();
                }
            }

            // Spam tick.
            if (s_spamActive && now >= s_spamNextAt) {
                if (!s_spamSentDown) {
                    ops.push_back({PendingOpKind::KeyDown, s_spamRunningKey});
                    s_spamSentDown = true;
                    s_spamNextAt = now + std::chrono::milliseconds(s_spamDownMs);
                } else {
                    ops.push_back({PendingOpKind::KeyUp, s_spamRunningKey});
                    s_spamSentDown = false;
                    s_spamNextAt = now + std::chrono::milliseconds(s_spamUpMs);
                }
            }

            // Combo tick (while loop advances immediately across 0ms hold/delay steps).
            while (s_comboRunning && now >= s_comboNextAt) {
                if (s_comboStepIdx < 0 || static_cast<size_t>(s_comboStepIdx) >= s_comboSnapshot.size()) {
                    StopComboLocked();
                    break;
                }
                const auto& step = s_comboSnapshot[static_cast<size_t>(s_comboStepIdx)];
                const int effHold = s_comboOverrideAll ? s_comboDefaultHoldMs : step.holdMs;
                const int effDelay = s_comboOverrideAll ? s_comboDefaultDelayMs : step.delayMs;

                if (!s_comboSentDown) {
                    if (step.type == StepType::Wait) {
                        // Pure wait step.
                        if (static_cast<size_t>(s_comboStepIdx + 1) >= s_comboSnapshot.size()) {
                            StopComboLocked();
                            break;
                        }
                        s_comboStepIdx += 1;
                        s_telemetryDirty = true;
                        if (effDelay > 0) {
                            s_comboNextAt = now + std::chrono::milliseconds(effDelay);
                            break;
                        }
                        continue;
                    }
                    s_comboActiveType = step.type;
                    if (step.type == StepType::Lmb) {
                        s_comboActiveKey = "LButton";
                        ops.push_back({PendingOpKind::KeyDown, "LButton"});
                    } else if (step.type == StepType::Rmb) {
                        s_comboActiveKey = "RButton";
                        ops.push_back({PendingOpKind::KeyDown, "RButton"});
                    } else {
                        s_comboActiveKey = step.key;
                        ops.push_back({PendingOpKind::KeyDown, step.key});
                    }
                    s_comboSentDown = true;
                    s_telemetryDirty = true;
                    if (effHold > 0) {
                        s_comboNextAt = now + std::chrono::milliseconds(effHold);
                        break;
                    }
                    // 0ms hold falls through immediately to key up.
                } else {
                    if (!s_comboActiveKey.empty()) {
                        ops.push_back({PendingOpKind::KeyUp, s_comboActiveKey});
                    }
                    s_comboSentDown = false;
                    s_comboActiveKey.clear();

                    if (static_cast<size_t>(s_comboStepIdx + 1) >= s_comboSnapshot.size()) {
                        StopComboLocked();
                        break;
                    }
                    s_comboStepIdx += 1;
                    s_telemetryDirty = true;
                    if (effDelay > 0) {
                        s_comboNextAt = now + std::chrono::milliseconds(effDelay);
                        break;
                    }
                    // 0ms delay loops immediately into next step.
                }
            }

            // Push live elapsed time while recording.
            if (s_recording) {
                s_telemetryDirty = true;
            }
            if (s_telemetryDirty) {
                out.sendTelemetry = true;
                out.telemetry = BuildTelemetryLocked();
                s_telemetryDirty = false;
            }
        }

        // Execute OS input OUTSIDE s_mutex.
        for (const auto& op : ops) {
            switch (op.kind) {
                case PendingOpKind::RmbDown: input_sender::SendMouse(VK_RBUTTON, true); break;
                case PendingOpKind::RmbUp:   input_sender::SendMouse(VK_RBUTTON, false); break;
                case PendingOpKind::KeyDown: input_sender::SendKey(op.key, true); break;
                case PendingOpKind::KeyUp:   input_sender::SendKey(op.key, false); break;
            }
        }

        DispatchEvents(out);
    }

    input_sender::ReleaseAll();
    if (s_timerPeriodActive.exchange(false, std::memory_order_relaxed)) {
        timeEndPeriod(1);
    }
}

} // namespace

bool Start(const HydraxConfig& initialConfig, Callbacks callbacks) {
    if (s_running.load(std::memory_order_acquire)) return true;

    std::string exeName;
    bool isRoblox = false;
    CheckForeground(exeName, isRoblox);
    const bool procRunning = isRoblox || IsRobloxProcessRunning();

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_cfg = initialConfig;
        NormalizeConfig(s_cfg);
        RebuildHotkeysLocked();
        s_callbacks = std::move(callbacks);
        s_paused = false;
        s_robloxFocused = isRoblox;
        s_robloxRunning = procRunning;
        s_focusedExeName = std::move(exeName);
        s_pendingOps.clear();
        s_telemetryDirty = true;
    }

    s_running.store(true, std::memory_order_release);

    s_winEventHook = SetWinEventHook(
        EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, WinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);

    s_workerThread = std::thread(WorkerThreadMain);
    s_hookThread = std::thread(HookThreadMain);
    return true;
}

void Stop() {
    if (!s_running.exchange(false, std::memory_order_acq_rel)) return;

    if (s_winEventHook) {
        UnhookWinEvent(s_winEventHook);
        s_winEventHook = nullptr;
    }

    const DWORD tid = s_hookThreadId.load(std::memory_order_acquire);
    if (tid != 0) {
        PostThreadMessageW(tid, WM_QUIT, 0, 0);
    }
    if (s_hookThread.joinable()) s_hookThread.join();

    {
        std::lock_guard<std::mutex> lock(s_mutex);
        DisarmAllLocked();
        s_capturing = false;
        s_recording = false;
        s_recordActive.clear();
        s_callbacks = {};
    }
    s_cv.notify_all();
    if (s_workerThread.joinable()) s_workerThread.join();

    input_sender::ReleaseAll();
}

void ApplyConfig(const HydraxConfig& cfg) {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        const bool prevSpamEnabled = s_cfg.spam.enabled;
        const std::string prevSpamKey = s_cfg.spam.key;
        const bool prevLockEnabled = s_cfg.lockMouse.enabled;

        s_cfg = cfg;
        NormalizeConfig(s_cfg);
        RebuildHotkeysLocked();

        if (!s_cfg.lockMouse.enabled && prevLockEnabled) {
            s_lockArmed = false;
            s_userHoldingRmb = false;
            EnqueueRmbLocked(false);
        }
        if ((!s_cfg.spam.enabled && prevSpamEnabled) || (s_spamActive && s_cfg.spam.key != prevSpamKey)) {
            StopSpamLocked();
        } else if (s_spamActive) {
            s_spamDownMs = std::max(1, s_cfg.spam.downMs);
            s_spamUpMs = std::max(1, s_cfg.spam.upMs);
        }
        if (!IsTargetActiveLocked()) {
            PauseOnLeaveLocked();
        }
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

HydraxConfig GetConfig() {
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_cfg;
}

LiveTelemetry GetTelemetry() {
    std::lock_guard<std::mutex> lock(s_mutex);
    return BuildTelemetryLocked();
}

void SetPaused(bool paused) {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_paused = paused;
        if (s_paused) {
            DisarmAllLocked();
        }
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void TogglePaused() {
    bool next = false;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        next = !s_paused;
    }
    SetPaused(next);
}

void EmergencyStop() {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        DisarmAllLocked();
        s_capturing = false;
        s_recording = false;
        s_recordActive.clear();
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void TriggerToggleLock() {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        ToggleLockLocked();
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void TriggerToggleSpam() {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (s_spamActive) StopSpamLocked();
        else StartSpamLocked();
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void TriggerRunCombo() {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        StartComboLocked();
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void StartCapture(const std::string& mode) {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        s_capturing = true;
        s_captureMode = (mode == "key") ? "key" : "hotkey";
        s_captureDeadline = SteadyClock::now() + std::chrono::seconds(10);
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void StopCapture() {
    OutgoingEvents out;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_capturing) return;
        s_capturing = false;
        s_captureMode.clear();
        s_telemetryDirty = true;
        out.sendCapture = true;
        out.captureCancelled = true;
        out.sendTelemetry = true;
        out.telemetry = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    DispatchEvents(out);
}

void StartRecording(const std::string& comboId) {
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        PauseOnLeaveLocked();
        s_capturing = false;
        s_recording = true;
        s_recordComboId = comboId;
        if (const auto* active = FindActiveComboLocked(); s_recordComboId.empty() && active) {
            s_recordComboId = active->id;
        }
        const TimePoint now = SteadyClock::now();
        s_recordStartAt = now;
        s_recordIgnoreUntil = now + std::chrono::milliseconds(150);
        s_recordIgnoreInitialLmbUp = true;
        s_recordHasPrevious = false;
        s_recordActive.clear();
        s_recordSteps.clear();
        s_telemetryDirty = true;
        tel = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
}

void StopRecording(bool trimTrailingLmb) {
    OutgoingEvents out;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (!s_recording) return;
        FinishRecordingLocked(trimTrailingLmb, out);
        out.sendTelemetry = true;
        out.telemetry = BuildTelemetryLocked();
        s_telemetryDirty = false;
    }
    s_cv.notify_one();
    DispatchEvents(out);
}

void SyncForegroundWindow() {
    std::string exeName;
    bool isRoblox = false;
    CheckForeground(exeName, isRoblox);

    bool changed = false;
    LiveTelemetry tel;
    {
        std::lock_guard<std::mutex> lock(s_mutex);
        if (exeName != s_focusedExeName || isRoblox != s_robloxFocused) {
            s_focusedExeName = std::move(exeName);
            s_robloxFocused = isRoblox;
            if (isRoblox) s_robloxRunning = true;
            if (!IsTargetActiveLocked()) {
                PauseOnLeaveLocked();
            }
            s_telemetryDirty = true;
            tel = BuildTelemetryLocked();
            s_telemetryDirty = false;
            changed = true;
        }
    }
    if (changed) {
        s_cv.notify_one();
        if (s_callbacks.onTelemetry) s_callbacks.onTelemetry(tel);
    }
}

} // namespace hydrax::engine

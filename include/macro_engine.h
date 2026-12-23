#pragma once

#include "types.h"
#include <functional>
#include <string>
#include <vector>

namespace hydrax::engine {

struct Callbacks {
    std::function<void(const LiveTelemetry&)> onTelemetry;
    std::function<void(const std::string& keyName, bool cancelled)> onCaptureResult;
    std::function<void(const std::string& comboId, const std::vector<ComboStep>& steps)> onRecordDone;
};

bool Start(const HydraxConfig& initialConfig, Callbacks callbacks);
void Stop();

void ApplyConfig(const HydraxConfig& cfg);
HydraxConfig GetConfig();
LiveTelemetry GetTelemetry();

void SetPaused(bool paused);
void TogglePaused();
void EmergencyStop();

void TriggerToggleLock();
void TriggerToggleSpam();
void TriggerRunCombo();

void StartCapture(const std::string& mode); // "hotkey" | "key"
void StopCapture();

void StartRecording(const std::string& comboId);
void StopRecording(bool trimTrailingLmb);

// Called from main window's periodic timer to keep UWP/focus state in sync.
void SyncForegroundWindow();

} // namespace hydrax::engine

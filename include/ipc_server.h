#pragma once

#include "types.h"
#include <cstdint>
#include <string>
#include <vector>

namespace hydrax::ipc {

bool Start(uint16_t port = kDefaultPort);
void Stop();
std::wstring GetDashboardUrl();

void BroadcastTelemetry(const LiveTelemetry& t);
void BroadcastConfigChanged(const HydraxConfig& cfg);
void BroadcastCaptureResult(const std::string& keyName, bool cancelled);
void BroadcastRecordDone(const std::string& comboId, const std::vector<ComboStep>& steps);

} // namespace hydrax::ipc

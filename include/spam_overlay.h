#pragma once

#include "types.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace hydrax::spam_overlay {

bool Init(HINSTANCE instance);
void Update(const LiveTelemetry& telemetry, bool spamEnabled);
void Shutdown();

} // namespace hydrax::spam_overlay

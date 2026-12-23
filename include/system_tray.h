#pragma once

#include "types.h"
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace hydrax::tray {

bool Init(HWND window, HINSTANCE instance);
void Update(const LiveTelemetry& telemetry);
bool HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
void Shutdown();

} // namespace hydrax::tray

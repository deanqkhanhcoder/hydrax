#pragma once

#include "types.h"
#include <cstdint>
#include <string_view>

namespace hydrax::input_sender {

constexpr uintptr_t kHydraxExtraInfo = 0x485944525800ULL; // "HYDRX\0"

bool SendKey(std::string_view keyName, bool down);
bool SendMouse(uint32_t vkMouse, bool down);
void ReleaseAll();

} // namespace hydrax::input_sender

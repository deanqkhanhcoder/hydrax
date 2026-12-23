#pragma once

#include "types.h"
#include <string>
#include <string_view>

namespace hydrax::config_store {

std::wstring GetExeDirectoryW();
std::wstring GetConfigPathW();
std::string GetConfigPathUtf8();

// UTF-8 INI serialization & parsing (preserves Vietnamese profile names cleanly).
std::string SerializeIni(const HydraxConfig& cfg);
HydraxConfig ParseIni(std::string_view text);

// Atomic file load/save (hydrax.ini next to executable).
bool Load(HydraxConfig& outCfg);
bool Save(const HydraxConfig& cfg);
bool SaveToPath(const std::wstring& path, const HydraxConfig& cfg);
bool LoadFromPath(const std::wstring& path, HydraxConfig& outCfg);

// JSON serialization & strict validation.
std::string ConfigToJson(const HydraxConfig& cfg);
std::string TelemetryToJson(const LiveTelemetry& t);
std::string StepsToJson(const std::vector<ComboStep>& steps);
bool ParseConfigJson(std::string_view json, HydraxConfig& outCfg, std::string& outError);

} // namespace hydrax::config_store

#include "config_store.h"
#include "ipc_security.h"
#include "types.h"

#include <cassert>
#include <cstdio>
#include <string>

using namespace hydrax;

int main() {
    // 1. Default config matches roblox_macro.ahk exactly.
    HydraxConfig def = MakeDefaultConfig();
    assert(def.hotkeys.lockRmb == "F1");
    assert(def.hotkeys.spamKey == "XButton1");
    assert(def.hotkeys.combo == "XButton2");
    assert(def.hotkeys.emergencyStop == "F10");
    assert(def.hotkeys.recordCombo == "F9");
    assert(def.spam.key == "r");
    assert(def.spam.downMs == 5 && def.spam.upMs == 5);
    assert(def.spam.mode == SpamMode::Toggle);
    assert(def.combos.size() == 1);
    const auto& c = def.combos[0];
    assert(c.defaultDelayMs == 100);
    assert(c.defaultHoldMs == 50);
    assert(c.overrideAll == false);
    assert(c.steps.size() == 7);
    assert(c.steps[0].key == "3" && c.steps[0].holdMs == 50 && c.steps[0].delayMs == 0);
    assert(c.steps[1].key == "x" && c.steps[1].holdMs == 50 && c.steps[1].delayMs == 500);
    assert(c.steps[2].key == "z" && c.steps[2].holdMs == 50 && c.steps[2].delayMs == 0);
    assert(c.steps[3].key == "1" && c.steps[3].holdMs == 50 && c.steps[3].delayMs == 300);
    assert(c.steps[4].key == "c" && c.steps[4].holdMs == 50 && c.steps[4].delayMs == 500);
    assert(c.steps[5].key == "x" && c.steps[5].holdMs == 50 && c.steps[5].delayMs == 500);
    assert(c.steps[6].key == "z" && c.steps[6].holdMs == 50 && c.steps[6].delayMs == 0);
    // Total = 7*50 + (0+500+0+300+500+500) = 350 + 1800 = 2150 ms.
    assert(ComputeComboTotalMs(c) == 2150);

    // 2. OverrideAll total calculation = 7*50 + 6*100 = 950 ms.
    ComboProfile overridden = c;
    overridden.overrideAll = true;
    assert(ComputeComboTotalMs(overridden) == 950);

    // 3. Key canonicalization & resolution.
    assert(CanonicalizeKeyName("mb4") == "XButton1");
    assert(CanonicalizeKeyName("MB5") == "XButton2");
    assert(CanonicalizeKeyName("C") == "c");
    assert(CanonicalizeKeyName("esc") == "Escape");
    assert(IsMouseKeyName("XButton1"));
    assert(!IsMouseKeyName("r"));
    assert(ResolveKey("r").kind == KeyKind::Keyboard && ResolveKey("r").code == 'R');
    assert(ResolveKey("ArrowUp").kind == KeyKind::None);
    assert(ResolveKey("Up").extended == true);

    // 4. UTF-8 INI round-trip (Vietnamese name preserved cleanly).
    HydraxConfig custom = def;
    custom.allowAnyWindow = true;
    custom.theme = "dark";
    custom.lang = "en";
    ComboProfile extra;
    extra.id = "dough-v2";
    extra.name = "Combo B\xe1\xbb\x83m Th\xe1\xbb\xa7y"; // UTF-8 Vietnamese
    extra.defaultDelayMs = 120;
    extra.defaultHoldMs = 60;
    extra.overrideAll = true;
    extra.steps = {
        {StepType::Key, "c", 50, 100},
        {StepType::Lmb, "", 40, 200},
        {StepType::Wait, "", 0, 150},
        {StepType::Rmb, "", 50, 0},
    };
    custom.combos.push_back(extra);
    custom.activeComboId = "dough-v2";

    const std::string ini = config_store::SerializeIni(custom);
    const HydraxConfig parsed = config_store::ParseIni(ini);
    assert(parsed.allowAnyWindow == true);
    assert(parsed.theme == "dark");
    assert(parsed.lang == "en");
    assert(parsed.activeComboId == "dough-v2");
    assert(parsed.combos.size() == 2);
    assert(parsed.combos[1].name == extra.name);
    assert(parsed.combos[1].overrideAll == true);
    assert(parsed.combos[1].steps.size() == 4);
    assert(parsed.combos[1].steps[1].type == StepType::Lmb);
    assert(parsed.combos[1].steps[2].type == StepType::Wait && parsed.combos[1].steps[2].delayMs == 150);
    assert(parsed.combos[1].steps[3].type == StepType::Rmb);

    // 5. JSON round-trip & strict validation.
    const std::string json = config_store::ConfigToJson(custom);
    HydraxConfig fromJson = MakeDefaultConfig();
    std::string err;
    assert(config_store::ParseConfigJson(json, fromJson, err));
    assert(fromJson.combos.size() == 2);
    assert(fromJson.combos[1].name == extra.name);
    assert(fromJson.activeComboId == "dough-v2");

    // Reject invalid JSON payloads.
    assert(!config_store::ParseConfigJson("{\"spam\":{\"downMs\":0}}", fromJson, err));
    assert(!config_store::ParseConfigJson("{\"combos\":[]}", fromJson, err));
    assert(!config_store::ParseConfigJson("{\"theme\":\"neon\"}", fromJson, err));

    // 6. Security helpers.
    assert(security::IsAllowedHost("127.0.0.1:47750", 47750));
    assert(!security::IsAllowedHost("evil.com", 47750));
    assert(security::IsAllowedOrigin("http://127.0.0.1:47750", 47750));
    assert(!security::IsAllowedOrigin("https://evil.com", 47750));
    assert(security::ConstantTimeEquals("abcd", "abcd"));
    assert(!security::ConstantTimeEquals("abcd", "abce"));

    // 7. Atomic file save & reload.
    const std::wstring tempIni = L"build/tests/hydrax_test.ini";
    assert(config_store::SaveToPath(tempIni, custom));
    HydraxConfig reloaded;
    assert(config_store::LoadFromPath(tempIni, reloaded));
    assert(reloaded.combos.size() == 2);
    assert(reloaded.combos[1].name == extra.name);

    std::puts("ALL HYDRAX CORE TESTS PASSED");
    return 0;
}

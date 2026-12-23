#include "input_sender.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <mutex>
#include <set>

namespace hydrax::input_sender {
namespace {

std::mutex s_heldMutex;
std::set<uint32_t> s_heldVk;
std::set<uint32_t> s_heldMouse;

bool SendScanKey(uint32_t vk, bool extended, bool down) {
    UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
    INPUT inp{};
    inp.type = INPUT_KEYBOARD;
    inp.ki.dwExtraInfo = kHydraxExtraInfo;

    if (scan != 0) {
        inp.ki.wScan = static_cast<WORD>(scan);
        inp.ki.dwFlags = KEYEVENTF_SCANCODE;
        if (extended) inp.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        if (!down) inp.ki.dwFlags |= KEYEVENTF_KEYUP;
    } else {
        inp.ki.wVk = static_cast<WORD>(vk);
        if (extended) inp.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        if (!down) inp.ki.dwFlags |= KEYEVENTF_KEYUP;
    }

    // Track held keys so ReleaseAll() never leaks a stuck key.
    {
        std::lock_guard<std::mutex> lock(s_heldMutex);
        if (down) s_heldVk.insert(vk);
        else s_heldVk.erase(vk);
    }
    return SendInput(1, &inp, sizeof(INPUT)) == 1;
}

bool SendMouseVk(uint32_t vkMouse, bool down) {
    INPUT inp{};
    inp.type = INPUT_MOUSE;
    inp.mi.dwExtraInfo = kHydraxExtraInfo;

    switch (vkMouse) {
        case VK_LBUTTON:
            inp.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
            break;
        case VK_RBUTTON:
            inp.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
            break;
        case VK_MBUTTON:
            inp.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
            break;
        case VK_XBUTTON1:
            inp.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
            inp.mi.mouseData = XBUTTON1;
            break;
        case VK_XBUTTON2:
            inp.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
            inp.mi.mouseData = XBUTTON2;
            break;
        default:
            return false;
    }

    {
        std::lock_guard<std::mutex> lock(s_heldMutex);
        if (down) s_heldMouse.insert(vkMouse);
        else s_heldMouse.erase(vkMouse);
    }
    return SendInput(1, &inp, sizeof(INPUT)) == 1;
}

} // namespace

bool SendKey(std::string_view keyName, bool down) {
    const ResolvedKey rk = ResolveKey(keyName);
    if (rk.kind == KeyKind::Keyboard) {
        return SendScanKey(rk.code, rk.extended, down);
    }
    if (rk.kind == KeyKind::Mouse) {
        return SendMouseVk(rk.code, down);
    }
    return false;
}

bool SendMouse(uint32_t vkMouse, bool down) {
    return SendMouseVk(vkMouse, down);
}

void ReleaseAll() {
    std::set<uint32_t> keys;
    std::set<uint32_t> buttons;
    {
        std::lock_guard<std::mutex> lock(s_heldMutex);
        keys.swap(s_heldVk);
        buttons.swap(s_heldMouse);
    }
    for (uint32_t vk : keys) {
        const std::string name = KeyNameFromVk(vk);
        const ResolvedKey rk = ResolveKey(name);
        SendScanKey(vk, rk.extended, false);
    }
    for (uint32_t btn : buttons) {
        SendMouseVk(btn, false);
    }
}

} // namespace hydrax::input_sender

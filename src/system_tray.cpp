#include "system_tray.h"
#include "ipc_server.h"
#include "macro_engine.h"
#include "resource.h"

#include <shellapi.h>
#include <cwchar>

namespace hydrax::tray {
namespace {

NOTIFYICONDATAW s_nid{};
UINT s_taskbarCreated = 0;
bool s_added = false;
bool s_lastPaused = false;
LockState s_lastLock = LockState::Off;
bool s_lastSpam = false;
bool s_lastCombo = false;
bool s_tipInit = false;

void OpenDashboard() {
    const std::wstring url = ipc::GetDashboardUrl();
    ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool AddIcon() {
    s_added = Shell_NotifyIconW(NIM_ADD, &s_nid) != FALSE;
    return s_added;
}

void ShowMenu(HWND window) {
    const LiveTelemetry t = engine::GetTelemetry();
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, ID_TRAY_OPEN, L"Open Dashboard");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (t.paused ? MF_CHECKED : MF_UNCHECKED),
                ID_TRAY_PAUSE, t.paused ? L"Resume Engine" : L"Pause All");
    AppendMenuW(menu, MF_STRING, ID_TRAY_STOP, L"Emergency Stop");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, ID_TRAY_EXIT, L"Exit Hydrax");

    POINT pt{};
    if (GetCursorPos(&pt)) {
        SetForegroundWindow(window);
        const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                        pt.x, pt.y, 0, window, nullptr);
        PostMessageW(window, WM_NULL, 0, 0);
        if (cmd) PostMessageW(window, WM_COMMAND, cmd, 0);
    }
    DestroyMenu(menu);
}

} // namespace

bool Init(HWND window, HINSTANCE instance) {
    Shutdown();
    s_nid.cbSize = sizeof(s_nid);
    s_nid.hWnd = window;
    s_nid.uID = IDI_HYDRAX;
    s_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    s_nid.uCallbackMessage = WM_TRAY_CALLBACK;
    s_nid.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_HYDRAX));
    s_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    if (!s_nid.hIcon || !s_taskbarCreated) return false;

    s_tipInit = false;
    Update(engine::GetTelemetry());
    return AddIcon();
}

void Update(const LiveTelemetry& t) {
    if (s_tipInit &&
        t.paused == s_lastPaused &&
        t.lockState == s_lastLock &&
        t.spamActive == s_lastSpam &&
        t.comboRunning == s_lastCombo) {
        return;
    }
    s_tipInit = true;
    s_lastPaused = t.paused;
    s_lastLock = t.lockState;
    s_lastSpam = t.spamActive;
    s_lastCombo = t.comboRunning;

    if (t.paused) {
        wcscpy_s(s_nid.szTip, L"Hydrax: Paused");
    } else {
        const wchar_t* lockStr = (t.lockState == LockState::Lock) ? L"LOCK"
                               : (t.lockState == LockState::Wait) ? L"WAIT" : L"OFF";
        swprintf_s(s_nid.szTip, L"Hydrax: RMB %ls · Spam %ls · Combo %ls",
                   lockStr,
                   t.spamActive ? L"ON" : L"OFF",
                   t.comboRunning ? L"RUN" : L"OFF");
    }

    if (s_added) {
        Shell_NotifyIconW(NIM_MODIFY, &s_nid);
    }
}

bool HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (s_taskbarCreated && message == s_taskbarCreated && s_nid.hWnd) {
        AddIcon();
        return true;
    }
    if (message == WM_TRAY_CALLBACK && wParam == s_nid.uID) {
        switch (lParam) {
            case WM_LBUTTONUP:
            case NIN_SELECT:
            case NIN_KEYSELECT:
                OpenDashboard();
                break;
            case WM_RBUTTONUP:
            case WM_CONTEXTMENU:
                ShowMenu(window);
                break;
        }
        return true;
    }
    if (message == WM_COMMAND && lParam == 0) {
        switch (LOWORD(wParam)) {
            case ID_TRAY_OPEN:
                OpenDashboard();
                return true;
            case ID_TRAY_PAUSE:
                engine::TogglePaused();
                return true;
            case ID_TRAY_STOP:
                engine::EmergencyStop();
                return true;
            case ID_TRAY_EXIT:
                PostMessageW(window, WM_CLOSE, 0, 0);
                return true;
        }
    }
    return false;
}

void Shutdown() {
    if (s_added) {
        Shell_NotifyIconW(NIM_DELETE, &s_nid);
    }
    s_added = false;
    s_nid = {};
    s_taskbarCreated = 0;
    s_tipInit = false;
}

} // namespace hydrax::tray

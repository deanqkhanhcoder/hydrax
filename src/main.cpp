#include "config_store.h"
#include "ipc_server.h"
#include "macro_engine.h"
#include "resource.h"
#include "spam_overlay.h"
#include "system_tray.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace {

constexpr UINT_PTR kFocusSyncTimerId = 1;
constexpr wchar_t kWindowClassName[] = L"HydraxTrayMessageWindow";

LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (hydrax::tray::HandleMessage(hwnd, msg, wParam, lParam)) {
        return 0;
    }
    switch (msg) {
        case WM_TIMER:
            if (wParam == kFocusSyncTimerId) {
                hydrax::engine::SyncForegroundWindow();
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, kFocusSyncTimerId);
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    HANDLE singleMutex = CreateMutexW(nullptr, TRUE, L"Local\\Hydrax_Roblox_Macro_SingleInstance");
    if (!singleMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (singleMutex) CloseHandle(singleMutex);
        MessageBoxW(nullptr,
                    L"Hydrax \x0111\x0061ng ch\x1ea1y \x1edf khay h\x1ec7 th\x1ed1ng (system tray).",
                    L"Hydrax", MB_OK | MB_ICONINFORMATION);
        return 0;
    }

    hydrax::HydraxConfig cfg = hydrax::MakeDefaultConfig();
    if (!hydrax::config_store::Load(cfg)) {
        hydrax::config_store::Save(cfg);
    }

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = instance;
    wc.lpszClassName = kWindowClassName;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_HYDRAX));
    if (!RegisterClassExW(&wc)) {
        CloseHandle(singleMutex);
        return 1;
    }

    // Use a regular top-level hidden window (NOT HWND_MESSAGE) so it receives TaskbarCreated.
    HWND hwnd = CreateWindowExW(
        0, kWindowClassName, L"Hydrax", WS_OVERLAPPED,
        0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    if (!hwnd) {
        CloseHandle(singleMutex);
        return 1;
    }

    hydrax::engine::Callbacks cb;
    cb.onTelemetry = [](const hydrax::LiveTelemetry& t) {
        hydrax::ipc::BroadcastTelemetry(t);
        hydrax::tray::Update(t);
        hydrax::spam_overlay::Update(t, hydrax::engine::GetConfig().spam.enabled);
    };
    cb.onCaptureResult = [](const std::string& keyName, bool cancelled) {
        hydrax::ipc::BroadcastCaptureResult(keyName, cancelled);
    };
    cb.onRecordDone = [](const std::string& comboId, const std::vector<hydrax::ComboStep>& steps) {
        hydrax::HydraxConfig updated = hydrax::engine::GetConfig();
        hydrax::config_store::Save(updated);
        hydrax::ipc::BroadcastConfigChanged(updated);
        hydrax::ipc::BroadcastRecordDone(comboId, steps);
    };

    if (!hydrax::ipc::Start(hydrax::kDefaultPort)) {
        MessageBoxW(nullptr,
                    L"Kh\x00f4ng th\x1ec3 kh\x1edfi \x0111\x1ed9ng IPC server t\x1ea1i 127.0.0.1:47750.",
                    L"Hydrax", MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd);
        CloseHandle(singleMutex);
        return 1;
    }

    hydrax::engine::Start(cfg, std::move(cb));
    hydrax::tray::Init(hwnd, instance);
    hydrax::spam_overlay::Init(instance);
    hydrax::spam_overlay::Update(hydrax::engine::GetTelemetry(), cfg.spam.enabled);
    SetTimer(hwnd, kFocusSyncTimerId, 250, nullptr);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    hydrax::spam_overlay::Shutdown();
    hydrax::tray::Shutdown();
    hydrax::engine::Stop();
    hydrax::ipc::Stop();
    CloseHandle(singleMutex);
    return 0;
}

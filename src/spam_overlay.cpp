#include "spam_overlay.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace hydrax::spam_overlay {
namespace {

constexpr wchar_t kOverlayClassName[] = L"HydraxSpamDotOverlay";
constexpr UINT WM_APP_OVERLAY_UPDATE = WM_APP + 41;

constexpr int kOverlaySize = 18;
constexpr int kOverlayPosX = 12;
constexpr int kOverlayPosY = 12;

enum class DotMode : uint8_t {
    Hidden = 0,
    Red = 1,    // Not focused on Roblox
    Yellow = 2, // Focused on Roblox, spam off
    Green = 3,  // Spam active
};

HWND s_hwnd = nullptr;
std::atomic<uint8_t> s_lastMode{0xFF};

void PaintDot(HWND hwnd, DotMode mode) {
    if (!hwnd) return;
    if (mode == DotMode::Hidden) {
        ShowWindow(hwnd, SW_HIDE);
        return;
    }

    uint8_t fr = 0xEF, fg = 0x44, fb = 0x44; // Red
    if (mode == DotMode::Yellow) {
        fr = 0xFA; fg = 0xCC; fb = 0x15; // Yellow
    } else if (mode == DotMode::Green) {
        fr = 0x22; fg = 0xC5; fb = 0x5E; // Green
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = kOverlaySize;
    bmi.bmiHeader.biHeight = -kOverlaySize; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib || !bits) {
        if (dib) DeleteObject(dib);
        DeleteDC(memDc);
        ReleaseDC(nullptr, screenDc);
        return;
    }

    HGDIOBJ oldBmp = SelectObject(memDc, dib);
    uint32_t* px = static_cast<uint32_t*>(bits);

    // 4x4 supersampled anti-aliased dot with dark rim for contrast on any game frame.
    const double cx = (kOverlaySize - 1) * 0.5;
    const double cy = (kOverlaySize - 1) * 0.5;
    const double innerR = 5.4;
    const double outerR = 7.2;

    for (int y = 0; y < kOverlaySize; ++y) {
        for (int x = 0; x < kOverlaySize; ++x) {
            double accA = 0.0, accR = 0.0, accG = 0.0, accB = 0.0;
            for (int sy = 0; sy < 4; ++sy) {
                for (int sx = 0; sx < 4; ++sx) {
                    const double pxX = x + (sx + 0.5) * 0.25 - 0.5;
                    const double pxY = y + (sy + 0.5) * 0.25 - 0.5;
                    const double dist = std::hypot(pxX - cx, pxY - cy);
                    if (dist <= innerR) {
                        accA += 1.0;
                        accR += fr;
                        accG += fg;
                        accB += fb;
                    } else if (dist <= outerR) {
                        accA += 0.88;
                        accR += 15.0 * 0.88;
                        accG += 18.0 * 0.88;
                        accB += 25.0 * 0.88;
                    }
                }
            }
            const double inv = 1.0 / 16.0;
            const uint8_t a = static_cast<uint8_t>(std::clamp(std::lround(accA * inv * 255.0), 0L, 255L));
            const uint8_t r = static_cast<uint8_t>(std::clamp(std::lround(accR * inv), 0L, 255L));
            const uint8_t g = static_cast<uint8_t>(std::clamp(std::lround(accG * inv), 0L, 255L));
            const uint8_t b = static_cast<uint8_t>(std::clamp(std::lround(accB * inv), 0L, 255L));
            px[y * kOverlaySize + x] = (static_cast<uint32_t>(a) << 24) |
                                       (static_cast<uint32_t>(r) << 16) |
                                       (static_cast<uint32_t>(g) << 8) |
                                       static_cast<uint32_t>(b);
        }
    }

    POINT dstPt{kOverlayPosX, kOverlayPosY};
    SIZE winSz{kOverlaySize, kOverlaySize};
    POINT srcPt{0, 0};
    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;

    UpdateLayeredWindow(hwnd, screenDc, &dstPt, &winSz, memDc, &srcPt, 0, &bf, ULW_ALPHA);
    SetWindowPos(hwnd, HWND_TOPMOST, kOverlayPosX, kOverlayPosY, kOverlaySize, kOverlaySize,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);

    SelectObject(memDc, oldBmp);
    DeleteObject(dib);
    DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
}

LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_APP_OVERLAY_UPDATE:
            PaintDot(hwnd, static_cast<DotMode>(wParam));
            return 0;
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

DotMode ComputeMode(const LiveTelemetry& t, bool spamEnabled) noexcept {
    if (!spamEnabled) return DotMode::Hidden;
    if (t.spamActive) return DotMode::Green;
    if (t.targetActive) return DotMode::Yellow;
    return DotMode::Red;
}

} // namespace

bool Init(HINSTANCE instance) {
    if (s_hwnd) return true;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = OverlayWndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kOverlayClassName;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    s_hwnd = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        kOverlayClassName,
        L"",
        WS_POPUP,
        kOverlayPosX, kOverlayPosY, kOverlaySize, kOverlaySize,
        nullptr, nullptr, instance, nullptr);
    if (!s_hwnd) return false;

    s_lastMode.store(0xFF, std::memory_order_relaxed);
    return true;
}

void Update(const LiveTelemetry& telemetry, bool spamEnabled) {
    if (!s_hwnd) return;
    const DotMode mode = ComputeMode(telemetry, spamEnabled);
    const uint8_t raw = static_cast<uint8_t>(mode);
    if (s_lastMode.exchange(raw, std::memory_order_relaxed) == raw) {
        return;
    }
    PostMessageW(s_hwnd, WM_APP_OVERLAY_UPDATE, static_cast<WPARAM>(raw), 0);
}

void Shutdown() {
    if (s_hwnd) {
        DestroyWindow(s_hwnd);
        s_hwnd = nullptr;
    }
    s_lastMode.store(0xFF, std::memory_order_relaxed);
}

} // namespace hydrax::spam_overlay

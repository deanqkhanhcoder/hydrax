# Hydrax

Macro Roblox Blox Fruits cho Windows 10/11 (x64).

App chạy nền dưới dạng một file `hydrax.exe` (C++20 + giao diện React nhúng sẵn), không cần cài thêm runtime. Mọi cấu hình lưu tự động vào `hydrax.ini` nằm cạnh file `.exe`.

## Tính năng

- **Lock Mouse (`F1`):** Giống `roblox_macro.ahk`. Bấm `F1` vào trạng thái `WAIT`, giữ rồi thả chuột phải (RMB) một lần để `LOCK`. Có tùy chọn khóa ngay khi bấm phím.
- **Spam Key (`MB4`):** Mặc định spam phím `r` (`5ms` giữ / `5ms` nghỉ, chế độ `Toggle`). Chỉnh được phím kích hoạt, phím spam, thời gian giữ/nghỉ và chế độ `Toggle` / `Hold`.
- **Combo Builder (`MB5`, one-shot):**
  - Tạo, đổi tên, nhân bản và xóa nhiều profile combo.
  - Profile mặc định giữ nguyên chuỗi từ `roblox_macro.ahk`: `3 → x (500) → z → 1 (300) → c (500) → x (500) → z` (`hold 50ms`).
  - Profile mới mặc định `hold 50ms`, `delay 100ms`. Có nút áp dụng cho toàn bộ bước và công tắc ghi đè toàn khối (vẫn giữ nguyên số riêng của từng bước).
  - Bắt phím trực tiếp qua low-level hook, nhập tay, kéo thả đổi thứ tự, chọn loại bước (`Key`, `LMB`, `RMB`, `Wait`), ghi combo toàn cục (`F9` hoặc `Esc`), và timeline tương tác.
- **An toàn khi chơi:** Chỉ hoạt động khi cửa sổ `RobloxPlayerBeta.exe` hoặc `Windows10Universal.exe` đang focus (có tùy chọn bật mọi cửa sổ trong Settings để thử ngoài game). Tự nhả phím đang giữ khi `Alt+Tab`, bấm `Win`, rời Roblox hoặc bấm phím dừng khẩn cấp (`F10`).
- **Giao diện cục bộ:** Mở tại `http://127.0.0.1:47750` qua khay hệ thống, dùng token theo phiên, hỗ trợ sáng/tối và Tiếng Việt / English.

## Cách dùng

1. Tải `hydrax.exe` từ trang [Releases](https://github.com/deanqkhanhcoder/hydrax/releases/latest) và đặt vào một thư mục riêng.
2. Chạy `hydrax.exe` (chạy quyền Administrator nếu Roblox chạy ở quyền cao hơn).
3. Bấm chuột trái icon giọt nước ở khay hệ thống để mở giao diện. Bấm chuột phải để tạm dừng, dừng khẩn cấp hoặc thoát.
4. Để thử nhanh ngoài game, vào **Cài đặt** và bật tạm **Mọi cửa sổ**. Tắt lại trước khi chơi Roblox.

### Phím tắt mặc định

| Phím | Chức năng |
| --- | --- |
| `F1` | Bật/tắt Lock RMB |
| `MB4` | Bật/tắt Spam `r` |
| `MB5` | Chạy combo đang chọn |
| `F9` | Bắt đầu / dừng ghi combo |
| `F10` | Dừng khẩn cấp và nhả mọi phím |

Mọi phím tắt đều đổi lại được trong giao diện và lưu trong `hydrax.ini`.

## Build từ source

Cần: Windows 10/11 x64, MinGW-w64 (`g++`, `windres`, `mingw32-make`), Node.js 20+, Python 3.8+.

```powershell
npm --prefix ui install
npm --prefix ui run build
mingw32-make embed test release
```

File build xong nằm ở `hydrax.exe` và `dist/hydrax.exe`.

## Ghi chú bảo mật

Bản release Windows hiện chưa ký số (code signing), nên Windows SmartScreen hoặc một số trình diệt virus có thể cảnh báo khi chạy lần đầu. Bạn có thể tự đối chiếu SHA-256 ở trang Release hoặc build lại từ source trong repo này.

# AOE Multiview

Plugin cho OBS Studio 33 trở lên (Windows): bấm một phím, màn game đang xem thu nhỏ thành màn chính, các màn game khác và camera chạy vào kiểu vMix. Bấm lại thì phóng to trở về.

- Tự nhận người chơi theo các scene có Media RTMP / SRT, tự chọn bố cục 2, 3 hoặc 4 người theo số luồng đang phát.
- Tự nhận camera tên `cam 1` đến `cam 4`.
- Tự vẽ khung, tên người chơi và nền mờ cho cả ba bố cục.
- Ở nhiều màn chỉ hiện hình game và chỉ nghe tiếng màn chính. Scene gốc không bị sửa.

## Cài đặt

1. Tải [AOE-Multiview-Setup.exe](AOE-Multiview-Setup.exe).
2. Đóng OBS, chạy file vừa tải, bấm **Cài đặt**.
3. Mở OBS, vào **Settings > Hotkeys**, gán phím cho **AOE: Bật / tắt nhiều màn**.

Bộ cài chưa có chữ ký số, nên Windows có thể hiện cảnh báo. Bấm **More info > Run anyway**.

Hướng dẫn đầy đủ: [HUONG-DAN.md](HUONG-DAN.md).

## Mã nguồn

- `src/aoe-multiview.c`: plugin (C, libobs và obs-frontend-api).
- `src/Installer.cs`: bộ cài.
- `src/make-installer.sh`: biên dịch và đóng gói. Cần có trước trong `_build`: zig 0.17.1 (giải nén vào `_build/zig`) và mã nguồn OBS 33.0.1 (giải nén vào `_build/obs-src`).
- `src/ban-lua-cu`: bản Lua đầu tiên, không còn dùng.

## Giấy phép

Copyright (C) 2026 giacatkien.

Phát hành theo GNU General Public License phiên bản 2, hoặc (tùy bạn chọn) phiên bản mới hơn, cùng giấy phép với OBS Studio. Phần mềm được cung cấp nguyên trạng, không kèm bảo hành. Toàn văn: [LICENSE](LICENSE).

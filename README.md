# AOE Multiview

Plugin cho OBS Studio 33 trở lên (Windows): bấm một phím, màn game đang xem thu nhỏ thành màn chính, các màn game khác và camera chạy vào kiểu vMix. Bấm lại thì phóng to trở về.

- Tự nhận người chơi theo các scene có Media RTMP / SRT, tự chọn bố cục 1, 2, 3 hoặc 4 người theo số luồng đang phát.
- Chọn bố cục một màn chính to, hoặc cân bằng: các màn game to bằng nhau, camera ở dưới.
- Phím tắt riêng cho bố cục cân bằng và phụ bên trái.
- Phím TAB đưa màn phụ lên màn chính, tiếng đổi theo.
- Biến điện thoại thành bàn phím hai nút MULTIVIEW và TAB qua Wi-Fi, quét mã QR là dùng được.
- Tự nhận camera tên `cam 1` đến `cam 4`.
- Tự vẽ khung, tên người chơi và nền mờ cho cả bốn bố cục.
- Ở nhiều màn chỉ hiện hình game và chỉ nghe tiếng màn chính. Scene gốc không bị sửa.

![Các bố cục cho 2, 3 và 4 người](hinh/bo-cuc.png)

## Cài đặt

1. Tải [AOE-Multiview-Setup.exe](AOE-Multiview-Setup.exe).
2. Đóng OBS, chạy file vừa tải, bấm **Cài đặt**.
3. Mở OBS, vào **Settings > Hotkeys**, gán phím cho **AOE: Bật / tắt nhiều màn**.

Bộ cài chưa có chữ ký số, nên Windows có thể hiện cảnh báo. Bấm **More info > Run anyway**.

Hướng dẫn đầy đủ: [HUONG-DAN.md](HUONG-DAN.md).

## Plugin thứ hai: Màn dọc 9:16

Thêm một màn hình dọc ngay trong OBS, luôn đúng tỷ lệ 9:16, để ghi hình riêng hoặc đưa ra camera ảo. Hai plugin cài độc lập, dùng chung được với nhau.

- Tạo nguồn mới hoặc lấy nguồn, scene từ màn chính sang, kéo thả để dàn cảnh.
- Ghi ra file dọc 1080 x 1920 hoặc 720 x 1280, cùng lúc với màn chính.
- Chọn các scene cần ẩn: khi màn chính phát scene đó, màn dọc giữ lại scene gần nhất trước đó.

Tải [Man-Doc-Setup.exe](Man-Doc-Setup.exe), đóng OBS rồi chạy. Hướng dẫn: [man-doc/HUONG-DAN.md](man-doc/HUONG-DAN.md).

## Bản cho XScan Studio

XScan Studio dùng bản riêng của cả hai plugin: tải [XScan-Plugins.zip](xscan/XScan-Plugins.zip), giải nén, đóng XScan rồi chạy từng bộ cài. Hướng dẫn: [xscan/HUONG-DAN.md](xscan/HUONG-DAN.md).

## Mã nguồn

- `src/aoe-multiview.c`: plugin (C, libobs và obs-frontend-api). `phone.h`, `phone.html`: điều khiển bằng điện thoại. `draw.h`: mã QR và hình bố cục.
- `src/Installer.cs`: bộ cài.
- `src/make-installer.sh`: biên dịch và đóng gói. Cần có trước trong `_build`: zig 0.17.1 (giải nén vào `_build/zig`) và mã nguồn OBS 33.0.1 (giải nén vào `_build/obs-src`).
- `man-doc/src`: mã nguồn và bộ cài của Màn dọc 9:16, biên dịch bằng `make-installer.sh` trong thư mục đó.
- `xscan`: mã nguồn và bộ cài của bản XScan Studio, tách riêng với bản OBS.
- `src/ban-lua-cu`: bản Lua đầu tiên, không còn dùng.

## Giấy phép

Copyright (C) 2026 giacatkien.

Phát hành theo GNU General Public License phiên bản 2, hoặc (tùy bạn chọn) phiên bản mới hơn, cùng giấy phép với OBS Studio. Phần mềm được cung cấp nguyên trạng, không kèm bảo hành. Toàn văn: [LICENSE](LICENSE).

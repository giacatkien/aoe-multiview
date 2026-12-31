# AOE Multiview

Plugin cho OBS Studio và XScan Studio (Windows): bấm một phím, màn game đang xem thu nhỏ thành màn chính, các màn game khác và camera chạy vào kiểu vMix. Bấm lại thì phóng to trở về.

- Tự nhận người chơi theo các scene có Media RTMP / SRT, tự chọn bố cục 1, 2, 3 hoặc 4 người theo số luồng đang phát.
- Chọn bố cục một màn chính to, hoặc cân bằng: các màn game to bằng nhau, camera ở dưới.
- Hai chế độ: LIVE THƯỜNG, và LIVE TIKTOK SHOP không camera; mỗi chế độ có đủ bố cục phụ bên phải, phụ bên trái, cân bằng.
- Phím tắt riêng cho bố cục cân bằng, phụ bên trái và LIVE TIKTOK SHOP.
- Phím TAB đưa màn phụ lên màn chính, tiếng đổi theo.
- Biến điện thoại thành bàn phím điều khiển qua Wi-Fi (vào / ra nhiều màn, đổi màn chính, chọn và lưu bố cục), quét mã QR là dùng được.
- Tự nhận camera tên `cam 1` đến `cam 4`.
- Tự vẽ khung, tên người chơi, và lấp chỗ trống bằng tranh trận đánh AOE.
- Ở nhiều màn chỉ hiện hình game và chỉ nghe tiếng màn chính. Scene gốc không bị sửa.

LIVE THƯỜNG:

![Các bố cục cho 2, 3 và 4 người](hinh/bo-cuc.png)

LIVE TIKTOK SHOP:

![Các bố cục LIVE TIKTOK SHOP](hinh/bo-cuc-shop.png)

## Tải về

Bộ 1.2 gồm AOE Multiview 1.1 và Màn dọc 9:16 1.1. Mỗi chương trình một bản riêng, không dùng lẫn được:

| Bạn dùng | Tải ở đây | Hướng dẫn |
|---|---|---|
| **OBS Studio** 33 trở lên | [Bản OBS 1.2](https://github.com/giacatkien/aoe-multiview/releases/tag/obs-v1.2) | [obs/HUONG-DAN.txt](obs/HUONG-DAN.txt) |
| **XScan Studio** | [Bản XScan 1.2](https://github.com/giacatkien/aoe-multiview/releases/tag/xscan-v1.2) | [xscan/HUONG-DAN.md](xscan/HUONG-DAN.md) |

Mỗi bản có hai bộ cài riêng cho hai plugin, và một file zip gồm cả hai.

## Cài đặt

1. Chạy bộ cài, bấm **Cài đặt**. Cài được cả khi OBS hoặc XScan đang mở.
2. Mở OBS / XScan (đang mở thì tắt rồi mở lại).
3. Vào **Settings > Hotkeys**, gán phím cho **AOE: Bật / tắt nhiều màn**.

Bộ cài chưa có chữ ký số, nên Windows có thể hiện cảnh báo. Bấm **More info > Run anyway**.

Hướng dẫn đầy đủ: [AOE Multiview](obs/aoe-multiview/HUONG-DAN.md), [Màn dọc 9:16](obs/man-doc/HUONG-DAN.md).

## Plugin thứ hai: Màn dọc 9:16

Thêm một màn hình dọc ngay trong OBS / XScan, luôn đúng tỷ lệ 9:16, để ghi hình riêng hoặc đưa ra camera ảo. Hai plugin cài độc lập, dùng chung được với nhau.

- Tạo nguồn mới hoặc lấy nguồn, scene từ màn chính sang, kéo thả để dàn cảnh.
- Xoay camera 90°, 180° hoặc 270° bằng một nút, màn chính không bị xoay theo.
- Ghi ra file dọc 1080 x 1920 hoặc 720 x 1280, cùng lúc với màn chính.
- Chọn các scene cần ẩn: khi màn chính phát scene đó, màn dọc giữ lại scene gần nhất trước đó.

## Mã nguồn

- `obs`: bản OBS Studio. `xscan`: bản XScan Studio. Mỗi thư mục có mã nguồn và bộ cài riêng của hai plugin.
- `aoe-multiview`: plugin nhiều màn (C, libobs và obs-frontend-api). `phone.h`, `phone.html`: điều khiển bằng điện thoại. `draw.h`: mã QR và hình bố cục. `hinh`: tranh nền.
- `man-doc`: plugin Màn dọc 9:16. Mã nằm trong `src`, mục lục ở đầu `src/man-doc.c`.
- `dong-goi.sh`: biên dịch và đóng gói cả hai bản. Cần có trước trong `_build`: zig 0.17.1 (giải nén vào `_build/zig`) và mã nguồn OBS 33.0.1 (giải nén vào `_build/obs-src`).

## Giấy phép

Copyright (C) 2026 giacatkien.

Phát hành theo GNU General Public License phiên bản 2, hoặc (tùy bạn chọn) phiên bản mới hơn, cùng giấy phép với OBS Studio. Phần mềm được cung cấp nguyên trạng, không kèm bảo hành. Toàn văn: [LICENSE](LICENSE).

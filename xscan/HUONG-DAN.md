# Bản riêng cho XScan Studio

Hai plugin AOE Multiview 1.8.0 và Màn dọc 9:16 1.3.1, làm riêng cho XScan Studio (đã thử với bản 32.2.2-xscan2.6.6). Dùng OBS Studio thì lấy bộ cài ở thư mục ngoài, đừng dùng bản này.

## Cài đặt

1. Giải nén XScan Studio ra một thư mục, rồi đóng nó nếu đang mở.
2. Chạy `XScan-AOE-Multiview-Setup.exe` và `XScan-Man-Doc-Setup.exe`. Bộ cài chưa có chữ ký số nên Windows có thể hiện cảnh báo: bấm **More info > Run anyway**.
3. Bộ cài tự tìm XScan Studio trong Downloads, Desktop, Documents và ngoài cùng các ổ đĩa. Không thấy thì bấm **Chọn thư mục…** rồi chỉ tới thư mục có chứa `bin` và `obs-plugins`.
4. Bấm **Cài đặt**.

Mỗi plugin chỉ chép một file vào `obs-plugins\64bit` của XScan. Đổi sang thư mục XScan mới thì chạy lại bộ cài. Muốn gỡ: chạy lại bộ cài, bấm **Gỡ cài đặt**.

## Cách dùng

Giống bản OBS: [AOE Multiview](../HUONG-DAN.md), [Màn dọc 9:16](../man-doc/HUONG-DAN.md).

Các scene mẫu `Gamer 1` đến `Gamer 4` của XScan chỉ được tính là người chơi khi bạn đã nhập địa chỉ luồng vào `Máy gamer`.

# Màn dọc 9:16 cho OBS

Thêm một màn hình thứ hai ngay trong OBS, luôn đúng tỷ lệ 9:16. Bạn lấy hình từ màn chính sang, dàn lại cho khổ dọc, rồi ghi ra file hoặc đưa ra camera ảo. Màn chính vẫn phát và ghi như bình thường.

Cần OBS Studio 33 trở lên, Windows 64-bit.

## Cài đặt

1. Chạy `OBS-Man-Doc-Setup.exe`, bấm **Cài đặt**. Cài được cả khi OBS đang mở. Bộ cài chưa có chữ ký số nên Windows có thể hiện cảnh báo: bấm **More info > Run anyway**.
2. Mở OBS, hoặc tắt rồi mở lại nếu nó đang chạy. Khung **Màn dọc 9:16** tự hiện ở lần đầu. Kéo khung vào cạnh cửa sổ OBS để gắn cố định.

Lỡ tắt khung thì mở lại ở menu **Docks** hoặc **Tools > Màn dọc 9:16**.

## Dàn cảnh

Nút **+** (thêm nguồn) làm việc giống nút **+** ở khung Sources của OBS. Cột trái là loại nguồn, cột phải là nguồn đã có thuộc loại đó, kèm hình xem trước.

- **Tạo nguồn mới:** chọn loại (Browser, Image, Text, Display Capture, Media, Video Capture Device...), đặt tên, bấm **Tạo mới**. Phần thuộc tính của nguồn tự mở ra.
- **Dùng lại nguồn đã có:** chọn trong danh sách rồi bấm **Thêm nguồn đã chọn**. Giữ **Ctrl** hoặc **Shift** để chọn nhiều nguồn cùng lúc.
- **Từ màn chính:** mục đầu tiên, gồm cả màn chính đang phát (tự đổi theo khi bạn chuyển scene), từng scene, và từng nguồn trong scene.
- **Tạo gần đây:** các nguồn vừa tạo gần nhất.

Loại nguồn cài thêm bằng plugin khác cũng có trong danh sách. Loại chỉ có tiếng (micro, tiếng máy tính) phải thêm ở màn chính, vì file ghi màn dọc lấy tiếng của màn chính.

Nguồn lấy từ màn chính là nguồn dùng chung, nên không phải nhận luồng RTMP / SRT thêm lần nữa. Vị trí và cỡ ở màn dọc thì riêng, chỉnh ở đây không làm đổi màn chính. Riêng khi sửa **thuộc tính** hay **bộ lọc** của nguồn dùng chung thì màn chính cũng đổi theo.

| Muốn làm | Thao tác |
|---|---|
| Di chuyển | Kéo hình. Hình tự hít vào mép và giữa; giữ **Ctrl** để tắt hít, giữ **Shift** để đi thẳng |
| Phóng to, thu nhỏ | Kéo góc |
| Cắt bớt | Kéo cạnh |
| Xoay | Nút **Xoay** (mũi tên tròn) hoặc phím **R**, mỗi lần xoay phải 90°; **Shift + R** xoay trái |
| Nhích từng chút | Phím mũi tên, thêm **Shift** để nhích xa hơn |
| Lấp đầy, vừa khít, đưa vào giữa, đổi lớp | Chuột phải vào hình |
| Ẩn, hiện | Ô vuông trước tên nguồn |
| Xóa khỏi màn dọc | Phím **Delete** hoặc nút thùng rác |
| Đổi lớp trên, dưới | Nút mũi tên lên, xuống |

### Xoay camera

Dùng khi camera gắn nằm nghiêng hoặc treo ngược.

- Bấm vào hình ở màn dọc, rồi bấm nút **Xoay**: một lần là 90°, hai lần là 180°.
- Hoặc chuột phải vào hình: **Xoay phải 90°**, **Xoay trái 90°**, **Xoay 180°**, **Bỏ xoay**.

Xoay được mọi nguồn, không riêng camera. Hình đang **Lấp đầy** hoặc **Vừa khít** thì xoay xong vẫn như vậy. Hình đặt cỡ khác thì giữ nguyên cỡ, chỉ thu nhỏ khi dài hơn màn dọc. Camera ngang xoay 90° rồi chọn **Vừa khít** là kín cả màn dọc.

Xoay chỉ có tác dụng ở màn dọc, màn chính vẫn như cũ. Danh sách nguồn ghi rõ nguồn nào đang xoay bao nhiêu độ. Khi hình đang xoay vẫn kéo góc, kéo cạnh để cắt như bình thường.

### Tự ẩn theo scene của màn chính

Dùng khi có một hoặc nhiều scene của màn chính mà bạn không muốn hiện ở màn dọc.

1. Chọn nguồn ở màn dọc, ví dụ **Cả màn chính (đang phát)**.
2. Bấm nút ba chấm (hoặc chuột phải vào hình), chọn **Ẩn theo scene của màn chính...**
3. Đánh dấu các scene cần ẩn, bấm **Lưu**.

Khi màn chính phát một trong các scene đó:

- **Cả màn chính (đang phát)** giữ lại scene gần nhất trước đó. Scene này vẫn chạy trực tiếp chứ không đứng hình. Màn chính sang scene khác không bị ẩn thì màn dọc đi theo trở lại.
- **Nguồn khác** (một camera, một scene cố định...) thì tự ẩn, và hiện lại khi màn chính rời đi. Lúc ẩn, chỗ đó lộ ra nguồn nằm lớp dưới, hoặc màu đen nếu không có gì.

Mỗi nguồn có danh sách riêng, và danh sách nguồn ghi rõ "ẩn ở mấy scene". Tiếng trong file ghi vẫn là tiếng của màn chính lúc đó.

Màn dọc được lưu theo từng bộ scene (Scene Collection).

## Ghi hình

Bấm **Ghi hình**, bấm lại để dừng. File tên `Màn dọc <ngày> <giờ>.mp4`, nằm trong thư mục ghi hình của OBS. Có thể ghi màn chính cùng lúc.

Nút bánh răng mở **Thiết lập**, đổi được độ phân giải (1080 x 1920 hoặc 720 x 1280), chất lượng, bộ mã hóa, loại file và nơi lưu.

Plugin không cho ghi khi ổ đĩa còn dưới 500 MB, và tự dừng ghi khi còn dưới 200 MB.

## Camera ảo

Bấm **Camera ảo**, rồi ở phần mềm kia chọn camera **OBS Virtual Camera**.

Windows chỉ có một camera ảo OBS, nên màn chính và màn dọc không dùng cùng lúc được. Nếu đang bật **Start Virtual Camera** của màn chính, hãy tắt nó trước.

Camera ảo chỉ có hình, không có tiếng.

## Phím tắt

**Settings > Hotkeys**, tìm chữ "Màn dọc":

- **Màn dọc: Bật / dừng ghi hình**
- **Màn dọc: Bật / tắt camera ảo**

## Âm thanh

- Tiếng trong file ghi là tiếng đang phát của màn chính (track 1). Nguồn chỉ có ở màn dọc thì không có tiếng trong file.
- Nguồn đang bật Monitor mà chỉ hiện ở màn dọc sẽ được tạm tắt Monitor, để tai nghe không bị hai tiếng chồng nhau. Khi màn chính dùng tới nguồn đó, plugin tự bật lại.

## Gỡ cài đặt

Vào **Settings > Apps** của Windows, gỡ **Màn dọc 9:16 (plugin OBS)**. OBS đang mở thì plugin mất hẳn ở lần mở sau. Scene, nguồn và video đã ghi vẫn còn.

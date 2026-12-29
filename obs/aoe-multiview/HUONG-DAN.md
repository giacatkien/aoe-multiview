# AOE Multiview: plugin OBS thu nhiều màn game bằng một phím

## Cài đặt

1. Chạy **OBS-AOE-Multiview-Setup.exe**, bấm **Cài đặt**. Cài được cả khi OBS đang mở.
2. OBS đang mở thì tắt rồi mở lại để nhận plugin.
3. Trong OBS, vào **Settings > Hotkeys**, tìm **AOE: Bật / tắt nhiều màn** và gán một phím.

Cần OBS 33.0 trở lên. Bộ cài chưa có chữ ký số, nên Windows có thể hiện "Windows protected your PC". Khi đó bấm **More info > Run anyway**.

Gỡ plugin: chạy lại bộ cài rồi bấm **Gỡ cài đặt**, hoặc gỡ trong Settings > Apps của Windows.

## Một phím duy nhất

Đang ở scene của một người chơi, bấm phím: màn đó thu nhỏ thành màn chính, các màn khác và camera chạy vào. Bấm lại: phóng to về scene vừa xem.

Số người tự chọn theo số luồng RTMP/SRT **đang có hình** lúc bấm phím:

| Luồng đang phát | Bố cục |
|---|---|
| 4 | 1 to, 3 nhỏ, 4 camera |
| 3 | 1 to, 2 nhỏ, 3 camera |
| 2 | 1 to ở góc trên trái, 1 nhỏ bên phải, 2 camera hàng dưới cùng |
| 1 | 1 to ở trên, 2 camera bên dưới |

Chế độ 1 người lấy camera của người đang xem, cộng thêm một camera khác: ưu tiên `cam 1` đến `cam 4`, rồi tới bất kỳ nguồn nào có chữ CAM trong tên (ví dụ `CAM HỒNG ANH` dù không có người chơi tên đó), cuối cùng là webcam. Camera đang có hình được chọn trước. Muốn đổi camera thì chọn tay trong **Tools > AOE Multiview**. Nếu chỉ có 1 camera thì camera nằm giữa.

Có người vào thêm hoặc rớt mạng khi đang ở nhiều màn thì bố cục giữ nguyên. Bấm phím về rồi bấm lại để đếm lại.

Muốn luôn hiện đúng 1, 2, 3 hoặc 4 người: chọn ở **Tools > AOE Multiview > Số người hiện**. Đổi lúc đang ở nhiều màn thì thấy ngay.

## Chọn chế độ LIVE

Ô **Chế độ** ở đầu bảng **Tools > AOE Multiview**, đổi lúc đang ở nhiều màn thì thấy ngay:

- **LIVE THƯỜNG:** có camera, chia màn theo ô **Bố cục** bên dưới.
- **LIVE TIKTOK SHOP:** bộ bố cục riêng, chỉ có màn game, không camera, cho 2, 3 và 4 người.

![Các bố cục LIVE TIKTOK SHOP](../../hinh/bo-cuc-shop.png)

LIVE TIKTOK SHOP cũng có **Màn phụ bên phải**, **Màn phụ bên trái**, **Cân bằng** và bố cục riêng. 2 người thì màn phụ nằm đè lên góc dưới của màn chính. Chế độ này không có cảnh 1 người: chọn "Luôn 1 người" hay chỉ có 1 luồng đang phát thì vẫn hiện từ 2 màn. Nếu khung hình OBS là khung dọc 9:16 thì các màn game xếp chồng từ trên xuống.

Mỗi chế độ nhớ bố cục đã chọn và vị trí tự kéo riêng của nó, không ảnh hưởng nhau.

## Chọn bố cục

![Các bố cục cho 2, 3 và 4 người](../../hinh/bo-cuc.png)

Chọn ở **Tools > AOE Multiview > Bố cục**, hình minh họa của chế độ đang dùng nằm ngay bên dưới ô chọn. Hình trên là LIVE THƯỜNG:

- **Màn phụ bên phải**, **Màn phụ bên trái:** một màn chính to, các màn phụ nhỏ.
- **Cân bằng:** các màn game to bằng nhau ở trên, camera nhỏ hơn ở dưới. Người ở màn chính nằm ô đầu tiên, góc trên bên trái. 3 người thì game chiếm ba góc, ba camera nằm ở góc dưới bên phải. 4 người thì game xếp 2 x 2.

Ở các kiểu có màn game bằng nhau, người đang có tiếng được tô vàng bảng tên.

### Phím riêng cho từng bố cục

Trong **Settings > Hotkeys** có bốn phím bật / tắt nhiều màn:

| Phím | Bố cục |
|---|---|
| **AOE: Bật / tắt nhiều màn** | theo bảng cài đặt, mặc định là phụ bên phải |
| **AOE: Bật / tắt nhiều màn, bố cục cân bằng** | cân bằng, theo chế độ LIVE đang dùng |
| **AOE: Bật / tắt nhiều màn, màn phụ bên trái** | phụ bên trái, theo chế độ LIVE đang dùng |
| **AOE: Bật / tắt nhiều màn, LIVE TIKTOK SHOP (không camera)** | bố cục đã chọn của LIVE TIKTOK SHOP |

Ba phím dưới chưa gán sẵn, cần dùng thì tự gán. Đang ở nhiều màn mà bấm phím của bố cục khác thì các ô chạy sang bố cục đó. Bấm lại đúng phím của bố cục đang hiện, hoặc bấm phím chính, thì thu về. Ba phím này không làm đổi bố cục đã chọn trong bảng cài đặt.

## Phím TAB: đổi màn phụ thành màn chính

Đang ở nhiều màn, bấm **TAB**: người kế tiếp lên màn chính, màn chính cũ xuống chỗ của người đó, tiếng đổi theo. Ở bố cục cân bằng, hai màn game đổi chỗ cho nhau và camera đi theo game. Bấm tiếp để lần lượt qua từng người. Bấm phím thu về thì về scene của người đang ở màn chính.

- 1 người: chuyển sang người chơi khác đang phát, nếu có.
- Ngoài scene nhiều màn, phím này không làm gì. Alt+Tab và Ctrl+Tab cũng không bị tính.
- OBS nhận phím cả khi bạn đang gõ ở chương trình khác. Nếu hay bấm TAB trên máy phát, đổi phím ở **Settings > Hotkeys**, mục **AOE: Đổi màn phụ thành màn chính**.

## Điều khiển bằng điện thoại

1. Cho điện thoại và máy chạy OBS vào chung một mạng (Wi-Fi hoặc dây cùng một router).
2. Mở **Tools > AOE Multiview**, kéo xuống cuối, bấm **Bật điều khiển bằng điện thoại**.
3. Windows hỏi tường lửa thì bấm **Cho phép (Allow)**, chọn mạng riêng (Private).
4. Mở camera điện thoại, quét mã QR. Trang hiện ra trong trình duyệt, không cần cài ứng dụng. Muốn mở nhanh lần sau thì chọn **Thêm vào màn hình chính**.

![Trang điều khiển trên điện thoại](../../hinh/dien-thoai.png)

Trang vừa khít một màn hình, cầm dọc hay ngang đều không phải cuộn. Có bốn nút, không hiện tên scene hay nguồn nào:

- **MULTIVIEW:** vào / ra nhiều màn. Nút sáng vàng khi đang ở nhiều màn.
- **TAB:** đổi màn phụ thành màn chính. Nút mờ đi khi không ở nhiều màn.
- **BỐ CỤC:** chọn chế độ LIVE THƯỜNG hoặc TIKTOK SHOP, rồi chọn phụ bên phải, phụ bên trái, cân bằng, hoặc bố cục riêng nếu bạn đã lưu. Đang ở nhiều màn thì các ô chạy sang ngay, không thì lần bấm MULTIVIEW sau mới dùng.
- **LƯU:** đặt bố cục đang chọn làm mặc định cho phím chính, giống như chọn trong bảng cài đặt. Đang ở TIKTOK SHOP mà lưu thì ô **Chế độ** cũng đổi theo. Nút sáng lên khi bố cục đang chọn khác bố cục đã lưu.

Lưu ý:

- Ai có mã QR đều điều khiển được. Đừng để lộ khi đang live. Lỡ lộ thì bấm **Đổi mã**: các điện thoại cũ bị ngắt, quét lại hoặc nhập mã mới.
- Chỉ máy trong mạng nội bộ vào được. Đường truyền không mã hóa, nên chỉ bật trong mạng của bạn, đừng bật ở Wi-Fi công cộng.
- Bảng cài đặt có dòng **Lần gọi gần nhất**: cho biết điện thoại đã gọi tới máy này chưa và vướng ở đâu. Đóng bảng rồi mở lại để xem dòng mới.
- Mất kết nối thì trang tự nối lại. Trang hỏi mã thì nhập **6 số** đang hiện trong bảng cài đặt, không cần quét lại. Nhập sai 10 lần trong một phút thì bị khóa một phút, máy đang nối không bị ảnh hưởng.
- **Số điện thoại được phép nối** mặc định là 1. Máy thứ hai sẽ thấy báo đã đủ điện thoại. Muốn đổi máy thì đóng trang ở máy cũ rồi chờ khoảng 10 giây, hoặc tăng số này lên (tối đa 8).
- Không vào được trang: kiểm tra điện thoại không dùng 4G hoặc Wi-Fi khách, rồi vào Windows Security > Firewall > **Allow an app through firewall**, tích ô Private cho OBS.
- Máy đổi địa chỉ mạng thì quét lại mã QR.

## Khung, bảng tên và nền

Plugin tự vẽ khung quanh các ô, tên người chơi (lấy từ tên scene), và lấp chỗ trống bằng tranh trận đánh AOE, mỗi chỗ một góc tranh khác nhau.

Chỉnh ở **Tools > AOE Multiview**, nhóm **Bố cục và hiệu ứng**:

- **Vẽ khung quanh các ô**, **Màu khung**.
- **Tên người chơi trên game:** góc trên trái, góc dưới trái, hoặc không hiện.
- **Lấp chỗ trống bằng hình nền**, và **Hình nền**: bối cảnh trận đánh AOE, hoặc nền mờ của màn chính.
- **Độ tối hình nền (%)**: mặc định 50. Kéo lên nếu nền còn chói, kéo xuống nếu muốn thấy tranh rõ hơn.

Khung và nền là hai nguồn **AOE Khung**, **AOE Nền** trong scene AOE MULTIVIEW, đã khóa sẵn. Đừng xóa, muốn tắt thì bỏ chọn ở trên.

## Chỉ hiện hình game

Ở nhiều màn, mỗi ô chỉ có Media game của người đó. Logo, webcam, khung donate, bảng quân... đặt trong scene người chơi sẽ ẩn đi, và hiện lại đầy đủ khi bấm phím về.

Plugin đưa thẳng Media vào ô chứ không tắt nguồn nào trong scene của bạn, nên scene gốc luôn nguyên vẹn. Media đang cắt mép hoặc kéo giãn trong scene thế nào thì trong ô cũng vậy.

Muốn có logo riêng khi ở nhiều màn: thêm chúng vào scene **AOE MULTIVIEW**.

## Âm thanh

- Ở nhiều màn: chỉ nghe game của màn chính. Tiếng của những người khác bị tắt, cả phần phát đi lẫn phần bạn tự nghe qua Monitor.
- Tiếng trong luồng camera chỉ được phát nếu camera đó cũng nằm trong scene của người ở màn chính. Nếu không thì bị tắt, để tránh lặp tiếng game.
- Monitor (nghe thử) của những người khác được bật lại đúng như cũ khi về bình thường. Plugin không tự bật Monitor cho ai: muốn nghe người nào thì bật Monitor cho Media người đó trong Advanced Audio Properties.
- Về bình thường: Media game của mọi người chơi được bật tiếng lại, **kể cả cái bạn đã tự tắt trước đó**. Camera chỉ bật lại nếu do plugin tắt.
- Mic trong Audio Mixer (Settings > Audio) không bị đụng tới. Nhạc hoặc mic đặt bên trong scene người chơi sẽ im khi ở nhiều màn, vì nguồn đó đang ẩn.
- Muốn tự chỉnh tiếng: bỏ chọn **Chỉ phát và nghe tiếng màn chính khi ở nhiều màn**.

## Plugin tự nhận diện thế nào?

- **Người chơi:** scene nào có một Media nhận luồng mạng (RTMP, SRT...) chiếm từ nửa màn hình trở lên. Tối đa 4 người, theo thứ tự trong danh sách Scenes. TVC, trailer dùng file trong máy và scene có chữ CAM trong tên được bỏ qua.
- **Màn chính:** luôn là người ở scene đang xem. Ví dụ đang ở CHẨU MẠNH HÀ thì CHẨU MẠNH HÀ to nhất, ba người còn lại giữ thứ tự cũ.
- **Camera:** đặt tên nguồn là `cam 1`, `cam 2`, `cam 3`, `cam 4` (viết hoa hay liền chữ đều được). Số là thứ tự người chơi từ trên xuống trong danh sách Scenes. Cũng có thể đặt `CAM` kèm tên, ví dụ `CAM CHIM SẺ`.

### Camera qua RTMP / SRT

1. Tạo một scene, ví dụ `CAM`, thêm 4 Media Source tên `cam 1` đến `cam 4`. Không cần tự thêm vào scene nhiều màn, plugin làm việc đó khi bấm phím.
2. Trong mỗi Media: bỏ chọn **Local File**, nhập địa chỉ, rồi bỏ chọn **Restart playback when source becomes active** và **Close file when inactive**. Nếu để, camera sẽ đen vài giây mỗi lần bấm phím.

Mỗi nguồn phải có địa chỉ (stream key) riêng. Hai nguồn chung một địa chỉ thì ra cùng một hình; bảng cài đặt sẽ báo nếu gặp.

Camera chưa phát thì ô của nó để trống, có hình lúc nào hiện lúc đó. Số người chỉ tính theo luồng game, không tính camera.

Vào **Tools > AOE Multiview** để xem kết quả nhận diện. Nếu sai, chọn tay trong danh sách.

## Tự sắp xếp vị trí

1. Bấm phím để vào nhiều màn, kéo các ô trong khung xem của OBS.
2. Vào **Tools > AOE Multiview**, bấm **Lưu vị trí các ô hiện tại làm bố cục riêng**. Bố cục 1, 2, 3 và 4 người được lưu riêng.

Có thể thêm logo, khung viền của bạn vào scene **AOE MULTIVIEW**. Plugin chỉ di chuyển các ô của nó. Muốn dùng ảnh nền riêng thì bỏ chọn **Lấp chỗ trống bằng hình nền**.

## Lưu ý khi phát trực tiếp

- **Media RTMP/SRT:** để trống ô **Close file when inactive**. Nếu bật, hình sẽ đen vài giây khi chuyển cảnh và plugin không biết luồng đó có đang phát hay không.

## Dành cho người sửa mã

Mã nguồn bản OBS ở `obs/aoe-multiview`. Chạy `bash obs/aoe-multiview/make-installer.sh` để tạo lại bộ cài. Thư mục `_build` chứa trình biên dịch và mã nguồn OBS; xóa được nếu không cần sửa plugin.

# MPU6050 — Quy trình lấy thông số cho accident detector

Dùng module gắn chắc trên một gá để bàn có tư thế đứng chuẩn. Đo ba nhóm dữ liệu để chỉnh code: **gia tốc đỉnh khi xóc hoặc va chạm, góc khi nghiêng, thời gian nghiêng liên tục**. Lưu gia tốc XYZ từng mẫu để có thể thử lại công thức góc và ngưỡng với cùng dữ liệu. Thu các lượt mô phỏng trên gá nhỏ và dùng đệm cho cú chạm ở M08.

## M01–M04 · Xác nhận cấu hình và góc tham chiếu

### M01 — Đọc thanh ghi một lần

Chạy Phase 2 với `#define HARDWARE_TEST_MODE 1` và `#define HARDWARE_TEST_PHASE 2` trong `main/system_config.h`. Runner dùng SDA GPIO8, SCL GPIO9 và INT GPIO7. Dùng địa chỉ I²C `0x68` cho thống nhất với driver ứng dụng.

```powershell
. C:\Espressif\tools\Microsoft.v5.5.4.PowerShell_profile.ps1
Set-Location D:\KLTN_ESP32\smart_helmet_iot\helmet_node
idf.py -D HELMET_INTEGRATED_APP=OFF build
idf.py -p COMx flash monitor
```

Thay `COMx` bằng cổng board đã xác nhận. Giữ `CONFIG_SMART_HELMET_POWER_TEST` tắt để chạy đúng Phase 2. Lưu các dòng nhận dạng, đọc lại cấu hình và một dòng `PASS #...`.

| Thanh ghi | Địa chỉ | Giá trị hiện tại | Dùng để biết |
|---|---|---|---|
| `WHO_AM_I` | `0x75` | `0x68` | Định danh cảm biến |
| `SMPLRT_DIV` | `0x19` | `0x07` | MPU6050 tạo mẫu ở 125 Hz theo cấu hình |
| `CONFIG` | `0x1A` | `0x03` | Cấu hình bộ lọc DLPF |
| `GYRO_CONFIG` | `0x1B` | `0x00` | Thang gyro ±250 °/s |
| `ACCEL_CONFIG` | `0x1C` | `0x08` | Thang gia tốc ±4 g, 8192 LSB/g |

### M02 — Kiểm tra logger từng mẫu

CSV tối thiểu là `sample_id,t_ms,valid,ax_g,ay_g,az_g`. Lấy timestamp thực từ ESP32 ở mỗi lần đọc. Ghi `valid=0` khi đọc lỗi và giữ số thứ tự để kiểm tra mất mẫu. Nếu có giá trị raw, ghi thêm ba trục raw để nhận diện mẫu gần giới hạn ±4 g theo từng trục. Ghi trước và sau thao tác vài giây để có đoạn tham chiếu.

Mục tiêu là thu đúng các mẫu mà detector sẽ nhận trong firmware ứng dụng, với cấu hình và nhịp đọc của đường chạy đó. Task ứng dụng nghỉ 20 ms sau mỗi vòng, nên lấy chênh lệch `t_ms` để biết nhịp thực. Tốc độ tạo mẫu 125 Hz của MPU6050 là thông số riêng. Phase 2 hiện in mỗi 50 mẫu và Phase 5 in định kỳ mỗi 500 ms theo bộ đếm nội bộ, kèm các dòng sự kiện. Cần bổ sung logger từng mẫu trước khi thu M03–M08 để chọn ngưỡng. Có thể chạy Phase 5 với `HARDWARE_TEST_PHASE 5` để xem phản ứng sơ bộ.

### M03 — Đo tư thế chuẩn 0°

Giữ gá ở tư thế đứng chuẩn, +Z hướng lên khoảng 5 giây. Lấy trung bình `ax_g, ay_g, az_g` và độ lớn gia tốc `A`. Ở tư thế chuẩn, kỳ vọng `A` gần 1 g, `az_g` gần +1 g. Ghi rõ cách đặt module để lặp lại tư thế giữa các lượt.

### M04 — Đối chiếu góc thật với công thức

Dùng thước hoặc gá có mốc, giữ khoảng 3 giây mỗi góc 45°, 60°, 75°, 90° và 180°. Ghi góc tham chiếu và góc tính từ các mẫu khi gá đã đứng yên. So thêm chiều nghiêng trái và phải tại 60° nếu sai số thay đổi theo hướng.

Code hiện tại tính `theta = atan2(sqrt(ax² + ay²), abs(az)) × 180/π`. Ở 180°, công thức trả về góc gần 0° vì dùng `abs(az)`. Nếu cần coi tư thế lật úp là ngã và +Z là trục đứng chuẩn, thử bỏ trị tuyệt đối rồi kiểm tra lại các mốc trên CSV. Ghi rõ tư thế nào được tính là ngã trước khi chọn công thức.

### M11 — Đo góc theo các trục X, Y, Z

Làm ngay sau M04. Đánh dấu chiều dương của các trục trên gá, đặt +Z hướng lên làm mốc, rồi xoay riêng quanh từng trục X, Y, Z. Dùng các mốc 0°, +45°, −45° và +90°, giữ yên khoảng 3 giây ở mỗi mốc và đưa gá về mốc ban đầu trước khi đổi trục. Ghi `t_ms`, trục xoay, góc tham chiếu theo thước hoặc gá, `Ax, Ay, Az` và ba góc suy từ gia tốc trong đoạn giữ yên.

Ba góc suy từ gia tốc biểu diễn góc giữa từng trục cảm biến và phương thẳng đứng hướng lên khi gá đứng yên. Với trục X, tính `goc_x_deg = atan2(sqrt(Ay² + Az²), Ax) × 180/π`, rồi đổi trục tương ứng để tính `goc_y_deg` và `goc_z_deg`. Khi +Z hướng lên, bộ góc kỳ vọng gần `(90°, 90°, 0°)`. Khi xoay gá quanh Z mà +Z vẫn hướng lên, ba góc này gần như giữ nguyên. Ghi góc quay quanh Z từ mốc trên gá vì gia tốc tĩnh không xác định được góc quay đó.

Đối chiếu với `M08_truc*.txt` và `M09_*do.txt` trong bộ log cũ. Các dòng `ACC[g] X/Y/Z` cho phép tính lại góc tĩnh, còn `GYRO[dps] X/Y/Z` ghi tốc độ quay. Giữ tên file và nhãn góc gốc. Nếu nhãn và vector gia tốc lệch nhau, ghi sai lệch rồi đo lại tư thế đó trước khi dùng dữ liệu để chỉnh công thức.

## M05–M08 · Đo tình huống để phân biệt ngã và báo nhầm

Thực hiện thử khoảng 5 lượt mỗi tình huống trong bảng, thay đổi hướng hoặc tốc độ vừa phải giữa các lượt. Đặt tên file theo mã và lượt, ví dụ `M06_03.csv`. Ghi góc tham chiếu hoặc tư thế cuối cùng riêng với nhãn tình huống. Xác định nhãn theo thao tác đã làm trước khi xem kết quả detector.

| Mã | Tình huống | Dữ liệu cần trích |
|---|---|---|
| M05 | Nghiêng ngắn rồi dựng, quay hoặc đổi hướng bằng tay. Nhãn `khong_nga`. | Đỉnh `A`, đỉnh góc, đoạn dài nhất liên tục vượt mỗi ngưỡng góc đang thử. |
| M06 | Giật ngắn ở gá rồi giữ gá đứng để mô phỏng xóc hoặc ổ gà. Nhãn `khong_nga`. | Đỉnh `A`, góc thay đổi trong cú xóc và thời gian nghiêng sau đó. |
| M07 | Nghiêng nhanh, dừng ở tư thế nằm nghiêng và giữ vài giây. Nhãn `mo_phong_nga`. | Góc sau khi dừng, thời điểm bắt đầu vượt ngưỡng và thời gian nghiêng liên tục. |
| M08 | Lật gá có kiểm soát lên đệm, giữ nguyên tư thế cuối. Nhãn `mo_phong_nga`. | Đỉnh `A`, góc sau cú chạm, khoảng thời gian từ đỉnh đến khi bắt đầu nghiêng liên tục. |

Dùng `A = sqrt(ax² + ay² + az²)` theo đơn vị g, gồm cả trọng lực như detector hiện tại. Lấy đỉnh `A` trên từng lượt từ CSV. Đánh dấu lượt có mẫu lỗi, khoảng trống thời gian hoặc trục chạm giới hạn. Với lượt chạm thang đo, đỉnh ghi được có thể thấp hơn đỉnh thực. Ghi rõ điều kiện của gá và đệm khi dùng số đo làm căn cứ chọn ngưỡng.

## M09–M10 · Chọn thông số và kiểm tra trên lượt mới

### M09 — Phát lại dữ liệu và chọn ngưỡng

- **Ngưỡng va chạm** (`ACCIDENT_ACCEL_THRESHOLD_G`, hiện 3,0 g). So đỉnh `A` ở M06 với M08. Thử các giá trị cho ít báo nhầm và ít bỏ sót. Nếu hai nhóm chồng lấn, ghi nhận mức chồng lấn trước khi cân nhắc phối hợp va chạm với tư thế sau đó. Khi hệ thống đang ở chế độ giám sát lái xe, sự kiện va chạm hiện có thể kích hoạt trạng thái tai nạn riêng.
- **Ngưỡng góc** (`FALL_TILT_THRESHOLD_DEG`, hiện 60°). Đối chiếu sai số góc ở M04 và M11, góc trong các lượt M05–M06 và góc ổn định sau ngã ở M07–M08. Thử lại trên CSV nếu thay công thức góc.
- **Thời gian xác nhận** (`FALL_CONFIRM_TIME_MS`, hiện 2000 ms). Với mỗi ngưỡng góc thử, tính khoảng từ mẫu đầu tiên có góc trên ngưỡng đến từng mẫu tiếp theo. Bắt đầu lại khi có mẫu bằng hoặc dưới ngưỡng. So khoảng nghiêng ngắn ở M05–M06 với khoảng giữ ở M07–M08 để chọn thời gian có độ trễ phù hợp. Đánh dấu đoạn mất mẫu khi so thời gian.

Chạy lại chuỗi theo đúng thứ tự mẫu và timestamp khi đánh giá từng bộ ngưỡng. Ghi số lượt báo nhầm, số lượt bỏ sót và thời gian xác nhận. Các giá trị hiện tại là mốc để so kết quả.

### M10 — Kiểm tra trước khi đưa vào firmware

Giữ nguyên bộ ngưỡng đã chọn rồi thu thêm lượt mới cho M05–M08. Ghi lại báo nhầm, bỏ sót và độ trễ trên các lượt mới. Bảng chốt gồm **công thức góc, ngưỡng g, ngưỡng độ, thời gian ms và các file CSV làm căn cứ**. Bộ số liệu này có phạm vi là các tình huống mô phỏng trên gá đã đo.

| Ca/lượt | Nhãn | CSV | Đỉnh A (g) | Góc sau khi dừng (°) | Thời gian liên tục trên ngưỡng (ms) | Kết quả detector |
|---|---|---|---|---|---|---|
| | | | | | | |

Các vị trí cập nhật là [công thức và điều kiện phát hiện](../components/accident_detector/accident_detector.c) và [ba hằng số cấu hình](../main/system_config.h). Đối chiếu nhịp đọc tại [task IMU của ứng dụng](../main/main.c) và log hiện có tại [Phase 2](../hardware_tests/phase2_mpu6050_test.c), [Phase 5](../hardware_tests/phase5_accident_test.c). Xem [checklist M01–M11](MPU6050_Huong_dan_test_nghiem_thu.md) khi thu dữ liệu.

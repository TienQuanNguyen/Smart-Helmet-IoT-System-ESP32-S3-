# Helmet Node · Thử nghiệm IMPACT chỉ dùng cho chẩn đoán

## Phạm vi

Trong ứng dụng tích hợp, task IMU gọi `accident_detector_update`, rồi
`imu_publish_events` gửi sự kiện qua hàng đợi. Task quản lý chuyển sự kiện
cho `system_state_handle_event`. Trong `DRIVING_MONITORING`, khi đã sẵn
sàng nhận cảnh báo, OFF chấp nhận IMPACT hoặc FALL, ON chỉ chấp nhận FALL.
Task quản lý kiểm tra chuyển trạng thái để bật cảnh báo và lập báo cáo.
Khi ON, IMPACT đơn lẻ không tạo `new_accident`. SOS thủ công vẫn độc lập.

| Đại lượng | OFF (mặc định) | ON |
|---|---|---|
| Gia tốc tổng | > 3,0 g | > 3,0 g |
| Góc nghiêng | > 60° | > 60° |
| Thời gian nghiêng | ≥ 2000 ms | ≥ 2000 ms |
| Mốc mẫu đầu của task | 0 ms | uptime_ms() |
| IMPACT sau lần phát thành công | Chốt tới rearm | Cho phép đợt mới sau mẫu ≤ 3 g |
| FALL sau lần phát thành công | Chốt tới rearm | Như OFF |

Giữ công thức `atan2(sqrt(ax² + ay²), abs(az)) × 180/π`. Mẫu góc ≤ ngưỡng
xóa thời điểm bắt đầu. IMPACT khi góc vẫn trên ngưỡng không làm gián đoạn
bộ đếm. Không thêm bộ lọc hay quy tắc giới hạn khoảng trống giữa mẫu.
Nếu đọc lỗi, task bỏ qua mẫu. Thời gian trôi qua giữa hai lần đọc thành
công không chứng minh tư thế trong đoạn thiếu dữ liệu.

## Tái hiện trên Windows

Từ PowerShell tại `D:\KLTN_ESP32\smart_helmet_iot\helmet_node`, chạy
hai bộ test trước khi nạp môi trường ESP-IDF.

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File hardware_tests/host/run_tilt.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File hardware_tests/host/run.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File hardware_tests/host/run.ps1 -TiltConfirmOnly
```

Trong PowerShell ESP-IDF v5.5.4 tại cùng thư mục, chọn ON để thử hoặc OFF
để dùng chính sách cũ. Mỗi chế độ có cache riêng. Khi thư mục mới chưa
có sdkconfig, lệnh sau sao chép cấu hình của dự án.

```powershell
$mode = 'ON'
$dir = "build_tilt_$mode"
New-Item -ItemType Directory -Force $dir | Out-Null
if (!(Test-Path "$dir/sdkconfig")) { Copy-Item sdkconfig "$dir/sdkconfig" }
idf.py -B $dir -D "SDKCONFIG=$PWD\$dir\sdkconfig" -D HELMET_INTEGRATED_APP=ON -D "HELMET_EXPERIMENTAL_TILT_CONFIRM_ONLY=$mode" build
```

Để quay lại, đặt `$mode = 'OFF'` rồi chạy lại từ dòng gán `$dir`.
Giữ `HELMET_INTEGRATED_APP=ON` cho cả hai bản. Build mặc định mới của
checkout chọn test phần cứng Phase 5 nếu thiếu tùy chọn tích hợp.
Chỉ build sẽ không đổi firmware trên bo.

## Kết quả build và hồi quy

ESP-IDF v5.5.4, ESP32-S3, hai bản tích hợp đều hoàn tất. Lần đầu có
cảnh báo Git về quyền sở hữu thư mục ESP-IDF và PowerShell ngoài trả 1.
Chạy lại trực tiếp `python "$env:IDF_PATH/tools/idf.py" -B $dir build`
trong môi trường IDF cho mã 0 cả hai. Đã đối chiếu compile_commands.json
với cờ ON/OFF và HARDWARE_TEST_MODE=0 của main. Hai bản sao sdkconfig
giống hệt tệp gốc. Mỗi ảnh 1.266.352 byte, còn trống 18% phân vùng.

| Thư mục | SHA-256 của smart_helmet_iot.bin |
|---|---|
| build_tilt_ON | `9BD5DCC807B70757A924DC2C23ED22452329EA88F63B3BC009E5951BF7BFFD0E` |
| build_tilt_OFF | `8C66EB2981997CC2AAF44B5C56622C63E644732294E5ABE8D702C71C0A083CDB` |

Hồi quy run.ps1 đạt ở cả hai chế độ. OFF có 112 kiểm tra an toàn và
96 kiểm tra mô hình nguồn/JSON/an toàn. ON có 113 và 99 do kiểm tra
thêm trạng thái sau IMPACT. Cả hai đạt nhóm RFID, hai nhóm cloud giả lập
(107 và 255 kiểm tra) và 39 kiểm tra task nguồn. Chưa flash hay đo trên bo.

## Đối chiếu log

Đọc trực tiếp các dòng trong `logs/`. Chỉ thống kê giá trị in ra.
Không phát lại mẫu thưa như chuỗi IMU liên tục. Phase 2 in mỗi 50 mẫu.
Phase 5 tăng biến thời gian danh định 20 ms mỗi vòng, in mẫu mỗi 500 ms,
in cờ riêng và reset detector sau FALL. Số dòng FALL có thể vượt số lượt.

| Tệp | Quan sát |
|---|---|
| M06_phiatruoc, M06_trai | Đỉnh 4,11 và 4,76 g. Có IMPACT, không có FALL |
| M06_phai, M06_sau, M06_thangdung | Không cờ. Góc đỉnh in ra 29,6°, 10,2° và 12,5° |
| M07_1–4 | Đỉnh lần lượt 4,36 / 5,28 / 3,76 / 3,47 g. Cả bốn có IMPACT lẫn FALL |
| M07_lan1–3 | Từ XYZ đã làm tròn, góc đỉnh 17,39° / 29,81° / 46,77°. Cả 57° và 60° đều hụt trên các dòng này |
| M05_nghiengnhanh | Các dòng mẫu cách đúng 500 ms có khoảng từ dòng đầu tới dòng cuối dài nhất 1,0 s trên 60°, 1,5 s trên 57°, 2,0 s trên 55° |
| M04_65_do, M04_75_do | Góc tối đa 56,30° và tối thiểu 57,80°. Cần kiểm tra gá và hiệu chuẩn |

Năm tệp M06 theo hướng được tính riêng với M06.txt. Thao tác trên gá
không xác nhận ổ gà thật hay va chạm với vật. M07 giữ nghiêng lâu vẫn
thỏa điều kiện FALL nên thay chính sách IMPACT không loại được tình huống đó.

## Kiểm thử tổng hợp trên host

GCC biên dịch detector, hàm phát sự kiện và máy trạng thái C thật.
Test thay hàng đợi bằng chuyển sự kiện đồng bộ, dùng vector
`(g sin θ, 0, g cos θ)` và kiểm tra lại cả độ lớn lẫn góc.
Không chạy scheduler, BLE, còi hay Firebase thật. Số lần cảnh báo ở đây
đếm chuyển từ chưa có sang có tai nạn trong máy trạng thái.

- Mặc định, OFF, ON và ON với 57° đều đạt các kiểm tra bắt buộc trong run_tilt.ps1.
- 3,0 g không tạo IMPACT. ON ghi một sự kiện mỗi đợt xung, không báo tai nạn.
  OFF báo ngay từ xung 4,76 g đầu tiên trong giám sát.
- 85° trong 1 s và hai đoạn 1,5 s ngắt bởi mẫu dưới ngưỡng đều không báo.
  85° ở 1 g chưa báo tại 1999 ms, báo tại 2000 ms và chỉ phát một FALL
  khi giữ tiếp. Xung trong lúc nghiêng vẫn cho phép FALL đúng hạn.
- Giữ 58° trong 3 s cho 0 FALL ở 60° và 1 FALL ở 57°. Đã thử hai phía
  cách ngưỡng 0,01°. Góc danh định 60° tính ra 60,00000000°, còn 57°
  tính ra 56,99999619° trên host. Cả hai mẫu danh định đều không vượt ngưỡng.
- Cancel khi đang báo, tiếp tục nghiêng, dựng về bình thường, IMU_REARMED,
  ngã lần hai, SOS thủ công và kiểm tra trạng thái ngoài giám sát đều đạt.

### Nguy cơ còn tồn tại

Phép thử bổ sung `probe_startup_latch` tái hiện một lần bỏ sót trên cả
hai chính sách. Nghiêng 85° trong 2,1 s khi kiểm tra cồn, dựng 0,2 s,
vào giám sát rồi nghiêng 85° trong 2,1 s ở 1 g. Detector xác nhận nhưng
có **0 cảnh báo khi giám sát**. Lần đầu hàng đợi nhận FALL nên cờ phát
đã chốt, dù máy trạng thái bỏ qua sự kiện. Dựng lại khi chưa Cancel không
xóa cờ này. Phép thử in kết quả riêng vì đây là rủi ro có sẵn. Giữ nguyên
cơ chế chốt theo phạm vi yêu cầu.

ON có thể bỏ sót va chạm mạnh vẫn thẳng, hồi phục nhanh hoặc lật úp
do dùng trị tuyệt đối của az. Nghiêng chủ động lâu vẫn có thể báo nhầm.
Chưa đánh giá ngã thật, ngã mềm, mũ rơi riêng, xóc và rung trên xe.
Khi nghiệm thu cần lưu XYZ, timestamp từng mẫu, các lần đọc lỗi, sự kiện
và trạng thái, kèm mô tả thao tác độc lập cho mỗi lượt.

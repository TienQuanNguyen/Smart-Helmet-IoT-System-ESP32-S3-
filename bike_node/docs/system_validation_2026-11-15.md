# Kiểm tra toàn hệ thống — 15/11/2026

## Kết luận và phạm vi

**Chưa COMPLETE toàn hệ thống.** Kiểm tra checkout thực tế tại
`D:\KLTN_ESP32\smart_helmet_iot`, commit nền
`ee037ccde56779993bb0f2e9298abd9e712e24f7`, có thay đổi chưa commit.
Không dùng kết quả host/build để kết luận HARDWARE PASS.

Theo ràng buộc người dùng trong phiên này: không flash khi chưa xác nhận đúng
board/COM, không suy đoán controller OLED hoặc áp dụng GPIO từ BikeNode.c tham khảo.
Không sửa firmware, GPIO, CMake, ngưỡng cảm biến hoặc kiến trúc trong lượt kiểm tra này.
Giữ thay đổi có sẵn ở `.vscode/settings.json` và `bike_node/main/bike_config.h`.
README Bike được sửa để phản ánh GPIO0/3 đang có trong checkout; đây không phải
xác nhận wiring. OLED I2C 0x3C, kích thước dự kiến 128×64; SSD1306 chưa xác nhận.

## Bằng chứng host test

Lệnh từ `bike_node/`:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File ../helmet_node/hardware_tests/host/run.ps1
```

Compiler: `C:\msys64\ucrt64\bin\gcc.exe`; C11, `-Wall -Wextra -Werror`.
Runner hoàn thành exit code 0, output:

```text
PASS: 101 safety checks (host mocks, not hardware)
PASS: RFID allowlist + all Helmet authorization combinations
PASS: 97 cloud checks (mock HTTP/NVS, no network)
PASS: 229 cloud checks (mock HTTP/NVS, no network)
PASS: 96 power/model/JSON/safety checks (synthetic host data only)
PASS: 39 power task/snapshot/retry checks (mock scheduler/backend)
```

Tổng 562 checks có bộ đếm, cộng bộ RFID không in số lượng.
Không mô phỏng đầy đủ timing FreeRTOS, radio, ADC, I2C/SPI hoặc flash vật lý.

## Build hai node

Build độc lập với ESP-IDF 5.5.4, thư mục `build_system_validation` ở từng node,
dùng `sdkconfig` cục bộ hiện có. Lệnh từ từng node:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "& 'C:\Espressif\tools\Microsoft.v5.5.4.PowerShell_profile.ps1'; idf.py -B build_system_validation build"
```

**BUILD VERIFIED cả hai node**, cả hai tiến trình exit code 0.
Không tìm thấy compiler warning/error trong log hai lượt build cuối thành công.

| Node | Binary | App partition | Còn trống |
|---|---|---|---|
| Helmet / ESP32-S3 | `0x1348b0` bytes | `0x177000` | 18% |
| Bike / ESP32-C3 | `0x8d260` bytes | `0x100000` | 45% |

SHA256 của app binary tại `build_system_validation/` ở từng node:

```text
smart_helmet_iot.bin
C52595107F7EFE963B8FD3475E9EC5A03192525149FCBFF587614D58E84E1475
bike_node.bin
00A9D5D35B8CBF74DDE73C03C8CC81A869A05686EB7C668E836C1403F9A7F2B9
```

Log: `bike_node/build_system_validation.log` và
`helmet_node/build_system_validation.log`. Không phát hành binary/config chứa
cấu hình xác thực cục bộ. Không thực hiện request tới Firebase trong lượt này.

Lượt Bike đầu trong sandbox gặp PowerShell execution policy, sau đó lỗi ownership
Git của ESP-IDF. Đã chuyển sang môi trường người dùng cho build; không sửa Git
global config hoặc bộ cài ESP-IDF. Đây là lỗi môi trường của lượt đầu, không phải
bằng chứng lỗi firmware.

## Trạng thái các phase

| Phase / chức năng | Bằng chứng hiện tại | Điều kiện chưa hoàn thành |
|---|---|---|
| 1: Board Helmet | Có test bring-up | Boot/log board S3 hiện tại |
| 2: MPU6050 | Driver và test hiện diện | ACK, register readback, interrupt và dữ liệu thật |
| 3: GPS | Parser/checksum có host test | UART, fix ngoài trời, stale khi mất tín hiệu |
| 4: MQ-3 | ADC calibration và startup sampling có source | Điện áp ADC đo thực, warm-up, mẫu sạch/cồn và hiệu chuẩn nếu công bố nồng độ |
| 5: Accident | Detector và test phase có source | Jig/mẫu thật, false positives; chưa có cơ chế re-arm nhiều sự cố hoàn chỉnh |
| 6: FSM | Safety host tests PASS | Chuỗi event trên board; chưa có hủy khẩn cấp/timer theo đề xuất mở rộng |
| 7–8: Tích hợp | Wi-Fi/BLE/cloud và luồng cảm biến/IO có source | Runtime đồng thời, SOS, LED/còi, lỗi cảm biến |
| 9 / Firebase | HTTP/NVS/Firebase mock PASS | Board → Wi-Fi → TLS → Firebase; offline/reset phục hồi NVS |
| 10: Bike/BLE/RFID/relay | State/allowlist host PASS; RC522 driver đã có | BLE thật, đọc thẻ, quét lại, thời gian revoke và mức điện relay |
| OLED Bike | Chưa có driver ứng dụng | Xác nhận controller/wiring trước khi triển khai |
| 11: Nghiệm thu | Host tests PASS | Tất cả bài vật lý và soak ≥30 phút chưa chạy trong phiên này |
| 12: Power | Model/JSON/task mocks PASS | Backend đo thật, sơ đồ pin/sense, profile pin đã xác minh; chưa có power saving thực |

## Các khoảng trống source cần xử lý tiếp

1. `bike_node/main/bike_app.c` chỉ log pin OLED; chưa khởi tạo/render màn hình.
2. `bike_node/hardware_tests/bike_hardware_test_runner.c` vẫn là skeleton:
   đặt relay inactive, log cấu hình và trả ESP_OK. ESP_OK ở đây không chứng minh
   RC522/OLED/BLE đã được test.
3. `helmet_node/main/main.c` dùng Power Manager mặc định `POWER_DISABLED`, chỉ
   chuyển sang `POWER_MOCK` nếu bật cấu hình. Chưa gắn `POWER_EXTERNAL` với adapter
   đo thực; không thể công bố SOC/runtime thật.
4. BLE dùng service UUID và packet validation; chưa có authenticated pairing /
   bonding. UID RC522 allowlist cũng không phải xác thực mật mã.
5. Task IMU còn cờ `impact_event_sent`/`fall_event_sent` chốt sau lần publish
   thành công, chưa re-arm; FSM chưa có luồng hủy/recovery khẩn cấp theo đề xuất.
   Không tự chọn cooldown, hysteresis hoặc chính sách phục hồi từ dữ liệu giả.
6. Các mục trong `helmet_node/docs/proposed_changes.md` là đề xuất riêng,
   không đồng nghĩa toàn bộ đã được triển khai bởi việc hoàn tất build phase.
   Không đánh dấu các tính năng còn thiếu thành COMPLETE.

## Cấu hình và dependency đã đối chiếu

- Target Bike `esp32c3`, Helmet `esp32s3` trong CMake và sdkconfig.
- NimBLE bật cả hai node. Helmet bật Wi-Fi, cloud, Firebase và BLE.
- Bike không ở UID scan-only; cả hai ô allowlist có dữ liệu. Không thay UID.
- SSID/password và cloud URL/token có cấu hình cục bộ; không in giá trị.
  Có cấu hình không chứng minh kết nối hoặc quyền Firebase đang hoạt động.
- Power mock/test tắt, hardware test mode của cả hai node bằng 0,
  sensor mock Helmet bằng 0.
- RC522 manifest và lock cùng pin commit
  `a44b3e774b838ac33841213eead4f66491ee84f5`; dependency IDF 5.5.4.
- Relay active-low: GPIO1, inactive HIGH. Checklist cũ nói LOW khi khóa là
  lỗi thời đối với checkout này; phải đối chiếu module và đo HIGH khi boot/khóa.

## Serial và điều kiện nghiệm thu

`python -m serial.tools.list_ports -v` thấy 12 cổng:
COM1/COM2 là ELTIMA Virtual Serial Port; COM3–COM10 và COM13/COM14 là Bluetooth.
Không thấy USB UART / USB Serial JTAG ESP32. Không mở hoặc flash các cổng này.

Để tiếp tục nghiệm thu:

1. Cắm từng board bằng cáp data, chạy lại lệnh liệt kê và đối chiếu cổng mới,
   xác nhận S3/C3. Không suy đoán từ số COM của phiên trước.
2. Xác nhận nhãn/controller OLED và wiring thực (checkout hiện là SDA0/SCL3),
   nguồn, địa chỉ 0x3C. Khi rõ controller mới triển khai driver phù hợp.
3. Cung cấp sơ đồ shield pin, điểm sense/fuel gauge và thông số đo để làm backend
   power; không suy SOC từ rail ổn áp hoặc bốn LED.
4. Trên bench tải mô phỏng: RC522 3.3 V/common GND; đo relay GPIO1 HIGH khi khóa,
   LOW chỉ khi thẻ được phép và Helmet fresh/ready/alcohol PASS. Mất BLE phải
   thu hồi quyền; nối lại đơn thuần không tự mở lại.
5. Chạy các bài trong `helmet_node/docs/build_and_test_step_by_step.md` và
   `bike_node/docs/rfid_ble_integration.md`, có log hai board và số đo thực.
   Ưu tiên cấu hình/source hiện tại nếu tài liệu lịch sử mâu thuẫn.
6. Cloud: ghi SOS lên server, thử mất mạng, reset offline, phục hồi NVS,
   đối chiếu event ID và ACK; sau đó soak ≥30 phút. Không công bố PASS khi thiếu log.

Mỗi bài ghi ngày giờ, firmware SHA256, board/COM, wiring, thao tác, log và số đo,
kết quả PASS/FAIL/BLOCKED. Không cần thử trên mạch đề xe thật để nghiệm thu bench.

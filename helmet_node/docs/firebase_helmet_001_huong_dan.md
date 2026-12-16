# Firebase cho Helmet_001 và relay Bike ESP32-C3

File [firebase_helmet_001_update.json](firebase_helmet_001_update.json) là bản cập nhật nhiều đường dẫn cho **Firebase Realtime Database**. Áp dụng một lần khi chuyển phiên bản. File dọn dữ liệu cũ của Helmet_001 và đặt bảng mô tả trường ở `Schemas/helmet_bike_v2`. Firebase tạo các trường dữ liệu thực khi thiết bị gửi giá trị đầu tiên. Bảng mô tả phục vụ người phát triển; RTDB Security Rules mới là nơi thực thi quyền ghi và kiểm tra dữ liệu đầu vào.

## Các trường được chốt

Trong bảng, **telemetry** là `Devices/Helmet_001/telemetry`. **event** là một bản ghi `Events/Helmet_001/<event_id>`. Mọi thời gian Unix bên dưới dùng mili giây UTC. Chuyển sang giờ Việt Nam ở giao diện.

| Đường dẫn tương đối | Kiểu và giá trị | Nguồn ghi và ý nghĩa |
|---|---|---|
| telemetry/boot_id | Chuỗi UUID v4 | Helmet tạo một lần mỗi lần khởi động. Gửi cùng telemetry để phân biệt các phiên có uptime lặp lại. |
| event/boot_id | Cùng kiểu với telemetry/boot_id | Helmet chụp mã phiên **lúc phát sinh sự kiện**. SOS gửi bù sau khi reset vẫn mang mã phiên ban đầu. |
| telemetry/alcohol_sample_uptime_ms | Số nguyên ≥ 0, mili giây từ lúc Helmet khởi động | Thời điểm hoàn thành phép đo MQ-3 hợp lệ. Ghi cùng raw, điện áp, kết quả và boot_id. Trong cùng phiên, tuổi mẫu bằng uptime_ms trừ trường này. Sau boot mới hoặc phép đo lỗi, xóa giá trị cũ và đặt alcohol_valid=false cho tới khi có mẫu hợp lệ. Với bộ đếm uptime 32 bit hiện tại, cần xử lý vòng đếm nếu chạy liên tục khoảng 49,7 ngày. |
| event/occurred_at_ms | Số nguyên Unix ms | Helmet chụp ngay khi phát hiện SOS/ngã và đồng hồ đã đồng bộ đáng tin cậy. Nếu chưa biết giờ, để trường vắng và giữ uptime_ms cùng boot_id nếu biết. timestamp hiện có là giờ server nhận lần ghi, có thể muộn do mất mạng hoặc thử lại. |
| event/last_known_location | Đối tượng gồm lat, lng và captured_at_ms | Khi sự kiện có gps_fix=false, ghi trọn bộ tọa độ hợp lệ gần nhất đã có trước sự kiện và thời điểm lấy fix. lat thuộc [−90, 90], lng thuộc [−180, 180]. Thiếu fix cũ có giờ đáng tin cậy thì bỏ cả đối tượng. Giữ gps_fix=false và ghi nhãn “Vị trí cuối lúc …” trên bản đồ. Nếu sự kiện có fix thật, dùng tọa độ sự kiện. |
| telemetry/is_locked | Boolean | Trạng thái chuẩn do Bike C3 xác nhận bằng phản hồi vật lý. true khi tiếp điểm phản hồi cho biết mạch cho phép khởi động đang bị ngắt; false khi mạch đó được đóng cho phép khởi động. Ý nghĩa phải được đối chiếu với cách dùng COM/NO/NC trên bo lắp thật. |
| telemetry/lock | Boolean | Tên tương thích cho ứng dụng đang đọc lock. Bike ghi cùng giá trị với is_locked trong cùng một lần cập nhật. |
| telemetry/relay_observed_at_ms | Số nguyên Unix ms | **Trường bổ sung đề xuất cho Bike.** Ghi thời điểm Bike lấy phản hồi tiếp điểm bằng đồng hồ đáng tin cậy. App dùng để biết trạng thái còn mới khi Helmet vẫn đều đặn cập nhật last_update. |

### Các trường ngừng dùng và các đường dẫn dễ nhầm

| Đường dẫn | Cách xử lý |
|---|---|
| telemetry/power | Xóa toàn bộ đối tượng, gồm schema, source, status, mock, level, age_ms, các cờ hợp lệ và mọi số đo con. Thay đổi này chỉ liên quan đến xuất dữ liệu Firebase. |
| telemetry/battery, telemetry/bluetooth, telemetry/helmet_connected | Xóa và ngừng đọc/ghi ba trường này ở các ứng dụng đang sử dụng. |
| telemetry/lock, telemetry/is_locked | File chuyển đổi xóa **hai giá trị cũ chưa có phản hồi vật lý**. Hai tên trường vẫn được sử dụng. Chỉ Bike tạo lại chúng sau khi có phép đo thật. Trong thời gian chờ, app hiển thị “Chưa xác định”. |
| Devices/Helmet_001/control/lock | Đường dẫn lệnh riêng. Việc cập nhật telemetry không tác động tới lệnh hoặc điều kiện cấp phép khởi động. Giá trị lệnh không được sao chép sang trạng thái đo. |

## Triển khai trên hai thiết bị

1. **Helmet ESP32-S3.** Bỏ xuất power khỏi bản tin Firebase. Tạo boot_id trước khi sinh telemetry/sự kiện, ghi mốc thời gian hoàn tất phép đo cồn. Chụp thời điểm và bản sao vị trí cuối khi phát hiện sự kiện. Lưu chúng cùng report_id vào hàng đợi NVS. Khi thử lại, dùng cùng khóa Firebase và cùng dữ liệu gốc. Khi nâng phiên bản định dạng hàng đợi, cần đọc được các bản ghi cũ hoặc gửi hết chúng trước khi nâng cấp. Để trống những trường lịch sử không thể khôi phục chính xác. Với checkout đang ở Phase 4 MQ-3, dùng chế độ ứng dụng tích hợp để kiểm tra cloud. [Gửi telemetry và hàng đợi](../components/cloud_client/cloud_client.c) · [Đo MQ-3](../main/main.c) · [Chế độ chạy](../main/system_config.h)
2. **Bike ESP32-C3.** Driver hiện điều khiển GPIO1 active-low và lưu ignition_allowed trong RAM. Log “Relay ignition_allowed=…” xác nhận lệnh đã được firmware thực hiện. Để nghiệm thu tiếp điểm thật, cần xác định phần cứng phản hồi và cách nó biểu diễn khóa/mở trên bo, rồi bổ sung đường gửi trạng thái từ C3 tới Firebase. Chưa xác định chân feedback trên bo thực tế. [Cấu hình Bike](../../bike_node/main/bike_config.h) · [Driver relay](../../bike_node/components/relay_driver/relay_driver.c)
3. **Cập nhật trạng thái Bike.** Khi nhận được phản hồi hợp lệ với giờ đáng tin cậy, Bike gửi một PATCH chứa cả lock, is_locked và relay_observed_at_ms. Gửi khi đổi trạng thái và xác nhận lại định kỳ để app kiểm tra độ mới. Nếu phát hiện lỗi feedback khi đang online, xóa cả ba trong một PATCH. Nếu Bike mất mạng, app hiển thị “Chưa xác định” khi quá hạn theo chu kỳ báo thực tế của Bike. Khi kết nối lại, lấy lại trạng thái hiện tại; tránh để mẫu cũ ghi đè mẫu mới. Helmet chỉ PATCH các trường của Helmet.
4. **Ứng dụng và quyền ghi.** Với code cũ, cập nhật nơi đang ghi các trường đã bỏ và nơi còn dùng telemetry/lock như một lệnh. Các client đọc relay phải xử lý trường vắng, quá hạn, hoặc hai cờ khác nhau thành “Chưa xác định”. Nếu cần cưỡng chế quyền ghi theo thiết bị, dùng danh tính được phân quyền riêng cho Helmet và Bike cùng RTDB Rules phù hợp. Database secret dùng chung trong cơ chế REST cũ không phân biệt hai thiết bị.

### Đối chiếu sơ đồ Bike với tín hiệu phản hồi

Netlist xuất trực tiếp từ `bike_node.kicad_sch` bằng KiCad 10 cho thấy GPIO1 của U3 nối tới P3.4 qua `RL_CTR`. Net `NO` nối P3.2, P2.1, C6.2 và D1.2. U3 không có chân nào trên net này. P3.1 nối +5 V; P2.2 nối GND. Người lắp xác nhận bo thực tế có phản hồi. Phần dây hoặc mạch bổ sung đó chưa thể truy ra từ sơ đồ này. Để cấu hình Bike cần xác nhận GPIO nhận tín hiệu và điện áp ngay tại GPIO ở hai trạng thái khóa/mở. Trong thời gian chờ, ứng dụng hiển thị “Chưa xác định” cho phản hồi relay.

### Bản build Helmet để thử Firebase

Firmware Helmet đã có các trường trong bảng. Mốc sự kiện được chụp khi tác vụ trạng thái nhận SOS hoặc va đập/ngã. Sau khi SNTP đã đồng bộ, firmware tiếp tục ghi giờ sự kiện khi Wi-Fi rớt. Với fix thật gần nhất trong cùng phiên, firmware dùng tuổi fix theo đồng hồ đơn điệu để tính thời điểm thu fix. Bản ghi v1 còn trong NVS giữ ID và dữ liệu cũ khi nâng cấp. Các trường mới chưa biết của v1 được để vắng.

Trong terminal ESP-IDF v5.5.4 ở thư mục `helmet_node`, dùng thư mục build riêng cho bản tích hợp. Lệnh build mặc định trong `build` vẫn theo chế độ Phase 4 của checkout. Chỉ nạp sau khi xác nhận cổng của Helmet ESP32-S3.

```powershell
idf.py -B build_system_validation -D HELMET_INTEGRATED_APP=ON build
idf.py -B build_system_validation -p COMx flash monitor
```

Đối chiếu `Cloud write delivered, status=204` (hoặc 200), `last_update` tăng và các trường mới trên Firebase. Để thử dữ liệu pin đã dọn, kiểm tra bản tin Helmet mới không tạo lại nhánh power sau khi áp dụng JSON. Phần Bike chờ sơ đồ mạch phản hồi thực tế và GPIO đầu vào do người lắp xác nhận.

## Áp dụng JSON cho database đang có dữ liệu

1. Trong Firebase Console mở dự án **smarthelmet-thesis** → **Realtime Database** → **Data**, chọn instance **smarthelmet-thesis-default-rtdb**. Export bản dự phòng mới trước khi chuyển. Đối chiếu nhánh Devices/Helmet_001/telemetry và kiểm tra Schemas/helmet_bike_v2 chưa được dùng cho dữ liệu khác.
2. Chọn thời điểm chuyển khi bản firmware/app cũ đã ngừng ghi các trường bị bỏ và **trước khi** Bike bắt đầu gửi feedback mới. Điều này tránh việc firmware cũ tạo lại power hoặc bản chuyển đổi xóa kết quả relay mới. Có thể dọn dữ liệu trước khi có phần cứng feedback nếu ứng dụng đã hỗ trợ trạng thái “Chưa xác định”.
3. Dùng **Firebase CLI** với tài khoản có quyền trên dự án. Nếu máy chưa có CLI, cài theo [hướng dẫn chính thức](https://firebase.google.com/docs/cli#install_the_firebase_cli). Chạy các lệnh sau trong PowerShell, kiểm tra project, instance và nội dung file trước khi xác nhận lời nhắc của CLI.

   ```powershell
   Set-Location 'D:\KLTN_ESP32\smart_helmet_iot\helmet_node'
   firebase login
   firebase database:instances:list --project smarthelmet-thesis
   Get-Content -Raw -Encoding UTF8 '.\docs\firebase_helmet_001_update.json'
   firebase database:update / ".\docs\firebase_helmet_001_update.json" --project smarthelmet-thesis --instance smarthelmet-thesis-default-rtdb
   ```

   Dùng đúng **database:update** tại gốc vì các khóa trong file là đường dẫn tương đối từ gốc. Giá trị null xóa trường đích. **Import JSON tại gốc** hoặc **database:set /** có thể thay thế cả cây dữ liệu. Chỉ áp dụng file một lần, trước bản tin relay đầu tiên có phản hồi thật. [Cập nhật nhiều đường dẫn](https://firebase.google.com/docs/database/rest/save-data#updating_data_with_patch) · [Lệnh Firebase CLI](https://firebase.google.com/docs/cli#rtdb-commands)

4. Mở lại **Data**. Kiểm tra bốn trường bỏ đã biến mất; hai giá trị khóa cũ cũng vắng cho tới khi có feedback. Kiểm tra bảng mô tả dưới Schemas/helmet_bike_v2. Đối chiếu control, info, viewers, Events, TripHistory, Users và các trường telemetry khác với bản dự phòng, có tính đến dữ liệu mới của các client đang chạy. Không cần tạo trước UUID, tọa độ, thời gian hoặc Boolean mặc định trong Data.

## Nghiệm thu sau khi thiết bị hỗ trợ các trường mới

| Phép thử | Dấu hiệu đạt trên Firebase và app |
|---|---|
| Khởi động Helmet hai lần | Hai boot_id khác nhau. Đầu phiên mới không hiển thị mẫu cồn phiên trước. Sau khi đo thành công, alcohol_sample_uptime_ms ≤ uptime_ms của cùng mẫu telemetry. |
| SOS lúc offline, gửi sau khi có mạng | Khi đồng hồ đã đồng bộ trước lúc offline, occurred_at_ms phản ánh lúc bấm, timestamp phản ánh lúc nhận. Khởi động lại trước khi gửi vẫn giữ boot_id gốc và cùng khóa sự kiện. Khi chưa từng đồng bộ giờ, app hiển thị thời gian xảy ra chưa xác định. |
| GPS đã có fix rồi mất fix | SOS ghi gps_fix=false cùng vị trí cuối có captured_at_ms trước hoặc bằng occurred_at_ms nếu biết cả hai. Nếu từ đầu chưa có fix, last_known_location vắng. |
| Relay khóa, mở và mất feedback trên bàn thử | So sánh tiếp điểm đo độc lập với hai cờ và giờ quan sát của C3. Hai cờ đổi cùng nhau sau khi tiếp điểm đổi. Mất feedback hoặc Bike quá hạn phải đưa app về “Chưa xác định”, kể cả khi last_update của Helmet vẫn tăng. |

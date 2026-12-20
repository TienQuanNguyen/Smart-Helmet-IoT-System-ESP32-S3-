# MPU6050 — Các phép đo để chọn ngưỡng phát hiện ngã

**Ghi gia tốc ba trục `ax_g, ay_g, az_g` kèm thời điểm `t_ms` ở từng mẫu.** Mỗi lượt ghi thêm tình huống đã thực hiện và góc tham chiếu nếu có. Từ dữ liệu đó tính đỉnh gia tốc tổng, góc nghiêng và thời gian nghiêng liên tục để chọn ngưỡng đưa vào firmware.

| Mã | Việc cần làm | Dữ liệu lấy để sửa code |
|---|---|---|
| M01 | Chạy Phase 2 một lần để đọc định danh và thanh ghi cấu hình. | Xác nhận thang đo, bộ lọc và cấu hình lấy mẫu. |
| M02 | Kiểm tra CSV từng mẫu bằng một đoạn đứng yên rồi nghiêng module. | `sample_id,t_ms,valid,ax_g,ay_g,az_g`. Kiểm tra khoảng cách mẫu và mẫu lỗi. |
| M03 | Đặt module đứng yên ở góc 0° theo tư thế chuẩn của gá. | Trung bình ba trục và gia tốc tổng tại tư thế chuẩn. |
| M04 | Giữ module ở các mốc 45°, 60°, 75°, 90° và 180° trên gá. | Sai lệch giữa góc tham chiếu và góc tính từ gia tốc, gồm phản ứng khi lật úp. |
| M11 | Làm ngay sau M04. Xoay riêng quanh X, Y, Z theo mốc trên gá, giữ yên ở mỗi mốc. | Ghi trục xoay, góc tham chiếu, gia tốc XYZ và góc giữa từng trục với phương thẳng đứng. Với xoay quanh Z khi gá đứng, ghi góc từ gá để đối chiếu. |
| M05 | Mô phỏng chuyển động thường: nghiêng rồi dựng lại, quay hoặc đổi hướng bằng tay. | Đỉnh gia tốc, đỉnh góc và thời gian vượt ngưỡng trong ca không ngã. |
| M06 | Tạo cú giật ngắn trên gá rồi giữ gá đứng, mô phỏng xóc hoặc ổ gà. | Đỉnh gia tốc và thời gian nghiêng trong ca có xóc nhưng không ngã. |
| M07 | Cho gá nghiêng nhanh rồi nằm yên ở tư thế kết thúc, không tạo cú va rõ. | Góc ổn định sau ngã, thời điểm bắt đầu nghiêng và thời gian giữ. |
| M08 | Cho gá lật có kiểm soát lên đệm và để yên sau cú chạm. | Đỉnh gia tốc đo được, góc sau khi dừng và thứ tự va chạm → nghiêng. |
| M09 | Phát lại CSV M05–M08 qua detector để so các bộ ngưỡng. | Ngưỡng va chạm, góc, thời gian xác nhận và số lượt báo nhầm/bỏ sót. |
| M10 | Đo thêm lượt mới và kiểm tra lại bộ ngưỡng đã chọn. | Kết quả kiểm tra độc lập trước khi đưa giá trị vào mã nguồn. |

M01 chạy được bằng Phase 2 hiện có. **M02–M08 cần logger xuất từng mẫu.** M11 có thể dùng log Phase 2 ở các đoạn giữ yên. Xem [cấu hình thanh ghi và cách xử lý CSV](MPU6050_Quy_trinh_nghiem_thu_chi_tiet.md).

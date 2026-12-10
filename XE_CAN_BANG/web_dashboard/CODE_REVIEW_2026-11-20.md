# Rà soát dashboard web ngày 20/11/2026

Phạm vi: đọc frontend/backend, đối chiếu `MONITORING_SIGNALS.md` và firmware `bringup`. Đây là đánh giá mã và một số thử nghiệm cục bộ; chưa thử với STM32/serial thực. Không sửa mã dashboard trong lần rà soát.

## Kết luận

Ứng dụng có cấu trúc frontend, backend, Demo, Nhập tay, Thiết bị thực, nhiều đồ thị và ghi/phát lại CSV. Mã JavaScript qua `node --check` và Python qua `py_compile`. Cần sửa các lỗi dưới đây trước khi dùng màn hình Thiết bị thực làm căn cứ đánh giá xe.

## Phát hiện theo mức ưu tiên

1. **Cao — gói giả có thể được nhận là dữ liệu thật.** Trong `frontend/js/app.js:235-243`, chế độ `real` chỉ chặn gói khi *có* `_meta` và `_meta.source !== "mcu"`; gói thiếu `_meta` đi qua và đặt `hasRealData = true`. `backend/server.py:130-135,177-181` cho tiêm gói qua HTTP/WebSocket; `backend/serial_worker.py:199-255` chấp nhận cả `{}` rồi gắn `_meta.source = "mcu"`. Thử trực tiếp `handlePacket({source:"manual",theta:0.2})` ở `real` cho `hasRealData=true`, `packets_received=1`; `_process_line('{}')` tăng số gói nhận. Sửa bằng cách chỉ cho `real` nhận sự kiện telemetry do server tạo từ serial, dùng loại sự kiện rõ ràng, xác thực schema/nguồn và tách kênh inject thử khỏi kênh thật.
2. **Cao — dữ liệu cũ còn hiện khi serial mất kết nối/chuyển chế độ.** `app.js:165-211` không reset `hasRealData`, thẻ và lịch sử đồ thị khi vào chế độ thật hoặc rời khỏi đó. `app.js:445-450,474-476,497-515` đổi trạng thái kết nối nhưng không vô hiệu mẫu cũ. Màn hình có thể vẫn báo đang nhận STM32 dù không còn mẫu mới. Sửa bằng cách reset trạng thái theo phiên serial, clear/tách lịch sử theo nguồn và đặt timeout trên tuổi mẫu cuối.
3. **Cao — CSV phát lại thiếu nhiều trường của chính CSV xuất ra.** `csv_manager.js:49-85,95-132` xuất `accel_x_g`, `gyro_x_dps`, `ex_m`, `etheta_rad`, `vbus_meas_v`… nhưng `csv_manager.js:179-192` chỉ ánh xạ một phần tên có hậu tố đơn vị về tên telemetry. Thử nạp hàng CSV chứa `accel_x_g=0.3`, `gyro_x_dps=2.5`, `vbus_meas_v=11.2` cho `accel_x`, `gyro_x`, `vbus_meas` bằng `undefined` khi phát lại. Sửa bằng schema hai chiều duy nhất và kiểm thử export→import từng kênh, bao gồm CSV quoting và giá trị 64 bit dạng chuỗi.
4. **Trung bình — đồ thị trộn đơn vị trên một trục và cửa sổ không theo thời gian thực.** `charts.js:238-261` vẽ `ex` (m) và `etheta` (rad/°) chung trục y; `charts.js:376-390` vẽ ms và số lỗi chung trục. `charts.js:444-478` cắt lịch sử bằng `windowSeconds*25`, nên ở 50 gói/s cửa sổ 30 giây chỉ hiện khoảng 15 giây. Trục x dùng chuỗi `t_ms/1000` làm nhãn category. Sửa bằng đồ thị/trục riêng và cắt theo chênh lệch `t_ms`, xử lý reset/tràn thời gian MCU.
5. **Trung bình — bộ Demo không tạo trạng thái cân bằng hữu ích.** Trong `demo_generator.js:90-122`, dấu lệnh và mô hình góc tạo phản hồi tăng thay vì ổn định; `:138-143` đánh dấu FALLEN nhưng vẫn tiếp tục tích phân và tạo duty ở `:103-109,184-191`. Thử 50 bước (2 giây) với mặc định: FALLEN khoảng 440 ms, `theta` khoảng 25 rad và `x` khoảng −7,8 m. Sửa mô hình/demo để có kịch bản ổn định hoặc giới hạn/quy định rõ chỉ là dữ liệu đồ thị giả lập; khi FALLEN đặt duty 0 và đóng băng/đặt lại kịch bản.
6. **Trung bình — form cấu hình và dữ liệu thiếu chưa được kiểm tra đúng.** `config.js:53-73` nhận mọi giá trị; `app.js:630-659` parse số trống thành 0, không kiểm miền/bước/dấu. `app.js:365-374` ghi `Firmware đang giữ 0%` ngay cả khi gói thật thiếu duty; `:386-389` biến `fault_code` thiếu thành `Không có lỗi` và lỗi SPI thiếu thành 0. Sửa validation và hiển thị `—`/`chưa nhận` cho mọi trường thiếu.
7. **Trung bình — đường serial chưa giới hạn kích thước gói.** `serial_worker.py:142-165` tích lũy `bytearray` cho tới khi gặp newline, nên luồng lỗi không có newline có thể tăng RAM mãi. `:218-228` chỉ đếm mất gói bằng hiệu `seq` dương; cần thống nhất xử lý wrap/reset. Giới hạn chiều dài dòng, kiểm số/kiểu/đơn vị và báo rõ gói bị loại.
8. **Thấp — một số tính năng mô tả chưa được thực hiện đầy đủ.** `charts.js` không có xử lý zoom dù yêu cầu có zoom; `charts.js:20-49,414-442` không giữ `enc_l_count`/`enc_r_count` để vẽ số đếm, chỉ vẽ delta. `run.ps1`, `run.bat` dùng cổng cố định 8000/8765; khi cổng 8765 đã được dùng, lần chạy thử dừng bằng `WinError 10048` thay vì gợi ý đổi cổng.

## Kiểm tra đã chạy

- `node --check` cho 5 tệp JS tự viết: đạt. `python -m py_compile` cho 2 tệp backend: đạt.
- Thử các hàm xử lý chế độ thật, CSV và serial bằng mẫu cục bộ: tái hiện phát hiện 1 và 3.
- Chạy 50 bước Demo: tái hiện phát hiện 5.
- Khởi động server trên cổng mặc định: cổng 8765 đang bị chiếm trong môi trường này, gặp `WinError 10048`. Khởi động với cổng thay thế đã lên luồng HTTP/WebSocket, nhưng kết nối client từ tiến trình khác bị timeout trong môi trường chạy này, nên chưa xác nhận luồng browser→server→serial đầu cuối.
- Không có firmware gửi telemetry hoặc phần cứng STM32 được thử trong lần này.

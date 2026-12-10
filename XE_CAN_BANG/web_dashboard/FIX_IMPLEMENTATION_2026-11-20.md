# Hoàn tất sửa dashboard sau rà soát (20/11/2026)

Các thay đổi theo `ANTIGRAVITY_FIX_PROMPT.md` và báo cáo `ANTIGRAVITY_STATUS_2026-11-20.md`:

- `backend/serial_worker.py`: bắt buộc `version=1`, `seq` nguyên không âm (không nhận boolean), `t_ms` số hữu hạn; xác thực kiểu các trường telemetry và cờ boolean; áp đặt `source=mcu` chỉ sau khi đọc và xác thực serial; xóa timestamp/seq cũ khi đổi hoặc ngắt cổng.
- `frontend/js/csv_manager.js`: đọc bản ghi CSV có xuống dòng bên trong trường trích dẫn; giữ `source=playback` thay vì ghi đè bằng nguồn gốc xuất CSV; bổ sung version, mẫu IMU, chu kỳ và thời gian thực thi vào schema.
- `frontend/js/charts.js`: vẽ trên trục x tuyến tính theo `t_ms` (giây); chuyển count encoder sang delta tương đối bằng BigInt trước khi đổi sang Number; buffer giữ tối đa 900 s, zoom chỉ thay giới hạn hiển thị và không xóa mẫu. Reset/tràn timestamp bắt đầu đoạn lịch sử mới.
- `frontend/js/app.js`: đổi cổng hoặc ngắt kết nối đặt lại trạng thái dữ liệu thật và chờ gói telemetry mới.
- `frontend/js/config.js`: bỏ qua cấu hình localStorage không hợp lệ khi tải.

Đã chạy `node --check` cho toàn bộ JS tự viết và `python -m py_compile` backend. Thử trực tiếp 5 gói serial (4 lỗi bị loại, 1 hợp lệ và nguồn `mcu`), CSV export/import chứa dấu phẩy, dấu nháy, xuống dòng và count `9007199254740993`, zoom 1.500 mẫu giữ nguyên số mẫu, trục x `linear`, count tương đối 0..1499. Các thử nghiệm Demo 20 s và cửa sổ thời gian 25/50 Hz đã chạy ở lần rà soát trước.

Giới hạn: chưa kiểm thử end-to-end trên trình duyệt, WebSocket/serial thực tế, ngắt cáp và phần cứng STM32; chưa đối chiếu tín hiệu với bộ Fuzzy trên xe. Count encoder trên đồ thị giờ là **độ lệch tương đối so với mẫu đầu tiên của từng nguồn**, đơn vị xung; CSV vẫn lưu số đếm tuyệt đối dạng chuỗi.

# Tình trạng sửa dashboard theo prompt gần nhất (20/11/2026)

Đối chiếu với `ANTIGRAVITY_FIX_PROMPT.md`, đọc mã hiện tại và thử riêng các luồng quan trọng. Đây là kết quả rà soát tại thời điểm kiểm tra, chưa phải nghiệm thu với STM32 thật.

## Đã làm được

- Overview đã bỏ bốn thẻ `v_cmd`, `fault_code`, Vbus và dòng động cơ; vẫn giữ dữ liệu tương ứng trong log/biểu đồ khi có.
- Sidebar trái, menu mobile, đồ thị 2 cột desktop/1 cột màn hẹp, chiều cao 350 px, chọn/ẩn đồ thị và lưu lựa chọn; mã HTML/JS/CSS tự viết không thấy emoji hay icon trang trí.
- Có nút Zoom In/Out/Reset, đồ thị encoder count, tách trục y sai số và chẩn đoán, lịch sử bốn chế độ riêng; cửa sổ 30 s giữ đúng 30.000 ms với luồng 25 hoặc 50 Hz trong phép thử.
- Demo mặc định chạy 20 s không FALLEN hoặc NaN trong một phép thử 500 mẫu; FALLEN trả duty hai motor về 0 trong mã. Validation từ chối ô cấu hình trống, alpha ngoài miền và bán kính bằng 0.
- Chặn inject qua HTTP/WebSocket bằng metadata `inject`; real chỉ nhận sự kiện `mcu_telemetry` có `_meta.source=mcu` và `certified=true`. Có cảnh báo mẫu quá hạn 2,5 s và WebSocket mất kết nối.
- Backend giới hạn buffer/dòng serial, hỗ trợ đổi cổng HTTP/WebSocket, bind 127.0.0.1; `node --check` các JS và `python -m py_compile` hai tệp backend đều qua.

## Chưa đạt, ưu tiên sửa

1. **Schema serial chưa đủ chặt:** `serial_worker.py::_process_line` chưa yêu cầu `version`, chấp nhận `seq: true` (Python coi `bool` là `int`) và chấp nhận `theta: "abc"` rồi vẫn chứng nhận `mcu_telemetry`. Thử `{}` bị loại nhưng ba trường hợp trên được nhận. Gói serial mang `source: "demo"` được backend chứng nhận mà frontend `charts.addPacket` vẫn phân loại vào lịch sử Demo, `updateOverviewCards` vẫn gắn nhãn Giả lập: phải phân loại theo metadata đáng tin, không theo trường `source` của gói.
2. **CSV Replay gắn nhãn sai:** `csv_manager.js::loadCSV` đặt `source: "playback"` rồi vòng `CSV_SCHEMA` nạp đè cột `source` từ tệp. Xuất rồi nhập gói Demo thử nghiệm trả `source: "demo"`, mặc dù `_meta.source` là replay; biểu đồ và Overview dùng `source` nên phát lại đi vào Demo, nhãn Giả lập. Cột `source` trong CSV phải lưu nguồn gốc riêng, còn packet phát lại luôn có `source: "playback"`.
3. **CSV multiline lỗi:** `loadCSV` chia tệp bằng `text.split(/\r?\n/)` trước khi parse các trường trích dẫn. Tệp có `fault_code` gồm xuống dòng không nhập lại được (phép thử 1 dòng dữ liệu cho ra 0 packet). `escapeField` có trích dẫn nhưng parser tệp phải đọc được bản ghi nhiều dòng.
4. **Zoom làm mất lịch sử:** `zoomIn()` gọi `trimBufferByTime()` trên buffer nguồn, khiến Zoom Out/Reset không thể phục hồi các mẫu bị xóa; thử 1402 mẫu -> 1027 mẫu -> vẫn 1027. Cần giữ buffer nguồn đủ lâu và thay đổi giới hạn xem trên biểu đồ. Pause cũng không khôi phục mẫu đã cắt.
5. **Trục x chưa là thời gian số:** Chart.js nhận `labels: buf.timeBuffer` dạng chuỗi và x mặc định `category`; các khoảng thời gian không đều được giãn đều theo chỉ số mẫu, dù tooltip có `t_ms` và hàm cắt cửa sổ dựa vào thời gian thật. Chuyển sang trục `linear`/time với điểm `{x: t_ms, y: value}`; khi reset hoặc tràn phải tạo gap thích hợp.
6. **Encoder count trên đồ thị mất chính xác:** `charts.js` chuyển count bằng `parseFloat`. Giá trị `9007199254740993` thành `9007199254740992`; CSV giữ nguyên chuỗi nhưng đồ thị sai. Nên hiển thị delta tương đối theo một mốc int64 và ghi rõ quy ước.
7. **Tình trạng live qua phiên:** `hasRealData` được reset khi WebSocket đóng, nhưng đổi cổng serial/ngắt thủ công không luôn reset ngay; `updateSerialStatus(false)` chỉ đổi pill. Cần buộc phiên/cổng mới chờ gói serial hợp lệ mới hiển thị live.
8. **Validation load:** `ConfigManager.load()` gộp dữ liệu localStorage mà không xác thực trước khi dùng. Sửa hoặc xóa giá trị lưu không hợp lệ phải trở về mặc định có thông báo.

## Giới hạn kiểm tra

- Đã chạy server bằng `--http-port 18080 --ws-port 18765`, log báo hai listener mở. Lần gọi HTTP localhost từ một tiến trình công cụ khác bị timeout; chưa thể xác nhận tương tác UI trên trình duyệt hay WebSocket thực tế trong lần này.
- Chưa có luồng telemetry từ STM32/xe thật, chưa thử ngắt cáp serial, responsive bằng ảnh chụp hoặc đối chiếu mô hình Fuzzy. Các nhận xét UI dựa trên mã HTML/CSS/JS.

**Kết luận:** Phần lớn bố cục và kiểm soát nguồn dữ liệu đã được triển khai, nhưng chưa đạt toàn bộ tiêu chí nghiệm thu. Ưu tiên sửa các mục 1–6 trước khi dùng log/đồ thị để đánh giá hoạt động xe.

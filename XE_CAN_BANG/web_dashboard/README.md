# BẢNG ĐIỀU KHIỂN WEB SERIAL (DÙNG VỚI FIRMWARE HIỆN TẠI)

Thư mục `webserial/` là trang điều khiển nói chuyện **trực tiếp** với console USB CDC của firmware, không cần backend Python hay WebSocket.

- **Mở:** nhấp đúp `run_webserial.bat` (mở http://127.0.0.1:8383/webserial/index.html), hoặc mở thẳng `webserial/index.html` bằng **Chrome/Edge**.
- **Kết nối:** đóng Serial Monitor của VS Code (cổng COM chỉ mở được một nơi), bấm **Kết nối COM**, chọn cổng của BlackPill (COM11 trên máy thử).
- **Chức năng:** trạng thái tự cập nhật mỗi 1 s; nút `cal`, `arm`, `disarm`, `stop`, `trip`, bật/tắt log; `move`; form `tune`, `trim`, `jog`; 4 đồ thị từ dòng log `L` (góc/góc đặt, tốc độ góc, duty kèm vạch trần, vị trí); tải CSV; terminal có lịch sử lệnh.
- **An toàn:** nút DISARM luôn ở thanh trên; phím **Space** (khi không gõ trong ô nhập) hoặc **Esc** gửi `disarm` ngay, bỏ qua hàng đợi lệnh.

Phần bên dưới mô tả giao diện cũ trong `frontend/` + `backend/`, dùng giao thức JSON mà firmware hiện chưa gửi.

---

# HỆ THỐNG GIÁM SÁT XE HAI BÁNH TỰ CÂN BẰNG (WEB MONITOR LOCALHOST)
## STM32F411 BlackPill · IMU ICM-20948 · Dual Encoder · Dual DRV8871 · Fuzzy 2 Vòng Cascade

---

## 1. Giới thiệu tổng quan

Hệ thống giám sát web app chạy **hoàn toàn cục bộ trên localhost** (`127.0.0.1`), được thiết kế chuyên biệt để theo dõi, thu thập dữ liệu và chẩn đoán hoạt động của xe hai bánh tự cân bằng sử dụng vi điều khiển **STM32F411CEU6 BlackPill**.

Ứng dụng phục vụ quá trình chuyển giao từ thử bàn (bringup) sang điều khiển thực tế, tuân thủ nghiêm ngặt các ranh giới tín hiệu chuẩn trong tài liệu `AGENT.md` và `MONITORING_SIGNALS.md`.

### Địa chỉ và cổng truy cập:
- **Giao diện Web (HTTP):** [http://127.0.0.1:8000](http://127.0.0.1:8000)
- **Hub dữ liệu thời gian thực (WebSocket):** `ws://127.0.0.1:8765`
- **Chính sách mạng:** Chỉ bind vào `127.0.0.1`, không mở ra mạng ngoài.
- **Tính độc lập:** Toàn bộ thư viện (kể cả Chart.js và stylesheet) đều lưu trữ cục bộ, hoạt động 100% offline không cần internet.

---

## 2. Ranh giới thực tế và Quy tắc nguồn dữ liệu

Theo khảo sát firmware và tài liệu hiện tại trong thư mục:
- **Firmware hiện hành (`bringup.c` / `bringup.h`):** Chỉ đọc cảm biến IMU ICM-20948 qua SPI1 và 2 encoder qua TIM2/TIM3 vào biến `bench` trong RAM để quan sát qua debugger SWD; PWM 4 kênh trên TIM4 đang giữ mức 0%.
- **Chưa có trên firmware:** Chưa có luồng truyền thông telemetry qua UART hoặc USB CDC; chưa tính toán bộ lọc góc nghiêng; chưa chạy 2 vòng điều khiển mờ (Fuzzy PD); chưa cấu hình ADC đo điện áp nguồn pin hay dòng motor.
- **Tệp FIS:** Các tệp mô hình mờ `TWIP_Position_PD_revised.fis` và `TWIP_Balance_PD_revised.fis` chưa có trong thư mục hiện tại.

### Quy ước hiển thị trên giao diện:
1. **Phân loại nguồn rõ ràng:** Mọi thẻ số liệu đều có nhãn nguồn:
   - `Đo từ MCU`: Dữ liệu thô thực tế đọc từ cảm biến (IMU, Encoder).
   - `Tính trên MCU`: Dữ liệu thuật toán tính toán (Góc $\theta$, vị trí $x$, vận tốc $v_x$, lệnh $v_{cmd}$).
   - `Giả lập`: Dữ liệu sinh ra từ mô hình toán trong chế độ Demo.
   - `Nhập tay`: Dữ liệu do người dùng nhập hoặc phát lại từ kịch bản test.
   - `Giả định`: Giá trị tham số giả định trên PC (ví dụ `vbus_assumed` = 11.1 V).
   - `Chưa hỗ trợ`: Các tín hiệu chưa có cảm biến phần cứng (ví dụ dòng điện motor).
2. **Quy tắc trường thiếu:** Khi vi điều khiển chưa gửi một trường dữ liệu, giao diện hiển thị dấu gạch ngang **`—`**, **tuyệt đối không tự ý điền số 0 giả**.
3. **Quy tắc chế độ Thiết bị thực:** Khi chọn chế độ "Thiết bị thực", nếu chưa có cổng COM hoặc chưa nhận được gói JSON thực từ STM32, giao diện hiển thị thông báo **"Chưa có dữ liệu từ STM32"** và đưa toàn bộ thẻ về `—`, không vẽ số giả.
4. **Quy tắc điện áp và dòng:**
   - Chỉ hiển thị `vbus_meas`, `v5_meas`, `v3v3_meas` là "Đo thực" khi vi điều khiển thật sự gửi các trường đó qua kênh đo ADC.
   - Khi nhập điện áp pin trên giao diện, trường được đặt tên rõ ràng là `vbus_assumed` (nhãn Giả định).
   - **Tuyệt đối không suy ra dòng điện motor từ Duty PWM**.

---

## 3. Ba chế độ hoạt động (Luôn nhìn thấy trên Header)

1. **🔘 Chế độ Demo (`DEMO`):**
   - Bộ sinh dữ liệu mô phỏng (`demo_generator.js`) phát dữ liệu vật lý thời gian thực ở tần số 25 Hz.
   - Mô phỏng động học con lắc ngược, góc nghiêng dao động tắt dần, phản ứng của hai vòng cascade vị trí và cân bằng, cờ bão hòa và encoder tích lũy 64-bit.
   - Dùng để kiểm tra toàn diện đồ thị, hiệu năng và các tính năng giao diện khi chưa cắm board STM32.

2. **✍️ Chế độ Nhập tay (`MANUAL`):**
   - Cho phép nhập từng mẫu đo tùy chỉnh qua form (góc, vận tốc, vị trí, duty, trạng thái lỗi).
   - Có sẵn 4 kịch bản động: Dao động tắt dần, bước đặt vị trí $x_{ref} = 0.15$ m, bão hòa điện áp $\pm 12$ V, và giả lập ngã xe ($> 35^\circ$).
   - Cho phép dán trực tiếp dòng JSON thô để kiểm tra bộ phân tích cú pháp.

3. **🔌 Chế độ Thiết bị thực (`REAL`):**
   - Chỉ tiếp nhận và hiển thị dữ liệu thực nhận từ STM32 qua cổng Serial WebSocket.
   - Nếu chưa kết nối hoặc mất tín hiệu: Hiện cảnh báo màu đỏ nổi bật *"Chưa có dữ liệu từ STM32"* và khóa các thẻ ở trạng thái `—`.

---

## 4. Các màn hình chức năng

### 4.1. Trang Tổng quan (Overview)
Gồm 16 thẻ giám sát kỹ thuật với đơn vị chuẩn và nhãn nguồn:
- **Góc nghiêng thực $\theta$:** Hiển thị đồng thời độ ($^\circ$) và radian (rad).
- **Góc đặt $\theta_{ref}$:** Đầu ra của vòng vị trí ngoài.
- **Vận tốc góc $\omega$:** Đo từ con quay hồi chuyển sau khi trừ bias ($rad/s$ hoặc $^\circ/s$).
- **Vị trí xe $x$ & Vị trí đặt $x_{ref}$:** Tính từ encoder hai bánh ($m$).
- **Vận tốc xe $v_x$:** Đạo hàm vị trí $\Delta x / \Delta t$ ($m/s$).
- **Lệnh điện áp $v_{cmd}$:** Điện áp tương đương cấp cho motor ($V$).
- **Động cơ Trái & Phải:** Chiều chạy (`forward` / `reverse` / `brake` / `stop`) và độ rộng xung PWM ($0..100\%$).
- **Trạng thái IMU:** Mã WHO_AM_I (`0xEA`), trạng thái SPI (`READY`, `SPI_ERROR`, ...).
- **Trạng thái xe:** Máy trạng thái FSM (`IDLE`, `RUNNING`, `FALLEN`, `FAULT`).
- **Mã lỗi:** Hiển thị cờ lỗi bảo vệ và số lần lỗi truyền thông SPI.
- **Encoder Trái & Phải:** Số xung tích lũy xử lý an toàn 64-bit và độ tăng $\Delta n$.
- **Nguồn điện:** `vbus_meas` (khi có ADC) hoặc `vbus_assumed` (giả định 11.1V).
- **Dòng motor:** Khóa ở trạng thái `Chưa hỗ trợ` (chờ bổ sung mạch đo dòng).

### 4.2. Trang Đồ thị thời gian thực (Real-time Charts)
- **Nhóm A (Cân bằng):** Đồ thị 1 vẽ $\theta$ và $\theta_{ref}$ trên cùng trục góc; Đồ thị 2 vẽ $\omega$ ở khung riêng.
- **Nhóm B (Di chuyển):** Đồ thị 1 vẽ $x$ và $x_{ref}$ trên cùng trục mét; Đồ thị 2 vẽ $v_x$ và tốc độ từng bánh ($wheel\_l\_speed$, $wheel\_r\_speed$).
- **Nhóm C (Điều khiển & Bão hòa):** Sai số $e_x$, $e_\theta$; Lệnh $v_{cmd}$ trước chặn ($raw$) và sau chặn ($limited$, $\pm 12$V); Duty PWM Trái/Phải kèm đánh dấu thời điểm bão hòa (`pos_sat`, `bal_sat`, `duty_sat`) hoặc ngã xe.
- **Nhóm D (Cảm biến thô):** Gia tốc 3 trục $X, Y, Z$ ($g$); Con quay hồi chuyển Gyro 3 trục ($^\circ/s$); Độ tăng xung encoder hai bánh.
- **Nhóm E (Hiệu năng):** Tuổi mẫu IMU ($imu\_age\_ms$), chu kỳ vòng điều khiển ($loop\_dt\_ms$), thời gian tính toán vi điều khiển ($loop\_exec\_us$), lỗi SPI tích lũy.
- **Tính năng đồ thị:** Tạm dừng/Tiếp tục, xóa lịch sử, chọn cửa sổ thời gian (10s, 30s, 60s, 300s), chuyển đổi đơn vị góc giữa Độ ($^\circ$) và Radian (rad), tooltip chi tiết kèm timestamp MCU ($t_{ms}$).

### 4.3. Trang Cấu hình & Tham số
- Quản lý và lưu trữ cấu hình trên PC (thông qua `localStorage` của trình duyệt):
  - $x_{ref}$ ($m$), $\theta_{ref}$ thử bàn ($^\circ$).
  - Bán kính bánh xe $R_L, R_R$ ($m$, mặc định $0.0325$ m cho bánh đường kính 65 mm).
  - Số xung x4 trên 1 vòng trục ra $C_L, C_R$ (mặc định $1320$ count).
  - Dấu encoder Trái/Phải (+1 / -1).
  - Gyro bias trục nghiêng ($^\circ/s$), góc zero cân bằng $\theta_{zero}$ ($^\circ$), hệ số lọc bổ sung $\alpha$ ($0.98$).
  - Gain vòng vị trí: $K_{p\_pos} = 2.0$, $K_{d\_pos} = 2.0$, $K_{out\_pos} = 0.087$.
  - Gain vòng cân bằng: $K_{p\_bal} = 5.0$, $K_{d\_bal} = 0.4$, $K_{out\_bal} = 12.0$.
  - Giới hạn chuẩn hóa $\pm 1.0$, góc đặt $\pm 0.087$ rad ($\pm 5^\circ$), điện áp $\pm 12$ V, duty an toàn thử bàn ($25\%$).
- Nút **Lưu cấu hình** và **Khôi phục mặc định**.
- Ghi chú rõ: *Các gain lấy theo hồ sơ bàn giao, chưa đối chiếu file FIS. Các ô nhập không gửi lệnh motor xuống STM32 trong phiên bản này.*

### 4.4. Trang Kết nối Serial & Nhật ký
- **Kết nối Serial:** Dropdown tự quét cổng COM, chọn baudrate (115200, 921600, ...), tùy chọn tự động kết nối lại khi cắm lại cáp USB, nút Kết nối/Ngắt kết nối.
- **Giám sát chất lượng truyền thông:** Bảng theo dõi số gói nhận, số gói bị mất (phát hiện khi $seq$ nhảy bước), số gói lỗi cú pháp JSON, độ trễ và tuổi mẫu cuối.
- **Ghi và Xuất CSV:** Nút bắt đầu/dừng ghi log. Xuất file CSV có đầy đủ header và đơn vị tiêu chuẩn.
- **Phát lại CSV (Replay):** Nạp file CSV đã ghi và phát lại lên đồ thị ở các tốc độ $0.5x, 1x, 2x, 5x$, kèm thanh tiến độ.
- **Khung Terminal:** Xem các thông báo sự kiện, lỗi cổng nối tiếp và gói tin thô.

---

## 5. Cấu trúc thư mục

```text
web_dashboard/
├── backend/
│   ├── requirements.txt       # pyserial, websockets
│   ├── serial_worker.py       # Quản lý cổng Serial, đọc JSON theo dòng, kiểm tra mất gói
│   └── server.py              # Server HTTP (port 8000) & WebSocket (port 8765) bind 127.0.0.1
├── frontend/
│   ├── index.html             # Giao diện chính tiếng Việt, thiết kế kỹ thuật Dark Theme
│   ├── css/
│   │   └── style.css          # CSS responsive, huy hiệu nguồn, bảng màu độ tương phản cao
│   └── js/
│       ├── chart.umd.min.js   # Thư viện Chart.js lưu cục bộ (hoạt động 100% offline)
│       ├── config.js          # Quản lý thông số cấu hình và lưu trữ localStorage
│       ├── demo_generator.js  # Bộ sinh dữ liệu mô phỏng vật lý 25Hz cho chế độ Demo
│       ├── csv_manager.js     # Ghi nhật ký, xuất CSV chuẩn và bộ máy phát lại CSV
│       ├── charts.js          # Khởi tạo và cập nhật 5 nhóm đồ thị thời gian thực
│       └── app.js             # Điều phối trung tâm, xử lý WebSocket và 3 chế độ
├── run.bat                    # Script khởi chạy nhanh trên Windows (1 click)
├── run.ps1                    # Script khởi chạy qua PowerShell
└── README.md                  # Hướng dẫn chi tiết bằng tiếng Việt
```

---

## 6. Hướng dẫn cài đặt và khởi chạy

### Yêu cầu hệ thống:
- Hệ điều hành: Windows 10 / 11
- Python: Phiên bản 3.8 trở lên (đã có sẵn `python` trên máy)
- Thư viện Python: `pyserial` và `websockets`

### Bước 1: Cài đặt thư viện phụ thuộc (nếu chưa có)
Mở PowerShell hoặc CMD và chạy lệnh:
```bash
python -m pip install -r web_dashboard/backend/requirements.txt
```

### Bước 2: Khởi động hệ thống
Người dùng có thể khởi chạy bằng **1 trong 3 cách** sau:

1. **Cách 1: Nhấp đúp chuột vào file `run.bat`** trong thư mục `web_dashboard`.
2. **Cách 2: Chạy qua PowerShell:**
   ```powershell
   cd "C:\Users\Luu Gia Bao\Downloads\2_XE_CAN_BANG\2_XE_CAN_BANG\XE_CAN_BANG\web_dashboard"
   .\run.ps1
   ```
3. **Cách 3: Chạy trực tiếp script Python:**
   ```bash
   cd "C:\Users\Luu Gia Bao\Downloads\2_XE_CAN_BANG\2_XE_CAN_BANG\XE_CAN_BANG\web_dashboard\backend"
   python server.py
   ```

### Bước 3: Mở trình duyệt
Truy cập đường dẫn sau trên bất kỳ trình duyệt nào:
👉 **[http://127.0.0.1:8000](http://127.0.0.1:8000)**

---

## 7. Hợp đồng dữ liệu JSON (Telemetry Protocol)

Mỗi gói tin từ vi điều khiển gửi lên máy tính là một dòng văn bản chứa đối tượng JSON hoàn chỉnh, kết thúc bằng ký tự xuống dòng `\n`. Tần suất gửi đề xuất từ STM32: **20 đến 50 gói/giây** (lấy mẫu giảm tải từ vòng điều khiển chính 200 Hz).

### Ví dụ gói dữ liệu chuẩn:
```json
{
  "version": 1,
  "seq": 1450,
  "t_ms": 29000,
  "source": "mcu",
  "imu_status": "READY",
  "imu_who_am_i": 234,
  "imu_samples": 5800,
  "imu_transfer_errors": 0,
  "imu_age_ms": 2,
  "accel_x": 0.0215,
  "accel_y": -0.0032,
  "accel_z": 0.9985,
  "gyro_x": 0.12,
  "gyro_y": -1.45,
  "gyro_z": 0.05,
  "enc_l_count": "105420",
  "enc_r_count": "105398",
  "enc_l_delta": 8,
  "enc_r_delta": 8,
  "wheel_l_pos": 0.254,
  "wheel_r_pos": 0.253,
  "wheel_l_speed": 0.045,
  "wheel_r_speed": 0.045,
  "theta": 0.0185,
  "theta_ref": 0.0,
  "omega": -0.0253,
  "x": 0.2535,
  "x_ref": 0.0,
  "vx": 0.045,
  "ex": -0.2535,
  "etheta": -0.0185,
  "v_cmd": -1.85,
  "v_cmd_raw": -1.85,
  "pos_sat": false,
  "bal_sat": false,
  "duty_sat": false,
  "motor_l_dir": "reverse",
  "motor_r_dir": "reverse",
  "duty_l": 15.4,
  "duty_r": 15.4,
  "run_state": "RUNNING",
  "fault_code": null,
  "loop_dt_ms": 5.0,
  "loop_exec_us": 820,
  "deadline_miss": 0,
  "vbus_meas": null,
  "v5_meas": null,
  "v3v3_meas": null,
  "motor_l_current": null,
  "motor_r_current": null
}
```

### Bảng tra cứu các trường chính:
| Trường | Kiểu | Đơn vị | Ý nghĩa & Điều kiện hiển thị |
|---|---|---|---|
| `t_ms` | uint32 | ms | Thời gian vi điều khiển (dùng làm trục hoành đồ thị) |
| `seq` | uint32 | số | Số thứ tự gói (phát hiện mất gói khi nhảy bước) |
| `imu_status` | string | enum | Trạng thái cảm biến: `READY`, `SPI_ERROR`, `WRONG_ID` |
| `imu_who_am_i` | uint8 | hex/dec | Giá trị thanh ghi WHO_AM_I (chuẩn là `0xEA` = 234) |
| `accel_x/y/z` | float | g | Gia tốc 3 trục |
| `gyro_x/y/z` | float | °/s | Vận tốc góc 3 trục (DPS) |
| `enc_l/r_count`| string/int| count | Số đếm tích lũy encoder (bảo vệ an toàn số 64-bit) |
| `theta` | float | rad | Góc nghiêng thực tế (UI hỗ trợ đổi sang °) |
| `theta_ref` | float | rad | Góc nghiêng đặt từ vòng ngoài |
| `omega` | float | rad/s | Tốc độ nghiêng của thân xe |
| `x`, `x_ref` | float | m | Vị trí thực và vị trí đặt tịnh tiến |
| `vx` | float | m/s | Vận tốc tịnh tiến dọc |
| `v_cmd` | float | V | Điện áp lệnh tương đương sau khi giới hạn |
| `duty_l`, `duty_r`| float | % | Độ rộng xung cấp cho motor trái / phải |
| `motor_l/r_dir`| string | enum | Chiều quay: `forward`, `reverse`, `brake`, `stop` |
| `run_state` | string | enum | Trạng thái: `IDLE`, `RUNNING`, `FALLEN`, `FAULT` |
| `vbus_meas` | float | V | **Chỉ hiện là đo thực khi MCU thật sự gửi giá trị đo** |
| `vbus_assumed` | float | V | Điện áp danh định tham chiếu do người dùng nhập |
| `motor_l/r_current`| float | A | **Chỉ hiện khi có cảm biến dòng phần cứng**, không suy từ duty |

---

## 8. Hướng dẫn tích hợp vi điều khiển STM32 sau này

Để gửi dữ liệu từ STM32F411 lên Web Dashboard, có hai phương án phần cứng:

### Phương án A: Dùng USART2 qua USB-UART logic 3.3V (Khuyến nghị ưu tiên)
1. Trong STM32CubeMX:
   - Cấu hình **USART2** ở chế độ Asynchronous.
   - Gán chân: **PA2 làm TX**, **PA3 làm RX** (theo bảng bàn giao chân trong `AGENT.md`).
   - Tốc độ Baud: `115200` bps, 8 bit dữ liệu, 1 stop bit, không parity.
2. Đấu dây:
   - Chân `TX (PA2)` của BlackPill $\to$ Chân `RX` của mạch nạp/chuyển đổi USB-UART.
   - Chân `GND` BlackPill $\to$ Chân `GND` USB-UART.
   - **Lưu ý:** Chỉ dùng mạch chuyển đổi logic **3.3V**.
3. Firmware:
   - Trong vòng lặp hoặc timer ngắt (ví dụ 25 Hz), định dạng chuỗi JSON bằng `snprintf` và gửi qua `HAL_UART_Transmit_DMA` hoặc `HAL_UART_Transmit`.

### Phương án B: Dùng cổng USB Type-C của BlackPill (USB CDC)
1. Lưu ý: Cấu hình USB Device hiện tại trong file `XE_CAN_BANG.ioc` mới chỉ là phần cứng USB_OTG_FS cơ bản (`hpcd_USB_OTG_FS`), chưa nạp middleware **USB Device Virtual COM Port (CDC)**.
2. Để kích hoạt:
   - Cần thêm thư viện Middleware STM32 USB Device (Class CDC).
   - Khi đó BlackPill sẽ nhận diện trực tiếp như một cổng COM ảo trên Windows khi cắm cáp USB-C.
   - Gửi dữ liệu bằng hàm `CDC_Transmit_FS((uint8_t*)json_buf, strlen(json_buf))`.

---

## 9. Các hạng mục còn chờ Firmware & Phần cứng

| Hạng mục | Tình trạng hiện tại | Việc cần làm tiếp theo |
|---|---|---|
| **Cổng Telemetry PC** | Chưa có luồng gửi UART/USB | Thêm hàm định dạng JSON và truyền UART2 PA2/PA3 hoặc USB CDC vào firmware |
| **Ước lượng góc nghiêng** | Mới đọc gia tốc/gyro thô vào `bench` | Cài đặt bộ lọc bổ sung (Complementary Filter) hoặc Kalman trong firmware |
| **Bộ điều khiển Fuzzy** | Chưa có mã nguồn và chưa có file FIS | Tìm hoặc đối chiếu 2 file `*.fis`, lập bảng tra (lookup table) nội suy trên STM32 |
| **Điều khiển PWM Motor** | TIM4 PWM đang đặt so sánh = 0% | Kiểm tra phần cứng kê bánh, thử nghiệm chế độ drive/brake theo bảng chân PB6–PB9 |
| **Đo điện áp Vbus/5V/3V3** | Chưa có mạch ADC chia áp | Lắp cầu chia áp vào chân ADC của BlackPill để gửi `vbus_meas` thực tế |
| **Đo dòng điện motor** | Chưa có cảm biến dòng | Cần thêm module cảm biến dòng (ví dụ ACS712 hoặc shunt) nếu muốn đo dòng thực |

# STM32 Self-Balancing Two-Wheeled Vehicle

Dự án **xe hai bánh tự cân bằng (Two-Wheeled Inverted Pendulum – TWIP)** sử dụng vi điều khiển **STM32F411CEU6 BlackPill**, điều khiển **Fuzzy-PD 2 vòng cascade**, đi kèm mô phỏng **MATLAB/Simulink & Python**, **Web Serial Dashboard**, **GUI C++ WinForms** và báo cáo lý thuyết/mô phỏng.

---

## Tổng quan hệ thống

### Phần cứng chính
| Thành phần | Model / Thông số | Kết nối STM32F411CEU6 |
|---|---|---|
| **MCU** | STM32F411CEU6 (WeAct BlackPill, 100 MHz, FPU) | SWD (`PA13`/`PA14`), USB-C CDC (`PA11`/`PA12`) |
| **IMU** | ICM-20948 (SPI1, 5.25 MHz) | `PB3` (SCK), `PB4` (MISO), `PB5` (MOSI), `PA10` (CS) |
| **Motor Driver** | 2 × DRV8871 (PWM 20 kHz, chế độ drive/brake) | Trái: `PB6`/`PB7` (TIM4 CH1–CH2)<br>Phải: `PB8`/`PB9` (TIM4 CH3–CH4) |
| **Động cơ + Encoder** | 2 × JGB37-520 (12 V, 333 RPM, 1300 xung/vòng, bánh Ø65 mm) | Trái: `PA0`/`PA1` (TIM2 x4)<br>Phải: `PA6`/`PA7` (TIM3 x4) |
| **Nguồn** | Pin Li-ion 3S (BMS) + mạch hạ áp XL4015 (5 V logic) | 12 V cấp driver, 5 V cấp BlackPill |

### Thuật toán điều khiển
- **Bộ điều khiển Fuzzy-PD 2 vòng cascade (Mamdani 25 luật, giải mờ centroid 101 điểm)**:
  - **Vòng trong (Cân bằng góc, 200 Hz / 5 ms):** Nhận sai số góc nghiêng $e_\theta$ và tốc độ góc $\dot{\theta}$ (qua bộ lọc bổ sung & bộ lọc thông thấp bậc 1), kết hợp bù sức phản điện động (back-EMF feedforward) xuất lệnh PWM.
  - **Vòng ngoài (Giữ & di chuyển vị trí, 50 Hz / 20 ms):** Nhận sai số vị trí $e_x$ và vận tốc $\dot{x}$ từ encoder hai bánh để sinh góc đặt $\theta_{\text{ref}}$ (giới hạn $\pm 0.087\text{ rad} \approx \pm 5^\circ$).
- **An toàn & Tự khởi động:** Tự hiệu chuẩn & bật cân bằng khi giữ xe thẳng đứng 1.5 s (`ROBOT_AUTO_START`), tự ngắt PWM khi ngã quá $\pm 20^\circ$ (`fault=fallen`) hoặc lỗi IMU.

---

## Cấu trúc thư mục

```text
.
├── XE_CAN_BANG/                        # Firmware STM32F411 (CubeMX + CMake)
│   ├── Core/                           # Mã nguồn điều khiển (robot.c, fuzzy_pd.c, bringup.c, usb_console.c)
│   ├── Drivers/ & Middlewares/         # STM32 HAL & USB Device CDC
│   ├── XE_CAN_BANG.ioc                 # Cấu hình chân & ngoại vi STM32CubeMX
│   ├── CMakeLists.txt & CMakePresets.json
│   ├── AGENT.md                        # Hồ sơ bàn giao phần cứng, bảng đấu dây & hướng dẫn cân chỉnh
│   └── web_dashboard/
│       ├── webserial/                  # Bảng điều khiển Web Serial (kết nối trực tiếp USB CDC, không cần backend)
│       ├── frontend/ & backend/        # Web Monitor localhost (HTTP + WebSocket, hỗ trợ Demo / Manual / Real)
│       └── run_webserial.bat / run.bat
├── GUI_XeCanBang_Cpp/                  # Ứng dụng Desktop Windows (C++/CLI WinForms, Visual Studio)
├── TWIP_Position_PD_revised/           # Mô phỏng điều khiển
│   ├── TWIN_FuzzyPD.slx                # Mô hình Simulink gốc
│   ├── TWIN_FuzzyPD_smooth.slx         # Mô hình Simulink rời rạc có lọc
│   ├── TWIP_Balance_PD_revised.fis     # Bộ mờ vòng cân bằng (25 luật)
│   ├── TWIP_Position_PD_revised.fis    # Bộ mờ vòng vị trí (25 luật)
│   ├── simulate_firmware.py            # Mô phỏng A/B gọi trực tiếp mã C firmware
│   ├── build_smooth_model.m & plot_firmware_results.m
│   └── results/                        # Kết quả & đồ thị so sánh (comparison.png, metrics.json, traces.csv)
├── Bao_cao_ly_thuyet_xe_can_bang_hoan_chinh.docx
└── PHAN_MO_PHONG_TWIP.docx
```

---

## Hướng dẫn sử dụng nhanh

### 1. Build firmware STM32
Yêu cầu `cmake`, `ninja` và `arm-none-eabi-gcc` trong `PATH`:
```bash
cd XE_CAN_BANG
cmake --preset UsbCdcDebug
cmake --build --preset UsbCdcDebug
```
Nạp file `.elf` qua ST-LINK/SWD và kết nối cổng USB-C trên BlackPill để giao tiếp Serial (`115200 baud`).

### 2. Giao diện Web Serial Dashboard (khuyến nghị)
1. Chạy `XE_CAN_BANG/web_dashboard/run_webserial.bat` (hoặc mở `XE_CAN_BANG/web_dashboard/webserial/index.html` bằng Chrome/Edge).
2. Bấm **Kết nối COM** và chọn cổng USB CDC của BlackPill.
3. Sử dụng các lệnh/nút điều khiển: `status`, `cal`, `arm`, `disarm`, `move`, `stop`, `tune`, `ptune`, `trim`, `jog`, `trip`, `log on/off`, `auto on/off`.
   - Phím **Space** hoặc **Esc** gửi `disarm` khẩn cấp ngay lập tức.

### 3. Mô phỏng MATLAB / Simulink & Python
- **Simulink:** Mở thư mục `TWIP_Position_PD_revised` trong MATLAB và mở `TWIN_FuzzyPD.slx` hoặc `TWIN_FuzzyPD_smooth.slx`.
- **Mô phỏng mã C firmware:** Chạy từ thư mục gốc:
  ```bash
  python TWIP_Position_PD_revised/simulate_firmware.py
  ```

### 4. Tài liệu chi tiết
- Xem sơ đồ nguồn, bảng đấu dây và quy trình hiệu chuẩn chi tiết tại [`XE_CAN_BANG/AGENT.md`](XE_CAN_BANG/AGENT.md).
- Xem hướng dẫn Web Dashboard tại [`XE_CAN_BANG/web_dashboard/README.md`](XE_CAN_BANG/web_dashboard/README.md).

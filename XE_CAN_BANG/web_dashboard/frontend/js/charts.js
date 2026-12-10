/**
 * Quản lý các đồ thị thời gian thực bằng Chart.js (chạy offline 100% trên localhost).
 * Hỗ trợ các yêu cầu kỹ thuật:
 * - Tách trục y riêng biệt cho các đại lượng khác đơn vị (ex [m] và etheta [rad/°]; ms và đếm lỗi SPI)
 * - Cửa sổ thời gian 10/30/60/300s cắt theo t_ms thực tế, xử lý tràn/reset và khoảng mất mẫu
 * - Bổ sung đồ thị xem số đếm Encoder (count) bên cạnh đồ thị Delta
 * - Tách biệt hoàn toàn lịch sử đồ thị giữa Demo, Nhập tay, Replay và Thiết bị thực
 * - Hỗ trợ Zoom in, Zoom out, Reset zoom theo trục thời gian dùng được ở cả Live, Pause và Replay
 * - Tooltip hiển thị đầy đủ t_ms chính xác và đơn vị chuẩn
 */

function createEmptyBuffer() {
  return {
    timeBuffer: [],
    t_ms: [],
    theta: [],
    theta_ref: [],
    omega: [],
    x: [],
    x_ref: [],
    vx: [],
    wheel_l_speed: [],
    wheel_r_speed: [],
    ex: [],
    etheta: [],
    v_cmd_raw: [],
    v_cmd: [],
    duty_l: [],
    duty_r: [],
    sat_markers: [],
    accel_x: [],
    accel_y: [],
    accel_z: [],
    gyro_x: [],
    gyro_y: [],
    gyro_z: [],
    enc_l_delta: [],
    enc_r_delta: [],
    enc_l_count: [],
    enc_r_count: [],
    imu_age_ms: [],
    imu_transfer_errors: [],
    loop_dt_ms: [],
    loop_exec_us: []
  };
}

class DashboardCharts {
  constructor() {
    this.isPaused = false;
    this.windowSeconds = 30; // Mặc định 30 giây (10, 30, 60, 300s)
    this.angleUnit = "deg";  // "deg" hoặc "rad"
    this.zoomFactor = 1.0;   // 1.0 = mặc định theo cửa sổ, < 1.0 = zoom in, > 1.0 = zoom out
    this.activeMode = "demo"; // "demo" | "manual" | "playback" | "real"

    this.charts = {};

    // Tách riêng lịch sử đồ thị theo 4 nguồn độc lập
    this.histories = {
      demo: createEmptyBuffer(),
      manual: createEmptyBuffer(),
      playback: createEmptyBuffer(),
      real: createEmptyBuffer()
    };
    this.encoderBases = { demo: {}, manual: {}, playback: {}, real: {} };

    this.initCharts();
    this.chartDataKeys = {
      theta: ["theta", "theta_ref"], omega: ["omega"], position: ["x", "x_ref"],
      speed: ["vx", "wheel_l_speed", "wheel_r_speed"], errors: ["ex", "etheta"],
      voltage: ["v_cmd", "v_cmd_raw"], duty: ["duty_l", "duty_r", "sat_markers"],
      accel: ["accel_x", "accel_y", "accel_z"], gyro: ["gyro_x", "gyro_y", "gyro_z"],
      enc: ["enc_l_delta", "enc_r_delta"], encCount: ["enc_l_count", "enc_r_count"],
      health: ["imu_age_ms", "loop_dt_ms", "imu_transfer_errors"]
    };
  }

  get activeBuffer() {
    return this.histories[this.activeMode] || this.histories.demo;
  }

  setMode(mode) {
    if (this.histories[mode]) {
      this.activeMode = mode;
      this.reloadActiveBufferToCharts();
    }
  }

  reloadActiveBufferToCharts() {
    const buf = this.activeBuffer;
    for (const key in this.charts) {
      const chart = this.charts[key];
      if (!chart) continue;
      chart.data.labels = buf.timeBuffer;
    }

    if (this.charts.theta && this.charts.theta.data.datasets.length >= 2) {
      this.charts.theta.data.datasets[0].data = buf.theta;
      this.charts.theta.data.datasets[1].data = buf.theta_ref;
    }
    if (this.charts.omega && this.charts.omega.data.datasets.length >= 1) {
      this.charts.omega.data.datasets[0].data = buf.omega;
    }
    if (this.charts.position && this.charts.position.data.datasets.length >= 2) {
      this.charts.position.data.datasets[0].data = buf.x;
      this.charts.position.data.datasets[1].data = buf.x_ref;
    }
    if (this.charts.speed && this.charts.speed.data.datasets.length >= 3) {
      this.charts.speed.data.datasets[0].data = buf.vx;
      this.charts.speed.data.datasets[1].data = buf.wheel_l_speed;
      this.charts.speed.data.datasets[2].data = buf.wheel_r_speed;
    }
    if (this.charts.errors && this.charts.errors.data.datasets.length >= 2) {
      this.charts.errors.data.datasets[0].data = buf.ex;
      this.charts.errors.data.datasets[1].data = buf.etheta;
    }
    if (this.charts.voltage && this.charts.voltage.data.datasets.length >= 2) {
      this.charts.voltage.data.datasets[0].data = buf.v_cmd;
      this.charts.voltage.data.datasets[1].data = buf.v_cmd_raw;
    }
    if (this.charts.duty && this.charts.duty.data.datasets.length >= 3) {
      this.charts.duty.data.datasets[0].data = buf.duty_l;
      this.charts.duty.data.datasets[1].data = buf.duty_r;
      this.charts.duty.data.datasets[2].data = buf.sat_markers;
    }
    if (this.charts.accel && this.charts.accel.data.datasets.length >= 3) {
      this.charts.accel.data.datasets[0].data = buf.accel_x;
      this.charts.accel.data.datasets[1].data = buf.accel_y;
      this.charts.accel.data.datasets[2].data = buf.accel_z;
    }
    if (this.charts.gyro && this.charts.gyro.data.datasets.length >= 3) {
      this.charts.gyro.data.datasets[0].data = buf.gyro_x;
      this.charts.gyro.data.datasets[1].data = buf.gyro_y;
      this.charts.gyro.data.datasets[2].data = buf.gyro_z;
    }
    if (this.charts.enc && this.charts.enc.data.datasets.length >= 2) {
      this.charts.enc.data.datasets[0].data = buf.enc_l_delta;
      this.charts.enc.data.datasets[1].data = buf.enc_r_delta;
    }
    if (this.charts.encCount && this.charts.encCount.data.datasets.length >= 2) {
      this.charts.encCount.data.datasets[0].data = buf.enc_l_count;
      this.charts.encCount.data.datasets[1].data = buf.enc_r_count;
    }
    if (this.charts.health && this.charts.health.data.datasets.length >= 3) {
      this.charts.health.data.datasets[0].data = buf.imu_age_ms;
      this.charts.health.data.datasets[1].data = buf.loop_dt_ms;
      this.charts.health.data.datasets[2].data = buf.imu_transfer_errors;
    }

    this.scheduleRender();
  }

  getChartCommonOptions(yTitle, yUnit) {
    const self = this;
    return {
      responsive: true,
      maintainAspectRatio: false,
      animation: false,
      elements: {
        point: { radius: 0, hitRadius: 8, hoverRadius: 4 },
        line: { tension: 0.15, borderWidth: 1.8 }
      },
      interaction: {
        mode: "index",
        intersect: false
      },
      plugins: {
        legend: {
          labels: {
            color: "#94a3b8",
            font: { size: 11, family: "ui-monospace, monospace" },
            boxWidth: 12,
            boxHeight: 12
          }
        },
        tooltip: {
          backgroundColor: "rgba(15, 23, 42, 0.95)",
          titleColor: "#38bdf8",
          bodyColor: "#f8fafc",
          borderColor: "#334155",
          borderWidth: 1,
          padding: 8,
          bodyFont: { family: "ui-monospace, monospace", size: 11 },
          callbacks: {
            title: function (contexts) {
              if (contexts && contexts.length > 0) {
                const idx = contexts[0].dataIndex;
                const buf = self.activeBuffer;
                const t_ms = buf.t_ms[idx];
                const t_sec = contexts[0].label;
                return t_ms !== null && t_ms !== undefined
                  ? `Thời gian MCU: ${t_ms} ms (${t_sec} s)`
                  : `Thời gian: ${t_sec} s`;
              }
              return "";
            },
            label: function (context) {
              let label = context.dataset.label || "";
              if (label) label += ": ";
              if (context.parsed.y !== null && !isNaN(context.parsed.y)) {
                label += context.parsed.y + " " + (context.dataset.unit || yUnit || "");
              } else {
                label += "—";
              }
              return label;
            }
          }
        }
      },
      scales: {
        x: {
          type: "linear",
          grid: { color: "rgba(51, 65, 85, 0.4)" },
          ticks: {
            color: "#64748b",
            font: { size: 10, family: "ui-monospace, monospace" },
            maxTicksLimit: 8
          },
          title: {
            display: true,
            text: "Thời gian MCU (giây)",
            color: "#64748b",
            font: { size: 10 }
          }
        },
        y: {
          grid: { color: "rgba(51, 65, 85, 0.4)" },
          ticks: {
            color: "#64748b",
            font: { size: 10, family: "ui-monospace, monospace" }
          },
          title: {
            display: true,
            text: yTitle ? `${yTitle} (${yUnit})` : yUnit,
            color: "#94a3b8",
            font: { size: 11 }
          }
        }
      }
    };
  }

  initCharts() {
    const buf = this.activeBuffer;

    // 1. Góc nghiêng theta & theta_ref
    const ctxTheta = document.getElementById("canvasTheta")?.getContext("2d");
    if (ctxTheta) {
      this.charts.theta = new Chart(ctxTheta, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "Góc thực θ",
              data: buf.theta,
              borderColor: "#38bdf8",
              backgroundColor: "rgba(56, 189, 248, 0.1)",
              unit: this.angleUnit === "deg" ? "°" : "rad"
            },
            {
              label: "Góc đặt θ_ref",
              data: buf.theta_ref,
              borderColor: "#f59e0b",
              borderDash: [5, 4],
              unit: this.angleUnit === "deg" ? "°" : "rad"
            }
          ]
        },
        options: this.getChartCommonOptions("Góc nghiêng", this.angleUnit === "deg" ? "°" : "rad")
      });
    }

    // 2. Vận tốc góc omega
    const ctxOmega = document.getElementById("canvasOmega")?.getContext("2d");
    if (ctxOmega) {
      this.charts.omega = new Chart(ctxOmega, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "Tốc độ nghiêng ω",
              data: buf.omega,
              borderColor: "#a855f7",
              unit: this.angleUnit === "deg" ? "°/s" : "rad/s"
            }
          ]
        },
        options: this.getChartCommonOptions("Tốc độ nghiêng", this.angleUnit === "deg" ? "°/s" : "rad/s")
      });
    }

    // 3. Vị trí x & x_ref
    const ctxPos = document.getElementById("canvasPosition")?.getContext("2d");
    if (ctxPos) {
      this.charts.position = new Chart(ctxPos, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "Vị trí thực x",
              data: buf.x,
              borderColor: "#10b981",
              unit: "m"
            },
            {
              label: "Vị trí đặt x_ref",
              data: buf.x_ref,
              borderColor: "#f59e0b",
              borderDash: [5, 4],
              unit: "m"
            }
          ]
        },
        options: this.getChartCommonOptions("Vị trí tịnh tiến", "m")
      });
    }

    // 4. Vận tốc vx & tốc độ bánh
    const ctxSpeed = document.getElementById("canvasSpeed")?.getContext("2d");
    if (ctxSpeed) {
      this.charts.speed = new Chart(ctxSpeed, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "Vận tốc xe vx",
              data: buf.vx,
              borderColor: "#34d399",
              unit: "m/s"
            },
            {
              label: "Tốc độ bánh Trái",
              data: buf.wheel_l_speed,
              borderColor: "#38bdf8",
              borderDash: [3, 3],
              unit: "m/s"
            },
            {
              label: "Tốc độ bánh Phải",
              data: buf.wheel_r_speed,
              borderColor: "#f43f5e",
              borderDash: [3, 3],
              unit: "m/s"
            }
          ]
        },
        options: this.getChartCommonOptions("Vận tốc", "m/s")
      });
    }

    // 5. Sai số ex (m) & etheta (rad/°): TÁCH 2 TRỤC Y KHÁC NHAU!
    const ctxErr = document.getElementById("canvasErrors")?.getContext("2d");
    if (ctxErr) {
      const errOpts = this.getChartCommonOptions("", "");
      errOpts.scales.y = {
        type: "linear",
        position: "left",
        grid: { color: "rgba(51, 65, 85, 0.4)" },
        ticks: { color: "#fb923c", font: { size: 10, family: "ui-monospace, monospace" } },
        title: { display: true, text: "Sai số vị trí ex (m)", color: "#fb923c", font: { size: 11 } }
      };
      errOpts.scales.y1 = {
        type: "linear",
        position: "right",
        grid: { drawOnChartArea: false },
        ticks: { color: "#ec4899", font: { size: 10, family: "ui-monospace, monospace" } },
        title: {
          display: true,
          text: `Sai số góc eθ (${this.angleUnit === "deg" ? "°" : "rad"})`,
          color: "#ec4899",
          font: { size: 11 }
        }
      };

      this.charts.errors = new Chart(ctxErr, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "Sai số vị trí ex",
              data: buf.ex,
              borderColor: "#fb923c",
              yAxisID: "y",
              unit: "m"
            },
            {
              label: "Sai số góc eθ",
              data: buf.etheta,
              borderColor: "#ec4899",
              yAxisID: "y1",
              unit: this.angleUnit === "deg" ? "°" : "rad"
            }
          ]
        },
        options: errOpts
      });
    }

    // 6. Lệnh điện áp v_cmd raw & limited
    const ctxVolt = document.getElementById("canvasVoltage")?.getContext("2d");
    if (ctxVolt) {
      this.charts.voltage = new Chart(ctxVolt, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "v_cmd (áp dụng)",
              data: buf.v_cmd,
              borderColor: "#38bdf8",
              unit: "V"
            },
            {
              label: "v_cmd_raw (trước chặn)",
              data: buf.v_cmd_raw,
              borderColor: "#ef4444",
              borderDash: [4, 4],
              unit: "V"
            }
          ]
        },
        options: this.getChartCommonOptions("Điện áp điều khiển tương đương", "V")
      });
    }

    // 7. Duty PWM Trái / Phải & Cờ bão hòa
    const ctxDuty = document.getElementById("canvasDuty")?.getContext("2d");
    if (ctxDuty) {
      this.charts.duty = new Chart(ctxDuty, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            {
              label: "Duty Trái",
              data: buf.duty_l,
              borderColor: "#0284c7",
              unit: "%"
            },
            {
              label: "Duty Phải",
              data: buf.duty_r,
              borderColor: "#f43f5e",
              unit: "%"
            },
            {
              label: "Bão hòa / Lỗi",
              data: buf.sat_markers,
              borderColor: "#ef4444",
              backgroundColor: "#ef4444",
              pointRadius: 4,
              showLine: false,
              unit: "sự kiện"
            }
          ]
        },
        options: this.getChartCommonOptions("Duty PWM", "%")
      });
    }

    // 8. Gia tốc 3 trục
    const ctxAccel = document.getElementById("canvasAccel")?.getContext("2d");
    if (ctxAccel) {
      this.charts.accel = new Chart(ctxAccel, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            { label: "Accel X", data: buf.accel_x, borderColor: "#ef4444", unit: "g" },
            { label: "Accel Y", data: buf.accel_y, borderColor: "#10b981", unit: "g" },
            { label: "Accel Z", data: buf.accel_z, borderColor: "#38bdf8", unit: "g" }
          ]
        },
        options: this.getChartCommonOptions("Gia tốc", "g")
      });
    }

    // 9. Gyro 3 trục
    const ctxGyro = document.getElementById("canvasGyro")?.getContext("2d");
    if (ctxGyro) {
      this.charts.gyro = new Chart(ctxGyro, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            { label: "Gyro X", data: buf.gyro_x, borderColor: "#f97316", unit: "°/s" },
            { label: "Gyro Y", data: buf.gyro_y, borderColor: "#a855f7", unit: "°/s" },
            { label: "Gyro Z", data: buf.gyro_z, borderColor: "#06b6d4", unit: "°/s" }
          ]
        },
        options: this.getChartCommonOptions("Vận tốc góc", "°/s")
      });
    }

    // 10. Encoder delta / xung
    const ctxEnc = document.getElementById("canvasEnc")?.getContext("2d");
    if (ctxEnc) {
      this.charts.enc = new Chart(ctxEnc, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            { label: "Delta Encoder Trái", data: buf.enc_l_delta, borderColor: "#38bdf8", unit: "count/mẫu" },
            { label: "Delta Encoder Phải", data: buf.enc_r_delta, borderColor: "#f43f5e", unit: "count/mẫu" }
          ]
        },
        options: this.getChartCommonOptions("Độ tăng xung (Delta)", "count")
      });
    }

    // 11. Encoder Count tích lũy (Số đếm 64-bit)
    const ctxEncCount = document.getElementById("canvasEncCount")?.getContext("2d");
    if (ctxEncCount) {
      this.charts.encCount = new Chart(ctxEncCount, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            { label: "Encoder Trái (so với mẫu đầu)", data: buf.enc_l_count, borderColor: "#0ea5e9", unit: "count" },
            { label: "Encoder Phải (so với mẫu đầu)", data: buf.enc_r_count, borderColor: "#e11d48", unit: "count" }
          ]
        },
        options: this.getChartCommonOptions("Encoder tương đối từ mẫu đầu", "count")
      });
    }

    // 12. Tình trạng hệ thống & Chu kỳ: TÁCH 2 TRỤC Y RIÊNG (Thời gian ms & Số lỗi đếm)!
    const ctxHealth = document.getElementById("canvasHealth")?.getContext("2d");
    if (ctxHealth) {
      const healthOpts = this.getChartCommonOptions("", "");
      healthOpts.scales.y = {
        type: "linear",
        position: "left",
        grid: { color: "rgba(51, 65, 85, 0.4)" },
        ticks: { color: "#f59e0b", font: { size: 10, family: "ui-monospace, monospace" } },
        title: { display: true, text: "Thời gian (ms)", color: "#f59e0b", font: { size: 11 } }
      };
      healthOpts.scales.y1 = {
        type: "linear",
        position: "right",
        grid: { drawOnChartArea: false },
        ticks: { color: "#ef4444", font: { size: 10, family: "ui-monospace, monospace" } },
        title: { display: true, text: "Lỗi SPI (đếm)", color: "#ef4444", font: { size: 11 } }
      };

      this.charts.health = new Chart(ctxHealth, {
        type: "line",
        data: {
          labels: buf.timeBuffer,
          datasets: [
            { label: "Tuổi mẫu IMU", data: buf.imu_age_ms, borderColor: "#f59e0b", yAxisID: "y", unit: "ms" },
            { label: "Chu kỳ vòng loop_dt", data: buf.loop_dt_ms, borderColor: "#10b981", yAxisID: "y", unit: "ms" },
            { label: "Lỗi SPI tích lũy", data: buf.imu_transfer_errors, borderColor: "#ef4444", yAxisID: "y1", unit: "lỗi" }
          ]
        },
        options: healthOpts
      });
    }
  }

  addPacket(p) {
    if (this.isPaused) return;

    // Xác định bộ đệm lịch sử tương ứng theo nguồn gói tin
    let targetMode = "real";
    if (p.source === "demo") {
      targetMode = "demo";
    } else if (p.source === "manual") {
      targetMode = "manual";
    } else if (p.source === "playback") {
      targetMode = "playback";
    }

    const buf = this.histories[targetMode];
    if (!buf) return;

    const rad2deg = 180.0 / Math.PI;
    const isDeg = this.angleUnit === "deg";

    // Trục thời gian: dùng t_ms từ MCU
    const t_ms_val = p.t_ms !== undefined && p.t_ms !== null ? Number(p.t_ms) : null;
    const t_sec = t_ms_val !== null ? (t_ms_val / 1000.0).toFixed(2) : (Date.now() / 1000 % 1000).toFixed(2);

    if (buf.t_ms.length && t_ms_val !== null) {
      const previous = [...buf.t_ms].reverse().find(v => v !== null);
      if (previous !== undefined && t_ms_val < previous) {
        // Reset or wrap of the MCU clock starts a new time segment.
        for (const key in buf) buf[key].length = 0;
        this.encoderBases[targetMode] = {};
      }
    }

    // Kiểm tra khoảng mất mẫu (dead time > 1000ms): nếu có, chèn điểm null để ngắt đường vẽ
    if (buf.t_ms.length > 0 && t_ms_val !== null) {
      const prev_t = buf.t_ms[buf.t_ms.length - 1];
      if (prev_t !== null && t_ms_val - prev_t > 1000) {
        // Chèn gap marker
        buf.timeBuffer.push("");
        buf.t_ms.push(null);
        for (const k in buf) {
          if (k !== "timeBuffer" && k !== "t_ms") {
            buf[k].push(null);
          }
        }
      }
    }

    buf.timeBuffer.push(t_sec);
    buf.t_ms.push(t_ms_val);

    const theta_val = p.theta !== null && p.theta !== undefined ? (isDeg ? p.theta * rad2deg : p.theta) : null;
    const theta_ref_val = p.theta_ref !== null && p.theta_ref !== undefined ? (isDeg ? p.theta_ref * rad2deg : p.theta_ref) : null;
    const omega_val = p.omega !== null && p.omega !== undefined ? (isDeg ? p.omega * rad2deg : p.omega) : null;
    const etheta_val = p.etheta !== null && p.etheta !== undefined ? (isDeg ? p.etheta * rad2deg : p.etheta) : null;

    const is_sat = p.pos_sat || p.bal_sat || p.duty_sat || p.run_state === "FALLEN";
    const sat_marker_val = is_sat ? (p.duty_l || 50) : null;

    buf.theta.push(theta_val !== null ? parseFloat(theta_val.toFixed(3)) : null);
    buf.theta_ref.push(theta_ref_val !== null ? parseFloat(theta_ref_val.toFixed(3)) : null);
    buf.omega.push(omega_val !== null ? parseFloat(omega_val.toFixed(3)) : null);
    buf.x.push(p.x ?? null);
    buf.x_ref.push(p.x_ref ?? null);
    buf.vx.push(p.vx ?? null);
    buf.wheel_l_speed.push(p.wheel_l_speed ?? null);
    buf.wheel_r_speed.push(p.wheel_r_speed ?? null);
    buf.ex.push(p.ex ?? null);
    buf.etheta.push(etheta_val !== null ? parseFloat(etheta_val.toFixed(3)) : null);
    buf.v_cmd_raw.push(p.v_cmd_raw ?? null);
    buf.v_cmd.push(p.v_cmd ?? null);
    buf.duty_l.push(p.duty_l ?? null);
    buf.duty_r.push(p.duty_r ?? null);
    buf.sat_markers.push(sat_marker_val);
    buf.accel_x.push(p.accel_x ?? null);
    buf.accel_y.push(p.accel_y ?? null);
    buf.accel_z.push(p.accel_z ?? null);
    buf.gyro_x.push(p.gyro_x ?? null);
    buf.gyro_y.push(p.gyro_y ?? null);
    buf.gyro_z.push(p.gyro_z ?? null);
    buf.enc_l_delta.push(p.enc_l_delta ?? null);
    buf.enc_r_delta.push(p.enc_r_delta ?? null);

    // Chuyển đổi số đếm encoder thành số hữu hạn cho đồ thị
    // Use an exact BigInt subtraction before converting the small relative count to Number.
    const relativeCount = (value, side) => {
      if (value === null || value === undefined) return null;
      try {
        const current = BigInt(value);
        const baseKey = side === "l" ? "_encBaseL" : "_encBaseR";
        const bases = this.encoderBases[targetMode];
        if (bases[baseKey] === undefined) bases[baseKey] = current;
        const delta = current - bases[baseKey];
        return delta <= BigInt(Number.MAX_SAFE_INTEGER) && delta >= BigInt(Number.MIN_SAFE_INTEGER) ? Number(delta) : null;
      } catch { return null; }
    };
    const encLNum = relativeCount(p.enc_l_count, "l");
    const encRNum = relativeCount(p.enc_r_count, "r");
    buf.enc_l_count.push(encLNum);
    buf.enc_r_count.push(encRNum);

    buf.imu_age_ms.push(p.imu_age_ms ?? null);
    buf.imu_transfer_errors.push(p.imu_transfer_errors ?? null);
    buf.loop_dt_ms.push(p.loop_dt_ms ?? null);
    buf.loop_exec_us.push(p.loop_exec_us ?? null);

    // CẮT TỈA CỬA SỔ DỰA TRÊN t_ms THỰC TẾ (KHÔNG DỰA TRÊN GIẢ ĐỊNH 25 MẪU/S)
    this.trimBufferByTime(buf);

    // Nếu gói thuộc chế độ đang hiển thị thì render cập nhật
    if (targetMode === this.activeMode) {
      this.scheduleRender();
    }
  }

  trimBufferByTime(buf) {
    if (buf.t_ms.length < 2) return;

    // Tính độ dài cửa sổ thời gian hiệu dụng (có tính cả zoomFactor)
    const effectiveWindowMs = 900000; // Retain enough history for zoom-out on the 300 s view.

    let latest_t = null;
    for (let i = buf.t_ms.length - 1; i >= 0; i--) {
      if (buf.t_ms[i] !== null) {
        latest_t = buf.t_ms[i];
        break;
      }
    }

    if (latest_t === null) return;

    // Giữ ít nhất 20 mẫu để đồ thị không bị giật
    while (buf.t_ms.length > 20) {
      const oldest_t = buf.t_ms[0];
      if (oldest_t !== null) {
        // Kiểm tra MCU reset/tràn thời gian
        if (latest_t < oldest_t - 5000) {
          // MCU reset: xóa phần cũ
          this.shiftBuffer(buf);
          continue;
        }

        const elapsed = latest_t - oldest_t;
        if (elapsed > effectiveWindowMs) {
          this.shiftBuffer(buf);
        } else {
          break;
        }
      } else {
        this.shiftBuffer(buf);
      }
    }
  }

  shiftBuffer(buf) {
    buf.timeBuffer.shift();
    for (const k in buf) {
      if (k !== "timeBuffer") {
        buf[k].shift();
      }
    }
  }

  scheduleRender() {
    if (this._renderScheduled) return;
    this._renderScheduled = true;
    requestAnimationFrame(() => {
      this._renderScheduled = false;
      const buf = this.activeBuffer;
      const latest = [...buf.t_ms].reverse().find(v => v !== null);
      for (const key in this.charts) {
        const chart = this.charts[key];
        if (chart && this.chartDataKeys[key]) {
          this.chartDataKeys[key].forEach((field, datasetIndex) => {
            if (!chart.data.datasets[datasetIndex]) return;
            chart.data.datasets[datasetIndex].data = buf[field].map((value, i) => ({
              x: buf.t_ms[i] === null ? (i ? buf.t_ms[i - 1] : 0) / 1000 : buf.t_ms[i] / 1000,
              y: value
            }));
          });
          if (latest !== undefined) {
            chart.options.scales.x.min = Math.max(0, (latest - this.windowSeconds * this.zoomFactor * 1000) / 1000);
            chart.options.scales.x.max = latest / 1000;
          }
        }
        if (chart && chart.canvas && chart.canvas.offsetParent !== null) {
          chart.update("none");
        }
      }
    });
  }

  setWindow(seconds) {
    this.windowSeconds = seconds;
    this.zoomFactor = 1.0; // Đặt lại zoom khi đổi cửa sổ thời gian
    this.scheduleRender();
  }

  // Chức năng Zoom in, Zoom out, Reset zoom
  zoomIn() {
    this.zoomFactor = Math.max(0.2, this.zoomFactor * 0.75); // phóng to (+25%)
    this.scheduleRender();
  }

  zoomOut() {
    this.zoomFactor = Math.min(3.0, this.zoomFactor * 1.33); // thu nhỏ
    this.scheduleRender();
  }

  resetZoom() {
    this.zoomFactor = 1.0;
    this.scheduleRender();
  }

  setAngleUnit(unit) {
    if (this.angleUnit === unit) return;
    this.angleUnit = unit;
    const factor = unit === "deg" ? (180.0 / Math.PI) : (Math.PI / 180.0);

    // Quy đổi lại buffer góc của tất cả các lịch sử
    for (const m in this.histories) {
      const b = this.histories[m];
      for (let i = 0; i < b.theta.length; i++) {
        if (b.theta[i] !== null) b.theta[i] = parseFloat((b.theta[i] * factor).toFixed(3));
        if (b.theta_ref[i] !== null) b.theta_ref[i] = parseFloat((b.theta_ref[i] * factor).toFixed(3));
        if (b.omega[i] !== null) b.omega[i] = parseFloat((b.omega[i] * factor).toFixed(3));
        if (b.etheta[i] !== null) b.etheta[i] = parseFloat((b.etheta[i] * factor).toFixed(3));
      }
    }

    const unitStr = unit === "deg" ? "°" : "rad";
    const speedUnitStr = unit === "deg" ? "°/s" : "rad/s";

    if (this.charts.theta) {
      this.charts.theta.options.scales.y.title.text = `Góc nghiêng (${unitStr})`;
      this.charts.theta.data.datasets[0].unit = unitStr;
      this.charts.theta.data.datasets[1].unit = unitStr;
    }
    if (this.charts.omega) {
      this.charts.omega.options.scales.y.title.text = `Tốc độ nghiêng (${speedUnitStr})`;
      this.charts.omega.data.datasets[0].unit = speedUnitStr;
    }
    if (this.charts.errors) {
      this.charts.errors.options.scales.y1.title.text = `Sai số góc eθ (${unitStr})`;
      this.charts.errors.data.datasets[1].unit = unitStr;
    }

    this.scheduleRender();
  }

  togglePause() {
    this.isPaused = !this.isPaused;
    return this.isPaused;
  }

  clearHistory() {
    const buf = this.activeBuffer;
    this.encoderBases[this.activeMode] = {};
    buf.timeBuffer.length = 0;
    for (const k in buf) {
      if (k !== "timeBuffer") {
        buf[k].length = 0;
      }
    }
    this.scheduleRender();
  }
}

window.DashboardCharts = DashboardCharts;

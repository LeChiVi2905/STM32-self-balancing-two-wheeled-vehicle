/**
 * Bộ tạo dữ liệu Demo cho Web Dashboard Giám sát Xe Cân Bằng.
 * CHỈ DÙNG KIỂM TRA GIAO DIỆN (UI Test), không phải mô phỏng 25 luật Mamdani đã kiểm chứng.
 * Cung cấp luồng dữ liệu biến thiên thời gian thực có giới hạn, ổn định quanh điểm cân bằng.
 * Khi trạng thái FALLEN xảy ra, duty hai động cơ được ngắt ngay về 0%.
 */

class DemoGenerator {
  constructor(onPacketCallback) {
    this.onPacket = onPacketCallback;
    this.timer = null;
    this.intervalMs = 40; // ~25 Hz (phù hợp đề xuất 20-50 Hz)
    this.isRunning = false;

    // Trạng thái vật lý mô phỏng
    this.t_ms = 0;
    this.seq = 0;
    this.sim_time = 0; // giây

    // Trạng thái góc
    this.theta = 0.02; // rad (~1.15 độ lệch ban đầu)
    this.omega = 0.0;  // rad/s
    this.theta_ref = 0.0;

    // Trạng thái vị trí
    this.x = 0.0;      // m
    this.vx = 0.0;     // m/s
    this.x_ref = 0.0;

    // Trạng thái ngã
    this.isFallen = false;

    // Encoder tích lũy (dùng BigInt an toàn 64-bit)
    this.enc_l_accum = BigInt(1000000000);
    this.enc_r_accum = BigInt(1000000000);
    this.imu_samples = 0;
    this.spi_errors = 0;
  }

  start() {
    if (this.isRunning) return;
    this.isRunning = true;
    this.timer = setInterval(() => this.step(), this.intervalMs);
  }

  stop() {
    this.isRunning = false;
    if (this.timer) {
      clearInterval(this.timer);
      this.timer = null;
    }
  }

  reset() {
    this.t_ms = 0;
    this.seq = 0;
    this.sim_time = 0;
    this.theta = 0.02;
    this.omega = 0.0;
    this.theta_ref = 0.0;
    this.x = 0.0;
    this.vx = 0.0;
    this.x_ref = 0.0;
    this.isFallen = false;
    this.enc_l_accum = BigInt(1000000000);
    this.enc_r_accum = BigInt(1000000000);
  }

  triggerFall() {
    this.isFallen = true;
    this.theta = 0.75; // ~43 độ
    this.omega = 0.0;
  }

  injectPush(magnitudeRad = 0.04) {
    if (!this.isFallen) {
      this.theta += magnitudeRad;
    }
  }

  setStepPosition(xTarget = 0.15) {
    this.x_ref = xTarget;
  }

  step() {
    const dt = this.intervalMs / 1000.0;
    this.sim_time += dt;
    this.t_ms += this.intervalMs;
    this.seq += 1;
    this.imu_samples += 1;

    const cfg = window.configManager ? window.configManager.current : {
      pos_kp: 2.0, pos_kd: 2.0, pos_kout: 0.087,
      bal_kp: 5.0, bal_kd: 0.4, bal_kout: 12.0,
      vbus_assumed: 11.1, duty_test_limit_pct: 25.0,
      wheel_radius_l: 0.0325, enc_cpr_l: 1320
    };

    // Kiểm tra trạng thái ngã
    if (Math.abs(this.theta) > 0.6) {
      this.isFallen = true;
    }

    let run_state = "DEMO";
    let fault_code = null;
    let duty_l = 0;
    let duty_r = 0;
    let v_cmd = 0;
    let v_cmd_raw = 0;
    let dir = "stop";
    let pos_sat = false;
    let bal_sat = false;
    let duty_sat = false;
    let ex = 0;
    let etheta = 0;

    if (this.isFallen) {
      // Khi xe bị ngã (FALLEN): DUTY CẢ HAI MOTOR BẮT BUỘC VỀ 0%
      run_state = "FALLEN";
      fault_code = "ERR_FALL_DETECTED";
      duty_l = 0.0;
      duty_r = 0.0;
      v_cmd = 0.0;
      v_cmd_raw = 0.0;
      dir = "brake";
      this.omega = 0.0;
      this.vx = 0.0;
      ex = this.x_ref - this.x;
      etheta = this.theta_ref - this.theta;
    } else {
      // Thêm nhiễu nhẹ mô phỏng cảm biến
      const noise_theta = (Math.random() - 0.5) * 0.001;
      const noise_gyro = (Math.random() - 0.5) * 0.008;

      // VÒNG NGOÀI (Vị trí): e_x = x_ref - x
      ex = this.x_ref - this.x;
      const theta_ref_raw = (0.15 * ex) - (0.25 * this.vx);
      pos_sat = Math.abs(theta_ref_raw) > (cfg.theta_ref_limit_rad || 0.087);
      this.theta_ref = Math.max(-0.087, Math.min(0.087, theta_ref_raw));

      // VÒNG TRONG (Cân bằng):
      // Khi nghiêng về trước (theta > theta_ref), bánh phải đẩy tiến (v_cmd > 0) để khôi phục cân bằng.
      etheta = this.theta_ref - this.theta;
      v_cmd_raw = - (5.0 * etheta - 0.4 * this.omega); // = 5.0*(theta - theta_ref) + 0.4*omega
      bal_sat = Math.abs(v_cmd_raw) > (cfg.v_cmd_limit_v || 12.0);
      v_cmd = Math.max(-12.0, Math.min(12.0, v_cmd_raw));

      // Động cơ và Duty
      const duty_calc = (Math.abs(v_cmd) / 12.0) * 100.0;
      duty_sat = duty_calc > (cfg.duty_test_limit_pct || 25.0);
      const duty_applied = Math.min(duty_calc, cfg.duty_test_limit_pct || 25.0);

      dir = v_cmd >= 0 ? "forward" : "reverse";
      duty_l = duty_applied;
      duty_r = duty_applied;

      // Mô hình động học ổn định có phản hồi hồi phục
      const alpha = 12.0 * Math.sin(this.theta) - 4.5 * v_cmd - 3.0 * this.omega;
      this.omega += alpha * dt + noise_gyro;
      this.theta += this.omega * dt + noise_theta;

      const ax = 0.8 * v_cmd - 0.5 * this.vx;
      this.vx += ax * dt;
      this.x += this.vx * dt;
    }

    // Xung encoder (C = 1320 xung/vòng, R = 0.0325m)
    const meters_per_count = (2 * Math.PI * (cfg.wheel_radius_l || 0.0325)) / (cfg.enc_cpr_l || 1320);
    const delta_count = this.isFallen ? 0 : Math.round((this.vx * dt) / meters_per_count);
    this.enc_l_accum += BigInt(delta_count);
    this.enc_r_accum += BigInt(delta_count);

    // Cảm biến IMU giả lập
    const accel_x = Math.sin(this.theta) + (Math.random() - 0.5) * 0.01;
    const accel_y = (Math.random() - 0.5) * 0.005;
    const accel_z = Math.cos(this.theta) + (Math.random() - 0.5) * 0.01;
    const gyro_x = (Math.random() - 0.5) * 0.1;
    const gyro_y = (this.omega * 180.0 / Math.PI) + (Math.random() - 0.5) * 0.2;
    const gyro_z = (Math.random() - 0.5) * 0.1;

    const packet = {
      version: 1,
      seq: this.seq,
      t_ms: this.t_ms,
      source: "demo",
      imu_status: "READY",
      imu_who_am_i: 234, // 0xEA
      imu_samples: this.imu_samples,
      imu_transfer_errors: this.spi_errors,
      imu_age_ms: 1,
      accel_x: parseFloat(accel_x.toFixed(4)),
      accel_y: parseFloat(accel_y.toFixed(4)),
      accel_z: parseFloat(accel_z.toFixed(4)),
      gyro_x: parseFloat(gyro_x.toFixed(2)),
      gyro_y: parseFloat(gyro_y.toFixed(2)),
      gyro_z: parseFloat(gyro_z.toFixed(2)),
      enc_l_count: this.enc_l_accum.toString(),
      enc_r_count: this.enc_r_accum.toString(),
      enc_l_delta: delta_count,
      enc_r_delta: delta_count,
      wheel_l_pos: parseFloat(this.x.toFixed(4)),
      wheel_r_pos: parseFloat(this.x.toFixed(4)),
      wheel_l_speed: parseFloat(this.vx.toFixed(3)),
      wheel_r_speed: parseFloat(this.vx.toFixed(3)),
      theta: parseFloat(this.theta.toFixed(5)),
      theta_ref: parseFloat(this.theta_ref.toFixed(5)),
      theta_ref_raw: parseFloat(this.theta_ref.toFixed(5)),
      omega: parseFloat(this.omega.toFixed(4)),
      x: parseFloat(this.x.toFixed(4)),
      x_ref: parseFloat(this.x_ref.toFixed(4)),
      vx: parseFloat(this.vx.toFixed(3)),
      ex: parseFloat(ex.toFixed(4)),
      etheta: parseFloat(etheta.toFixed(5)),
      v_cmd: parseFloat(v_cmd.toFixed(2)),
      v_cmd_raw: parseFloat(v_cmd_raw.toFixed(2)),
      pos_sat: pos_sat,
      bal_sat: bal_sat,
      duty_sat: duty_sat,
      motor_l_dir: dir,
      motor_r_dir: dir,
      duty_l: parseFloat(duty_l.toFixed(1)),
      duty_r: parseFloat(duty_r.toFixed(1)),
      pwm_ch1: dir === "forward" ? duty_l : 0,
      pwm_ch2: dir === "reverse" ? duty_l : 0,
      pwm_ch3: dir === "forward" ? duty_r : 0,
      pwm_ch4: dir === "reverse" ? duty_r : 0,
      run_state: run_state,
      fault_code: fault_code,
      loop_dt_ms: 5.0,
      loop_exec_us: 845,
      deadline_miss: 0,
      vbus_assumed: cfg.vbus_assumed || 11.1,
      // Giá trị đo thực để null vì firmware chưa có cảm biến đo ADC
      vbus_meas: null,
      v5_meas: null,
      v3v3_meas: null,
      motor_l_current: null,
      motor_r_current: null,
      _meta: {
        source: "demo",
        certified: false,
        host_time: new Date().toLocaleTimeString() + "." + String(Date.now() % 1000).padStart(3, "0"),
        stats: {
          packets_received: this.seq,
          packets_lost: 0,
          packets_corrupted: 0,
          last_seq: this.seq,
          connected: true
        }
      }
    };

    if (this.onPacket) {
      this.onPacket(packet);
    }
  }
}

window.DemoGenerator = DemoGenerator;

/**
 * Quản lý cấu hình & tham số xe tự cân bằng (Lưu trữ localStorage trên PC)
 * Căn cứ: AGENT.md (mục 4), MONITORING_SIGNALS.md (mục B)
 * Lưu ý: Các gain lấy theo hồ sơ bàn giao, CHƯA đối chiếu trực tiếp với file FIS.
 */

const CONFIG_STORAGE_KEY = "XE_CAN_BANG_DASHBOARD_CONFIG_V1";

const DEFAULT_CONFIG = {
  // Tham chiếu thử nghiệm
  x_ref: 0.0,              // Vị trí đặt (m)
  theta_ref_bench: 0.0,    // Góc đặt thử bàn (độ) - chỉ dùng cho Demo/Nhập tay

  // Cơ khí và encoder
  wheel_radius_l: 0.0325,  // Bán kính bánh trái (m) - đường kính 65 mm
  wheel_radius_r: 0.0325,  // Bán kính bánh phải (m)
  enc_cpr_l: 1320,         // Xung encoder x4 trên 1 vòng trục ra bánh trái
  enc_cpr_r: 1320,         // Xung encoder x4 trên 1 vòng trục ra bánh phải
  enc_sign_l: 1,           // Dấu encoder trái (+1 hoặc -1)
  enc_sign_r: 1,           // Dấu encoder phải (+1 hoặc -1)

  // Cảm biến IMU & Ước lượng góc
  gyro_bias_y: 0.0,        // Độ lệch tĩnh gyro trục nghiêng (deg/s)
  theta_zero: 0.0,         // Góc offset tư thế thẳng đứng (độ)
  complementary_alpha: 0.98, // Hệ số lọc bổ sung (0.0 - 1.0)

  // Gain hai vòng Fuzzy theo hồ sơ (Chưa đối chiếu file FIS!)
  // Vòng ngoài: vị trí (e_x -> theta_ref)
  pos_kp: 2.0,
  pos_kd: 2.0,
  pos_kout: 0.087,         // rad

  // Vòng trong: cân bằng (e_theta -> V_a)
  bal_kp: 5.0,
  bal_kd: 0.4,
  bal_kout: 12.0,          // V

  // Giới hạn an toàn & Chuẩn hóa
  norm_input_limit: 1.0,   // Giới hạn đầu vào chuẩn hóa Fuzzy (±1)
  theta_ref_limit_rad: 0.087, // Giới hạn góc đặt (±0.087 rad ~ ±5.0 deg)
  v_cmd_limit_v: 12.0,     // Giới hạn điện áp lệnh (±12 V)
  duty_test_limit_pct: 25.0, // Giới hạn duty PWM an toàn khi thử bàn (%)

  // Nguồn giả định
  vbus_assumed: 11.1       // Điện áp danh định pin 3S (V) - Nhãn GIẢ ĐỊNH
};

class ConfigManager {
  constructor() {
    this.current = this.load();
  }

  load() {
    try {
      const stored = localStorage.getItem(CONFIG_STORAGE_KEY);
      if (stored) {
        const parsed = JSON.parse(stored);
        const merged = { ...DEFAULT_CONFIG, ...parsed };
        if (this.validate(merged).isValid) return merged;
        console.warn("Cấu hình đã lưu không hợp lệ; sử dụng giá trị mặc định.");
      }
    } catch (e) {
      console.warn("Không thể đọc cấu hình từ localStorage:", e);
    }
    return { ...DEFAULT_CONFIG };
  }

  /**
   * Xác thực toàn bộ giá trị cấu hình trước khi lưu.
   * Tuyệt đối không tự động chuyển ô trống thành 0.
   */
  validate(cfg) {
    const errors = {};

    const checkFinite = (key, name, min = -Infinity, max = Infinity) => {
      const val = cfg[key];
      if (val === undefined || val === null || val === "" || isNaN(val)) {
        errors[key] = `${name} không được để trống hoặc sai kiểu số.`;
      } else if (!Number.isFinite(val)) {
        errors[key] = `${name} phải là số hữu hạn.`;
      } else if (val < min || val > max) {
        errors[key] = `${name} phải nằm trong khoảng [${min}, ${max}].`;
      }
    };

    const checkPositive = (key, name) => {
      const val = cfg[key];
      if (val === undefined || val === null || val === "" || isNaN(val)) {
        errors[key] = `${name} không được để trống.`;
      } else if (!Number.isFinite(val) || val <= 0) {
        errors[key] = `${name} phải là số dương lớn hơn 0.`;
      }
    };

    checkFinite("x_ref", "Vị trí đặt x_ref", -10.0, 10.0);
    checkFinite("theta_ref_bench", "Góc đặt thử bàn", -45.0, 45.0);

    checkPositive("wheel_radius_l", "Bán kính bánh Trái (R_L)");
    checkPositive("wheel_radius_r", "Bán kính bánh Phải (R_R)");

    // Xung CPR phải là số nguyên > 0
    if (!Number.isInteger(cfg.enc_cpr_l) || cfg.enc_cpr_l <= 0) {
      errors["enc_cpr_l"] = "Số xung encoder Trái phải là số nguyên > 0.";
    }
    if (!Number.isInteger(cfg.enc_cpr_r) || cfg.enc_cpr_r <= 0) {
      errors["enc_cpr_r"] = "Số xung encoder Phải phải là số nguyên > 0.";
    }

    // Dấu encoder phải là +1 hoặc -1
    if (cfg.enc_sign_l !== 1 && cfg.enc_sign_l !== -1) {
      errors["enc_sign_l"] = "Dấu encoder Trái chỉ nhận giá trị +1 hoặc -1.";
    }
    if (cfg.enc_sign_r !== 1 && cfg.enc_sign_r !== -1) {
      errors["enc_sign_r"] = "Dấu encoder Phải chỉ nhận giá trị +1 hoặc -1.";
    }

    checkFinite("gyro_bias_y", "Gyro Bias Y", -50.0, 50.0);
    checkFinite("theta_zero", "Góc bù Zero", -45.0, 45.0);
    checkFinite("complementary_alpha", "Hệ số Alpha", 0.0, 1.0);

    checkPositive("pos_kp", "Gain Kp_pos");
    checkPositive("pos_kd", "Gain Kd_pos");
    checkPositive("pos_kout", "Gain Kout_pos");

    checkPositive("bal_kp", "Gain Kp_bal");
    checkPositive("bal_kd", "Gain Kd_bal");
    checkPositive("bal_kout", "Gain Kout_bal");

    checkPositive("norm_input_limit", "Giới hạn đầu vào chuẩn hóa");
    checkPositive("theta_ref_limit_rad", "Giới hạn góc đặt θ_ref");
    checkPositive("v_cmd_limit_v", "Giới hạn điện áp lệnh V_a");

    checkFinite("duty_test_limit_pct", "Giới hạn duty an toàn", 0.0, 100.0);
    checkPositive("vbus_assumed", "Điện áp danh định vbus_assumed");

    return {
      isValid: Object.keys(errors).length === 0,
      errors
    };
  }

  save(newConfig) {
    const validation = this.validate(newConfig);
    if (!validation.isValid) {
      return { success: false, errors: validation.errors };
    }

    this.current = { ...this.current, ...newConfig };
    try {
      localStorage.setItem(CONFIG_STORAGE_KEY, JSON.stringify(this.current));
      return { success: true };
    } catch (e) {
      console.error("Lỗi lưu localStorage:", e);
      return { success: false, error: e.message };
    }
  }

  reset() {
    this.current = { ...DEFAULT_CONFIG };
    try {
      localStorage.removeItem(CONFIG_STORAGE_KEY);
    } catch (e) {}
    return this.current;
  }
}

window.configManager = new ConfigManager();

/**
 * Quản lý ghi nhật ký, xuất CSV và phát lại (Replay) cho Web Monitor.
 * Đảm bảo:
 * - Schema hai chiều duy nhất: khôi phục 100% mọi trường khi xuất rồi nhập lại
 * - Chuẩn RFC 4180: xử lý BOM, dấu phẩy trong trường dữ liệu, dấu nháy kép, null, số 0
 * - Bảo vệ số nguyên 64-bit cho encoder (giữ nguyên chuỗi, không ép kiểu qua Number)
 * - Gán nhãn phát lại (Replay), tuyệt đối không mạo nhận dữ liệu Thiết bị thực
 */

// Định nghĩa schema trường CSV: [Tên cột CSV, Khóa packet, Kiểu dữ liệu]
// Kiểu dữ liệu: "int", "float", "string", "bool", "bigint_string"
const CSV_SCHEMA = [
  ["version", "version", "int"],
  ["t_ms", "t_ms", "int"],
  ["seq", "seq", "int"],
  ["source", "source", "string"],
  ["theta_rad", "theta", "float"],
  ["theta_deg", "_theta_deg", "calc_deg"],
  ["theta_ref_rad", "theta_ref", "float"],
  ["theta_ref_deg", "_theta_ref_deg", "calc_deg"],
  ["omega_rad_s", "omega", "float"],
  ["omega_deg_s", "_omega_deg", "calc_deg"],
  ["x_m", "x", "float"],
  ["x_ref_m", "x_ref", "float"],
  ["vx_m_s", "vx", "float"],
  ["ex_m", "ex", "float"],
  ["etheta_rad", "etheta", "float"],
  ["v_cmd_v", "v_cmd", "float"],
  ["v_cmd_raw_v", "v_cmd_raw", "float"],
  ["duty_l_pct", "duty_l", "float"],
  ["duty_r_pct", "duty_r", "float"],
  ["motor_l_dir", "motor_l_dir", "string"],
  ["motor_r_dir", "motor_r_dir", "string"],
  ["accel_x_g", "accel_x", "float"],
  ["accel_y_g", "accel_y", "float"],
  ["accel_z_g", "accel_z", "float"],
  ["gyro_x_dps", "gyro_x", "float"],
  ["gyro_y_dps", "gyro_y", "float"],
  ["gyro_z_dps", "gyro_z", "float"],
  ["enc_l_count", "enc_l_count", "bigint_string"],
  ["enc_r_count", "enc_r_count", "bigint_string"],
  ["enc_l_delta", "enc_l_delta", "int"],
  ["enc_r_delta", "enc_r_delta", "int"],
  ["wheel_l_pos_m", "wheel_l_pos", "float"],
  ["wheel_r_pos_m", "wheel_r_pos", "float"],
  ["wheel_l_speed_m_s", "wheel_l_speed", "float"],
  ["wheel_r_speed_m_s", "wheel_r_speed", "float"],
  ["imu_status", "imu_status", "string"],
  ["imu_who_am_i", "imu_who_am_i", "int"],
  ["imu_age_ms", "imu_age_ms", "int"],
  ["imu_transfer_errors", "imu_transfer_errors", "int"],
  ["imu_samples", "imu_samples", "int"],
  ["loop_dt_ms", "loop_dt_ms", "float"],
  ["loop_exec_us", "loop_exec_us", "float"],
  ["run_state", "run_state", "string"],
  ["fault_code", "fault_code", "string"],
  ["vbus_meas_v", "vbus_meas", "float"],
  ["vbus_assumed_v", "vbus_assumed", "float"],
  ["pos_sat", "pos_sat", "bool"],
  ["bal_sat", "bal_sat", "bool"],
  ["duty_sat", "duty_sat", "bool"]
];

class CsvManager {
  constructor(onReplayPacketCallback) {
    this.onReplayPacket = onReplayPacketCallback;
    this.isRecording = false;
    this.recordedPackets = [];
    this.startTime = null;

    // Trạng thái phát lại
    this.replayPackets = [];
    this.replayIndex = 0;
    this.isPlaying = false;
    this.replaySpeed = 1.0;
    this.replayTimer = null;
    this.onProgressCallback = null;
  }

  startRecording() {
    this.isRecording = true;
    this.recordedPackets = [];
    this.startTime = Date.now();
  }

  stopRecording() {
    this.isRecording = false;
    return this.recordedPackets.length;
  }

  recordPacket(packet) {
    if (!this.isRecording) return;
    if (this.recordedPackets.length >= 50000) {
      this.isRecording = false;
      alert("Đã đạt giới hạn bộ nhớ ghi log (50.000 mẫu). Tự động dừng ghi.");
      return;
    }
    // Sao chép gói để lưu trữ bất biến
    this.recordedPackets.push({ ...packet });
  }

  /**
   * Escape trường dữ liệu theo RFC 4180
   */
  static escapeField(val) {
    if (val === null || val === undefined) return "";
    const str = String(val);
    if (str.includes(",") || str.includes('"') || str.includes("\n") || str.includes("\r")) {
      return '"' + str.replace(/"/g, '""') + '"';
    }
    return str;
  }

  /**
   * Phân tích một dòng CSV theo RFC 4180 (xử lý dấu nháy kép, dấu phẩy bên trong nháy)
   */
  static parseLine(line) {
    const result = [];
    let cur = "";
    let inQuotes = false;
    for (let i = 0; i < line.length; i++) {
      const c = line[i];
      if (inQuotes) {
        if (c === '"') {
          if (i + 1 < line.length && line[i + 1] === '"') {
            cur += '"';
            i++;
          } else {
            inQuotes = false;
          }
        } else {
          cur += c;
        }
      } else {
        if (c === '"') {
          inQuotes = true;
        } else if (c === ',') {
          result.push(cur);
          cur = "";
        } else {
          cur += c;
        }
      }
    }
    result.push(cur);
    return result;
  }

  // Split records only on newlines outside quoted fields (RFC 4180).
  static parseRecords(text) {
    const records = [];
    let record = "", quoted = false;
    for (let i = 0; i < text.length; i++) {
      const c = text[i];
      if (c === '"') {
        if (quoted && text[i + 1] === '"') { record += '""'; i++; continue; }
        quoted = !quoted;
      }
      if ((c === '\n' || c === '\r') && !quoted) {
        if (record.trim()) records.push(record);
        record = "";
        if (c === '\r' && text[i + 1] === '\n') i++;
      } else record += c;
    }
    if (quoted) throw new Error("CSV có dấu nháy chưa đóng");
    if (record.trim()) records.push(record);
    return records;
  }

  exportCSV() {
    if (this.recordedPackets.length === 0) {
      alert("Chưa có dữ liệu nào được ghi!");
      return;
    }

    const headers = CSV_SCHEMA.map(col => col[0]);
    const lines = [headers.join(",")];

    for (const p of this.recordedPackets) {
      const row = [];
      for (const [csvCol, pktKey, type] of CSV_SCHEMA) {
        let val = null;

        if (type === "calc_deg") {
          // Trường quy đổi độ tính toán để người dùng mở Excel đọc dễ
          if (csvCol === "theta_deg" && p.theta !== null && p.theta !== undefined) {
            val = (p.theta * 180.0 / Math.PI).toFixed(4);
          } else if (csvCol === "theta_ref_deg" && p.theta_ref !== null && p.theta_ref !== undefined) {
            val = (p.theta_ref * 180.0 / Math.PI).toFixed(4);
          } else if (csvCol === "omega_deg_s" && p.omega !== null && p.omega !== undefined) {
            val = (p.omega * 180.0 / Math.PI).toFixed(3);
          }
        } else if (type === "bigint_string") {
          // Bắt buộc giữ chuỗi cho số đếm 64-bit
          val = p[pktKey] !== null && p[pktKey] !== undefined ? String(p[pktKey]) : "";
        } else {
          val = p[pktKey];
        }

        row.push(CsvManager.escapeField(val));
      }
      lines.push(row.join(","));
    }

    // Xuất UTF-8 BOM để Excel hiển thị đúng dấu tiếng Việt và ký tự đặc biệt
    const csvContent = "\uFEFF" + lines.join("\r\n");
    const blob = new Blob([csvContent], { type: "text/csv;charset=utf-8;" });
    const url = URL.createObjectURL(blob);
    const link = document.createElement("a");
    const timestamp = new Date().toISOString().replace(/[:.]/g, "-").slice(0, 19);
    link.setAttribute("href", url);
    link.setAttribute("download", `xe_can_bang_log_${timestamp}.csv`);
    document.body.appendChild(link);
    link.click();
    document.body.removeChild(link);
    URL.revokeObjectURL(url);
  }

  loadCSV(file, onLoaded) {
    const reader = new FileReader();
    reader.onload = (e) => {
      try {
        let text = e.target.result;
        // Bỏ BOM nếu có
        if (text.charCodeAt(0) === 0xFEFF) {
          text = text.slice(1);
        }

        const lines = CsvManager.parseRecords(text);
        if (lines.length < 2) {
          alert("Tệp CSV không chứa dữ liệu hợp lệ!");
          return;
        }

        const headerLine = lines[0];
        const headers = CsvManager.parseLine(headerLine).map(h => h.trim());

        // Tạo bản đồ vị trí cột
        const colMap = {};
        headers.forEach((h, idx) => {
          colMap[h] = idx;
        });

        const packets = [];

        for (let i = 1; i < lines.length; i++) {
          const cols = CsvManager.parseLine(lines[i]);
          if (cols.length < headers.length) continue;

          const obj = {
            source: "playback",
            _meta: {
              source: "replay",
              certified: false
            }
          };

          // Khôi phục đầy đủ từng trường theo CSV_SCHEMA
          for (const [csvCol, pktKey, type] of CSV_SCHEMA) {
            if (type === "calc_deg" || pktKey === "source") continue; // nguồn gốc CSV không được ghi đè nhãn Replay

            const idx = colMap[csvCol];
            if (idx === undefined) continue;

            const rawVal = cols[idx];
            if (rawVal === "" || rawVal === "null" || rawVal === "undefined") {
              obj[pktKey] = null;
            } else if (type === "bigint_string") {
              // Tuyệt đối giữ dạng chuỗi an toàn 64-bit
              obj[pktKey] = String(rawVal).trim();
            } else if (type === "int") {
              obj[pktKey] = parseInt(rawVal, 10);
            } else if (type === "float") {
              obj[pktKey] = parseFloat(rawVal);
            } else if (type === "bool") {
              obj[pktKey] = rawVal === "true" || rawVal === "1";
            } else {
              obj[pktKey] = rawVal;
            }
          }

          // Đảm bảo t_ms và seq hợp lệ
          if (obj.t_ms === null || obj.t_ms === undefined || isNaN(obj.t_ms)) {
            obj.t_ms = i * 40;
          }
          if (obj.seq === null || obj.seq === undefined || isNaN(obj.seq)) {
            obj.seq = i;
          }

          packets.push(obj);
        }

        this.replayPackets = packets;
        this.replayIndex = 0;
        if (onLoaded) onLoaded(packets.length);
      } catch (err) {
        alert("Lỗi khi đọc file CSV: " + err.message);
      }
    };
    reader.readAsText(file, "UTF-8");
  }

  startReplay(speed = 1.0, onProgress) {
    if (this.replayPackets.length === 0) {
      alert("Chưa nạp file CSV để phát lại!");
      return;
    }
    this.isPlaying = true;
    this.replaySpeed = speed;
    this.onProgressCallback = onProgress;
    this._playNext();
  }

  pauseReplay() {
    this.isPlaying = false;
    if (this.replayTimer) {
      clearTimeout(this.replayTimer);
      this.replayTimer = null;
    }
  }

  stopReplay() {
    this.pauseReplay();
    this.replayIndex = 0;
    if (this.onProgressCallback) {
      this.onProgressCallback(0, this.replayPackets.length);
    }
  }

  _playNext() {
    if (!this.isPlaying) return;
    if (this.replayIndex >= this.replayPackets.length) {
      this.isPlaying = false;
      this.replayIndex = 0;
      if (this.onProgressCallback) {
        this.onProgressCallback(this.replayPackets.length, this.replayPackets.length);
      }
      alert("Đã phát lại xong toàn bộ tệp CSV!");
      return;
    }

    const current = this.replayPackets[this.replayIndex];
    if (this.onReplayPacket) {
      this.onReplayPacket(current);
    }

    if (this.onProgressCallback) {
      this.onProgressCallback(this.replayIndex + 1, this.replayPackets.length);
    }

    let delay = 40;
    if (this.replayIndex + 1 < this.replayPackets.length) {
      const next = this.replayPackets[this.replayIndex + 1];
      if (next.t_ms !== null && current.t_ms !== null && next.t_ms > current.t_ms) {
        delay = (next.t_ms - current.t_ms) / this.replaySpeed;
        delay = Math.max(5, Math.min(delay, 500)); // giới hạn an toàn
      }
    }

    this.replayIndex++;
    this.replayTimer = setTimeout(() => this._playNext(), delay);
  }
}

window.CsvManager = CsvManager;
window.CSV_SCHEMA = CSV_SCHEMA;
CsvManager.SCHEMA = CSV_SCHEMA;

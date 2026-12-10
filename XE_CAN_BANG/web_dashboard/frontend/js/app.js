/**
 * Ứng dụng Quản lý Trung tâm (Main App Controller)
 * Điều khiển 3 chế độ: DEMO, NHẬP TAY, THIẾT BỊ THỰC
 * Quản lý WebSocket, phát hiện dữ liệu cũ/mất kết nối, xác thực gói MCU nghiêm ngặt,
 * Lựa chọn hiển thị đồ thị, Zoom thời gian, Form validation và Nhật ký.
 * TUYỆT ĐỐI KHÔNG DÙNG ICON/EMOJI TRANG TRÍ.
 */

class DashboardApp {
  constructor() {
    this.currentMode = "demo"; // "demo" | "manual" | "real"
    this.hasRealData = false;
    this.lastRealPacketTime = 0;
    this.staleCheckTimer = null;
    this.ws = null;
    this.wsConnected = false;
    this.wsUrl = `ws://${window.location.hostname || "127.0.0.1"}:8765`;

    // Khởi tạo các module con
    this.charts = new DashboardCharts();
    this.demoGen = new DemoGenerator((p) => this.handlePacket(p));
    this.csvMgr = new CsvManager((p) => this.handlePacket(p));

    // Thống kê phiên
    this.stats = {
      packets_received: 0,
      packets_lost: 0,
      packets_corrupted: 0,
      last_seq: null,
      last_t_ms: null,
      last_host_time: null,
      run_state: "—",
      fault_code: "—"
    };

    // Danh sách cấu hình đồ thị
    this.chartKeys = [
      "canvasTheta", "canvasOmega", "canvasPosition", "canvasSpeed",
      "canvasErrors", "canvasVoltage", "canvasDuty", "canvasAccel",
      "canvasGyro", "canvasEnc", "canvasEncCount", "canvasHealth"
    ];

    this.initUI();
    this.initChartSelector();
    this.discoverServerConfigAndConnectWS();
    this.setMode("demo"); // Mặc định ở chế độ Demo để người dùng kiểm tra ngay
    this.startStaleDataWatchdog();
  }

  /* ==================== KHỞI TẠO UI & SỰ KIỆN ==================== */
  initUI() {
    // 1. Chuyển đổi 3 Chế độ
    document.getElementById("btnModeDemo")?.addEventListener("click", () => this.setMode("demo"));
    document.getElementById("btnModeManual")?.addEventListener("click", () => this.setMode("manual"));
    document.getElementById("btnModeReal")?.addEventListener("click", () => this.setMode("real"));

    // 2. Chuyển Tab qua Sidebar
    const navItems = document.querySelectorAll(".nav-item");
    navItems.forEach(item => {
      item.addEventListener("click", () => {
        const target = item.getAttribute("data-tab");
        this.switchTab(target);
      });
      // Hỗ trợ bàn phím Enter/Space
      item.addEventListener("keydown", (e) => {
        if (e.key === "Enter" || e.key === " ") {
          e.preventDefault();
          const target = item.getAttribute("data-tab");
          this.switchTab(target);
        }
      });
    });

    // Nút toggle menu trên mobile
    document.getElementById("btnToggleSidebar")?.addEventListener("click", () => {
      const sidebar = document.getElementById("sidebarNav");
      if (sidebar) {
        sidebar.classList.toggle("open");
      }
    });

    // 3. Toolbar Đồ thị
    document.getElementById("btnChartPause")?.addEventListener("click", (e) => {
      const isPaused = this.charts.togglePause();
      const btn = e.currentTarget;
      btn.textContent = isPaused ? "Tiếp tục đồ thị" : "Tạm dừng đồ thị";
      btn.classList.toggle("paused", isPaused);
    });

    document.getElementById("btnChartClear")?.addEventListener("click", () => {
      this.charts.clearHistory();
    });

    // Zoom controls
    document.getElementById("btnZoomIn")?.addEventListener("click", () => {
      this.charts.zoomIn();
    });
    document.getElementById("btnZoomOut")?.addEventListener("click", () => {
      this.charts.zoomOut();
    });
    document.getElementById("btnZoomReset")?.addEventListener("click", () => {
      this.charts.resetZoom();
    });

    // Cửa sổ thời gian đồ thị
    const winBtns = document.querySelectorAll(".btn-win");
    winBtns.forEach(btn => {
      btn.addEventListener("click", () => {
        winBtns.forEach(b => b.classList.remove("active"));
        btn.classList.add("active");
        const sec = parseInt(btn.getAttribute("data-sec") || "30", 10);
        this.charts.setWindow(sec);
      });
    });

    // Đơn vị góc
    const unitBtns = document.querySelectorAll(".btn-unit");
    unitBtns.forEach(btn => {
      btn.addEventListener("click", () => {
        unitBtns.forEach(b => b.classList.remove("active"));
        btn.classList.add("active");
        const unit = btn.getAttribute("data-unit") || "deg";
        this.charts.setAngleUnit(unit);
      });
    });

    // 4. Form Cấu hình
    this.loadConfigToForm();
    document.getElementById("btnSaveConfig")?.addEventListener("click", () => this.saveFormConfig());
    document.getElementById("btnResetConfig")?.addEventListener("click", () => {
      if (confirm("Khôi phục tất cả cấu hình về mặc định ban đầu?")) {
        window.configManager.reset();
        this.loadConfigToForm();
        this.clearFormErrors();
        alert("Đã khôi phục cấu hình mặc định.");
      }
    });

    // 5. Kết nối Serial & Quét cổng
    document.getElementById("btnScanPorts")?.addEventListener("click", () => this.scanPorts());
    document.getElementById("btnConnectSerial")?.addEventListener("click", () => this.connectSerial());
    document.getElementById("btnDisconnectSerial")?.addEventListener("click", () => this.disconnectSerial());

    // 6. Ghi & Xuất CSV
    document.getElementById("btnStartLog")?.addEventListener("click", () => {
      this.csvMgr.startRecording();
      document.getElementById("btnStartLog").style.display = "none";
      document.getElementById("btnStopLog").style.display = "inline-flex";
      document.getElementById("logStatusBadge").textContent = "ĐANG GHI NHẬT KÝ";
      document.getElementById("logStatusBadge").className = "status-pill log-recording";
    });

    document.getElementById("btnStopLog")?.addEventListener("click", () => {
      const count = this.csvMgr.stopRecording();
      document.getElementById("btnStartLog").style.display = "inline-flex";
      document.getElementById("btnStopLog").style.display = "none";
      document.getElementById("logStatusBadge").textContent = `Đã ghi ${count} mẫu`;
      document.getElementById("logStatusBadge").className = "status-pill";
    });

    document.getElementById("btnExportCSV")?.addEventListener("click", () => {
      this.csvMgr.exportCSV();
    });

    // Nạp CSV phát lại
    document.getElementById("inputCsvFile")?.addEventListener("change", (e) => {
      const file = e.target.files[0];
      if (file) {
        this.csvMgr.loadCSV(file, (count) => {
          document.getElementById("csvFileInfo").textContent = `Đã nạp ${count} mẫu từ "${file.name}"`;
          document.getElementById("btnStartReplay").disabled = false;
        });
      }
    });

    document.getElementById("btnStartReplay")?.addEventListener("click", () => {
      const speed = parseFloat(document.getElementById("selectReplaySpeed").value || "1.0");
      this.setMode("manual");
      this.charts.setMode("playback");
      this.csvMgr.startReplay(speed, (idx, total) => {
        const pct = Math.round((idx / total) * 100);
        document.getElementById("replayProgressFill").style.width = pct + "%";
        document.getElementById("replayProgressText").textContent = `${idx}/${total} mẫu (${pct}%)`;
      });
    });

    document.getElementById("btnPauseReplay")?.addEventListener("click", () => this.csvMgr.pauseReplay());
    document.getElementById("btnStopReplay")?.addEventListener("click", () => this.csvMgr.stopReplay());

    // 7. Mẫu thử & Nhập tay thủ công
    document.getElementById("btnInjectManualSample")?.addEventListener("click", () => this.injectManualFormSample());
    document.getElementById("btnSendRawJson")?.addEventListener("click", () => this.sendRawJsonSample());

    // Các kịch bản có sẵn
    document.querySelectorAll(".btn-run-scenario").forEach(btn => {
      btn.addEventListener("click", (e) => {
        const sc = e.currentTarget.getAttribute("data-scenario");
        this.runScenario(sc);
      });
    });

    // Quét cổng COM khi tải trang
    this.scanPorts();
  }

  /* ==================== BẢNG CHỌN ĐỒ THỊ (MULTI-SELECT) ==================== */
  initChartSelector() {
    const STORAGE_KEY = "XE_CAN_BANG_DASHBOARD_CHART_SELECTION_V1";
    const DEFAULT_CHARTS = ["canvasTheta", "canvasOmega", "canvasPosition", "canvasDuty"];

    let saved = null;
    try {
      const str = localStorage.getItem(STORAGE_KEY);
      if (str) saved = JSON.parse(str);
    } catch (e) {}

    const activeSet = new Set(Array.isArray(saved) ? saved : DEFAULT_CHARTS);

    const applyVisibility = () => {
      let visibleCount = 0;
      this.chartKeys.forEach(id => {
        const isChecked = activeSet.has(id);
        const card = document.getElementById("card_" + id);
        const chk = document.querySelector(`.chk-chart[data-chart="${id}"]`);
        if (chk) chk.checked = isChecked;
        if (card) {
          card.style.display = isChecked ? "flex" : "none";
          if (isChecked) visibleCount++;
        }
      });

      // Nếu chỉ có đúng 1 đồ thị được hiển thị, cho nó chiếm full width
      const chartsContainer = document.querySelector(".charts-grid");
      if (chartsContainer) {
        if (visibleCount === 1) {
          chartsContainer.classList.add("single-chart-mode");
        } else {
          chartsContainer.classList.remove("single-chart-mode");
        }
      }

      this.charts.scheduleRender();
    };

    // Lắng nghe sự kiện checkbox
    document.querySelectorAll(".chk-chart").forEach(chk => {
      chk.addEventListener("change", (e) => {
        const chartId = e.target.getAttribute("data-chart");
        if (e.target.checked) {
          activeSet.add(chartId);
        } else {
          activeSet.delete(chartId);
        }
        try {
          localStorage.setItem(STORAGE_KEY, JSON.stringify(Array.from(activeSet)));
        } catch (err) {}
        applyVisibility();
      });
    });

    // Nút Chọn tất cả
    document.getElementById("btnSelectAllCharts")?.addEventListener("click", () => {
      this.chartKeys.forEach(k => activeSet.add(k));
      try {
        localStorage.setItem(STORAGE_KEY, JSON.stringify(Array.from(activeSet)));
      } catch (err) {}
      applyVisibility();
    });

    // Nút Bỏ chọn tất cả
    document.getElementById("btnDeselectAllCharts")?.addEventListener("click", () => {
      activeSet.clear();
      try {
        localStorage.setItem(STORAGE_KEY, JSON.stringify([]));
      } catch (err) {}
      applyVisibility();
    });

    // Nút Khôi phục mặc định
    document.getElementById("btnResetDefaultCharts")?.addEventListener("click", () => {
      activeSet.clear();
      DEFAULT_CHARTS.forEach(k => activeSet.add(k));
      try {
        localStorage.setItem(STORAGE_KEY, JSON.stringify(DEFAULT_CHARTS));
      } catch (err) {}
      applyVisibility();
    });

    applyVisibility();
  }

  /* ==================== QUẢN LÝ CHẾ ĐỘ (MODE) ==================== */
  setMode(mode) {
    this.currentMode = mode;
    this.charts.setMode(mode);

    // Cập nhật nút chọn chế độ
    const btnDemo = document.getElementById("btnModeDemo");
    const btnManual = document.getElementById("btnModeManual");
    const btnReal = document.getElementById("btnModeReal");
    const indicator = document.getElementById("modeIndicator");

    [btnDemo, btnManual, btnReal].forEach(b => b?.classList.remove("active", "mode-demo", "mode-manual", "mode-real"));

    if (mode === "demo") {
      btnDemo?.classList.add("active", "mode-demo");
      indicator.className = "mode-badge-indicator demo";
      indicator.textContent = "CHẾ ĐỘ DEMO: PHÁT DỮ LIỆU MẪU";
      this.demoGen.start();
      document.getElementById("realModeNoDataBanner").style.display = "none";
    } else if (mode === "manual") {
      btnManual?.classList.add("active", "mode-manual");
      indicator.className = "mode-badge-indicator manual";
      indicator.textContent = "CHẾ ĐỘ NHẬP TAY: TEST MẪU";
      this.demoGen.stop();
      document.getElementById("realModeNoDataBanner").style.display = "none";
    } else if (mode === "real") {
      btnReal?.classList.add("active", "mode-real");
      this.demoGen.stop();
      this.hasRealData = false;
      // Nếu chưa có gói tin thực nào trong phiên này, hiển thị ngay thông báo
      this.updateRealModeUI();
    }

    this.logTerminal(`Đã chuyển sang chế độ: ${mode.toUpperCase()}`, "info");
  }

  updateRealModeUI() {
    const indicator = document.getElementById("modeIndicator");
    const banner = document.getElementById("realModeNoDataBanner");

    if (!this.hasRealData) {
      indicator.className = "mode-badge-indicator real-nodata";
      indicator.textContent = "CHƯA CÓ DỮ LIỆU TỪ STM32";
      if (banner) banner.style.display = "flex";
      // Xóa tất cả các thẻ về trạng thái "—" để TUYỆT ĐỐI KHÔNG HIỂN THỊ SỐ CŨ
      this.clearCardsToMissing("Chưa kết nối");
    } else {
      // Kiểm tra xem dữ liệu có bị cũ không
      const now = Date.now();
      const ageMs = now - this.lastRealPacketTime;
      if (ageMs > 2500) {
        indicator.className = "mode-badge-indicator real-stale";
        indicator.textContent = "DỮ LIỆU ĐÃ CŨ (QUÁ HẠN > 2,5S)";
        if (banner) banner.style.display = "flex";
        this.clearCardsToMissing("Dữ liệu đã cũ");
      } else {
        indicator.className = "mode-badge-indicator real-connected";
        indicator.textContent = "THIẾT BỊ THỰC: ĐANG NHẬN DỮ LIỆU STM32";
        if (banner) banner.style.display = "none";
      }
    }
  }

  startStaleDataWatchdog() {
    if (this.staleCheckTimer) clearInterval(this.staleCheckTimer);
    this.staleCheckTimer = setInterval(() => {
      if (this.currentMode === "real") {
        this.updateRealModeUI();
      }
    }, 500);
  }

  clearCardsToMissing(badgeText = "Chưa kết nối") {
    const fields = [
      "val_theta", "val_theta_ref", "val_omega", "val_x", "val_x_ref", "val_vx",
      "val_motor_l", "val_motor_r", "val_imu_status", "val_run_state",
      "val_enc_l", "val_enc_r"
    ];
    fields.forEach(id => {
      const el = document.getElementById(id);
      if (el) el.textContent = "—";
    });
    // Đặt nhãn nguồn dữ liệu về Chưa kết nối hoặc Dữ liệu cũ
    document.querySelectorAll(".card-source-badge").forEach(b => {
      b.textContent = badgeText;
      b.className = "card-badge badge-unsupported card-source-badge";
    });
  }

  /* ==================== XỬ LÝ GÓI DỮ LIỆU ==================== */
  handlePacket(packet) {
    if (!packet || typeof packet !== "object") return;

    // QUY TẮC BẢO MẬT NGHIÊM NGẶT:
    // Chế độ Thiết bị thực (real) CHỈ nhận gói tin do backend chứng thực từ serial
    if (this.currentMode === "real") {
      const isCertifiedMCU = packet.type === "mcu_telemetry" &&
                             packet._meta &&
                             packet._meta.source === "mcu" &&
                             packet._meta.certified === true;

      if (!isCertifiedMCU) {
        // Tuyệt đối không cho phép gói demo, manual, inject, replay hoặc uncertified hiển thị như dữ liệu MCU
        return;
      }

      this.hasRealData = true;
      this.lastRealPacketTime = Date.now();
      this.updateRealModeUI();
    }

    // Cập nhật thống kê truyền thông
    if (packet.seq !== undefined) this.stats.last_seq = packet.seq;
    if (packet.t_ms !== undefined) this.stats.last_t_ms = packet.t_ms;
    this.stats.packets_received++;
    if (packet.run_state) this.stats.run_state = packet.run_state;
    if (packet.fault_code !== undefined && packet.fault_code !== null) {
      this.stats.fault_code = String(packet.fault_code);
    }

    if (packet._meta && packet._meta.stats) {
      this.stats.packets_lost = packet._meta.stats.packets_lost || 0;
      this.stats.packets_corrupted = packet._meta.stats.packets_corrupted || 0;
    }

    // 1. Cập nhật các thẻ Tổng quan
    this.updateOverviewCards(packet);

    // 2. Cập nhật Đồ thị thời gian thực
    this.charts.addPacket(packet);

    // 3. Ghi log nếu đang bật
    this.csvMgr.recordPacket(packet);

    // 4. Cập nhật bảng thống kê kết nối & nhật ký
    this.updateStatsTable(packet);
  }

  /* ==================== CẬP NHẬT THẺ TỔNG QUAN ==================== */
  updateOverviewCards(p) {
    const isDeg = this.charts.angleUnit === "deg";
    const rad2deg = 180.0 / Math.PI;

    const formatNum = (val, decimals = 3) => {
      if (val === null || val === undefined || isNaN(val)) return "—";
      return Number(val).toFixed(decimals);
    };

    let badgeClass = "badge-mcu";
    let badgeText = "Đo từ MCU";
    if (p.source === "demo") {
      badgeClass = "badge-demo";
      badgeText = "Giả lập";
    } else if (p.source === "manual") {
      badgeClass = "badge-manual";
      badgeText = "Nhập tay";
    } else if (p.source === "playback") {
      badgeClass = "badge-manual";
      badgeText = "Replay";
    }

    const setCard = (valId, text, badgeId, bText, bClass, subId, subText) => {
      const valEl = document.getElementById(valId);
      const bEl = document.getElementById(badgeId);
      const subEl = document.getElementById(subId);
      if (valEl) valEl.textContent = text;
      if (bEl) {
        bEl.textContent = bText;
        bEl.className = `card-badge ${bClass} card-source-badge`;
      }
      if (subEl && subText !== undefined) subEl.textContent = subText;
    };

    // 1. Góc theta
    if (p.theta !== null && p.theta !== undefined) {
      const theta_deg = p.theta * rad2deg;
      const displayVal = isDeg ? `${theta_deg.toFixed(2)}°` : `${Number(p.theta).toFixed(4)} rad`;
      const sub = isDeg ? `rad: ${Number(p.theta).toFixed(4)}` : `độ: ${theta_deg.toFixed(2)}°`;
      setCard("val_theta", displayVal, "badge_theta", badgeText, badgeClass, "sub_theta", sub);
    } else {
      setCard("val_theta", "—", "badge_theta", "Chưa nhận", "badge-unsupported", "sub_theta", "");
    }

    // 2. Góc đặt theta_ref
    if (p.theta_ref !== null && p.theta_ref !== undefined) {
      const t_deg = p.theta_ref * rad2deg;
      const displayVal = isDeg ? `${t_deg.toFixed(2)}°` : `${Number(p.theta_ref).toFixed(4)} rad`;
      setCard("val_theta_ref", displayVal, "badge_theta_ref", badgeText, badgeClass, "sub_theta_ref", `eθ: ${formatNum(p.etheta, 4)}`);
    } else {
      setCard("val_theta_ref", "—", "badge_theta_ref", "Chưa nhận", "badge-unsupported", "sub_theta_ref", "");
    }

    // 3. Tốc độ nghiêng omega
    if (p.omega !== null && p.omega !== undefined) {
      const o_deg = p.omega * rad2deg;
      const displayVal = isDeg ? `${o_deg.toFixed(1)} °/s` : `${Number(p.omega).toFixed(3)} rad/s`;
      setCard("val_omega", displayVal, "badge_omega", badgeText, badgeClass, "sub_omega", `rad/s: ${Number(p.omega).toFixed(3)}`);
    } else {
      setCard("val_omega", "—", "badge_omega", "Chưa nhận", "badge-unsupported", "sub_omega", "");
    }

    // 4. Vị trí x
    if (p.x !== null && p.x !== undefined) {
      setCard("val_x", `${formatNum(p.x, 3)} m`, "badge_x", badgeText, badgeClass, "sub_x", `x_ref: ${formatNum(p.x_ref, 3)} m`);
    } else {
      setCard("val_x", "—", "badge_x", "Chưa nhận", "badge-unsupported", "sub_x", "");
    }

    // 5. Vị trí đặt x_ref
    if (p.x_ref !== null && p.x_ref !== undefined) {
      setCard("val_x_ref", `${formatNum(p.x_ref, 3)} m`, "badge_x_ref", "Tham chiếu", "badge-manual", "sub_x_ref", `ex: ${formatNum(p.ex, 3)} m`);
    } else {
      setCard("val_x_ref", "—", "badge_x_ref", "Chưa nhận", "badge-unsupported", "sub_x_ref", "");
    }

    // 6. Vận tốc vx
    if (p.vx !== null && p.vx !== undefined) {
      setCard("val_vx", `${formatNum(p.vx, 3)} m/s`, "badge_vx", badgeText, badgeClass, "sub_vx", `v_L: ${formatNum(p.wheel_l_speed, 2)} | v_R: ${formatNum(p.wheel_r_speed, 2)}`);
    } else {
      setCard("val_vx", "—", "badge_vx", "Chưa nhận", "badge-unsupported", "sub_vx", "");
    }

    // 7. Động cơ Trái (duty_l)
    if (p.duty_l !== null && p.duty_l !== undefined) {
      const dirText = p.motor_l_dir || "stop";
      setCard("val_motor_l", `${formatNum(p.duty_l, 1)} %`, "badge_motor_l", badgeText, badgeClass, "sub_motor_l", `Chiều: ${dirText.toUpperCase()}`);
    } else {
      // Tuyệt đối không tự suy ra 0% khi thiếu trường
      setCard("val_motor_l", "—", "badge_motor_l", "Chưa nhận", "badge-unsupported", "sub_motor_l", "Chưa có dữ liệu duty");
    }

    // 8. Động cơ Phải (duty_r)
    if (p.duty_r !== null && p.duty_r !== undefined) {
      const dirText = p.motor_r_dir || "stop";
      setCard("val_motor_r", `${formatNum(p.duty_r, 1)} %`, "badge_motor_r", badgeText, badgeClass, "sub_motor_r", `Chiều: ${dirText.toUpperCase()}`);
    } else {
      setCard("val_motor_r", "—", "badge_motor_r", "Chưa nhận", "badge-unsupported", "sub_motor_r", "Chưa có dữ liệu duty");
    }

    // 9. Trạng thái IMU
    const imuStatus = p.imu_status || "—";
    const whoAmI = p.imu_who_am_i ? `0x${p.imu_who_am_i.toString(16).toUpperCase()}` : "—";
    const imuBadgeClass = p.imu_status === "READY" ? badgeClass : "badge-unsupported";
    setCard("val_imu_status", imuStatus, "badge_imu", badgeText, imuBadgeClass, "sub_imu", `ID: ${whoAmI} (0xEA) | Tuổi: ${p.imu_age_ms ?? "—"}ms`);

    // 10. Trạng thái Xe (run_state)
    const runState = p.run_state || "—";
    setCard("val_run_state", runState, "badge_run_state", "Trạng thái", runState === "FALLEN" ? "badge-unsupported" : "badge-calc", "sub_run_state", `FSM: ${runState}`);

    // 11. Encoder Trái & Phải (64-bit safe)
    const encL = p.enc_l_count !== undefined && p.enc_l_count !== null ? String(p.enc_l_count) : "—";
    const encR = p.enc_r_count !== undefined && p.enc_r_count !== null ? String(p.enc_r_count) : "—";
    setCard("val_enc_l", encL, "badge_enc_l", badgeText, badgeClass, "sub_enc_l", `Delta: ${p.enc_l_delta ?? "—"}`);
    setCard("val_enc_r", encR, "badge_enc_r", badgeText, badgeClass, "sub_enc_r", `Delta: ${p.enc_r_delta ?? "—"}`);
  }

  /* ==================== CẬP NHẬT BẢNG THỐNG KÊ KẾT NỐI & LOG ==================== */
  updateStatsTable(p) {
    const setT = (id, val) => {
      const el = document.getElementById(id);
      if (el) el.textContent = val ?? "—";
    };

    setT("stat_seq", p.seq);
    setT("stat_t_ms", p.t_ms !== undefined ? `${p.t_ms} ms` : "—");
    setT("stat_host_time", p._meta?.host_time || new Date().toLocaleTimeString());
    setT("stat_rx_count", this.stats.packets_received);
    setT("stat_lost_count", this.stats.packets_lost);
    setT("stat_corrupt_count", this.stats.packets_corrupted);
    setT("stat_age_ms", p.imu_age_ms !== undefined ? `${p.imu_age_ms} ms` : "—");
    setT("stat_run_state", p.run_state || "—");

    // fault_code: chỉ báo Không có lỗi khi thật sự là 0 hoặc rỗng
    let faultText = "—";
    if (p.fault_code !== undefined && p.fault_code !== null) {
      faultText = String(p.fault_code);
      if (faultText === "0" || faultText === "") faultText = "0 (Bình thường)";
    }
    setT("stat_fault_code", faultText);
  }

  /* ==================== TÌM KIẾM CẤU HÌNH SERVER & WEBSOCKET ==================== */
  discoverServerConfigAndConnectWS() {
    fetch("/api/config")
      .then(res => res.json())
      .then(cfg => {
        if (cfg && cfg.ws_url) {
          this.wsUrl = cfg.ws_url;
          this.logTerminal(`Đã lấy cấu hình từ server: WebSocket URL = ${this.wsUrl}`, "info");
        }
        this.initWebSocket();
      })
      .catch(e => {
        // Fallback tự động
        this.logTerminal(`Không thể lấy /api/config (${e.message}), sử dụng WebSocket mặc định: ${this.wsUrl}`, "warn");
        this.initWebSocket();
      });
  }

  initWebSocket() {
    this.logTerminal(`Đang kết nối WebSocket Hub tại ${this.wsUrl}...`, "info");

    try {
      this.ws = new WebSocket(this.wsUrl);

      this.ws.onopen = () => {
        this.wsConnected = true;
        this.updateWsPill(true);
        this.logTerminal("Đã kết nối WebSocket Hub thành công", "success");
      };

      this.ws.onclose = () => {
        this.wsConnected = false;
        this.updateWsPill(false);
        if (this.currentMode === "real") {
          this.hasRealData = false;
          this.updateRealModeUI();
        }
        this.logTerminal("WebSocket đã đóng. Tự động thử lại sau 2 giây...", "warn");
        setTimeout(() => this.initWebSocket(), 2000);
      };

      this.ws.onerror = (e) => {
        this.logTerminal("Lỗi kết nối WebSocket Hub", "error");
      };

      this.ws.onmessage = (event) => {
        try {
          const msg = JSON.parse(event.data);
          if (msg.type === "server_status") {
            this.handleServerStatus(msg.serial);
          } else if (msg.type === "ports_list") {
            this.renderPortsDropdown(msg.ports);
          } else if (msg.type === "connect_result") {
            if (msg.success) {
              this.logTerminal(`Đã kết nối thành công tới ${msg.port} (${msg.baud} baud)`, "success");
              this.updateSerialStatus(true, msg.port);
            } else {
              this.logTerminal(`Lỗi kết nối tới ${msg.port}: ${msg.error}`, "error");
              this.updateSerialStatus(false);
            }
          } else if (msg.type === "corrupted_packet") {
            this.stats.packets_corrupted++;
            this.logTerminal(`Gói tin lỗi: ${msg.error} (${msg.raw})`, "warn");
          } else if (msg.type === "connection_error") {
            this.logTerminal(`Lỗi Serial: ${msg.error}`, "error");
            this.updateSerialStatus(false);
            if (this.currentMode === "real") {
              this.hasRealData = false;
              this.updateRealModeUI();
            }
          } else {
            // Gói telemetry thông thường
            this.handlePacket(msg);
          }
        } catch (err) {
          this.logTerminal("Lỗi phân tích JSON từ server: " + err.message, "error");
        }
      };
    } catch (e) {
      console.error("Không thể tạo kết nối WebSocket:", e);
    }
  }

  updateWsPill(connected) {
    const dot = document.getElementById("wsStatusDot");
    const text = document.getElementById("wsStatusText");
    if (dot) dot.className = `status-dot ${connected ? "connected" : "disconnected"}`;
    if (text) text.textContent = connected ? "Hub: Online" : "Hub: Offline";
  }

  updateSerialStatus(connected, port) {
    if (!connected && this.currentMode === "real") {
      this.hasRealData = false;
      this.updateRealModeUI();
    }
    const dot = document.getElementById("serialStatusDot");
    const text = document.getElementById("serialStatusText");
    const badge = document.getElementById("serialConnBadge");

    if (dot) dot.className = `status-dot ${connected ? "connected" : "disconnected"}`;
    if (text) text.textContent = connected ? `Serial: ${port}` : "Serial: Đã ngắt";
    if (badge) {
      badge.textContent = connected ? `ĐÃ KẾT NỐI (${port})` : "CHƯA KẾT NỐI";
      badge.className = `status-pill ${connected ? "connected" : "disconnected"}`;
    }
  }

  handleServerStatus(serialStatus) {
    if (serialStatus && serialStatus.connected) {
      this.updateSerialStatus(true, serialStatus.port);
    } else {
      this.updateSerialStatus(false);
    }
  }

  /* ==================== ĐIỀU KHIỂN CỔNG SERIAL ==================== */
  scanPorts() {
    if (this.ws && this.wsConnected) {
      this.ws.send(JSON.stringify({ cmd: "list_ports" }));
    } else {
      fetch("/api/ports")
        .then(r => r.json())
        .then(d => {
          if (d.ports) this.renderPortsDropdown(d.ports);
        })
        .catch(e => console.warn("Lỗi fetch /api/ports:", e));
    }
  }

  renderPortsDropdown(ports) {
    const select = document.getElementById("selectComPort");
    if (!select) return;
    select.innerHTML = "";

    if (!ports || ports.length === 0) {
      const opt = document.createElement("option");
      opt.value = "";
      opt.textContent = "Không tìm thấy cổng COM";
      select.appendChild(opt);
      return;
    }

    ports.forEach(p => {
      const opt = document.createElement("option");
      opt.value = p.device;
      opt.textContent = `${p.device} - ${p.description}`;
      select.appendChild(opt);
    });
  }

  connectSerial() {
    const port = document.getElementById("selectComPort")?.value;
    const baud = parseInt(document.getElementById("selectBaudRate")?.value || "115200", 10);
    const autoReconnect = document.getElementById("chkAutoReconnect")?.checked ?? true;

    if (!port) {
      alert("Vui lòng chọn một cổng COM khả dụng!");
      return;
    }

    this.hasRealData = false;
    if (this.currentMode === "real") this.updateRealModeUI();

    this.logTerminal(`Đang yêu cầu kết nối tới ${port} (${baud} baud)...`, "info");
    if (this.ws && this.wsConnected) {
      this.ws.send(JSON.stringify({ cmd: "connect", port, baud, auto_reconnect: autoReconnect }));
    } else {
      fetch("/api/connect", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ port, baud, auto_reconnect: autoReconnect })
      })
        .then(r => r.json())
        .then(res => {
          if (res.success) {
            this.updateSerialStatus(true, port);
            this.logTerminal(`Đã kết nối thành công tới ${port}`, "success");
          } else {
            this.logTerminal(`Lỗi kết nối: ${res.error}`, "error");
          }
        });
    }
  }

  disconnectSerial() {
    this.logTerminal("Đang ngắt kết nối cổng Serial...", "info");
    if (this.ws && this.wsConnected) {
      this.ws.send(JSON.stringify({ cmd: "disconnect" }));
    } else {
      fetch("/api/disconnect", { method: "POST" })
        .then(r => r.json())
        .then(() => {
          this.updateSerialStatus(false);
          this.logTerminal("Đã ngắt kết nối Serial", "info");
        });
    }
  }

  /* ==================== QUẢN LÝ CẤU HÌNH & XÁC THỰC FORM ==================== */
  loadConfigToForm() {
    const cfg = window.configManager.current;
    const setV = (id, val) => {
      const el = document.getElementById(id);
      if (el) el.value = val;
    };

    setV("cfg_x_ref", cfg.x_ref);
    setV("cfg_theta_ref_bench", cfg.theta_ref_bench);
    setV("cfg_wheel_radius_l", cfg.wheel_radius_l);
    setV("cfg_wheel_radius_r", cfg.wheel_radius_r);
    setV("cfg_enc_cpr_l", cfg.enc_cpr_l);
    setV("cfg_enc_cpr_r", cfg.enc_cpr_r);
    setV("cfg_enc_sign_l", cfg.enc_sign_l);
    setV("cfg_enc_sign_r", cfg.enc_sign_r);
    setV("cfg_gyro_bias_y", cfg.gyro_bias_y);
    setV("cfg_theta_zero", cfg.theta_zero);
    setV("cfg_complementary_alpha", cfg.complementary_alpha);
    setV("cfg_pos_kp", cfg.pos_kp);
    setV("cfg_pos_kd", cfg.pos_kd);
    setV("cfg_pos_kout", cfg.pos_kout);
    setV("cfg_bal_kp", cfg.bal_kp);
    setV("cfg_bal_kd", cfg.bal_kd);
    setV("cfg_bal_kout", cfg.bal_kout);
    setV("cfg_norm_input_limit", cfg.norm_input_limit);
    setV("cfg_theta_ref_limit_rad", cfg.theta_ref_limit_rad);
    setV("cfg_v_cmd_limit_v", cfg.v_cmd_limit_v);
    setV("cfg_duty_test_limit_pct", cfg.duty_test_limit_pct);
    setV("cfg_vbus_assumed", cfg.vbus_assumed);
  }

  clearFormErrors() {
    document.querySelectorAll(".form-control-row input").forEach(input => {
      input.classList.remove("input-error");
    });
    document.querySelectorAll(".field-error").forEach(err => {
      err.remove();
    });
  }

  saveFormConfig() {
    this.clearFormErrors();

    // Đọc thô, KHÔNG tự ép ô trống về 0
    const getRawFloat = (id) => {
      const val = document.getElementById(id)?.value?.trim();
      return val === "" ? NaN : parseFloat(val);
    };

    const getRawInt = (id) => {
      const val = document.getElementById(id)?.value?.trim();
      return val === "" ? NaN : parseInt(val, 10);
    };

    const newCfg = {
      x_ref: getRawFloat("cfg_x_ref"),
      theta_ref_bench: getRawFloat("cfg_theta_ref_bench"),
      wheel_radius_l: getRawFloat("cfg_wheel_radius_l"),
      wheel_radius_r: getRawFloat("cfg_wheel_radius_r"),
      enc_cpr_l: getRawInt("cfg_enc_cpr_l"),
      enc_cpr_r: getRawInt("cfg_enc_cpr_r"),
      enc_sign_l: getRawInt("cfg_enc_sign_l"),
      enc_sign_r: getRawInt("cfg_enc_sign_r"),
      gyro_bias_y: getRawFloat("cfg_gyro_bias_y"),
      theta_zero: getRawFloat("cfg_theta_zero"),
      complementary_alpha: getRawFloat("cfg_complementary_alpha"),
      pos_kp: getRawFloat("cfg_pos_kp"),
      pos_kd: getRawFloat("cfg_pos_kd"),
      pos_kout: getRawFloat("cfg_pos_kout"),
      bal_kp: getRawFloat("cfg_bal_kp"),
      bal_kd: getRawFloat("cfg_bal_kd"),
      bal_kout: getRawFloat("cfg_bal_kout"),
      norm_input_limit: getRawFloat("cfg_norm_input_limit"),
      theta_ref_limit_rad: getRawFloat("cfg_theta_ref_limit_rad"),
      v_cmd_limit_v: getRawFloat("cfg_v_cmd_limit_v"),
      duty_test_limit_pct: getRawFloat("cfg_duty_test_limit_pct"),
      vbus_assumed: getRawFloat("cfg_vbus_assumed")
    };

    const res = window.configManager.save(newCfg);
    if (res.success) {
      alert("Đã lưu cấu hình thành công vào máy tính (localStorage)!");
      this.logTerminal("Đã lưu cấu hình tham số mới", "success");
    } else {
      // Hiển thị lỗi ngay bên dưới từng ô nhập
      const errors = res.errors || {};
      for (const key in errors) {
        const input = document.getElementById("cfg_" + key);
        if (input) {
          input.classList.add("input-error");
          const parentGroup = input.closest(".form-group");
          if (parentGroup) {
            const errDiv = document.createElement("div");
            errDiv.className = "field-error";
            errDiv.textContent = errors[key];
            parentGroup.appendChild(errDiv);
          }
        }
      }
      alert("Lỗi cấu hình: Vui lòng kiểm tra lại các ô nhập bị đánh dấu đỏ!");
    }
  }

  /* ==================== MẪU THỬ & NHẬP TAY ==================== */
  injectManualFormSample() {
    const getF = (id, def = 0) => {
      const v = document.getElementById(id)?.value?.trim();
      return v !== "" && !isNaN(Number(v)) ? parseFloat(v) : def;
    };

    const thetaVal = getF("manual_theta", 0.03);
    const thetaRefVal = getF("manual_theta_ref", 0.0);
    const xVal = getF("manual_x", 0.02);
    const xRefVal = getF("manual_x_ref", 0.0);

    const sample = {
      version: 1,
      seq: (this.stats.last_seq || 0) + 1,
      t_ms: (this.stats.last_t_ms || 0) + 40,
      source: "manual",
      theta: thetaVal,
      theta_ref: thetaRefVal,
      omega: getF("manual_omega", -0.05),
      x: xVal,
      x_ref: xRefVal,
      vx: getF("manual_vx", 0.01),
      ex: xRefVal - xVal,
      etheta: thetaRefVal - thetaVal,
      v_cmd: getF("manual_v_cmd", -2.5),
      v_cmd_raw: getF("manual_v_cmd", -2.5),
      duty_l: getF("manual_duty_l", 15),
      duty_r: getF("manual_duty_r", 15),
      motor_l_dir: document.getElementById("manual_dir_l")?.value || "forward",
      motor_r_dir: document.getElementById("manual_dir_r")?.value || "forward",
      accel_x: 0.02,
      accel_y: 0.0,
      accel_z: 0.99,
      gyro_x: 0.0,
      gyro_y: -2.8,
      gyro_z: 0.0,
      enc_l_count: document.getElementById("manual_enc_l")?.value || "1000",
      enc_r_count: document.getElementById("manual_enc_r")?.value || "1000",
      enc_l_delta: 5,
      enc_r_delta: 5,
      imu_status: document.getElementById("manual_imu_status")?.value || "READY",
      imu_who_am_i: 234,
      imu_age_ms: 1,
      run_state: document.getElementById("manual_run_state")?.value || "MANUAL_TEST",
      fault_code: document.getElementById("manual_fault_code")?.value || null,
      vbus_assumed: window.configManager.current.vbus_assumed || 11.1
    };

    this.setMode("manual");
    this.handlePacket(sample);
    this.logTerminal(`Đã phát 1 mẫu thủ công: theta=${sample.theta}, v_cmd=${sample.v_cmd}V`, "info");
  }

  sendRawJsonSample() {
    const raw = document.getElementById("txtRawJson")?.value?.trim();
    if (!raw) return;

    try {
      const obj = JSON.parse(raw);
      obj.source = "manual";
      this.setMode("manual");
      this.handlePacket(obj);
      this.logTerminal("Đã phát mẫu JSON thô thành công", "success");
    } catch (e) {
      alert("Cú pháp JSON không hợp lệ: " + e.message);
      this.logTerminal("Lỗi cú pháp JSON thô: " + e.message, "error");
    }
  }

  runScenario(type) {
    this.setMode("manual");
    this.logTerminal(`Bắt đầu chạy kịch bản thử nghiệm: ${type}`, "info");

    let count = 0;
    const maxSteps = 40;
    const interval = 50; // ms

    const runTimer = setInterval(() => {
      count++;
      const t = count * 0.05;
      let packet = {};

      if (type === "damped_osc") {
        // Dao động tắt dần
        const theta = 0.08 * Math.exp(-1.2 * t) * Math.cos(6.0 * t);
        const omega = -0.48 * Math.exp(-1.2 * t) * Math.sin(6.0 * t);
        packet = {
          theta: parseFloat(theta.toFixed(4)),
          theta_ref: 0.0,
          omega: parseFloat(omega.toFixed(4)),
          x: 0.0,
          vx: 0.0,
          v_cmd: parseFloat((5.0 * (-theta) - 0.4 * omega).toFixed(2)),
          duty_l: Math.min(25, Math.abs(theta) * 200),
          duty_r: Math.min(25, Math.abs(theta) * 200),
          run_state: "OSC_TEST"
        };
      } else if (type === "step_x") {
        // Bước vị trí 0.15m
        const target = 0.15;
        const x = target * (1 - Math.exp(-0.8 * t));
        const vx = target * 0.8 * Math.exp(-0.8 * t);
        const theta_ref = Math.max(-0.087, Math.min(0.087, 2.0 * (target - x) - 2.0 * vx));
        packet = {
          x: parseFloat(x.toFixed(4)),
          x_ref: target,
          vx: parseFloat(vx.toFixed(4)),
          theta: parseFloat((theta_ref * 0.8).toFixed(4)),
          theta_ref: parseFloat(theta_ref.toFixed(4)),
          v_cmd: 2.5,
          duty_l: 15.0,
          duty_r: 15.0,
          run_state: "STEP_X_TEST"
        };
      } else if (type === "voltage_sat") {
        // Bão hòa điện áp 12V
        packet = {
          theta: 0.12,
          theta_ref: 0.0,
          v_cmd_raw: 16.5,
          v_cmd: 12.0,
          bal_sat: true,
          duty_l: 25.0,
          duty_r: 25.0,
          duty_sat: true,
          run_state: "SATURATION_WARNING"
        };
      } else if (type === "fall_detect") {
        // Giả lập rơi xe: KHI FALLEN THÌ DUTY BẮT BUỘC = 0%
        const theta = 0.1 + t * 0.6;
        const isFallen = theta > 0.6;
        packet = {
          theta: parseFloat(theta.toFixed(3)),
          omega: 1.5,
          duty_l: isFallen ? 0 : 25,
          duty_r: isFallen ? 0 : 25,
          run_state: isFallen ? "FALLEN" : "TILT_TOO_HIGH",
          fault_code: isFallen ? "ERR_FALL_DETECTED" : null
        };
      }

      packet.source = "manual";
      packet.seq = (this.stats.last_seq || 0) + 1;
      packet.t_ms = (this.stats.last_t_ms || 0) + interval;
      packet.vbus_assumed = 11.1;
      this.handlePacket(packet);

      if (count >= maxSteps) {
        clearInterval(runTimer);
        this.logTerminal(`Đã hoàn thành kịch bản: ${type}`, "success");
      }
    }, interval);
  }

  /* ==================== TIỆN ÍCH CHUYỂN TAB ==================== */
  switchTab(tabId) {
    document.querySelectorAll(".nav-item").forEach(b => b.classList.remove("active"));
    document.querySelectorAll(".tab-pane").forEach(p => p.classList.remove("active"));

    const navItem = document.querySelector(`.nav-item[data-tab="${tabId}"]`);
    const pane = document.getElementById(tabId);
    if (navItem) navItem.classList.add("active");
    if (pane) pane.classList.add("active");

    // Đóng sidebar trên mobile nếu đang mở
    const sidebar = document.getElementById("sidebarNav");
    if (sidebar && window.innerWidth <= 860) {
      sidebar.classList.remove("open");
    }

    if (tabId === "tabCharts") {
      setTimeout(() => this.charts.scheduleRender(), 50);
    }
  }

  logTerminal(msg, level = "info") {
    const term = document.getElementById("logTerminal");
    if (!term) return;

    const timeStr = new Date().toLocaleTimeString();
    const entry = document.createElement("div");
    entry.className = `log-entry ${level}`;
    entry.textContent = `[${timeStr}] ${msg}`;
    term.appendChild(entry);

    while (term.children.length > 200) {
      term.removeChild(term.firstChild);
    }
    term.scrollTop = term.scrollHeight;
  }
}

window.DashboardApp = DashboardApp;

// Khởi chạy khi DOM sẵn sàng
document.addEventListener("DOMContentLoaded", () => {
  window.dashboardApp = new DashboardApp();
});

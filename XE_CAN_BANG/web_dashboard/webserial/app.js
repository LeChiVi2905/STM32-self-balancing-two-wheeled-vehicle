/* Bảng điều khiển xe cân bằng qua Web Serial (Chrome/Edge).
 * Nói chuyện trực tiếp với console USB CDC của firmware (robot.c):
 *   lệnh: status | cal | arm | disarm | stop | move <mm> | jog <l> <r> <s>
 *         tune [<err> <rate> <duty pm> <dead pm>] | trim [<mrad>] | trip | log on|off
 *   log:  "L t_ms pitch_mrad ref_mrad rate_mrads duty_pm x_mm" mỗi 20 ms
 */
"use strict";

const $ = (id) => document.getElementById(id);
const BAUD = 115200;
const SEND_GAP_MS = 60;
const MAX_TERM_LINES = 400;
const MAX_SAMPLES = 200000;

let port = null;
let reader = null;
let writer = null;
let readDone = Promise.resolve();
let connected = false;
let logOn = false;
let paused = false;
let lastUserCmdMs = 0;
let sendQueue = [];
let sending = false;
let history = [];
let historyIndex = 0;
let samples = [];            // {t, pitch, ref, rate, duty, x}
let firstT = null;
let lastMode = "";

/* ---------------- Terminal ---------------- */
function term(text, cls) {
  const el = $("term");
  const line = document.createElement("div");
  if (cls) line.className = cls;
  line.textContent = text;
  el.appendChild(line);
  while (el.childNodes.length > MAX_TERM_LINES) el.removeChild(el.firstChild);
  el.scrollTop = el.scrollHeight;
}

/* ---------------- Gửi lệnh ---------------- */
function enqueue(cmd, fromUser = true) {
  if (!connected) { term("Chưa kết nối cổng COM", "err"); return; }
  if (fromUser) lastUserCmdMs = Date.now();
  sendQueue.push(cmd);
  pumpQueue();
}

async function pumpQueue() {
  if (sending) return;
  sending = true;
  try {
    while (sendQueue.length && connected) {
      const cmd = sendQueue.shift();
      await writeLine(cmd);
      if (cmd !== "status") term("> " + cmd, "tx");
      await new Promise((r) => setTimeout(r, SEND_GAP_MS));
    }
  } finally {
    sending = false;
  }
}

async function writeLine(cmd) {
  if (!writer) return;
  try {
    await writer.write(new TextEncoder().encode(cmd + "\r\n"));
  } catch (e) {
    term("Lỗi gửi: " + e.message, "err");
  }
}

/* DISARM bỏ qua hàng đợi để đi ngay. */
async function disarmNow() {
  sendQueue = [];
  if (!connected) { term("Chưa kết nối cổng COM", "err"); return; }
  lastUserCmdMs = Date.now();
  await writeLine("disarm");
  term("> disarm", "tx");
}

/* ---------------- Kết nối ---------------- */
async function connect() {
  if (connected) { await disconnect(); return; }
  try {
    port = await navigator.serial.requestPort();
    await port.open({ baudRate: BAUD });
  } catch (e) {
    term("Không mở được cổng: " + e.message + " (đóng Serial Monitor của VS Code nếu đang mở COM)", "err");
    port = null;
    return;
  }
  writer = port.writable.getWriter();
  connected = true;
  setConnUi();
  term("Đã kết nối cổng COM", "ok");
  readDone = readLoop();
  enqueue("status", false);
  enqueue("tune", false);
  enqueue("ptune", false);
  enqueue("trim", false);
}

let closing = false;
async function disconnect() {
  if (!port || closing) return;
  closing = true;
  connected = false;
  sendQueue = [];
  try { if (reader) await reader.cancel(); } catch (_) { /* ignore */ }
  try { await readDone; } catch (_) { /* ignore */ }   // reader lock released
  try { if (writer) { writer.releaseLock(); } } catch (_) { /* ignore */ }
  try { if (port) await port.close(); } catch (_) { /* ignore */ }
  reader = writer = port = null;
  closing = false;
  logOn = false;
  setConnUi();
  term("Đã ngắt kết nối", "err");
}

async function readLoop() {
  const decoder = new TextDecoder();
  let buffer = "";
  while (port && port.readable && connected) {
    reader = port.readable.getReader();
    try {
      for (;;) {
        const { value, done } = await reader.read();
        if (done) break;
        buffer += decoder.decode(value, { stream: true });
        let nl;
        while ((nl = buffer.indexOf("\n")) >= 0) {
          const line = buffer.slice(0, nl).replace(/\r$/, "");
          buffer = buffer.slice(nl + 1);
          if (line) handleLine(line);
        }
        if (buffer.length > 4096) buffer = "";
      }
    } catch (e) {
      if (connected) term("Lỗi đọc: " + e.message, "err");
    } finally {
      reader.releaseLock();
      reader = null;
    }
    if (connected) {
      // Device lost while connected: close after this loop has fully returned.
      setTimeout(disconnect, 0);
      return;
    }
  }
}

/* ---------------- Phân tích dòng ---------------- */
const MODES = ["idle", "calibrating", "armed", "jogging", "fault"];

function kv(line) {
  const out = {};
  for (const tok of line.split(/\s+/)) {
    const i = tok.indexOf("=");
    if (i > 0) out[tok.slice(0, i)] = tok.slice(i + 1);
  }
  return out;
}

function handleLine(line) {
  const m = /^L (\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+) (-?\d+)$/.exec(line);
  if (m) {
    addSample(+m[1], +m[2], +m[3], +m[4], +m[5], +m[6]);
    if ($("showL").checked) term(line);
    return;
  }
  const first = line.split(" ")[0];
  if (MODES.includes(first) && line.includes("cfg=")) {
    updateStatus(first, kv(line));
    if (Date.now() - lastUserCmdMs < 1500) term(line);
    return;
  }
  if (first === "trip") { updateTrip(line); term(line); return; }
  if (first === "tune") { updateTune(kv(line)); term(line); return; }
  if (first === "ptune") { updatePtune(kv(line)); term(line); return; }
  if (first === "trim") {
    const v = kv(line).balance_mrad;
    if (v !== undefined) { $("trimMrad").value = v; }
    term(line);
    return;
  }
  if (line.startsWith("OK log on")) { logOn = true; setLogUi(); }
  if (line.startsWith("OK log off")) { logOn = false; setLogUi(); }
  term(line, line.startsWith("ERR") ? "err" : line.startsWith("OK") ? "ok" : "");
}

function setText(id, text, cls) {
  const el = $(id);
  el.textContent = text;
  el.className = "v" + (cls ? " " + cls : "");
}

function updateStatus(mode, s) {
  setText("sMode", mode, mode === "armed" ? "good" : mode === "fault" ? "bad" : "");
  setText("sCfgCal", `${s.cfg ?? "—"} / ${s.cal ?? "—"}`, s.cfg === "1" && s.cal === "1" ? "good" : "warn");
  setText("sFault", s.fault ?? "—", s.fault && s.fault !== "none" ? "bad" : "good");
  setText("sImu", `${s.imu === "1" ? "READY" : "st=" + (s.imu ?? "?")} id=${s.id ?? "?"}`, s.imu === "1" && s.id === "EA" ? "good" : "bad");
  setText("sPitch", s.pitch_mrad ?? "—");
  setText("sRef", s.ref_mrad ?? "—");
  setText("sX", `${s.x_mm ?? "—"} / ${s.target_mm ?? "—"}`);
  setText("sDuty", s.duty_pm ?? "—");
  setText("sEnc", s.enc ?? "—");
  setText("sAcc", s.a_mg ?? "—");
  setText("sGyro", s.g_dps10 ?? "—");
  setText("sSamples", `${s.n ?? "—"} / ${s.err ?? "—"}`, s.err && s.err !== "0" ? "bad" : "");

  const pill = $("modePill");
  pill.textContent = mode.toUpperCase();
  pill.className = "pill " + (mode === "armed" ? "armed" : mode === "fault" ? "fault" : "idle");

  const banner = $("faultBanner");
  if (mode === "fault") {
    banner.textContent = `Xe đang ở trạng thái lỗi: ${s.fault}. Bấm "trip" để xem chi tiết, rồi disarm và cal lại.`;
    banner.classList.remove("hidden");
    if (lastMode === "armed") enqueue("trip", false);
  } else {
    banner.classList.add("hidden");
  }
  lastMode = mode;
}

function updateTrip(line) {
  if (line.trim() === "trip none") { setText("rReason", "chưa có"); return; }
  const reason = line.split(/\s+/)[1];
  const s = kv(line);
  setText("rReason", reason, "bad");
  setText("rAfter", s.after_ms ?? "—");
  setText("rPitch", `${s.pitch_mrad ?? "—"} / ${s.ref_mrad ?? "—"}`);
  setText("rRate", s.rate_mrads ?? "—");
  const sat = s.peak_duty_pm && s.max_duty_pm && Math.abs(+s.peak_duty_pm) >= +s.max_duty_pm - 1;
  setText("rDuty", `${s.duty_pm ?? "—"} / ${s.peak_duty_pm ?? "—"} / ${s.max_duty_pm ?? "—"}`, sat ? "warn" : "");
  setText("rX", `${s.x_mm ?? "—"} / ${s.v_mmps ?? "—"}`);
}

function updateTune(s) {
  if (s.err_gain_x1000 === undefined) return;
  const err = +s.err_gain_x1000 / 1000;
  const rate = +s.rate_gain_x1000 / 1000;
  $("tErr").value = err;
  $("tRate").value = rate;
  $("tDuty").value = s.max_duty_pm;
  $("tDead").value = s.deadband_pm;
  $("tuneNow").textContent = `đang dùng: ${err} / ${rate} / ${s.max_duty_pm}‰ / ${s.deadband_pm}‰`;
}

function updatePtune(s) {
  if (s.err_gain_x1000 === undefined) return;
  const err = +s.err_gain_x1000 / 1000;
  const rate = +s.rate_gain_x1000 / 1000;
  $("pErr").value = err;
  $("pRate").value = rate;
  $("pOut").value = s.out_mrad;
  $("ptuneNow").textContent = `đang dùng: ${err} / ${rate} / ${s.out_mrad} mrad · giữ vị trí ${s.hold === "1" ? "BẬT" : "tắt"}`;
}

/* ---------------- Đồ thị ---------------- */
const charts = {};

function makeChart(id, title, series, unit) {
  const ctx = $(id).getContext("2d");
  return new Chart(ctx, {
    type: "line",
    data: {
      datasets: series.map(([label, color]) => ({
        label, data: [], borderColor: color, backgroundColor: color,
        borderWidth: 1.5, pointRadius: 0, tension: 0,
      })),
    },
    options: {
      animation: false, responsive: true, maintainAspectRatio: false, parsing: false,
      interaction: { mode: "nearest", intersect: false },
      plugins: {
        title: { display: true, text: title, color: "#94a3b8", font: { size: 12 } },
        legend: { labels: { color: "#cbd5e1", boxWidth: 12, font: { size: 11 } } },
      },
      scales: {
        x: { type: "linear", title: { display: true, text: "t (s)", color: "#64748b" },
             ticks: { color: "#64748b", maxTicksLimit: 8 }, grid: { color: "#1e293b" } },
        y: { title: { display: true, text: unit, color: "#64748b" },
             ticks: { color: "#64748b" }, grid: { color: "#26354a" } },
      },
    },
  });
}

function initCharts() {
  charts.pitch = makeChart("cPitch", "Góc nghiêng và góc đặt", [["pitch", "#38bdf8"], ["ref", "#f59e0b"]], "rad");
  charts.rate = makeChart("cRate", "Tốc độ góc", [["rate", "#a855f7"]], "rad/s");
  charts.duty = makeChart("cDuty", "Duty", [["duty", "#10b981"], ["+trần", "#ef4444"], ["−trần", "#ef4444"]], "‰");
  charts.x = makeChart("cX", "Vị trí", [["x", "#f472b6"]], "mm");
  charts.duty.data.datasets[1].borderDash = [4, 4];
  charts.duty.data.datasets[2].borderDash = [4, 4];
}

function addSample(t, pitch, ref, rate, duty, x) {
  if (firstT === null || t < firstT) { firstT = t; }
  samples.push({ t, pitch, ref, rate, duty, x });
  if (samples.length > MAX_SAMPLES) samples.splice(0, samples.length - MAX_SAMPLES);
}

/* Rút gọn điểm để vẽ: chia thành MAX_BUCKETS nhóm, mỗi nhóm giữ điểm nhỏ nhất và lớn nhất
 * (theo đúng thứ tự thời gian) nên đỉnh nhọn không bị mất khi xem cả lần chạy dài. */
const MAX_BUCKETS = 1500;
function series(key, k) {
  const n = samples.length;
  const out = [];
  const pt = (s) => ({ x: (s.t - firstT) / 1000, y: s[key] * k });
  if (n <= MAX_BUCKETS * 2) {
    for (let i = 0; i < n; i++) out.push(pt(samples[i]));
    return out;
  }
  const size = n / MAX_BUCKETS;
  for (let b = 0; b < MAX_BUCKETS; b++) {
    const i0 = Math.floor(b * size), i1 = Math.min(n, Math.floor((b + 1) * size));
    let lo = i0, hi = i0;
    for (let i = i0 + 1; i < i1; i++) {
      if (samples[i][key] < samples[lo][key]) lo = i;
      if (samples[i][key] > samples[hi][key]) hi = i;
    }
    if (lo === hi) out.push(pt(samples[lo]));
    else if (lo < hi) { out.push(pt(samples[lo])); out.push(pt(samples[hi])); }
    else { out.push(pt(samples[hi])); out.push(pt(samples[lo])); }
  }
  out.push(pt(samples[n - 1]));   // luôn có mẫu mới nhất
  return out;
}

let redrawErrorShown = false;
function redraw() {
  try {
    redrawInner();
  } catch (e) {
    if (!redrawErrorShown) { term("Lỗi vẽ đồ thị: " + e.message, "err"); redrawErrorShown = true; }
  }
}

function redrawInner() {
  $("logCount").textContent = `${samples.length} mẫu`;
  if (paused || samples.length === 0) return;
  // Trục t luôn bắt đầu ở 0 (mẫu đầu tiên) và kéo dài tới mẫu mới nhất.
  const tEnd = samples[samples.length - 1].t;
  const pts = (key, k = 1) => series(key, k);
  charts.pitch.data.datasets[0].data = pts("pitch", 0.001);   // mrad -> rad
  charts.pitch.data.datasets[1].data = pts("ref", 0.001);
  charts.rate.data.datasets[0].data = pts("rate", 0.001);     // mrad/s -> rad/s
  charts.duty.data.datasets[0].data = pts("duty");
  const cap = +$("tDuty").value || 0;
  const x0 = 0;
  const x1 = (tEnd - firstT) / 1000;
  charts.duty.data.datasets[1].data = [{ x: x0, y: cap }, { x: x1, y: cap }];
  charts.duty.data.datasets[2].data = [{ x: x0, y: -cap }, { x: x1, y: -cap }];
  charts.x.data.datasets[0].data = pts("x");
  for (const c of Object.values(charts)) {
    c.options.scales.x.min = 0;
    c.options.scales.x.max = x1;
    c.update("none");
  }
}

function downloadCsv() {
  if (!samples.length) { term("Chưa có mẫu log để tải", "err"); return; }
  const rows = ["t_ms,pitch_mrad,ref_mrad,rate_mrads,duty_pm,x_mm"];
  for (const s of samples) rows.push(`${s.t},${s.pitch},${s.ref},${s.rate},${s.duty},${s.x}`);
  const blob = new Blob([rows.join("\n") + "\n"], { type: "text/csv" });
  const a = document.createElement("a");
  const stamp = new Date().toISOString().replace(/[:.]/g, "-").slice(0, 19);
  a.href = URL.createObjectURL(blob);
  a.download = `xe_can_bang_log_${stamp}.csv`;
  a.click();
  setTimeout(() => URL.revokeObjectURL(a.href), 1000);
}

/* ---------------- Giao diện ---------------- */
function setConnUi() {
  const pill = $("connPill");
  pill.textContent = connected ? "Đã kết nối" : "Chưa kết nối";
  pill.className = "pill " + (connected ? "on" : "off");
  $("btnConnect").textContent = connected ? "Ngắt kết nối" : "Kết nối COM";
  document.querySelectorAll("main button, #cmdForm button").forEach((b) => {
    const local = ["btnPause", "btnClear", "btnCsv"].includes(b.id);
    if (!local) b.disabled = !connected;
  });
  if (!connected) {
    $("modePill").textContent = "—";
    $("modePill").className = "pill";
  }
  setLogUi();
}

function setLogUi() {
  const b = $("btnLog");
  b.textContent = logOn ? "Tắt log" : "Bật log";
  b.classList.toggle("active", logOn);
}

function clampInput(id, lo, hi) {
  const v = Number($(id).value);
  if (!Number.isFinite(v) || v < lo || v > hi) {
    term(`Giá trị ${id} phải trong ${lo}..${hi}`, "err");
    return null;
  }
  return v;
}

function bind() {
  $("btnConnect").onclick = connect;
  $("btnDisarmTop").onclick = disarmNow;

  document.querySelectorAll("[data-cmd]").forEach((b) => {
    b.onclick = () => (b.dataset.cmd === "disarm" ? disarmNow() : enqueue(b.dataset.cmd));
  });
  document.querySelectorAll("[data-move]").forEach((b) => {
    b.onclick = () => enqueue("move " + b.dataset.move);
  });
  $("btnMove").onclick = () => {
    const mm = clampInput("moveMm", -1000, 1000);
    if (mm !== null) enqueue("move " + Math.round(mm));
  };
  $("btnLog").onclick = () => enqueue(logOn ? "log off" : "log on");

  $("btnTune").onclick = () => {
    const e = clampInput("tErr", 0.01, 30), r = clampInput("tRate", 0.01, 5);
    const d = clampInput("tDuty", 50, 800), z = clampInput("tDead", 0, 200);
    if ([e, r, d, z].includes(null)) return;
    enqueue(`tune ${e} ${r} ${Math.round(d)} ${Math.round(z)}`);
  };

  $("btnPtune").onclick = () => {
    const e = clampInput("pErr", 0, 20), r = clampInput("pRate", 0, 20), o = clampInput("pOut", 0, 87);
    if ([e, r, o].includes(null)) return;
    enqueue(`ptune ${e} ${r} ${Math.round(o)}`);
  };

  document.querySelectorAll("[data-trim]").forEach((b) => {
    b.onclick = () => {
      const v = Math.max(-87, Math.min(87, (Number($("trimMrad").value) || 0) + Number(b.dataset.trim)));
      $("trimMrad").value = v;
      enqueue("trim " + v);
    };
  });
  $("btnTrim").onclick = () => {
    const v = clampInput("trimMrad", -87, 87);
    if (v !== null) enqueue("trim " + Math.round(v));
  };

  $("btnJog").onclick = () => {
    const l = clampInput("jL", -300, 300), r = clampInput("jR", -300, 300), s = clampInput("jS", 1, 10);
    if ([l, r, s].includes(null)) return;
    if (Math.round(l) === 0 && Math.round(r) === 0) { term("Cần ít nhất một bánh khác 0", "err"); return; }
    enqueue(`jog ${Math.round(l)} ${Math.round(r)} ${Math.round(s)}`);
  };

  $("btnPause").onclick = () => {
    paused = !paused;
    $("btnPause").textContent = paused ? "Tiếp tục" : "Tạm dừng";
    $("btnPause").classList.toggle("active", paused);
  };
  $("btnClear").onclick = () => { samples = []; firstT = null; for (const c of Object.values(charts)) { c.data.datasets.forEach((d) => (d.data = [])); c.update("none"); } };
  $("btnCsv").onclick = downloadCsv;

  $("cmdForm").onsubmit = (ev) => {
    ev.preventDefault();
    const cmd = $("cmdInput").value.trim();
    if (!cmd) return;
    history.push(cmd);
    historyIndex = history.length;
    $("cmdInput").value = "";
    if (cmd === "disarm") disarmNow(); else enqueue(cmd);
  };
  $("cmdInput").addEventListener("keydown", (ev) => {
    if (ev.key === "ArrowUp" && historyIndex > 0) { historyIndex--; $("cmdInput").value = history[historyIndex]; ev.preventDefault(); }
    if (ev.key === "ArrowDown") { historyIndex = Math.min(history.length, historyIndex + 1); $("cmdInput").value = history[historyIndex] ?? ""; ev.preventDefault(); }
  });

  document.addEventListener("keydown", (ev) => {
    const tag = (ev.target.tagName || "").toLowerCase();
    const typing = tag === "input" || tag === "select" || tag === "textarea";
    if (ev.key === "Escape" || (ev.code === "Space" && !typing)) {
      ev.preventDefault();
      disarmNow();
    }
  });
}

function main() {
  if (!("serial" in navigator)) {
    $("unsupported").classList.remove("hidden");
    $("btnConnect").disabled = true;
  } else {
    navigator.serial.addEventListener("disconnect", (ev) => {
      if (port && ev.target === port) { term("Cáp USB bị rút", "err"); disconnect(); }
    });
  }
  initCharts();
  bind();
  setConnUi();
  setInterval(redraw, 100);
  setInterval(() => {
    if (connected && $("autoStatus").checked && !sendQueue.length && Date.now() - lastUserCmdMs > 400) {
      enqueue("status", false);
    }
  }, 1000);
  term("Mở trang bằng Chrome hoặc Edge, đóng Serial Monitor của VS Code, rồi bấm \"Kết nối COM\" và chọn cổng của BlackPill.");
}

main();

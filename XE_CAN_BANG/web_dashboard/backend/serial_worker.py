"""
Worker đọc và quản lý cổng Serial (UART / USB CDC) cho STM32F411 BlackPill.
Chịu trách nhiệm:
- Quét và liệt kê cổng COM
- Kết nối / ngắt kết nối / tự động kết nối lại an toàn (không tạo luồng trùng lặp)
- Đọc từng dòng JSON kết thúc bằng newline, giới hạn kích thước buffer/dòng
- Phân tích cú pháp JSON nghiêm ngặt, loại bỏ gói rỗng, sai schema hoặc sai kiểu
- Đếm số gói nhận, số gói mất (dựa trên seq và xử lý reset/tràn), số gói lỗi định dạng
- Bảo vệ số nguyên 64-bit cho encoder
- Gắn nhãn sự kiện mcu_telemetry và metadata chứng thực bởi backend
"""

import json
import logging
import math
import threading
import time
from datetime import datetime
from typing import Any, Callable, Dict, List, Optional

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    serial = None

logger = logging.getLogger("SerialWorker")

MAX_BUFFER_SIZE = 8192      # Giới hạn tối đa của bytearray đệm (8 KB) để tránh tràn RAM
MAX_LINE_LENGTH = 4096      # Chiều dài tối đa 1 dòng JSON từ STM32


class SerialManager:
    def __init__(self, on_packet_callback: Optional[Callable[[Dict[str, Any]], None]] = None):
        self.on_packet = on_packet_callback
        self.serial_port: Optional[Any] = None
        self.is_connected = False
        self.port_name = ""
        self.baud_rate = 115200
        self.auto_reconnect = True
        self._stop_event = threading.Event()
        self._thread: Optional[threading.Thread] = None
        self._reconnect_thread: Optional[threading.Thread] = None
        self._lock = threading.Lock()

        # Thống kê truyền thông
        self.stats = {
            "packets_received": 0,
            "packets_lost": 0,
            "packets_corrupted": 0,
            "last_seq": None,
            "last_t_ms": None,
            "last_rx_time": None,
            "last_error": None,
            "port": None,
            "baud": None,
            "connected": False
        }

    def list_ports(self) -> List[Dict[str, str]]:
        """Quét danh sách các cổng Serial trên máy."""
        if serial is None:
            return []
        ports = []
        try:
            for p in serial.tools.list_ports.comports():
                ports.append({
                    "device": p.device,
                    "description": p.description or "Không rõ",
                    "hwid": p.hwid or ""
                })
        except Exception as e:
            logger.error("Lỗi khi quét cổng COM: %s", e)
        return ports

    def connect(self, port: str, baud: int = 115200, auto_reconnect: bool = True) -> Dict[str, Any]:
        """Mở kết nối tới cổng Serial."""
        if serial is None:
            return {"success": False, "error": "Thư viện pyserial chưa được cài đặt"}

        with self._lock:
            if self.is_connected:
                self._disconnect_internal()

            self.port_name = port
            self.baud_rate = baud
            self.auto_reconnect = auto_reconnect
            self.stats["last_rx_time"] = None
            self.stats["last_seq"] = None
            self.stats["last_t_ms"] = None
            self._stop_event.clear()

            try:
                self.serial_port = serial.Serial(
                    port=port,
                    baudrate=baud,
                    bytesize=serial.EIGHTBITS,
                    parity=serial.PARITY_NONE,
                    stopbits=serial.STOPBITS_ONE,
                    timeout=0.5
                )
                self.is_connected = True
                self.stats["connected"] = True
                self.stats["port"] = port
                self.stats["baud"] = baud
                self.stats["last_error"] = None

                self._thread = threading.Thread(target=self._read_loop, name="SerialReaderThread", daemon=True)
                self._thread.start()
                logger.info("Đã kết nối cổng %s ở tốc độ %d baud", port, baud)
                return {"success": True, "port": port, "baud": baud}
            except Exception as e:
                err_msg = str(e)
                logger.error("Không thể mở cổng %s: %s", port, err_msg)
                self.stats["last_error"] = err_msg
                self.stats["connected"] = False
                self.is_connected = False
                return {"success": False, "error": err_msg}

    def disconnect(self) -> Dict[str, Any]:
        """Ngắt kết nối cổng Serial."""
        with self._lock:
            self.auto_reconnect = False
            self._disconnect_internal()
            return {"success": True}

    def _disconnect_internal(self):
        self._stop_event.set()
        if self.serial_port is not None:
            try:
                self.serial_port.close()
            except Exception:
                pass
            self.serial_port = None
        self.is_connected = False
        self.stats["connected"] = False
        self.stats["last_rx_time"] = None
        logger.info("Đã ngắt kết nối cổng Serial")

    def get_status(self) -> Dict[str, Any]:
        """Lấy trạng thái kết nối và số liệu thống kê gói tin."""
        with self._lock:
            age_ms = None
            if self.stats["last_rx_time"]:
                age_ms = int((time.time() - self.stats["last_rx_time"]) * 1000)
            return {
                "connected": self.is_connected,
                "port": self.port_name,
                "baud": self.baud_rate,
                "auto_reconnect": self.auto_reconnect,
                "stats": {
                    **self.stats,
                    "age_ms": age_ms
                }
            }

    def _read_loop(self):
        """Vòng lặp đọc dữ liệu dòng JSON từ cổng Serial."""
        buffer = bytearray()
        logger.info("Bắt đầu luồng đọc dữ liệu từ %s", self.port_name)

        while not self._stop_event.is_set():
            if not self.serial_port or not self.serial_port.is_open:
                break

            try:
                bytes_to_read = self.serial_port.in_waiting
                if bytes_to_read > 0:
                    raw = self.serial_port.read(bytes_to_read)
                    buffer.extend(raw)

                    # Kiểm tra giới hạn bộ đệm để tránh tràn RAM khi không có newline
                    if len(buffer) > MAX_BUFFER_SIZE:
                        logger.warning("Bộ đệm Serial vượt quá %d bytes mà không có ký tự newline. Đang xóa đệm...", MAX_BUFFER_SIZE)
                        self.stats["packets_corrupted"] += 1
                        self.stats["last_error"] = f"Bộ đệm vượt quá {MAX_BUFFER_SIZE} bytes (thiếu newline)"
                        if self.on_packet:
                            self.on_packet({
                                "type": "corrupted_packet",
                                "raw": "(buffer overflow - discarded)",
                                "error": "Thiếu newline, vượt quá giới hạn đệm",
                                "stats": self.get_status()["stats"]
                            })
                        buffer.clear()
                        continue

                    # Phân tích các dòng hoàn chỉnh (ngăn cách bởi \n)
                    while b"\n" in buffer:
                        line_bytes, _, remaining = buffer.partition(b"\n")
                        buffer = bytearray(remaining)

                        if len(line_bytes) > MAX_LINE_LENGTH:
                            self.stats["packets_corrupted"] += 1
                            self.stats["last_error"] = f"Dòng dữ liệu quá dài (> {MAX_LINE_LENGTH} bytes)"
                            if self.on_packet:
                                self.on_packet({
                                    "type": "corrupted_packet",
                                    "raw": "(dòng quá dài)",
                                    "error": "Vượt quá độ dài tối đa cho phép",
                                    "stats": self.get_status()["stats"]
                                })
                            continue

                        line_str = line_bytes.decode("utf-8", errors="replace").strip()
                        if line_str:
                            self._process_line(line_str)
                else:
                    time.sleep(0.005)
            except (serial.SerialException, OSError) as e:
                err_msg = f"Lỗi cổng serial ({self.port_name}): {e}"
                logger.warning(err_msg)
                self.stats["last_error"] = err_msg
                self.stats["packets_corrupted"] += 1
                self.is_connected = False
                self.stats["connected"] = False
                if self.on_packet:
                    self.on_packet({
                        "type": "connection_error",
                        "error": err_msg,
                        "stats": self.get_status()["stats"]
                    })
                break
            except Exception as e:
                logger.error("Lỗi không mong muốn trong read_loop: %s", e)
                time.sleep(0.02)

        # Xử lý tự động kết nối lại nếu bị ngắt đột ngột
        if not self._stop_event.is_set() and self.auto_reconnect:
            self._start_reconnect_thread()

    def _start_reconnect_thread(self):
        """Khởi động luồng reconnect an toàn, không tạo luồng trùng lặp."""
        with self._lock:
            if self._reconnect_thread and self._reconnect_thread.is_alive():
                return
            self._reconnect_thread = threading.Thread(
                target=self._handle_reconnect,
                name="SerialReconnectThread",
                daemon=True
            )
            self._reconnect_thread.start()

    def _process_line(self, raw_line: str):
        """Phân tích và xác thực nghiêm ngặt 1 dòng JSON từ STM32."""
        now_ts = time.time()
        now_str = datetime.now().strftime("%H:%M:%S.%f")[:-3]

        try:
            packet = json.loads(raw_line)
            if not isinstance(packet, dict):
                raise ValueError("JSON không phải là một Object")
        except Exception as e:
            self.stats["packets_corrupted"] += 1
            self.stats["last_error"] = f"JSON không hợp lệ: {raw_line[:60]}"
            if self.on_packet:
                self.on_packet({
                    "type": "corrupted_packet",
                    "raw": raw_line[:120],
                    "error": f"Lỗi cú pháp JSON: {e}",
                    "stats": self.get_status()["stats"]
                })
            return

        # 1. Loại bỏ gói JSON rỗng
        if not packet or len(packet) == 0:
            self.stats["packets_corrupted"] += 1
            self.stats["last_error"] = "Gói tin JSON rỗng {}"
            if self.on_packet:
                self.on_packet({
                    "type": "corrupted_packet",
                    "raw": raw_line[:60],
                    "error": "Gói tin JSON rỗng không chứa dữ liệu",
                    "stats": self.get_status()["stats"]
                })
            return

        # 2. Xác thực schema tối thiểu trước khi chứng nhận nguồn serial.
        version = packet.get("version")
        if type(version) is not int or version != 1:
            self.stats["packets_corrupted"] += 1
            self.stats["last_error"] = "version không hợp lệ"
            if self.on_packet:
                self.on_packet({"type": "corrupted_packet", "error": "Thiếu hoặc sai version (yêu cầu 1)", "raw": raw_line[:120], "stats": self.get_status()["stats"]})
            return
        seq = packet.get("seq")
        t_ms = packet.get("t_ms")

        if type(seq) is not int or seq < 0:
            self.stats["packets_corrupted"] += 1
            self.stats["last_error"] = f"Trường seq không hợp lệ: {seq}"
            if self.on_packet:
                self.on_packet({
                    "type": "corrupted_packet",
                    "raw": raw_line[:120],
                    "error": "Thiếu trường 'seq' hoặc seq không phải số nguyên không âm",
                    "stats": self.get_status()["stats"]
                })
            return

        if type(t_ms) not in (int, float) or t_ms < 0 or not math.isfinite(t_ms):
            self.stats["packets_corrupted"] += 1
            self.stats["last_error"] = f"Trường t_ms không hợp lệ: {t_ms}"
            if self.on_packet:
                self.on_packet({
                    "type": "corrupted_packet",
                    "raw": raw_line[:120],
                    "error": "Thiếu trường 't_ms' hoặc t_ms không phải số hữu hạn không âm",
                    "stats": self.get_status()["stats"]
                })
            return

        # 3. Kiểm tra các giá trị số khác: không chấp nhận NaN hoặc Infinity
        numeric_fields = {"theta", "theta_ref", "omega", "x", "x_ref", "vx", "ex", "etheta", "v_cmd", "v_cmd_raw", "duty_l", "duty_r", "accel_x", "accel_y", "accel_z", "gyro_x", "gyro_y", "gyro_z", "wheel_l_pos", "wheel_r_pos", "wheel_l_speed", "wheel_r_speed", "imu_age_ms", "imu_transfer_errors", "loop_dt_ms", "loop_exec_us", "vbus_meas", "vbus_assumed", "enc_l_delta", "enc_r_delta"}
        boolean_fields = {"pos_sat", "bal_sat", "duty_sat"}
        for k, v in list(packet.items()):
            if k in numeric_fields and v is not None and (type(v) not in (int, float) or not math.isfinite(v)):
                self.stats["packets_corrupted"] += 1
                self.stats["last_error"] = f"Trường {k} sai kiểu hoặc không hữu hạn"
                if self.on_packet:
                    self.on_packet({"type": "corrupted_packet", "error": self.stats["last_error"], "raw": raw_line[:120], "stats": self.get_status()["stats"]})
                return
            if k in boolean_fields and v is not None and type(v) is not bool:
                self.stats["packets_corrupted"] += 1
                self.stats["last_error"] = f"Trường {k} phải là boolean"
                if self.on_packet:
                    self.on_packet({"type": "corrupted_packet", "error": self.stats["last_error"], "raw": raw_line[:120], "stats": self.get_status()["stats"]})
                return
            if isinstance(v, float) and not math.isfinite(v):
                self.stats["packets_corrupted"] += 1
                self.stats["last_error"] = f"Trường {k} chứa giá trị số không hữu hạn (NaN/Inf)"
                if self.on_packet:
                    self.on_packet({
                        "type": "corrupted_packet",
                        "raw": raw_line[:120],
                        "error": f"Trường {k} chứa giá trị không hợp lệ (NaN hoặc Inf)",
                        "stats": self.get_status()["stats"]
                    })
                return

        # 4. Kiểm tra seq và xử lý mất gói / tràn số / MCU reset
        last_seq = self.stats["last_seq"]
        if last_seq is not None:
            diff = seq - last_seq
            if diff > 1:
                # Mất gói thông thường
                lost = diff - 1
                self.stats["packets_lost"] += lost
            elif diff < 0:
                # Kiểm tra trường hợp tràn bộ đếm 16-bit (65535 -> 0) hoặc 8-bit (255 -> 0)
                if last_seq > 65000 and seq < 1000:
                    lost = (65536 - last_seq) + seq - 1
                    if lost > 0:
                        self.stats["packets_lost"] += lost
                    logger.info("seq tràn 16-bit từ %d sang %d (mất %d gói)", last_seq, seq, max(0, lost))
                else:
                    logger.info("seq giảm từ %d xuống %d (MCU đã reset). Đặt lại mốc chuỗi.", last_seq, seq)
        self.stats["last_seq"] = seq

        self.stats["packets_received"] += 1
        self.stats["last_t_ms"] = t_ms
        self.stats["last_rx_time"] = now_ts

        # 5. Bảo vệ số nguyên 64-bit cho encoder đếm lớn trong JS
        if "enc_l_count" in packet and packet["enc_l_count"] is not None:
            packet["enc_l_count"] = str(packet["enc_l_count"])
        if "enc_r_count" in packet and packet["enc_r_count"] is not None:
            packet["enc_r_count"] = str(packet["enc_r_count"])

        # 6. Gắn loại sự kiện mcu_telemetry và metadata chứng thực bởi backend
        # Client không thể tự mạo nhận loại sự kiện này
        packet["source"] = "mcu"
        packet["type"] = "mcu_telemetry"
        packet["_meta"] = {
            "source": "mcu",
            "certified": True,
            "host_time": now_str,
            "host_ts": now_ts,
            "stats": {
                "packets_received": self.stats["packets_received"],
                "packets_lost": self.stats["packets_lost"],
                "packets_corrupted": self.stats["packets_corrupted"],
                "last_seq": self.stats["last_seq"],
                "connected": True
            }
        }

        if self.on_packet:
            self.on_packet(packet)

    def _handle_reconnect(self):
        """Cố gắng kết nối lại cổng serial khi bị rút cáp hoặc mất kết nối."""
        logger.info("Bắt đầu thử tự động kết nối lại cổng %s...", self.port_name)
        while not self._stop_event.is_set() and self.auto_reconnect:
            time.sleep(1.0)
            if self._stop_event.is_set():
                break
            ports = [p["device"] for p in self.list_ports()]
            if self.port_name in ports:
                res = self.connect(self.port_name, self.baud_rate, auto_reconnect=True)
                if res.get("success"):
                    logger.info("Đã tự động kết nối lại thành công tới %s", self.port_name)
                    if self.on_packet:
                        self.on_packet({
                            "type": "reconnected",
                            "port": self.port_name,
                            "stats": self.get_status()["stats"]
                        })
                    break

"""
Local Web Server & WebSocket Hub cho Web App Giám sát Xe Cân Bằng STM32F411.
Chỉ bind vào địa chỉ 127.0.0.1 (Bảo mật nội bộ máy tính).
- HTTP Server: Phục vụ frontend tĩnh và REST API cấu hình/cổng.
- WebSocket Server: Đẩy telemetry thời gian thực từ Serial hoặc kênh test tới trình duyệt.
- Hỗ trợ cấu hình cổng HTTP & WebSocket qua tham số dòng lệnh hoặc biến môi trường.
- Báo lỗi rõ ràng, thân thiện khi cổng bị ứng dụng khác chiếm dụng.
"""

import argparse
import asyncio
import json
import logging
import os
import socket
import sys
import threading
from datetime import datetime
from http.server import HTTPServer, SimpleHTTPRequestHandler
from pathlib import Path
from typing import Any, Dict, Optional, Set
from urllib.parse import urlparse

import websockets

from serial_worker import SerialManager

logging.basicConfig(
    level=logging.INFO,
    format="[%(asctime)s] [%(levelname)s] [%(name)s] %(message)s",
    datefmt="%H:%M:%S"
)
logger = logging.getLogger("DashboardServer")

HOST = "127.0.0.1"

# Thư mục gốc frontend
BASE_DIR = Path(__file__).resolve().parent.parent
FRONTEND_DIR = BASE_DIR / "frontend"

# Quản lý WebSocket clients
connected_clients: Set[Any] = set()
ws_loop: Optional[asyncio.AbstractEventLoop] = None
packet_queue: Optional[asyncio.Queue] = None

# Quản lý Serial
serial_mgr: Optional[SerialManager] = None

HTTP_PORT = 8000
WS_PORT = 8765


def on_serial_packet(data: Dict[str, Any]):
    """Callback nhận gói tin từ SerialManager (được gọi từ luồng đọc serial)."""
    if ws_loop and packet_queue:
        ws_loop.call_soon_threadsafe(packet_queue.put_nowait, data)


def is_port_available(port: int, host: str = "127.0.0.1") -> bool:
    """Kiểm tra cổng có đang rảnh hay bị chiếm."""
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        try:
            s.bind((host, port))
            return True
        except OSError:
            return False


class CustomHTTPHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=str(FRONTEND_DIR), **kwargs)

    def log_message(self, format, *args):
        # Giảm ồn log cho static file requests
        if args and len(args) > 0 and "/api/" in str(args[0]):
            logger.info("HTTP %s - %s", self.address_string(), format % args)

    def end_headers(self):
        # Thêm CORS và Cache-Control cho localhost
        self.send_header("Access-Control-Allow-Origin", f"http://127.0.0.1:{HTTP_PORT}")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.send_header("Cache-Control", "no-cache, no-store, must-revalidate")
        super().end_headers()

    def do_OPTIONS(self):
        self.send_response(200)
        self.end_headers()

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path

        if path == "/api/ports":
            ports = serial_mgr.list_ports() if serial_mgr else []
            self._send_json({"success": True, "ports": ports})
            return

        if path == "/api/status":
            status = serial_mgr.get_status() if serial_mgr else {"connected": False}
            self._send_json({"success": True, **status})
            return

        if path == "/api/config":
            self._send_json({
                "http_port": HTTP_PORT,
                "ws_port": WS_PORT,
                "ws_url": f"ws://127.0.0.1:{WS_PORT}"
            })
            return

        # Phục vụ file tĩnh
        super().do_GET()

    def do_POST(self):
        parsed = urlparse(self.path)
        path = parsed.path

        content_length = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(content_length) if content_length > 0 else b""
        payload = {}
        if body:
            try:
                payload = json.loads(body.decode("utf-8"))
            except Exception as e:
                self._send_json({"success": False, "error": f"JSON body không hợp lệ: {e}"}, status=400)
                return

        if path == "/api/connect":
            port = payload.get("port")
            baud = int(payload.get("baud", 115200))
            auto_reconnect = bool(payload.get("auto_reconnect", True))
            if not port:
                self._send_json({"success": False, "error": "Thiếu tham số 'port'"}, status=400)
                return
            res = serial_mgr.connect(port, baud, auto_reconnect) if serial_mgr else {"success": False}
            self._send_json(res)
            return

        if path == "/api/disconnect":
            res = serial_mgr.disconnect() if serial_mgr else {"success": False}
            self._send_json(res)
            return

        if path == "/api/inject":
            # Tiêm mẫu thủ công - Tuyệt đối không được gán nhãn là dữ liệu MCU thật
            data = payload.get("data", payload)
            if isinstance(data, dict):
                data["type"] = "injected_packet"
                data["_meta"] = {
                    "source": "inject",
                    "certified": False,
                    "host_time": datetime.now().strftime("%H:%M:%S.%f")[:-3]
                }
                on_serial_packet(data)
                self._send_json({"success": True, "message": "Đã tiêm dữ liệu thử (nhãn inject)"})
            else:
                self._send_json({"success": False, "error": "Dữ liệu tiêm phải là đối tượng JSON"}, status=400)
            return

        self._send_json({"success": False, "error": "Endpoint không tồn tại"}, status=404)

    def _send_json(self, data: Dict[str, Any], status: int = 200):
        body = json.dumps(data, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


async def ws_handler(websocket):
    """Xử lý kết nối WebSocket từ trình duyệt."""
    connected_clients.add(websocket)
    logger.info("Client WebSocket kết nối. Tổng client đang mở: %d", len(connected_clients))

    # Gửi trạng thái hiện thời ngay khi kết nối
    if serial_mgr:
        status_packet = {
            "type": "server_status",
            "serial": serial_mgr.get_status()
        }
        await websocket.send(json.dumps(status_packet))

    try:
        async for message in websocket:
            try:
                req = json.loads(message)
                cmd = req.get("cmd")
                if cmd == "list_ports":
                    ports = serial_mgr.list_ports() if serial_mgr else []
                    await websocket.send(json.dumps({"type": "ports_list", "ports": ports}))
                elif cmd == "connect":
                    port = req.get("port")
                    baud = int(req.get("baud", 115200))
                    auto_reconnect = bool(req.get("auto_reconnect", True))
                    res = serial_mgr.connect(port, baud, auto_reconnect) if serial_mgr else {"success": False}
                    await websocket.send(json.dumps({"type": "connect_result", **res}))
                elif cmd == "disconnect":
                    res = serial_mgr.disconnect() if serial_mgr else {"success": False}
                    await websocket.send(json.dumps({"type": "disconnect_result", **res}))
                elif cmd == "inject":
                    # Tiêm dữ liệu thử qua WebSocket - Nhãn rõ ràng là inject, không mạo danh MCU
                    data = req.get("data")
                    if isinstance(data, dict):
                        data["type"] = "injected_packet"
                        data["_meta"] = {
                            "source": "inject",
                            "certified": False,
                            "host_time": datetime.now().strftime("%H:%M:%S.%f")[:-3]
                        }
                        on_serial_packet(data)
                elif cmd == "ping":
                    await websocket.send(json.dumps({"type": "pong", "time": req.get("time")}))
            except Exception as e:
                logger.error("Lỗi xử lý tin nhắn từ client: %s", e)
    except websockets.exceptions.ConnectionClosed:
        pass
    finally:
        connected_clients.discard(websocket)
        logger.info("Client WebSocket ngắt kết nối. Còn lại: %d", len(connected_clients))


async def broadcast_loop():
    """Lấy dữ liệu từ packet_queue và broadcast cho tất cả WebSocket clients."""
    global packet_queue
    while True:
        try:
            packet = await packet_queue.get()
            if not connected_clients:
                continue

            msg = json.dumps(packet, ensure_ascii=False)
            dead_clients = set()
            for client in list(connected_clients):
                try:
                    await client.send(msg)
                except Exception:
                    dead_clients.add(client)
            connected_clients.difference_update(dead_clients)
        except asyncio.CancelledError:
            break
        except Exception as e:
            logger.error("Lỗi trong broadcast_loop: %s", e)


def run_http_server(httpd):
    logger.info("HTTP Server đang chạy tại http://%s:%d", HOST, HTTP_PORT)
    try:
        httpd.serve_forever()
    except Exception:
        pass


def parse_arguments():
    parser = argparse.ArgumentParser(description="Web Dashboard Server cho Xe Cân Bằng STM32F411")
    parser.add_argument("--http-port", type=int, default=int(os.environ.get("HTTP_PORT", 8000)),
                        help="Cổng phục vụ HTTP static & API (mặc định 8000)")
    parser.add_argument("--ws-port", type=int, default=int(os.environ.get("WS_PORT", 8765)),
                        help="Cổng phục vụ WebSocket Hub (mặc định 8765)")
    return parser.parse_args()


async def main():
    global ws_loop, packet_queue, serial_mgr, HTTP_PORT, WS_PORT

    args = parse_arguments()
    HTTP_PORT = args.http_port
    WS_PORT = args.ws_port

    # Kiểm tra cổng trước khi bind
    if not is_port_available(HTTP_PORT, HOST):
        print("\n" + "!" * 70)
        print(f"  [LỖI CỔNG HTTP]: Cổng {HTTP_PORT} đang bị ứng dụng khác chiếm dụng!")
        print("  Gợi ý khắc phục:")
        print(f"    1. Chạy với cổng khác: python server.py --http-port 8080 --ws-port {WS_PORT}")
        print("    2. Hoặc đặt biến môi trường: $env:HTTP_PORT=\"8080\"; python server.py")
        print("!" * 70 + "\n")
        sys.exit(1)

    if not is_port_available(WS_PORT, HOST):
        print("\n" + "!" * 70)
        print(f"  [LỖI CỔNG WEBSOCKET]: Cổng {WS_PORT} đang bị ứng dụng khác chiếm dụng!")
        print("  Gợi ý khắc phục:")
        print(f"    1. Chạy với cổng khác: python server.py --http-port {HTTP_PORT} --ws-port 8766")
        print("    2. Hoặc đặt biến môi trường: $env:WS_PORT=\"8766\"; python server.py")
        print("!" * 70 + "\n")
        sys.exit(1)

    ws_loop = asyncio.get_running_loop()
    packet_queue = asyncio.Queue()

    # Khởi tạo quản lý Serial
    serial_mgr = SerialManager(on_packet_callback=on_serial_packet)

    # Khởi động HTTP Server
    server_address = (HOST, HTTP_PORT)
    try:
        httpd = HTTPServer(server_address, CustomHTTPHandler)
    except OSError as e:
        logger.error("Không thể bind HTTP Server tới %s:%d: %s", HOST, HTTP_PORT, e)
        sys.exit(1)

    http_thread = threading.Thread(target=run_http_server, args=(httpd,), name="HTTPThread", daemon=True)
    http_thread.start()

    # Khởi động WebSocket Server
    logger.info("WebSocket Server đang lắng nghe tại ws://%s:%d", HOST, WS_PORT)
    try:
        ws_server = await websockets.serve(ws_handler, HOST, WS_PORT)
    except OSError as e:
        logger.error("Không thể bind WebSocket Server tới %s:%d: %s", HOST, WS_PORT, e)
        httpd.shutdown()
        sys.exit(1)

    broadcast_task = asyncio.create_task(broadcast_loop())
    print("\n" + "=" * 65)
    print("  HỆ THỐNG GIÁM SÁT XE CÂN BẰNG STM32F411 BLACKPILL")
    print(f"  URL Giao diện Web: http://{HOST}:{HTTP_PORT}")
    print(f"  WebSocket Hub:     ws://{HOST}:{WS_PORT}")
    print(f"  Bind địa chỉ:      {HOST} (CHỈ NỘI BỘ LOCALHOST)")
    print("  Nhấn Ctrl+C để dừng server.")
    print("=" * 65 + "\n")

    try:
        await asyncio.Future()  # Chạy mãi mãi
    except asyncio.CancelledError:
        pass
    finally:
        broadcast_task.cancel()
        ws_server.close()
        await ws_server.wait_closed()
        httpd.shutdown()
        if serial_mgr:
            serial_mgr.disconnect()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        logger.info("Đã nhận lệnh dừng (Ctrl+C). Đang tắt server...")
        sys.exit(0)

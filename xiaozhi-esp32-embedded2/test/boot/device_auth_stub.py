#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""IT-10 本地 stub 服务（20261109_device-http-auth · DeviceHttpAuthIT）。

模拟服务端最小语义（与 core/auth.py AuthManager 同款 HMAC）：
  POST /xiaozhi/ota/            → 签发设备 HMAC token（记录请求头）+ websocket 配置；
  GET  /xiaozhi/clock/today     → 捕获请求头并返回今日主题 JSON（断言主体）；
  GET  /xiaozhi/clock/download/xxx → 捕获下载请求（证明设备解析成功并继续下载链路）；
  TCP  5594                     → 最小 WebSocket 握手接受（让设备会话通道稳定，不发业务帧）。

所有请求头逐条写 <out_dir>/capture.jsonl（stub 自身不作判定，判定归 run_device_auth_ut.sh）。
端口纪律：默认 5593/5594（5590–5599 段，禁 5555/5557 与用户常驻端口）。
"""
import base64
import hashlib
import hmac as hmac_mod
import json
import os
import socket
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

AUTH_KEY = "it-auth-stub-secret"
HTTP_PORT = int(os.environ.get("STUB_HTTP_PORT", "5593"))
WS_PORT = int(os.environ.get("STUB_WS_PORT", "5594"))
OUT_DIR = sys.argv[1] if len(sys.argv) > 1 else "/tmp/device_auth_stub"


def capture(kind, handler):
    rec = {
        "ts": time.time(),
        "kind": kind,
        "path": getattr(handler, "path", ""),
        "headers": dict(getattr(handler, "headers", {})),
    }
    with open(os.path.join(OUT_DIR, "capture.jsonl"), "a") as f:
        f.write(json.dumps(rec, ensure_ascii=False) + "\n")
    return rec


def sign(client_id: str, device_id: str, ts: int) -> str:
    content = f"{client_id}|{device_id}|{ts}"
    sig = hmac_mod.new(
        AUTH_KEY.encode(), content.encode(), hashlib.sha256
    ).digest()
    return base64.urlsafe_b64encode(sig).decode().rstrip("=") + f".{ts}"


class Stub(BaseHTTPRequestHandler):
    def log_message(self, *a):  # 静默默认访问日志（判定走 capture.jsonl）
        pass

    def _send_json(self, obj, code=200):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0") or 0)
        if length:
            self.rfile.read(length)
        if self.path.startswith("/xiaozhi/ota/"):
            rec = capture("ota", self)
            mac = rec["headers"].get("Device-Id", "")
            token = sign(mac, mac, int(time.time()))
            self._send_json(
                {
                    "websocket": {
                        "url": f"ws://10.0.2.2:{WS_PORT}/xiaozhi/v1/",
                        "token": token,
                    },
                    "firmware": {"version": "0.0.0"},
                }
            )
        else:
            self._send_json({"ok": False, "code": "NOT_FOUND"}, 404)

    def do_GET(self):
        if self.path.startswith("/xiaozhi/clock/today"):
            capture("today", self)
            self._send_json(
                {
                    "success": True,
                    "code": "OK",
                    "clock_id": "stub-theme",
                    "url": f"http://10.0.2.2:{HTTP_PORT}/xiaozhi/clock/download/stub-theme",
                    "size_bytes": 4,
                }
            )
        elif self.path.startswith("/xiaozhi/clock/download/"):
            capture("download", self)
            self._send_json({"ok": False, "code": "NO_THEME_FILE"})  # 下载失败走 AC-17 语义
        else:
            self._send_json({"ok": False, "code": "NOT_FOUND"}, 404)


def ws_acceptor():
    """最小 WS 握手接受器：完成升级后不读不写业务帧（保活由内核 TCP 兜底）。"""
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("0.0.0.0", WS_PORT))
    srv.listen(4)
    while True:
        conn, _ = srv.accept()
        try:
            conn.settimeout(5)
            data = b""
            while b"\r\n\r\n" not in data:
                chunk = conn.recv(4096)
                if not chunk:
                    break
                data += chunk
            head = data.decode("latin1", "ignore")
            key = ""
            for line in head.split("\r\n"):
                if line.lower().startswith("sec-websocket-key:"):
                    key = line.split(":", 1)[1].strip()
            if key:
                accept = base64.b64encode(
                    hashlib.sha1((key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()
                ).decode()
                resp = (
                    "HTTP/1.1 101 Switching Protocols\r\n"
                    "Upgrade: websocket\r\nConnection: Upgrade\r\n"
                    f"Sec-WebSocket-Accept: {accept}\r\n\r\n"
                )
                conn.sendall(resp.encode())
            # 握手后周期回 Pong 空帧保活，防设备判死链
            conn.settimeout(None)

            def keepalive(c):
                ping = struct.pack("!BB", 0x8A, 0)
                while True:
                    time.sleep(15)
                    try:
                        c.sendall(ping)
                    except Exception:
                        return

            threading.Thread(target=keepalive, args=(conn,), daemon=True).start()
        except Exception:
            try:
                conn.close()
            except Exception:
                pass


if __name__ == "__main__":
    os.makedirs(OUT_DIR, exist_ok=True)
    threading.Thread(target=ws_acceptor, daemon=True).start()
    print(f"stub listening http:{HTTP_PORT} ws:{WS_PORT} out:{OUT_DIR}", flush=True)
    ThreadingHTTPServer(("0.0.0.0", HTTP_PORT), Stub).serve_forever()

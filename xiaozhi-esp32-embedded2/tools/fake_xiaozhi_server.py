#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""最小「假小智服务端」——端到端复跑 self.sleep.start 崩溃场景（2026-10-24 复盘）。

为什么不用真服务端：真服务端要拉 LLM / TTS / ASR 全套，本轮只验证**设备侧**端到端链路
    HTTP 取址 → WS 握手 → MCP tools/call → AppManager 迁移 SleepMode
用一个最小实现把服务端依赖剥掉，其余全部走设备真实代码路径。

协议依据（逐字对齐设备侧实现，不靠猜）：
  · main/ota/ota_service.cc   FetchOtaConfig：POST CONFIG_OTA_URL?version=&mac= ，
                              响应 {"websocket":{"url","token"}}（需 Device-Id/Client-Id header）
  · framework MessageChannel  连接建立即自动组包 hello：{"type":"hello","payload":{...}}
  · xiaozhi_protocol.cc       ParseServerHello 取 audio_params.sample_rate / frame_duration
  · SleepApp::RegisterMcpTools 工具 self.sleep.start(url, duration) —— 崩溃现场同一入口

下发报文与用户给的崩溃现场拓片逐字一致：
  {"type":"mcp","payload":{"jsonrpc":"2.0","id":1,"method":"tools/call",
   "params":{"name":"self.sleep.start","arguments":{"url":".../rain/manifest.json","duration":30}}}}

端口分工（避开给 websockets 塞 process_request 处理 POST 的兼容问题）：
  HTTP 8003 = OTA 取址（stdlib http.server）；WS 8004 = 会话（websockets）。
  设备视角宿主机 = 10.0.2.2（QEMU -nic user 的 NAT 网关主机地址）。

用法：python tools/fake_xiaozhi_server.py
"""
import asyncio
import json
import threading
import uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

import websockets

HTTP_PORT = 8003
WS_PORT = 8004
HOST_IP = "10.0.2.2"          # QEMU user NAT 下 guest 访问宿主机的地址
WS_URL = "ws://{}:{}/xiaozhi/v1/".format(HOST_IP, WS_PORT)
TRIGGER_FILE = "/tmp/trigger_sleep"   # 外部触发：`touch /tmp/trigger_sleep` 即下发

SLEEP_MANIFEST_URL = "http://{}:{}/xiaozhi/sleep/download/rain/manifest.json".format(HOST_IP, HTTP_PORT)


class OtaHandler(BaseHTTPRequestHandler):
    """OTA 取址：设备 POST CONFIG_OTA_URL，期望含 websocket.url / token。"""

    protocol_version = "HTTP/1.1"

    def _reply(self, body: bytes):
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        body = json.dumps({
            "websocket": {"url": WS_URL, "token": "fake-token"},
            "binding": {"bound": True},
        }).encode()
        print("[http] OTA 取址 {} -> {}\n".format(self.path, WS_URL), flush=True)
        self._reply(body)

    def do_GET(self):
        # 场景资源（manifest.json）：设备下载睡眠资源时会拉取；返回占位 JSON 即可
        # （睡眠主题包的真实内容不在本次验证范围内）。
        print("[http] GET {}\n".format(self.path), flush=True)
        self._reply(b'{"id":"rain","name":"\xe9\x9b\xa8\xe5\xa3\xb0"}')

    def log_message(self, fmt, *args):
        pass


def run_http():
    srv = ThreadingHTTPServer(("0.0.0.0", HTTP_PORT), OtaHandler)
    print("[http] OTA 服务就绪 :{}\n".format(HTTP_PORT), flush=True)
    srv.serve_forever()


async def wait_trigger():
    """等外部触发信号：便于先把设备推进到会话态（REPL `wake`）再下发，
    对齐崩溃现场 AiChatting → SleepMode 的时序。"""
    import os
    if os.path.exists(TRIGGER_FILE):
        os.remove(TRIGGER_FILE)
    print("[ws] 等待外部触发：touch {}\n".format(TRIGGER_FILE), flush=True)
    while not os.path.exists(TRIGGER_FILE):
        await asyncio.sleep(0.3)
    os.remove(TRIGGER_FILE)


async def send_sleep_start(ws):
    try:
        await wait_trigger()
        mcp = {"type": "mcp", "payload": {
            "jsonrpc": "2.0", "id": 1, "method": "tools/call",
            "params": {"name": "self.sleep.start",
                       "arguments": {"url": SLEEP_MANIFEST_URL, "duration": 30}}}}
        await ws.send(json.dumps(mcp))
        print("[ws] 已下发 self.sleep.start（等待设备侧迁移）\n", flush=True)
    except websockets.exceptions.ConnectionClosed as e:
        print("[ws] 下发前连接已关闭: {}\n".format(e), flush=True)


async def ws_handler(ws):
    print("[ws] 设备已连接\n", flush=True)
    try:
        async for raw in ws:
            if isinstance(raw, (bytes, bytearray)):   # 二进制音频上行帧：本场景不关心
                continue
            try:
                msg = json.loads(raw)
            except Exception:
                print("[ws] 非 JSON 帧（{} 字节），忽略\n".format(len(raw)), flush=True)
                continue
            t = msg.get("type")
            if t == "hello":
                sid = str(uuid.uuid4())
                ack = {
                    "type": "hello",
                    "session_id": sid,
                    "transport": "websocket",
                    "audio_params": {"format": "opus", "sample_rate": 16000,
                                     "channels": 1, "frame_duration": 60},
                }
                await ws.send(json.dumps(ack))
                print("[ws] hello 已应答 session={}\n".format(sid), flush=True)
                # 下发时机交给外部触发（touch /tmp/trigger_sleep）：先把设备推进到会话态
                # 再下发，对齐崩溃现场 AiChatting → SleepMode；用独立任务等待，不阻塞收包。
                asyncio.create_task(send_sleep_start(ws))
            elif t == "mcp":
                print("[ws] mcp 应答: {}\n".format(raw[:400]), flush=True)
            elif t == "ping":
                await ws.send(json.dumps({"type": "pong"}))
            else:
                print("[ws] {}: {}\n".format(t, raw[:300]), flush=True)
    except websockets.exceptions.ConnectionClosed as e:
        print("[ws] 连接关闭: {}\n".format(e), flush=True)


async def main():
    threading.Thread(target=run_http, daemon=True).start()
    async with websockets.serve(ws_handler, "0.0.0.0", WS_PORT,
                                ping_interval=None, max_size=None):
        print("[ws] 会话服务就绪 :{}\n".format(WS_PORT), flush=True)
        print("等待设备 OTA 取址…\n", flush=True)
        await asyncio.Future()


if __name__ == "__main__":
    asyncio.run(main())

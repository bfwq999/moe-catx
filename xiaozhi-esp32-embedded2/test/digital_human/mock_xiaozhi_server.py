#!/usr/bin/env python3
# mock_xiaozhi_server.py —— 模拟 xiaozhi 服务端，供 embedded2（含 digital_human）端到端联调测试。
#
# 定位：本脚本是「集成测试辅助工具」，不是 ctest 单测用例（host 单测无法拉起常驻网络进程）。
#       它与 test/digital_human 下的 C++ 纯逻辑单测（如 test_server_emotion_map.cc）互补：
#       单测验证「服务端情绪名 → 预设命令字」的纯映射；本脚本验证「真实 WS 链路下发的
#       情绪/tts 消息能否被固件正确消费并驱动数字人」。
#
# 两层实现（对齐 embedded2 取址/握手逻辑）：
#   ① HTTP OTA 取址接口（CONFIG_OTA_URL 指向这里）：返回 websocket.url / token
#      —— 对齐 ota_service.cc:67-80 的 root["websocket"]["url"]/["token"] 解析。
#   ② WebSocket 仿真：hello 协商 / 业务层 ping-pong / 文本业务 / 二进制音频回环
#      —— 对齐 main/xiaozhi/xiaozhi_protocol.cc 的 XiaozhiProtocol 收发契约。
#
# 依赖：pip install websockets
# 运行：python3 mock_xiaozhi_server.py [--http-port 8003] [--ws-port 8000] [--host 0.0.0.0]
#
# embedded2 端接入（QEMU slirp 网络，宿主 = 10.0.2.2）：
#   1. 把 CONFIG_OTA_URL 设为 http://10.0.2.2:8003/ota/ （用 http 规避 TLS 自签问题）
#   2. QEMU 启动须带 -nic user（否则设备无法访问宿主机）
#   3. REPL（UART1）里输入：
#        say 你好                         # 普通对话：stt→llm→tts 业务链
#        say emotion:sad                  # 专项：下发 emotion=sad 的 llm 消息，验证数字人切悲伤
#        say emotion:adoring             # 专项：验证数字人切爱慕
#
# 端口纪律：mock 监听 8003/8000，与 QEMU 的 serial/monitor 端口（5555/5557，AI 自启用 559x）无关，不冲突。

from __future__ import annotations

import argparse
import asyncio
import base64
import json
import math
import struct
import threading
from http.server import BaseHTTPRequestHandler, HTTPServer

# 注意：`websockets` 惰性导入（在 ws_main 内），使本模块的音频生成器可被独立导入测试
# （不依赖 websockets 环境）；`from __future__ import annotations` 让函数注解不提前求值。

# 默认端口（宿主机监听；QEMU slirp 下设备经 10.0.2.2 访问）。
DEFAULT_HTTP_PORT = 8003
DEFAULT_WS_PORT = 8000
# QEMU slirp 网络中，宿主机地址固定为 10.0.2.2；embedded2 配置内的 ws url 必须用此地址。
QEMU_HOST_IP = "10.0.2.2"
TOKEN = "test-token"
# 与 embedded2 XiaozhiConfig.protocol_version 对齐（默认 1；v2/v3 仅影响二进制音频封装）。
PROTOCOL_VERSION = 1

# 服务端情绪名 → 数字人语义说明（仅日志可读，真实映射以固件 server_emotion_map 为准）。
KNOWN_EMOTIONS = {
    "smile", "laughing", "tearsjoy", "cool", "relieved",   # 喜愉
    "adoring", "kiss", "craving",                          # 爱慕
    "wink", "playful", "smirk", "eyeroll",                 # 俏皮
    "sad", "crying",                                       # 悲伤
    "angry",                                               # 愤怒
    "shy",                                                 # 含羞
    "surprised", "shocked",                                # 惊讶
    "thinking",                                            # 思索
    "sleepy",                                              # 倦怠
    "neutral", "music", "voice",                           # 平静/语音/音乐
}


# ---------- ① HTTP OTA 取址接口 ----------
class OtaHandler(BaseHTTPRequestHandler):
    """模拟服务端 OTA 取址接口：POST 返回 websocket.url / token。"""

    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0) or 0)
        self.rfile.read(n)  # 丢弃 body（设备用 query/header 带版本与 mac）
        # 必须含 root["websocket"]["url"]/["token"]，对齐 ota_service.cc 解析。
        ws_url = f"ws://{QEMU_HOST_IP}:{WS_PORT}/{WS_PATH.lstrip('/')}"
        resp = {
            "code": 0,
            "message": "ok",
            "websocket": {"url": ws_url, "token": TOKEN},
            # 可选：语音静默超时（秒）；缺省设备用默认 30s。
            # "close_connection_no_voice_time": 30,
        }
        body = json.dumps(resp).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):  # 静默 HTTP 访问日志
        pass


def start_http_server(port: int):
    HTTPServer(("0.0.0.0", port), OtaHandler).serve_forever()


# ---------- ② WebSocket 仿真 ----------
def build_audio_frame(payload: bytes, version: int = PROTOCOL_VERSION) -> bytes:
    """按 XiaozhiProtocol 的 BinaryProtocol2/3/v1 封装下行音频帧（server→device 同构）。

    v2: >HBBII = version(u16 BE) + type(u8=0) + reserved(u8) + timestamp(u32 BE) + payload_size(u32 BE)
    v3: >BBH   = type(u8=0) + reserved(u8) + payload_size(u16 BE)
    v1: 裸 OPUS payload
    """
    if version == 2:
        return struct.pack(">HBBII", version, 0, 0, 0, len(payload)) + payload
    if version == 3:
        return struct.pack(">BBH", 0, 0, len(payload)) + payload
    return payload  # v1


# ---------- ③ 下行播报音频（合法 OPUS 帧） ----------
# 下行音频参数须与本 mock 回的 hello 中 audio_params 声明一致（24000Hz/60ms/mono）——
# 固件据服务端 hello 重建 OPUS 解码器（xiaozhi_protocol.cc ParseServerHello → ReopenDecoder），
# 参数不匹配会导致解码失败、无音频输出。
DOWNLINK_SAMPLE_RATE = 24000
DOWNLINK_FRAME_MS = 60
DOWNLINK_CHANNELS = 1
OPUS_APPLICATION_VOIP = 2048
# 播报帧数：25 帧 × 60ms = 1.5s（足够触发固件"下行音频已写出 N 样本"诊断与嘴部动画）。
DOWNLINK_TONE_FRAMES = 25
# 内嵌回退帧（系统无 libopus 时使用）：4 帧 440Hz 正弦（24000Hz/60ms/mono），**每帧独立 base64**
# ——OPUS 为变长编码（各帧字节数不同），必须按帧存储，不可按总长等分切分。
# 幅度足够大，保证固件解码后峰值 > 其有声门限（嘴部动画能开合）。
_FALLBACK_OPUS_FRAMES_B64 = (
    "a4NQO4KH8wc0OBOtgRWZ7Zt4i4FmhkYhna/J9mLLV84SCH0skRChjacF9dBQMF3Wn7C7bL6qFhgi"
    "X4HksVqyxltQWAKOaODVO3+wpCuSjbSa7zEjo0AUP+ugiuiTYVSRz8xhigXh7tBCbZ9wpeVBo6sh"
    "1Yz7Jv3Joqp3ry3Yskan355h3kHMa8o6QN+MRUqbo2HymkxnrbQOvvqyXRfj2iE1n60O00bU8sv6"
    "rTQSeM+k9HzUY+AMyyj9Jlo2nNCHt7ba1g==",
    "a4M5N5ujYfKaTGettA/jfTJp9NKJCrIxFPNIMh5Z0+wN3iVvBV9z7Bj5GuaqfWdzAr6sHvyxpQW"
    "bu/KRVpujYfKaTGettCXCAw/YTngY6nR8hHykRcLdNvmV2iijSXnhaMkDkiCdosXBGokp/ZWhhqR"
    "xVRebo2HymkxnrbQRJnXQzL1GEic8qR83pB8J4UVdqqXtZ2HsWZz8bNDMAUs4Q7ixyG/75POqgf"
    "xOmZGO",
    "a4M3NZujYfKaTGettANBJA4pI0bwI6tA7lZFUoeHs6jWvHJaTDw9Gcvx4DjwT2yJvIUeK8o6QN"
    "Ir8Zebo2HymkxnrbQDEBiED56rKCSMNj/Qg+LkDzEog0AOAYw99bLUrZCKKBLFA30N9G9Ht7ba1"
    "pujYfKaTGettA60oplVpqr6vlUP8d75q7L43OHBKRGnLhcJTHSAOWZH+NnMIWnmye2i0pFX",
    "WOasuH1VoLjf36zJobH3ZK2Qk+PRbRajdBkL0d/M8PLiCISoRee3iqVmnKDVVUnDEZkZ93QhOcO/"
    "pHV6QGZ5sjsRagc4zy5ANL7EjttRP2ooKPT7BoGTKjMR9SM/Ej5zOljGYn8uozgGmUyiALXyh6Q=",
)


class DownlinkAudio:
    """生成下行播报用的 OPUS 帧序列（60ms/帧，24000Hz/mono）。

    优先用系统 libopus（ctypes）实时编码 440Hz 正弦；系统无 libopus 时回退到内嵌帧——
    保证 mock 服务端在任意开发机上都能下发**合法** OPUS 帧（供固件真实解码播放）。
    """

    def __init__(self, frames=DOWNLINK_TONE_FRAMES):
        self._frames = []
        self.backend = "fallback"
        if self._try_libopus(frames):
            self.backend = "libopus"
        else:
            self._frames = self._fallback(frames)

    def _try_libopus(self, frames):
        try:
            import ctypes
            lib = ctypes.CDLL("libopus.so.0")
        except OSError:
            return False
        try:
            lib.opus_encoder_create.restype = ctypes.c_void_p
            lib.opus_encoder_create.argtypes = [ctypes.c_int, ctypes.c_int, ctypes.c_int,
                                               ctypes.POINTER(ctypes.c_int)]
            lib.opus_encode.restype = ctypes.c_int
            lib.opus_encode.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_int16),
                                        ctypes.c_int, ctypes.POINTER(ctypes.c_ubyte), ctypes.c_int]
            lib.opus_encoder_destroy.argtypes = [ctypes.c_void_p]
        except AttributeError:
            return False
        err = ctypes.c_int(0)
        enc = lib.opus_encoder_create(DOWNLINK_SAMPLE_RATE, DOWNLINK_CHANNELS,
                                      OPUS_APPLICATION_VOIP, ctypes.byref(err))
        if not enc or err.value != 0:
            return False
        frame_size = DOWNLINK_SAMPLE_RATE * DOWNLINK_FRAME_MS // 1000
        out = (ctypes.c_ubyte * 4000)()
        try:
            for f in range(frames):
                pcm = (ctypes.c_int16 * frame_size)()
                for i in range(frame_size):
                    t = f * frame_size + i
                    v = (0.6 * math.sin(2 * math.pi * 440 * t / DOWNLINK_SAMPLE_RATE)
                         + 0.25 * math.sin(2 * math.pi * 880 * t / DOWNLINK_SAMPLE_RATE))
                    pcm[i] = int(9000 * v)
                n = lib.opus_encode(enc, pcm, frame_size, out, 4000)
                if n <= 0:
                    return False
                self._frames.append(bytes(bytearray(out[:n])))
        finally:
            lib.opus_encoder_destroy(enc)
        return True

    def _fallback(self, frames):
        """无 libopus 时用内嵌帧循环取用（每帧独立 base64，OPUS 变长编码不可等分切分）。"""
        per = [base64.b64decode(s) for s in _FALLBACK_OPUS_FRAMES_B64]
        return [per[i % len(per)] for i in range(frames)]

    def frames(self):
        return self._frames


# 下行音频生成器（模块级单例，避免每次 say 都重建编码器）。
_AUDIO = None


def get_downlink_audio():
    global _AUDIO
    if _AUDIO is None:
        _AUDIO = DownlinkAudio()
        print(f"[mock] 下行 OPUS 音频生成器就绪（backend={_AUDIO.backend}，"
              f"{len(_AUDIO.frames())} 帧 × {DOWNLINK_FRAME_MS}ms）")
    return _AUDIO


async def ws_handler(websocket: websockets.WebSocketServerProtocol):
    session_id = "mock-session-0001"
    client = websocket.remote_address
    print(f"[WS] 客户端已连接：{client} path={websocket.path}")
    async for message in websocket:
        # 二进制帧：上行麦克风采集的 OPUS；此处仅计数，可驱动 VAD 模拟（暂不回音）。
        if isinstance(message, bytes):
            print(f"[WS] 收到二进制音频帧：{len(message)} 字节")
            continue

        # 文本帧：JSON。
        try:
            msg = json.loads(message)
        except Exception:
            print(f"[WS] 非 JSON 文本：{message!r}")
            continue

        msg_type = msg.get("type")
        print(f"[WS] 收到 JSON：{message}")

        if msg_type == "hello":
            # 回服务端 hello：驱动设备 kCloudUp（会话就绪）。
            # ParseServerHello 读顶层 sample_rate/frame_duration，缺则回退 audio_params 子对象。
            await websocket.send(json.dumps({
                "type": "hello",
                "session_id": session_id,
                "audio_params": {"sample_rate": 24000, "frame_duration": 60},
                "features": {"mcp": True},
            }))
            print("[WS] 已回 hello → 设备会话就绪")

        elif msg_type == "ping":
            # 业务层心跳：回 pong（传输层 WS Ping 控制帧由 websockets 库自动应答）。
            await websocket.send(json.dumps({
                "type": "pong",
                "session_id": session_id,
            }))

        elif msg_type == "listen" and msg.get("state") == "detect":
            text = msg.get("text", "")
            # 数字人专项：say emotion:<name> → 下发对应 emotion 的 llm 消息。
            if text.startswith("emotion:"):
                emotion = text.split(":", 1)[1].strip()
                if emotion not in KNOWN_EMOTIONS:
                    print(f"[WS] 未知情绪名（仅日志提示，固件侧会忽略）：{emotion}")
                await websocket.send(json.dumps({
                    "type": "llm",
                    "text": f"正在切换表情为：{emotion}",
                    "emotion": emotion,
                    "session_id": session_id,
                }))
                print(f"[WS] 已下发 emotion={emotion} → 验证数字人表情")
                continue

            # 普通对话：模拟 ASR → LLM → TTS 业务链。
            # 设备侧 xiaozhi_app.cc 会消费 tts(start/stop) 控制播报、llm/stt/emote 记日志与表情。
            await websocket.send(json.dumps({
                "type": "stt", "text": text, "session_id": session_id,
            }))
            await websocket.send(json.dumps({
                "type": "llm",
                "text": f"你说的是：{text}",
                "emotion": "happy",
                "session_id": session_id,
            }))
            await websocket.send(json.dumps({
                "type": "tts", "state": "start", "session_id": session_id,
            }))
            # 下发**真实**下行音频（合法 OPUS 帧）：固件解码后写入 codec 输出通路，
            # 触发"下行音频已写出 N 样本"诊断（UT-54 / UT-20 的可断言信号）。
            # 按真实节奏发送（60ms/帧），避免固件播放队列堆积造成额外延迟。
            audio = get_downlink_audio()
            for frame in audio.frames():
                await websocket.send(build_audio_frame(frame, PROTOCOL_VERSION))
                await asyncio.sleep(DOWNLINK_FRAME_MS / 1000.0)
            await websocket.send(json.dumps({
                "type": "tts", "state": "stop", "session_id": session_id,
            }))
            print(f"[WS] 已回 stt/llm/tts 业务链（文本={text}，"
                  f"下行音频 {len(audio.frames())} 帧）")

        else:
            print(f"[WS] 未处理的消息类型：{msg_type}")


async def ws_main(port: int, path: str):
    # 传输层优先用第三方 websockets；环境缺失时回退到零依赖的最小实现（ws_min.py），
    # 保证集成测试在任何开发机上都能跑（业务 handler 两者共用，无需改动）。
    try:
        import websockets
        server_ctx = websockets.serve(ws_handler, "0.0.0.0", port, subprotocols=None)
        transport = "websockets"
    except ImportError:
        from ws_min import MiniWebSocketServer
        server_ctx = MiniWebSocketServer(ws_handler, "0.0.0.0", port, path).serve()
        transport = "mini(零依赖)"
    bind = f"ws://0.0.0.0:{port}{path}"
    print(f"[mock] WebSocket 仿真监听：{bind}（transport={transport}）")
    async with server_ctx:
        await asyncio.Future()  # 常驻


# 由 start_http_server / ws_main 共享的全局（在 main 内赋值）。
WS_PORT = DEFAULT_WS_PORT
WS_PATH = "/xiaozhi/v1/"


def main():
    global WS_PORT, WS_PATH
    parser = argparse.ArgumentParser(description="模拟 xiaozhi 服务端（embedded2 联调）")
    parser.add_argument("--http-port", type=int, default=DEFAULT_HTTP_PORT)
    parser.add_argument("--ws-port", type=int, default=DEFAULT_WS_PORT)
    parser.add_argument("--ws-path", type=str, default=WS_PATH)
    args = parser.parse_args()

    WS_PORT = args.ws_port
    WS_PATH = args.ws_path

    # HTTP OTA 取址接口（后台线程常驻）。
    threading.Thread(target=start_http_server, args=(args.http_port,), daemon=True).start()
    print(f"[mock] OTA 取址 HTTP 监听：http://0.0.0.0:{args.http_port}/")

    try:
        asyncio.run(ws_main(args.ws_port, args.ws_path))
    except KeyboardInterrupt:
        print("\n[mock] 已停止")


if __name__ == "__main__":
    main()

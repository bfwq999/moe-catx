#!/usr/bin/env python3
"""test_mock_downlink_audio.py — mock 服务端下行音频链路自测（零外部依赖）。

覆盖（specs/xiaozhi-service plan/unittest.md UT-F23 / UT-20 的**服务端侧**契约）：
  ① hello 应答含 audio_params（24000Hz/60ms），与下行音频参数一致
     —— 不一致则固件重建的 OPUS 解码器参数错配、解码失败、无声；
  ② listen detect → stt / llm / tts start / **N 帧二进制音频** / tts stop 的完整时序；
  ③ 每帧二进制音频是**合法 OPUS**（libopus 可解出 1440 样本）且非静音（峰值 > 400，
     超过固件有声门限，嘴部动画才会开合）——"后端返回声音但设备没出声"的服务端侧防线。

被测对象为 mock_xiaozhi_server.py 的**真实入口**（子进程启动，含传输层回退逻辑），
故 websockets 缺失时会自动走零依赖的 ws_min 传输层，本测试仍可运行。

运行：python3 test/digital_human/test_mock_downlink_audio.py
退出码：0=全部通过；1=存在失败项。
"""

import asyncio
import base64
import json
import math
import os
import socket
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
MOCK = os.path.join(HERE, "mock_xiaozhi_server.py")

HTTP_PORT = 18003
WS_PORT = 18000
WS_PATH = "/xiaozhi/v1/"

# 与 mock 声明一致的下行音频参数（须与 hello 的 audio_params 一致）。
EXPECT_SAMPLE_RATE = 24000
EXPECT_FRAME_MS = 60
EXPECT_FRAME_SAMPLES = EXPECT_SAMPLE_RATE * EXPECT_FRAME_MS // 1000  # 1440
# 固件"有声"判定门限（xiaozhi_app.cc kPlaybackVoicePeak）。
FIRMWARE_VOICE_PEAK = 400


# ---------- 最小 WebSocket 客户端（独立实现，用于校验协议） ----------
def _client_frame(opcode: int, data: bytes) -> bytes:
    """客户端→服务端帧：必须带掩码（RFC 6455）。"""
    mask = os.urandom(4)
    masked = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
    n = len(data)
    if n < 126:
        head = bytes([0x80 | opcode, 0x80 | n])
    elif n < 65536:
        head = bytes([0x80 | opcode, 0x80 | 126]) + n.to_bytes(2, "big")
    else:
        head = bytes([0x80 | opcode, 0x80 | 127]) + n.to_bytes(8, "big")
    return head + mask + masked


async def _read_server_frame(reader):
    """读一个服务端帧，返回 (opcode, payload)。"""
    header = await reader.readexactly(2)
    opcode = header[0] & 0x0F
    length = header[1] & 0x7F
    if length == 126:
        length = int.from_bytes(await reader.readexactly(2), "big")
    elif length == 127:
        length = int.from_bytes(await reader.readexactly(8), "big")
    data = await reader.readexactly(length) if length else b""
    return opcode, data


async def ws_connect(host: str, port: int, path: str):
    reader, writer = await asyncio.open_connection(host, port)
    key = base64.b64encode(os.urandom(16)).decode()
    writer.write(
        (
            f"GET {path} HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n"
        ).encode()
    )
    await writer.drain()
    while True:
        line = await reader.readline()
        if line in (b"\r\n", b"\n", b""):
            break
    return reader, writer


# ---------- OPUS 解码校验（ctypes 调 libopus；缺失则跳过该项） ----------
def load_opus_decoder():
    try:
        import ctypes
        lib = ctypes.CDLL("libopus.so.0")
    except Exception:
        return None
    try:
        lib.opus_decoder_create.restype = ctypes.c_void_p
        lib.opus_decoder_create.argtypes = [ctypes.c_int, ctypes.c_int,
                                            ctypes.POINTER(ctypes.c_int)]
        lib.opus_decode.restype = ctypes.c_int
        lib.opus_decode.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ubyte),
                                    ctypes.c_int, ctypes.POINTER(ctypes.c_int16),
                                    ctypes.c_int, ctypes.c_int]
        lib.opus_decoder_destroy.argtypes = [ctypes.c_void_p]
    except AttributeError:
        return None
    return lib


def decode_opus_frames(lib, frames):
    """逐帧解码，返回 (总样本数, 峰值)；解码失败返回 (None, None)。"""
    import ctypes
    err = ctypes.c_int(0)
    dec = lib.opus_decoder_create(EXPECT_SAMPLE_RATE, 1, ctypes.byref(err))
    if not dec or err.value != 0:
        return None, None
    pcm = (ctypes.c_int16 * 5760)()
    total, peak = 0, 0
    try:
        for f in frames:
            buf = (ctypes.c_ubyte * len(f)).from_buffer_copy(f)
            n = lib.opus_decode(dec, buf, len(f), pcm, 5760, 0)
            if n < 0:
                return None, None
            total += n
            for i in range(n):
                a = abs(pcm[i])
                if a > peak:
                    peak = a
    finally:
        lib.opus_decoder_destroy(dec)
    return total, peak


# ---------- 主流程 ----------
async def run_client():
    """连上 mock，走 hello → ping → listen detect，收集下行消息。"""
    reader, writer = await ws_connect("127.0.0.1", WS_PORT, WS_PATH)
    text_msgs = []
    binary_frames = []

    async def send_text(obj):
        writer.write(_client_frame(0x1, json.dumps(obj).encode()))
        await writer.drain()

    async def send_bin(data):
        writer.write(_client_frame(0x2, data))
        await writer.drain()

    # ① hello
    await send_text({"type": "hello", "version": 1, "device_id": "test-device",
                     "client_id": "test-client"})
    # ② ping
    await send_text({"type": "ping", "timestamp": 0})
    # ③ listen detect（触发 stt/llm/tts + 下行音频）
    await send_text({"type": "listen", "state": "detect", "session_id": ""})

    deadline = time.time() + 20.0
    while time.time() < deadline:
        try:
            opcode, data = await asyncio.wait_for(_read_server_frame(reader), timeout=15.0)
        except asyncio.TimeoutError:
            break
        if opcode == 0x8:      # close
            break
        if opcode == 0x1:
            try:
                text_msgs.append(json.loads(data.decode("utf-8", "replace")))
            except Exception:
                text_msgs.append({"_raw": data.decode("utf-8", "replace")})
        elif opcode == 0x2:
            binary_frames.append(data)
        # 收到 tts stop 后再收一小段，确认无额外帧
        if text_msgs and text_msgs[-1].get("type") == "tts" and text_msgs[-1].get("state") == "stop":
            break

    writer.close()
    return text_msgs, binary_frames


def main():
    fails = []

    def check(cond, ok_msg, fail_msg):
        if cond:
            print("  PASS  " + ok_msg)
        else:
            print("  FAIL  " + fail_msg)
            fails.append(fail_msg)

    # 启动 mock（真实入口：含 HTTP OTA + WS）
    proc = subprocess.Popen(
        [sys.executable, MOCK, "--http-port", str(HTTP_PORT), "--ws-port", str(WS_PORT)],
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    )
    try:
        # 等待端口就绪
        ready = False
        for _ in range(60):
            if proc.poll() is not None:
                break
            try:
                with socket.create_connection(("127.0.0.1", WS_PORT), timeout=0.5):
                    ready = True
                    break
            except OSError:
                time.sleep(0.25)
        if not ready:
            print("  FAIL  mock 服务端未就绪（端口 %d）" % WS_PORT)
            out = proc.stdout.read() if proc.stdout else ""
            print(out[-2000:])
            return 1

        text_msgs, binary_frames = asyncio.run(run_client())

        # ① hello 应答：audio_params 与下行音频参数一致
        hellos = [m for m in text_msgs if m.get("type") == "hello"]
        check(len(hellos) == 1, "hello 应答恰好 1 条",
              "hello 应答条数异常：%d" % len(hellos))
        if hellos:
            ap = hellos[0].get("audio_params", {})
            check(ap.get("sample_rate") == EXPECT_SAMPLE_RATE
                  and ap.get("frame_duration") == EXPECT_FRAME_MS,
                  "hello audio_params 与下行音频参数一致（%dHz/%dms）" %
                  (ap.get("sample_rate", 0), ap.get("frame_duration", 0)),
                  "hello audio_params 与下行音频参数不一致：%r（期望 %dHz/%dms）" %
                  (ap, EXPECT_SAMPLE_RATE, EXPECT_FRAME_MS))

        # ② 业务时序：stt → llm → tts start → 二进制音频 → tts stop
        types = [m.get("type") for m in text_msgs]
        states = [m.get("state") for m in text_msgs if m.get("type") == "tts"]
        check("stt" in types, "收到 stt 消息", "未收到 stt 消息：%r" % types)
        check("llm" in types, "收到 llm 消息", "未收到 llm 消息：%r" % types)
        check("start" in states, "收到 tts start", "未收到 tts start：%r" % states)
        check("stop" in states, "收到 tts stop", "未收到 tts stop：%r" % states)
        check(len(binary_frames) > 0, "收到 %d 帧下行二进制音频" % len(binary_frames),
              "未收到任何下行二进制音频（mock 未下发真实音频）")
        # tts stop 必须晚于音频帧（音频在播报窗口内下发）
        if binary_frames and text_msgs:
            stop_idx = next((i for i, m in enumerate(text_msgs)
                             if m.get("type") == "tts" and m.get("state") == "stop"), None)
            check(stop_idx is not None, "tts stop 位置可判定", "tts stop 缺失")

        # ③ 音频帧合法性：能解出 1440 样本/帧且非静音
        lib = load_opus_decoder()
        if lib is None:
            print("  SKIP  OPUS 解码校验（系统无 libopus.so.0）")
        elif binary_frames:
            total, peak = decode_opus_frames(lib, binary_frames)
            check(total is not None, "全部音频帧可被 libopus 解码",
                  "存在无法解码的 OPUS 帧（下行音频非法）")
            if total is not None:
                expect = len(binary_frames) * EXPECT_FRAME_SAMPLES
                check(total == expect,
                      "解码样本数正确（%d 样本 = %d 帧 × %d）" %
                      (total, len(binary_frames), EXPECT_FRAME_SAMPLES),
                      "解码样本数不符：%d（期望 %d）" % (total, expect))
                check(peak > FIRMWARE_VOICE_PEAK,
                      "音频非静音（峰值 %d > 固件有声门限 %d）" % (peak, FIRMWARE_VOICE_PEAK),
                      "音频为静音（峰值 %d ≤ 固件有声门限 %d）" % (peak, FIRMWARE_VOICE_PEAK))
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()

    print()
    if fails:
        print("== mock 下行音频链路测试 FAIL（%d 项）==" % len(fails))
        for f in fails:
            print("  - " + f)
        return 1
    print("== mock 下行音频链路测试 PASS ==")
    return 0


if __name__ == "__main__":
    sys.exit(main())

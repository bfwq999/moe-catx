# -*- coding: utf-8 -*-
"""麦克风模拟设备客户端：验证 S2S 实时同传链路（scripts 隔离联调用）。

模拟 ESP32 设备接入 xiaozhi-esp32-server 设备 WS 通道：
  麦克风采集 16k/16bit/单声道 → opus 60ms 帧 → WS 二进制上行；
  下行 JSON 消息打印（stt 原文/译文显示）；下行语音帧（v3 头或裸流）
  解 opus 后经扬声器实时播放。

用法（在 xiaozhi-esp32-server 目录）：
  . .venv/bin/activate
  python scripts/mic_translate_client.py --host 127.0.0.1 --port 18000
  # 无声卡机器可用音频文件模拟麦克风输入（wav/mp3，自动重采样 16k 单声道）：
  python scripts/mic_translate_client.py --port 18000 --file /path/to/speech.wav
  # --duration 指定文件推流结束后继续收听译音的秒数（默认 30）

依赖：opuslib_next（工程已有）；麦克风模式需 sounddevice 或 pyaudio；
--file 模式需 soundfile（或 pydub）。Ctrl+C 结束。
"""
import argparse
import asyncio
import json
import queue as audio_queue
import sys

import websockets
from opuslib_next import Decoder, Encoder

# 下行语音帧类型（与 core/handle/sendAudioHandle.py 约定一致）
AUDIO_FRAME_TYPE_OPUS = 0x00
FRAME_SAMPLES = 960  # 60ms @16kHz
FRAME_BYTES = FRAME_SAMPLES * 2  # 16bit 单声道：1920 字节


def load_file_as_pcm16k(path: str) -> bytes:
    """音频文件 → 16k/16bit/单声道 PCM（模拟麦克风原始输入）。"""
    try:
        import numpy as np
        import soundfile as sf

        data, sr = sf.read(path, dtype="float32", always_2d=True)
        mono = data.mean(axis=1)
        if sr != 16000:
            import librosa

            mono = librosa.resample(mono, orig_sr=sr, target_sr=16000)
        peak = float(np.abs(mono).max() or 1.0)
        mono = mono / peak * 0.7  # 归一化防削波
        return (mono * 32767).astype("<i2").tobytes()
    except ImportError:
        from pydub import AudioSegment

        seg = AudioSegment.from_file(path)
        seg = seg.set_channels(1).set_frame_rate(16000).set_sample_width(2)
        return seg.raw_data


async def run(host: str, port: int, device_id: str, file_path: str,
              tail_seconds: float) -> None:
    # 音频设备可选：无声卡环境仍可用 --file 模式验证链路（下行仅解码计数）
    try:
        import sounddevice as sd
    except ImportError:
        sd = None

    url = f"ws://{host}:{port}/xiaozhi/v1/"
    headers = {"device-id": device_id}
    print(f"[客户端] 连接 {url} (device-id={device_id})")
    ws = await websockets.connect(url, additional_headers=headers, max_size=None)
    print("[客户端] 已连接")

    # hello 握手：声明 opus/16k 上行与 16k 下行
    await ws.send(
        json.dumps(
            {
                "type": "hello",
                "version": 1,
                "transport": "websocket",
                "audio_params": {
                    "format": "opus",
                    "sample_rate": 16000,
                    "channels": 1,
                    "frame_duration": 60,
                },
            }
        )
    )
    welcome = json.loads(await ws.recv())
    print(f"[客户端] 服务端欢迎: {json.dumps(welcome, ensure_ascii=False)[:200]}")

    down_pcm = audio_queue.Queue()  # 待播放 PCM 块
    encoder = Encoder(16000, 1, "audio")
    decoder = Decoder(16000, 1)
    stop = asyncio.Event()
    stats = {"audio_frames": 0, "pcm_samples": 0}

    # —— 扬声器播放线程（无声卡时仅排空队列） ——
    def play_thread():
        import threading

        def _run():
            try:
                if sd is not None:
                    with sd.OutputStream(
                        samplerate=16000, channels=1, dtype="int16"
                    ) as stream:
                        while True:
                            pcm = down_pcm.get()
                            if pcm is None:
                                return
                            stream.write(pcm)
                else:
                    import pyaudio

                    p = pyaudio.PyAudio()
                    out = p.open(
                        format=pyaudio.paInt16, channels=1, rate=16000,
                        output=True,
                    )
                    while True:
                        pcm = down_pcm.get()
                        if pcm is None:
                            return
                        out.write(pcm)
            except Exception as e:
                print(f"\n[客户端] 播放不可用（仅统计解码）: {e}")
                while True:
                    pcm = down_pcm.get()
                    if pcm is None:
                        return
                    stats["pcm_samples"] += len(pcm) // 2

        threading.Thread(target=_run, daemon=True).start()

    play_thread()

    # —— 下行接收协程 ——
    async def receiver():
        async for message in ws:
            if isinstance(message, str):
                event = json.loads(message)
                etype = event.get("type", "")
                if etype == "stt" and event.get("text"):
                    print(f"\n[显示] {event['text']}")
                elif etype == "tts":
                    state = event.get("state", "")
                    if state == "sentence_start" and event.get("text"):
                        print(f"\n[译文] {event['text']}")
                    # start/stop/sentence_end 状态消息不刷屏
                elif etype == "llm" and event.get("text"):
                    print(f"\n[提示] {event['text']}")
                else:
                    print(f"\n[消息] {event}")
            else:
                data = message
                # v3 路由帧（type|route_id|len 大端|payload）：type=0 为 opus
                if (
                    len(data) > 4
                    and data[0] == AUDIO_FRAME_TYPE_OPUS
                    and int.from_bytes(data[2:4], "big") == len(data) - 4
                ):
                    data = data[4:]
                try:
                    pcm = decoder.decode(data, FRAME_SAMPLES)
                    if pcm:
                        stats["audio_frames"] += 1
                        down_pcm.put(pcm)
                except Exception as e:
                    print(f"\n[客户端] opus 解码失败: {e}")

    # —— 上行：麦克风实时采集 ——
    async def mic_loop():
        loop = asyncio.get_running_loop()
        if sd is not None:
            raw_q = audio_queue.Queue()

            def sd_callback(indata, frames, time_info, status):
                raw_q.put(bytes(indata))

            with sd.InputStream(
                samplerate=16000, channels=1, dtype="int16",
                blocksize=FRAME_SAMPLES, callback=sd_callback,
            ):
                while not stop.is_set():
                    try:
                        chunk = await loop.run_in_executor(
                            None, raw_q.get, True, 0.5
                        )
                    except audio_queue.Empty:
                        continue
                    await ws.send(encoder.encode(chunk, FRAME_SAMPLES))
        else:
            print("[客户端] 本机无声卡且未装 pyaudio，请改用 --file 模式")
            await stop.wait()

    # —— 上行：音频文件模拟麦克风（按 60ms 节奏推流，保实时性） ——
    async def file_loop():
        pcm = load_file_as_pcm16k(file_path)
        total = len(pcm)
        print(f"[客户端] 文件推流: {file_path}（{total / 32000:.1f}s @16kHz）")
        for off in range(0, total, FRAME_BYTES):
            if stop.is_set():
                return
            await ws.send(encoder.encode(pcm[off:off + FRAME_BYTES], FRAME_SAMPLES))
            await asyncio.sleep(0.06)  # 与帧时长大体同步，模拟实时麦克风
        print(f"[客户端] 文件推流完毕，继续收听译音 {tail_seconds}s…")
        await asyncio.sleep(tail_seconds)

    recv_task = asyncio.create_task(receiver())
    if file_path:
        print("[客户端] 文件模式实时翻译验证")
        source = file_loop()
    else:
        print("[客户端] 开始实时翻译（对着麦克风说话，译文将实时播放）…")
        source = mic_loop()
    try:
        await source
    except (KeyboardInterrupt, asyncio.CancelledError):
        pass
    finally:
        stop.set()
        recv_task.cancel()
        down_pcm.put(None)  # 结束播放线程
        await ws.close()
        print(
            f"\n[客户端] 已退出。下行译音帧: {stats['audio_frames']}，"
            f"解码样本: {stats['pcm_samples']}"
        )


def main() -> None:
    parser = argparse.ArgumentParser(description="S2S 实时同传验证客户端")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=18000)
    parser.add_argument("--device-id", default="mic-translate-test")
    parser.add_argument(
        "--file", default=None,
        help="音频文件路径（wav/mp3），模拟麦克风输入；缺省用麦克风",
    )
    parser.add_argument(
        "--duration", type=float, default=30.0, help="推流结束后继续收听的秒数"
    )
    args = parser.parse_args()
    try:
        asyncio.run(run(args.host, args.port, args.device_id, args.file,
                        args.duration))
    except KeyboardInterrupt:
        print("\n[客户端] Ctrl+C 退出")


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""离线提示音资产生成器（构建期工具脚手架，非产品功能）。

用途：把中文提示语音转成设备端离线播报所需的音频资产。两种模式：

- ``ogg``（默认，20261201_offline-prompt-asset-ogg）：输出 24kbps/16kHz/mono/60ms 帧
  的 .ogg 文件（保留 Ogg 容器与 ``OpusHead.pre_skip``），落 ``main/assets/xiaozhi/``
  随 assets 分区烤入固件；构建期自带断言（体积/码率/帧长/尾部静音）。
  设备端运行时由 OGG simple decoder（``CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT=y``）解码。
- ``raw``（遗留，20261130_offline-wake-prompt）：剥离容器输出裸 Opus 帧 C 常量数组
  （``--out-header``/``--out-source``）。固件已改用 ogg 文件方案，raw 模式仅作留档复现。

流程（ogg 模式）：
  1. ffmpeg 把源音频转成 16kHz/mono、Opus 24kbps CBR、60ms 帧的 ogg（保留 pre_skip）；
  2. 解码为 wav 测量尾部静音时长，超过 100ms 则按「尾端非静音点 + 80ms 收尾」截断重编码
     （消除 edge-tts 尾部 DTX 静音导致的拖音，AC-201）；
  3. 构建期断言：体积 ≤8KB、码率 24kbps、帧长 60ms、尾部静音 ≤100ms，任一不过即失败。

用法：
    python3 make_offline_prompt.py --src <tts.mp3> --mode ogg \
        --out-ogg <embedded2>/main/assets/xiaozhi/network_unavailable.ogg

依赖：系统 ffmpeg（构建期一次性，设备运行时零依赖）。
"""

import argparse
import struct
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

TARGET_RATE = 16000
RAW_BITRATE = "16k"      # raw 遗留模式码率（20261130 口径）
OGG_BITRATE = "24k"      # ogg 模式码率（AC-201 下限，20261201 口径）
FRAME_MS = 60
MAX_BYTES = 8192             # AC-196/AC-201：资源体积上限
TAIL_SILENCE_MAX_MS = 100    # AC-201：播报尾部静音收尾上限
TAIL_SILENCE_KEEP_MS = 80    # 截断时保留的收尾静音（≤100ms 上限内留自然收尾）
SILENCE_SAMPLE_ABS = 500     # 绝对幅值低于此视为静音（≈ -36dBFS，覆盖 TTS 底噪）


def transcode(src: Path, ogg_path: Path, bitrate: str) -> None:
    """mp3 → 16kHz/mono Opus ogg（60ms 帧；bitrate=24k 时用 CBR 保证码率精确）。"""
    cmd = [
        "ffmpeg", "-y", "-loglevel", "error",
        "-i", str(src),
        "-ar", str(TARGET_RATE), "-ac", "1",
        "-c:a", "libopus", "-b:a", bitrate,
        "-frame_duration", str(FRAME_MS),
    ]
    if bitrate == OGG_BITRATE:
        cmd += ["-vbr", "off"]  # CBR：码率断言可精确复核
    cmd.append(str(ogg_path))
    subprocess.run(cmd, check=True)


def decode_to_wav(ogg: Path, wav_path: Path) -> None:
    subprocess.run([
        "ffmpeg", "-y", "-loglevel", "error",
        "-i", str(ogg), "-ar", str(TARGET_RATE), "-ac", "1", str(wav_path),
    ], check=True)


def read_wav_samples(wav_path: Path) -> list[int]:
    with wave.open(str(wav_path), "rb") as w:
        assert w.getframerate() == TARGET_RATE and w.getnchannels() == 1, "wav 参数与 16kHz/mono 不符"
        raw = w.readframes(w.getnframes())
    n = len(raw) // 2
    return list(struct.unpack(f"<{n}h", raw[: n * 2]))


def tail_silence_ms(samples: list[int]) -> int:
    """测量尾部连续静音时长（毫秒）：从尾端找最后一个非静音样本。"""
    last_loud = -1
    for i in range(len(samples) - 1, -1, -1):
        if abs(samples[i]) >= SILENCE_SAMPLE_ABS:
            last_loud = i
            break
    if last_loud < 0:
        return len(samples) * 1000 // TARGET_RATE  # 全静音
    return (len(samples) - 1 - last_loud) * 1000 // TARGET_RATE


def trim_tail_silence(ogg: Path, wav: Path, out_path: Path) -> int:
    """裁剪尾部多余静音（保留 TAIL_SILENCE_KEEP_MS 收尾），返回裁后产物的尾部静音毫秒数。"""
    samples = read_wav_samples(wav)
    tail = tail_silence_ms(samples)
    if tail <= TAIL_SILENCE_MAX_MS:
        out_path.write_bytes(ogg.read_bytes())
        return tail
    # 截断点 = 尾端非静音样本 + 保留收尾时长（重编码）
    last_loud = len(samples) - 1 - tail * TARGET_RATE // 1000
    keep_end = last_loud + TAIL_SILENCE_KEEP_MS * TARGET_RATE // 1000
    cut_sec = keep_end / TARGET_RATE
    subprocess.run([
        "ffmpeg", "-y", "-loglevel", "error",
        "-i", str(ogg), "-t", f"{cut_sec:.3f}",
        "-ar", str(TARGET_RATE), "-ac", "1",
        "-c:a", "libopus", "-b:a", OGG_BITRATE,
        "-frame_duration", str(FRAME_MS), "-vbr", "off",
        str(out_path),
    ], check=True)
    # 裁后复测（重编码可能引入编码器 flush 帧），保证返回值反映产物真实尾部
    with tempfile.TemporaryDirectory() as td2:
        wav2 = Path(td2) / "after.wav"
        decode_to_wav(out_path, wav2)
        return tail_silence_ms(read_wav_samples(wav2))


def assert_ogg_asset(ogg: Path, out_path: Path) -> dict:
    """AC-201 构建期断言：体积 / 码率 / 帧长 / 尾部静音，任一不过即抛错。"""
    data = out_path.read_bytes()
    if len(data) > MAX_BYTES:
        raise ValueError(f"ogg 体积 {len(data)} 字节超出上限 {MAX_BYTES}（AC-201）")
    if data[:4] != b"OggS":
        raise ValueError("产物不是合法 ogg 容器（OggS 魔数缺失）")
    # 码率复核（ffprobe format 级）
    probe = subprocess.run([
        "ffprobe", "-v", "error", "-show_entries", "format=bit_rate,duration",
        "-of", "default=noprint_wrappers=1", str(out_path),
    ], check=True, capture_output=True, text=True).stdout
    bitrate = duration = None
    for line in probe.splitlines():
        k, _, v = line.partition("=")
        if k == "bit_rate":
            bitrate = int(v)
        elif k == "duration":
            duration = float(v)
    if bitrate is None or abs(bitrate - 24000) > 4000:
        raise ValueError(f"码率 {bitrate} bps 偏离 24kbps 目标（AC-201）")
    # 帧长与尾部静音：解码 wav 复核
    with tempfile.TemporaryDirectory() as td:
        wav = Path(td) / "check.wav"
        decode_to_wav(out_path, wav)
        samples = read_wav_samples(wav)
    total_frames = None
    # 估算帧数：总样本 / 每帧样本（60ms@16k=960），容差 ±1 帧的取整误差
    frame_samples = TARGET_RATE * FRAME_MS // 1000
    est_frames = round(len(samples) / frame_samples)
    if est_frames <= 0 or abs(len(samples) - est_frames * frame_samples) > frame_samples // 2:
        raise ValueError(f"帧长复核失败：样本 {len(samples)} 与 {FRAME_MS}ms 帧对不上（AC-201）")
    total_frames = est_frames
    tail = tail_silence_ms(samples)
    if tail > TAIL_SILENCE_MAX_MS:
        raise ValueError(f"尾部静音 {tail}ms 超上限 {TAIL_SILENCE_MAX_MS}ms（AC-201）")
    return {"bytes": len(data), "bitrate": bitrate, "duration": duration, "frames": total_frames, "tail_ms": tail}


def ogg_to_raw_packets(ogg: bytes) -> list[bytes]:
    """解析 ogg 容器，按 lacing values 切出裸 Opus 包（首包为 OpusHead，需丢弃）。"""
    packets: list[bytes] = []
    pos = 0
    while pos + 27 <= len(ogg):
        if ogg[pos:pos + 4] != b"OggS":
            raise ValueError("ogg 页头校验失败")
        n_segs = ogg[pos + 26]
        lacing = list(ogg[pos + 27:pos + 27 + n_segs])
        payload_start = pos + 27 + n_segs
        total = sum(lacing)
        cur = bytearray()
        offset = payload_start
        for seg in lacing:
            cur.extend(ogg[offset:offset + seg])
            offset += seg
            if seg < 255:
                packets.append(bytes(cur))
                cur.clear()
        pos = payload_start + total
    # 首包是 OpusHead（通常以 'OpusHead' 开头），尾包可能是 OpusTags；二者非音频帧
    audio = [p for p in packets if not p.startswith(b"OpusHead") and not p.startswith(b"OpusTags")]
    return audio


def emit_raw(header: Path, source: Path, frames: list[bytes]) -> None:
    """raw 遗留模式：bin2c 输出固件侧 .h 声明 + .cc 常量数组。"""
    total = sum(len(f) for f in frames)
    if total == 0 or total > MAX_BYTES:
        raise ValueError(f"裸帧总体积 {total} 字节超出上限 {MAX_BYTES}（AC-196）")
    flat = b"".join(frames)
    lines = []
    for i in range(0, len(flat), 16):
        chunk = flat[i:i + 16]
        lines.append("    " + ",".join(f"0x{b:02x}" for b in chunk) + ",")
    body = "\n".join(lines)
    size_lines = []
    for i in range(0, len(frames), 16):
        size_lines.append("    " + ",".join(str(len(f)) for f in frames[i:i + 16]) + ",")
    size_body = "\n".join(size_lines)

    header.parent.mkdir(parents=True, exist_ok=True)
    source.parent.mkdir(parents=True, exist_ok=True)
    header.write_text(
        "#pragma once\n"
        "// 本文件由 make_offline_prompt.py 生成，勿手改（20261130_offline-wake-prompt，raw 遗留模式）。\n"
        "// 离线提示音「网络不可用，请稍后再试」的裸 Opus 帧，供 esp_opus_decoder 逐帧解码。\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n\n"
        "namespace app::offline_prompt {\n\n"
        f"inline constexpr uint32_t kSampleRate = {TARGET_RATE};\n"
        f"inline constexpr uint32_t kFrameDurationMs = {FRAME_MS};\n"
        f"inline constexpr size_t kFrameCount = {len(frames)};\n"
        f"inline constexpr size_t kPayloadBytes = {total};\n"
        "extern const uint8_t kOpusFrames[];\n"
        "extern const uint16_t kFrameSizes[];\n\n"
        "}  // namespace app::offline_prompt\n",
        encoding="utf-8",
    )
    source.write_text(
        "// 本文件由 make_offline_prompt.py 生成，勿手改（20261130_offline-wake-prompt，raw 遗留模式）。\n"
        "#include \"network_unavailable_prompt.h\"\n\n"
        "namespace app::offline_prompt {\n\n"
        "const uint8_t kOpusFrames[] = {\n"
        f"{body}\n"
        "};\n\n"
        "const uint16_t kFrameSizes[] = {\n"
        f"{size_body}\n"
        "};\n\n"
        "static_assert(sizeof(kOpusFrames) == kPayloadBytes, \"裸帧体积与声明不一致\");\n\n"
        "}  // namespace app::offline_prompt\n",
        encoding="utf-8",
    )
    print(f"生成完成：{len(frames)} 帧 / {total} 字节（上限 {MAX_BYTES}）")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", required=True, type=Path, help="源音频（edge-tts 生成的 mp3）")
    ap.add_argument("--mode", choices=["ogg", "raw"], default="ogg",
                    help="ogg=assets 分区 ogg 文件（20261201 口径，默认）；raw=裸帧 C 数组（遗留）")
    ap.add_argument("--out-ogg", type=Path, help="ogg 模式输出路径（main/assets/xiaozhi/*.ogg）")
    ap.add_argument("--out-header", type=Path, help="raw 模式 .h 输出")
    ap.add_argument("--out-source", type=Path, help="raw 模式 .cc 输出")
    args = ap.parse_args()
    if not args.src.exists():
        print(f"源文件不存在：{args.src}", file=sys.stderr)
        return 1
    with tempfile.TemporaryDirectory() as td:
        if args.mode == "ogg":
            if args.out_ogg is None:
                print("ogg 模式需要 --out-ogg", file=sys.stderr)
                return 1
            ogg = Path(td) / "prompt.ogg"
            transcode(args.src, ogg, OGG_BITRATE)
            wav = Path(td) / "probe.wav"
            decode_to_wav(ogg, wav)
            trimmed = Path(td) / "trimmed.ogg"
            tail_before = tail_silence_ms(read_wav_samples(wav))
            tail_after = trim_tail_silence(ogg, wav, trimmed)
            if tail_before > TAIL_SILENCE_MAX_MS and tail_after > TAIL_SILENCE_MAX_MS:
                print(f"裁尾后尾部静音仍 {tail_after}ms，超上限", file=sys.stderr)
                return 1
            out_path = args.out_ogg
            out_path.parent.mkdir(parents=True, exist_ok=True)
            out_path.write_bytes(trimmed.read_bytes())
            stats = assert_ogg_asset(ogg, out_path)
            print(f"ogg 生成完成：{out_path}")
            print(f"  体积 {stats['bytes']}B / 码率 {stats['bitrate']}bps / 时长 {stats['duration']}s"
                  f" / 帧 {stats['frames']}（{FRAME_MS}ms）/ 尾部静音 {stats['tail_ms']}ms"
                  f"（裁前 {tail_before}ms）")
            return 0

        # raw 遗留模式
        if args.out_header is None or args.out_source is None:
            print("raw 模式需要 --out-header 与 --out-source", file=sys.stderr)
            return 1
        ogg = Path(td) / "prompt.ogg"
        transcode(args.src, ogg, RAW_BITRATE)
        frames = ogg_to_raw_packets(ogg.read_bytes())
    if not frames:
        print("未提取到音频帧", file=sys.stderr)
        return 1
    emit_raw(args.out_header, args.out_source, frames)
    return 0


if __name__ == "__main__":
    sys.exit(main())

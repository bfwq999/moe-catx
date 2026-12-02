#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""小智离线文本转语音（TTS）脚本。

用本地离线模型（sherpa-onnx / VITS 系列）把文字合成为音频，输出参数默认对齐
小智系统口径：**16 kHz / 16-bit / 单声道**（设备端 ogg/p3 资源、服务端 ASR
与 QEMU 板型 codec 均为 16k；若需对齐服务端下发 TTS 流的
`xiaozhi.audio_params.sample_rate: 24000`，用 --sample-rate 24000 即可）。

模型路径不写死：脚本顶部「配置区」可改，也可用环境变量 XIAOZHI_MODELS_DIR /
XIAOZHI_TTS_MODEL 或命令行 --models-dir / --model 覆盖。

依赖（conda 环境 esp 已具备）：sherpa_onnx、numpy、soundfile、scipy；
导出 ogg 时额外需要 ffmpeg（oss/p3 资源转换同样依赖它）。

用法示例（在本脚本所在目录 xiaozhi-esp32-scripts/text2ogg 下执行）：
    conda activate esp
    # 1) 首次使用：下载默认中文模型到 models 目录
    python text_to_speech.py --download-model
    # 2) 单句合成（默认直接输出 ogg：opus 16k 单声道，与 mp3_to_ogg.sh 同规格）
    python text_to_speech.py -t "你好小智，今天天气不错" -o hello.ogg
    # 3) 批量合成（每行一句），输出 24k ogg
    python text_to_speech.py -f texts.txt --sample-rate 24000 --outdir out
    # 4) 需要 PCM 时改用 wav（16k/16bit/单声道）
    python text_to_speech.py -t "电量低，请充电" -o low_battery.wav --format wav
"""

from __future__ import annotations

import argparse
import math
import os
import re
import subprocess
import sys
import tarfile
import tempfile
import urllib.request
from pathlib import Path
from typing import List, Optional, Tuple

# ============================ 配置区（按需修改） ============================
# 模型根目录：默认指向兄弟工程 xiaozhi-esp32-server/models，可改成本机任意路径
# （仓库根 = 本脚本向上两级：xiaozhi-esp32-scripts/text2ogg/）
REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_MODELS_DIR = REPO_ROOT / "xiaozhi-esp32-server" / "models"
MODELS_DIR = os.environ.get("XIAOZHI_MODELS_DIR") or str(DEFAULT_MODELS_DIR)

# 模型目录名（位于 MODELS_DIR 下）。换音色/换语言只改这里
TTS_MODEL_NAME = os.environ.get("XIAOZHI_TTS_MODEL") or "vits-zh-hf-fanchen-C"
# 显式指定模型文件（留空则自动在模型目录内探测 *.onnx / tokens.txt / lexicon.txt）
MODEL_FILE = os.environ.get("XIAOZHI_TTS_MODEL_FILE") or ""
TOKENS_FILE = os.environ.get("XIAOZHI_TTS_TOKENS") or ""
LEXICON_FILE = os.environ.get("XIAOZHI_TTS_LEXICON") or ""

# 推理参数
SPEAKER_ID = 0       # 多说话人模型可换 sid（用 --list-speakers 查看数量）
SPEED = 1.0          # 语速
NUM_THREADS = 4
PROVIDER = "cpu"     # cpu / cuda / coreml

# 输出音频规格（对齐当前系统：16kHz / 16bit / 单声道）
SAMPLE_RATE = 16000  # 采样率 Hz
CHANNELS = 1         # 声道数
BIT_DEPTH = 16       # 位深：16 / 24 / 32
OPUS_BITRATE = "16k"          # ogg(opus) 码率，与 mp3_to_ogg.sh 一致
OPUS_FRAME_DURATION = 60      # ogg(opus) 帧长 ms，与 mp3_to_ogg.sh 一致
OUTPUT_FORMAT = "ogg"         # 默认直接输出 ogg(opus)；需要 PCM 时用 --format wav
KEEP_WAV = False              # 导出 ogg 时是否保留中间 wav（也可命令行 --keep-wav）
OUTPUT_DIR = Path(__file__).resolve().parent / "output"

# 模型下载源（sherpa-onnx 官方 tts-models release）
MODEL_DOWNLOAD_URL = (
    "https://github.com/k2-fsa/sherpa-onnx/releases/download/tts-models/{name}.tar.bz2"
)
# ========================== 配置区结束 ==========================

SUBTYPE_BY_DEPTH = {16: "PCM_16", 24: "PCM_24", 32: "PCM_32"}


def log(msg: str) -> None:
    print(msg, flush=True)


# ---------------------------------------------------------------- 模型部分
def model_dir_of(models_dir: str, model_name: str) -> Path:
    """模型目录：既接受 models/<name>，也接受直接给出一个绝对路径。"""
    p = Path(model_name).expanduser()
    if p.is_dir():  # 显式给了完整路径
        return p.resolve()
    path = Path(models_dir).expanduser() / model_name
    if not path.is_dir():
        raise SystemExit(
            f"[错误] 未找到 TTS 模型目录：{path}\n"
            f"       当前 MODELS_DIR = {Path(models_dir).expanduser()}\n"
            f"       可用方式：\n"
            f"         1) 下载默认模型：python {Path(__file__).name} --download-model\n"
            f"         2) 自行放置模型后，修改脚本顶部 MODELS_DIR / TTS_MODEL_NAME\n"
            f"         3) 命令行覆盖：--models-dir <dir> --model <name>"
        )
    return path


def resolve_model_files(
    model_dir: Path, model_file: str, tokens_file: str, lexicon_file: str
) -> Tuple[str, str, str]:
    """定位 model/tokens/lexicon 三个文件（显式优先，否则自动探测）。"""
    model = Path(model_file) if model_file else None
    if model is None:
        preferred = [model_dir / "model.onnx", model_dir / "model.int8.onnx"]
        candidates = [p for p in preferred if p.is_file()] + sorted(model_dir.rglob("*.onnx"))
        if not candidates:
            raise SystemExit(f"[错误] 模型目录内未找到 .onnx 文件：{model_dir}")
        model = candidates[0]

    tokens = Path(tokens_file) if tokens_file else model_dir / "tokens.txt"
    if not tokens.is_file():
        found = sorted(model_dir.rglob("tokens.txt"))
        if not found:
            raise SystemExit(f"[错误] 未找到 tokens.txt：{model_dir}")
        tokens = found[0]

    lexicon = Path(lexicon_file) if lexicon_file else model_dir / "lexicon.txt"
    if not lexicon.is_file():
        found = sorted(model_dir.rglob("lexicon.txt"))
        lexicon = found[0] if found else None

    log(f"[模型] model   = {model}")
    log(f"[模型] tokens  = {tokens}")
    log(f"[模型] lexicon = {lexicon if lexicon else '(无，单语言模型可缺省)'}")
    return str(model), str(tokens), str(lexicon) if lexicon else ""


def load_tts(model: str, tokens: str, lexicon: str, num_threads: int, provider: str):
    try:
        import sherpa_onnx
    except ImportError:
        raise SystemExit(
            "[错误] 缺少 sherpa_onnx，请先安装：conda activate esp && pip install sherpa-onnx"
        )

    # sherpa-onnx >= 1.12 用 OfflineTtsModelConfig；老版本用 OfflineModelConfig
    vits = sherpa_onnx.OfflineTtsVitsModelConfig(
        model=model,
        lexicon=lexicon,
        tokens=tokens,
    )
    model_cls = getattr(sherpa_onnx, "OfflineTtsModelConfig", None) or sherpa_onnx.OfflineModelConfig
    model_config = model_cls(vits=vits, num_threads=num_threads, provider=provider)

    tts_config = sherpa_onnx.OfflineTtsConfig(
        model=model_config,
        rule_fsts="",
        max_num_sentences=1,
    )
    if not tts_config.validate():
        raise SystemExit("[错误] TTS 配置校验失败，请检查模型文件是否完整/匹配")
    return sherpa_onnx.OfflineTts(tts_config)


def download_model(models_dir: str, model_name: str) -> Path:
    """下载并解压 sherpa-onnx 官方 TTS 模型到 models 目录。"""
    target = Path(models_dir).expanduser()
    target.mkdir(parents=True, exist_ok=True)
    url = MODEL_DOWNLOAD_URL.format(name=model_name)
    archive = target / f"{model_name}.tar.bz2"
    log(f"[下载] {url}")
    log(f"[下载] -> {archive}")

    last = [0]

    def _hook(count: int, block: int, total: int) -> None:
        done = count * block
        if total <= 0:
            return
        pct = min(100, int(done * 100 / total))
        if pct // 10 != last[0] // 10:
            last[0] = pct
            log(f"[下载] {pct}% ({done / 1048576:.1f}/{total / 1048576:.1f} MB)")

    urllib.request.urlretrieve(url, archive, reporthook=_hook)
    log("[解压] ...")
    with tarfile.open(archive, "r:bz2") as tar:
        tar.extractall(target)
    archive.unlink(missing_ok=True)
    out = target / model_name
    log(f"[完成] 模型已就绪：{out if out.is_dir() else target}")
    return out if out.is_dir() else target


# ---------------------------------------------------------------- 音频部分
def resample(samples, src_rate: int, dst_rate: int):
    """重采样到目标采样率（多相滤波，抗混叠）。"""
    import numpy as np

    if src_rate == dst_rate:
        return samples
    from scipy.signal import resample_poly

    g = math.gcd(int(src_rate), int(dst_rate))
    up, down = int(dst_rate) // g, int(src_rate) // g
    return resample_poly(np.asarray(samples, dtype=np.float64), up, down)


def to_pcm_array(samples, channels: int, bit_depth: int):
    """浮点样本 -> 目标声道数/位深的 ndarray（float64 交给 soundfile 量化）。"""
    import numpy as np

    data = np.asarray(samples, dtype=np.float64)
    if data.ndim == 1:
        data = data.reshape(-1, 1)
    # 声道数适配
    if channels == 1:
        if data.shape[1] > 1:
            data = data.mean(axis=1, keepdims=True)
    elif data.shape[1] == 1:
        data = np.repeat(data, channels, axis=1)
    # 限幅，避免削波
    peak = float(np.max(np.abs(data))) if data.size else 0.0
    if peak > 1.0:
        data = data / peak
    return data


def write_wav(path: Path, data, sample_rate: int, bit_depth: int) -> None:
    import soundfile as sf

    subtype = SUBTYPE_BY_DEPTH.get(bit_depth)
    if subtype is None:
        raise SystemExit(f"[错误] 不支持的位深：{bit_depth}（可选 16/24/32）")
    sf.write(str(path), data, sample_rate, subtype=subtype)


def write_ogg(
    path: Path, wav_path: Path, sample_rate: int, bitrate: str, frame_duration: int, keep_wav: bool = False
) -> None:
    """用 ffmpeg 编码为 opus/ogg（与 mp3_to_ogg.sh 同规格）。"""
    cmd = [
        "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
        "-i", str(wav_path),
        "-c:a", "libopus",
        "-b:a", bitrate,
        "-ac", "1",
        "-ar", str(sample_rate),
        "-frame_duration", str(frame_duration),
        str(path),
    ]
    try:
        subprocess.run(cmd, check=True)
        if keep_wav:
            wav_path.replace(path.with_suffix(".wav"))
    except FileNotFoundError:
        raise SystemExit("[错误] 未找到 ffmpeg，导出 ogg 需要它（或改用 --format wav）")
    except subprocess.CalledProcessError as e:
        raise SystemExit(f"[错误] ffmpeg 编码失败：{e}")
    finally:
        if not keep_wav:
            wav_path.unlink(missing_ok=True)


# ---------------------------------------------------------------- 合成流程
def safe_name(text: str, index: int, total: int) -> str:
    stem = re.sub(r"[^\w\u4e00-\u9fff]+", "_", text).strip("_")[:24] or "tts"
    return f"{index:03d}_{stem}" if total > 1 else stem


def synthesize(args) -> List[Path]:
    model_dir = model_dir_of(args.models_dir, args.model)
    model, tokens, lexicon = resolve_model_files(
        model_dir, args.model_file, args.tokens, args.lexicon
    )
    tts = load_tts(model, tokens, lexicon, args.threads, args.provider)
    log(f"[模型] 说话人数 = {getattr(tts, 'num_speakers', 1)}，原生采样率 = {tts.sample_rate} Hz")

    if args.list_speakers:
        log(f"[信息] 该模型共 {getattr(tts, 'num_speakers', 1)} 个说话人（sid 从 0 开始）")
        return []

    texts: List[str] = []
    if args.text:
        texts.extend(t for t in args.text if t.strip())
    if args.text_file:
        p = Path(args.text_file).expanduser()
        if not p.is_file():
            raise SystemExit(f"[错误] 找不到文本文件或为空：{p}")
        texts.extend(line.strip() for line in p.read_text(encoding="utf-8").splitlines() if line.strip())
    if not texts:
        raise SystemExit("[错误] 未提供文本：用 -t \"文字\" 或 -f 文本文件（每行一句）")

    outdir = Path(args.outdir).expanduser() if args.outdir else OUTPUT_DIR
    outdir.mkdir(parents=True, exist_ok=True)

    results: List[Path] = []
    total = len(texts)
    for i, text in enumerate(texts, start=1):
        log(f"[合成] ({i}/{total}) {text}")
        audio = tts.generate(text, sid=args.speaker, speed=args.speed)
        samples = resample(audio.samples, audio.sample_rate, args.sample_rate)
        data = to_pcm_array(samples, args.channels, args.bit_depth)

        if i == 1 and total == 1 and args.output:
            out = Path(args.output).expanduser()
            out.parent.mkdir(parents=True, exist_ok=True)
            stem, fmt = (out.stem, out.suffix.lstrip(".").lower() or args.format)
        else:
            stem, fmt = safe_name(text, i, total), args.format
            out = outdir / f"{stem}.{fmt}"

        if fmt in ("wav", "wave"):
            write_wav(out, data, args.sample_rate, args.bit_depth)
        elif fmt in ("ogg", "opus", "oga"):
            with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tmp:
                tmp_wav = Path(tmp.name)
            write_wav(tmp_wav, data, args.sample_rate, args.bit_depth)
            write_ogg(out, tmp_wav, args.sample_rate, args.bitrate, args.frame_duration, args.keep_wav)
        else:
            raise SystemExit(f"[错误] 不支持的输出格式：{fmt}（可选 wav / ogg）")

        duration = len(data) / args.sample_rate
        log(
            f"[完成] {out}  "
            f"{args.sample_rate} Hz / {args.bit_depth}-bit / {args.channels}ch / {duration:.2f}s"
        )
        results.append(out)
    return results


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description="小智离线 TTS：文字 -> 音频（默认 16kHz/16bit/单声道，模型路径可配置）",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    p.add_argument("-t", "--text", action="append", help="待合成文本，可重复传入")
    p.add_argument("-f", "--text-file", help="文本文件，每行一句，批量合成")
    p.add_argument("-o", "--output", help="单句模式下的输出文件路径（含扩展名）")
    p.add_argument("--outdir", help=f"批量模式输出目录（默认 {OUTPUT_DIR}）")
    p.add_argument("--format", choices=["wav", "ogg"], default=OUTPUT_FORMAT, help="输出格式")
    p.add_argument("--keep-wav", action="store_true", default=KEEP_WAV,
                   help="输出 ogg 时同时保留同名 wav（便于校验/二次处理）")

    p.add_argument("--models-dir", default=MODELS_DIR, help="模型根目录")
    p.add_argument("--model", default=TTS_MODEL_NAME, help="模型目录名，或模型目录的完整路径")
    p.add_argument("--model-file", default=MODEL_FILE, help="显式指定 .onnx 模型文件")
    p.add_argument("--tokens", default=TOKENS_FILE, help="显式指定 tokens.txt")
    p.add_argument("--lexicon", default=LEXICON_FILE, help="显式指定 lexicon.txt")

    p.add_argument("--speaker", type=int, default=SPEAKER_ID, help="说话人 id（多说话人模型）")
    p.add_argument("--speed", type=float, default=SPEED, help="语速")
    p.add_argument("--threads", type=int, default=NUM_THREADS, help="推理线程数")
    p.add_argument("--provider", default=PROVIDER, help="推理后端：cpu / cuda / coreml")

    p.add_argument("--sample-rate", type=int, default=SAMPLE_RATE, help="输出采样率 Hz")
    p.add_argument("--channels", type=int, default=CHANNELS, help="输出声道数")
    p.add_argument("--bit-depth", type=int, default=BIT_DEPTH, choices=[16, 24, 32], help="输出位深")
    p.add_argument("--bitrate", default=OPUS_BITRATE, help="ogg(opus) 码率")
    p.add_argument("--frame-duration", type=int, default=OPUS_FRAME_DURATION, help="ogg(opus) 帧长 ms")

    p.add_argument("--download-model", action="store_true", help="下载默认 TTS 模型到 --models-dir")
    p.add_argument("--list-speakers", action="store_true", help="仅打印模型说话人数量")
    return p


def main(argv: Optional[List[str]] = None) -> int:
    args = build_parser().parse_args(argv)

    if args.download_model:
        download_model(args.models_dir, Path(args.model).name if os.path.isdir(str(Path(args.model))) else args.model)
        if not (args.text or args.text_file):
            return 0

    results = synthesize(args)
    if results:
        log(f"[汇总] 共生成 {len(results)} 个文件：")
        for r in results:
            log(f"       {r}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

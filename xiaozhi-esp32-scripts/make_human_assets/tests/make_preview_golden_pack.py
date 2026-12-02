#!/usr/bin/env python3
"""把 preview（human_preview TS 引擎）参考帧打包成可嵌入固件的紧凑 golden 包。

背景（2026-10-22，specs/digital-human design §19.5 / T-IR6）：
  「渲染结果 vs 预览参考帧」的对比原本只在 host（PC gcc + Unity + CTest）上跑，测不到
  **目标端真实链路**（littlefs 取包 / PSRAM 主题解析 / 面板 BlitStrip + FlushFrameRect 送显）。
  按「跟显示相关的验证一律走 QEMU UT」的约定，对比要搬到 QEMU 目标端；而 golden 原始形态
  （16 帧 24bpp BMP，6.0MB）远超 app 分区余量，故需紧凑打包：

    24bpp BMP → 自上而下 RGB888 → 量化为 RGB565（**目标画布原生精度**）→ zlib(level 9)

  实测：6.0MB → 1.05MB，可直接 EMBED_FILES 进 UT 固件（app 分区 3MiB，UT app 仅 ~0.2MiB）。

量化到 565 是否改变判据：不改变阈值语义。原 host 判据为「逐通道 |Δ| ≤ 8/255」，在 RGB565
码值域的等价表达为「R/B 码值差 ≤ 1、G 码值差 ≤ 2」（5-6-5 各通道 1 码 = 8/255、4/255）。
实测 15 表情在 565 域的各分区差异占比**均低于** 888 域（两者同被量化、误差部分抵消），
故阈值（整眼 12 / 左右眼 18 / 眉 8 / 嘴 20）沿用，不存在「换口径 = 放水」。

产物格式（小端，与 C 侧 golden_pack.h 的解析一一对应）：
  magic "DHGP" | u32 version=1 | u32 width | u32 height | u32 count
  count × { char name[16]（0 填充）| u32 off | u32 zlen | u32 raw_len }
  随后为各帧 zlib 流（raw = width*height*2 字节，RGB565 LE，行优先自上而下）

用法：
  python3 make_preview_golden_pack.py [--data-dir <BMP 目录>] [--out <输出 .bin>]
默认：data-dir = xiaozhi-esp32-embedded2/test/digital_human/data
      out      = 同目录 preview_golden.bin
"""
import argparse
import glob
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
# tests/ → make_human_assets/ → xiaozhi-esp32-scripts/ → 仓库根
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
DEFAULT_DATA = os.path.join(
    REPO, "xiaozhi-esp32-embedded2", "test", "digital_human", "data")

MAGIC = b"DHGP"
VERSION = 1
NAME_LEN = 16


def read_bmp24_topdown(path):
    """读 24bpp BMP（BI_RGB，自下而上存储）→ 返回 (w, h, 自上而下 RGB888 bytes)。

    注意 BMP 行内字节序为 B,G,R（24bpp BI_RGB），此处**转成 R,G,B** 后再量化，
    否则 golden 与 C 侧 RGB565（R 高位）通道反转（曾致目标端整屏差异 ~42%）。
    """
    d = open(path, "rb").read()
    if d[:2] != b"BM":
        raise ValueError("不是 BMP：%s" % path)
    off = struct.unpack_from("<I", d, 10)[0]
    hdr = struct.unpack_from("<I", d, 14)[0]
    if hdr != 40:
        raise ValueError("仅支持 BITMAPINFOHEADER(40)：%s" % path)
    w, h = struct.unpack_from("<ii", d, 18)
    bpp = struct.unpack_from("<H", d, 28)[0]
    comp = struct.unpack_from("<I", d, 30)[0]
    if comp != 0 or bpp != 24:
        raise ValueError("仅支持 BI_RGB 24bpp：%s（bpp=%d comp=%d）" % (path, bpp, comp))
    top_down = h < 0
    h = abs(h)
    row = (w * 3 + 3) & ~3
    out = bytearray(w * h * 3)
    for y in range(h):
        src_y = y if top_down else (h - 1 - y)
        base = off + src_y * row
        line = d[base:base + w * 3]
        dst = y * w * 3
        for x in range(w):
            out[dst + x * 3 + 0] = line[x * 3 + 2]   # R
            out[dst + x * 3 + 1] = line[x * 3 + 1]   # G
            out[dst + x * 3 + 2] = line[x * 3 + 0]   # B
    return w, h, bytes(out)


def rgb888_to_565_le(px):
    """RGB888（R,G,B 顺序）→ RGB565 小端字节流（与 ESP32 小端 uint16_t 内存布局一致）。"""
    out = bytearray(len(px) // 3 * 2)
    for i in range(len(px) // 3):
        r = px[3 * i] >> 3
        g = px[3 * i + 1] >> 2
        b = px[3 * i + 2] >> 3
        v = (r << 11) | (g << 5) | b
        out[2 * i] = v & 0xFF
        out[2 * i + 1] = (v >> 8) & 0xFF
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default=DEFAULT_DATA)
    ap.add_argument("--out", default=None)
    args = ap.parse_args()
    out_path = args.out or os.path.join(args.data_dir, "preview_golden.bin")

    bmps = sorted(glob.glob(os.path.join(args.data_dir, "*.bmp")))
    if not bmps:
        print("FAIL: %s 下没有参考帧 BMP" % args.data_dir, file=sys.stderr)
        return 2

    frames = []          # (name, w, h, raw565)
    for p in bmps:
        name = os.path.splitext(os.path.basename(p))[0]
        if len(name) > NAME_LEN - 1:
            print("FAIL: 表情名过长（>%d）：%s" % (NAME_LEN - 1, name), file=sys.stderr)
            return 2
        w, h, px = read_bmp24_topdown(p)
        frames.append((name, w, h, rgb888_to_565_le(px)))

    w = frames[0][1]
    h = frames[0][2]
    for n, fw, fh, _ in frames:
        if (fw, fh) != (w, h):
            print("FAIL: 尺寸不一致 %s %dx%d ≠ %dx%d" % (n, fw, fh, w, h), file=sys.stderr)
            return 2

    header = MAGIC + struct.pack("<IIII", VERSION, w, h, len(frames))
    entry_size = NAME_LEN + 12
    data_off = len(header) + entry_size * len(frames)
    entries = b""
    payload = b""
    total_raw = 0
    for name, _, _, raw in frames:
        z = zlib.compress(raw, 9)
        entries += name.encode("ascii").ljust(NAME_LEN, b"\0")
        entries += struct.pack("<III", data_off + len(payload), len(z), len(raw))
        payload += z
        total_raw += len(raw)

    with open(out_path, "wb") as f:
        f.write(header + entries + payload)

    total = os.path.getsize(out_path)
    print("preview golden 包：%s" % out_path)
    print("  %d 帧 %dx%d RGB565（原始 %.1f MB）→ zlib %.1f KB（压缩比 %.1fx）"
          % (len(frames), w, h, total_raw / 1024 / 1024, total / 1024,
             total_raw / total))
    for name, _, _, raw in frames:
        print("    %-14s %7.1f KB" % (name, len(zlib.compress(raw, 9)) / 1024))
    return 0


if __name__ == "__main__":
    sys.exit(main())

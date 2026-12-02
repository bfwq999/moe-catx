#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""睡眠主题包打包工具：把服务端托管的主题散件打成设备唯一下载单元 `.sltp`。

容器格式 `SLTP` v1（判据唯一真源：specs/specs/sleep/specify/data-model.md §5.1）：
    头 16 B  = magic 'SLTP'(4) + version u16 + flags u16 + entry_count u16 + reserved u16 + total_size u32
    索引 40 B/条 = name[24] + kind u8 + reserved u8[3] + offset u32 + size u32 + crc32 u32
    数据区   = 各条目原始字节（原样存放，不二次压缩）
    尾 4 B  = 整包 CRC32（覆盖 [0, total_size-4)）

条目名固定（容器为单主题，不带主题 id 前缀）：
    bg.jpg(1, 必需) / fx.fxz(2, 可选) / scene.json(3, 可选) / meta.json(4, 可选)

用法：
    python3 pack_sleep_theme.py --all                 # 按 index.json 打包全部场景
    python3 pack_sleep_theme.py --scene-dir ../rain   # 打包单个场景目录
"""
import argparse
import json
import os
import struct
import sys
import zlib

MAGIC = b"SLTP"
VERSION = 1
FLAGS = 0
HEADER_SIZE = 16
INDEX_ITEM_SIZE = 40
TAIL_SIZE = 4
NAME_MAX = 24

KIND_BG_JPEG = 1
KIND_FX_RES = 2
KIND_SCENE_DEF = 3
KIND_META_JSON = 4

MAX_PACK_BYTES = 1 << 20  # 单主题容器上限 1 MB，超限显式报错
BG_WIDTH = 360
BG_HEIGHT = 360


def die(msg):
    print("[pack_sleep_theme] 错误：%s" % msg, file=sys.stderr)
    sys.exit(1)


def parse_jpeg_info(blob):
    """解析 JPEG 头：返回 (width, height, is_444, is_baseline)；失败返回 None。"""
    if len(blob) < 4 or blob[0] != 0xFF or blob[1] != 0xD8:
        return None
    i = 2
    while i + 3 < len(blob):
        if blob[i] != 0xFF:
            i += 1
            continue
        marker = blob[i + 1]
        if marker == 0xFF:
            i += 1
            continue
        if marker in (0xD8, 0x01) or 0xD0 <= marker <= 0xD7:
            i += 2
            continue
        if marker == 0xD9:
            break
        if i + 4 > len(blob):
            return None
        seg_len = (blob[i + 2] << 8) | blob[i + 3]
        if seg_len < 2:
            return None
        if marker == 0xC0:  # SOF0 = baseline
            if seg_len < 7 or i + 9 > len(blob):
                return None
            height = (blob[i + 5] << 8) | blob[i + 6]
            width = (blob[i + 7] << 8) | blob[i + 8]
            comps = blob[i + 9]
            is_444 = comps > 0
            for k in range(comps):
                off = i + 10 + 3 * k
                if off + 2 >= len(blob):
                    return None
                sampling = blob[off + 1]
                if (sampling >> 4) != 1 or (sampling & 0x0F) != 1:
                    is_444 = False
            return width, height, is_444, True
        i += 2 + seg_len
    return None


def verify_bg(blob):
    """底图校验：baseline JPEG、严格 360×360、4:4:4 采样（设备解码器只接受 4:4:4）。"""
    info = parse_jpeg_info(blob)
    if info is None:
        die("底图不是可解析的 baseline JPEG")
    width, height, is_444, _ = info
    if width != BG_WIDTH or height != BG_HEIGHT:
        die("底图尺寸须为 %d×%d，实为 %d×%d" % (BG_WIDTH, BG_HEIGHT, width, height))
    if not is_444:
        die("底图色度采样须为 4:4:4（设备解码器不接受 4:2:0 等下采样格式）")


def verify_fxz(blob):
    """动画资源校验：SFXZ 头（magic + u32 LE 解压后长度 + zlib 流）。"""
    if len(blob) < 8 or blob[:4] != b"SFXZ":
        die("动画资源不是 SFXZ 容器")
    raw_len = struct.unpack_from("<I", blob, 4)[0]
    if raw_len == 0 or raw_len > (1 << 20):
        die("动画资源解压后长度非法：%d" % raw_len)


def build_pack(scene_id, entries):
    """entries: [(name, kind, bytes)]；返回容器字节。"""
    count = len(entries)
    index_bytes = INDEX_ITEM_SIZE * count
    data_begin = HEADER_SIZE + index_bytes

    index = b""
    data = b""
    offset = data_begin
    for name, kind, payload in entries:
        if len(name.encode("utf-8")) > NAME_MAX:
            die("条目名过长：%s" % name)
        crc = zlib.crc32(payload) & 0xFFFFFFFF
        index += struct.pack(
            "<24sB3xIII",
            name.encode("utf-8").ljust(NAME_MAX, b"\x00"),
            kind,
            offset,
            len(payload),
            crc,
        )
        data += payload
        offset += len(payload)

    total_size = data_begin + len(data) + TAIL_SIZE
    header = struct.pack("<4sHHHHI", MAGIC, VERSION, FLAGS, count, 0, total_size)
    body = header + index + data
    pack = body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)
    return pack


def verify_pack(blob):
    """产出前自校验：逐条对齐 data-model §5.1 判据（离线可判子集）。"""
    if len(blob) < HEADER_SIZE + TAIL_SIZE:
        die("容器长度不足")
    if blob[:4] != MAGIC:
        die("容器 magic 非法")
    version, flags, count, reserved, total_size = struct.unpack_from("<HHHHI", blob, 4)
    if version != VERSION:
        die("容器版本不支持：%d" % version)
    if count < 1:
        die("容器条目数非法")
    if total_size != len(blob):
        die("容器总长度不自洽")
    index_bytes = INDEX_ITEM_SIZE * count
    data_begin = HEADER_SIZE + index_bytes
    if data_begin + TAIL_SIZE > len(blob):
        die("容器索引越界")

    names = {}
    for i in range(count):
        base = HEADER_SIZE + i * INDEX_ITEM_SIZE
        name_raw, kind, off, size, crc = struct.unpack_from("<24sB3xIII", blob, base)
        name = name_raw.rstrip(b"\x00").decode("utf-8")
        if off < data_begin or off + size > len(blob) - TAIL_SIZE:
            die("条目越界：%s" % name)
        if (zlib.crc32(blob[off:off + size]) & 0xFFFFFFFF) != crc:
            die("条目 CRC 不符：%s" % name)
        names[name] = kind
    if "bg.jpg" not in names or names["bg.jpg"] != KIND_BG_JPEG:
        die("必需条目 bg.jpg 缺失或 kind 非法")

    tail = struct.unpack_from("<I", blob, len(blob) - TAIL_SIZE)[0]
    if (zlib.crc32(blob[:len(blob) - TAIL_SIZE]) & 0xFFFFFFFF) != tail:
        die("整包 CRC 不符")
    return names


def pack_scene(scene_dir, scene_id=None):
    """打包单个场景目录 → 容器文件；返回 (输出路径, 容器字节数, 条目名列表)。"""
    scene_id = scene_id or os.path.basename(os.path.normpath(scene_dir))
    bg_path = os.path.join(scene_dir, "sleep_%s.jpg" % scene_id)
    fx_path = os.path.join(scene_dir, "sleep_%s.fxz" % scene_id)
    scene_def_path = os.path.join(scene_dir, "scene.json")
    meta_path = os.path.join(scene_dir, "meta.json")
    out_path = os.path.join(scene_dir, "sleep_%s.sltp" % scene_id)

    if not os.path.isfile(bg_path):
        die("缺少必需底图：%s" % bg_path)
    with open(bg_path, "rb") as f:
        bg = f.read()
    verify_bg(bg)

    entries = [("bg.jpg", KIND_BG_JPEG, bg)]
    if os.path.isfile(fx_path):
        with open(fx_path, "rb") as f:
            fx = f.read()
        verify_fxz(fx)
        entries.append(("fx.fxz", KIND_FX_RES, fx))
    if os.path.isfile(scene_def_path):
        with open(scene_def_path, "rb") as f:
            entries.append(("scene.json", KIND_SCENE_DEF, f.read()))
    if os.path.isfile(meta_path):
        with open(meta_path, "rb") as f:
            entries.append(("meta.json", KIND_META_JSON, f.read()))

    pack = build_pack(scene_id, entries)
    if len(pack) > MAX_PACK_BYTES:
        die("容器体积 %d 超过上限 %d" % (len(pack), MAX_PACK_BYTES))
    names = verify_pack(pack)
    with open(out_path, "wb") as f:
        f.write(pack)
    return out_path, len(pack), sorted(names.keys())


def main():
    parser = argparse.ArgumentParser(description="睡眠主题包打包工具（SLTP v1）")
    parser.add_argument("--scene-dir", help="单个场景目录（含 sleep_<id>.jpg）")
    parser.add_argument("--scene-id", help="场景 id（缺省取目录名）")
    parser.add_argument("--all", action="store_true", help="按 index.json 打包全部场景")
    parser.add_argument("--root", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                        help="睡眠资源根目录（默认 data/sleep）")
    args = parser.parse_args()

    targets = []
    if args.all:
        index_path = os.path.join(args.root, "index.json")
        if not os.path.isfile(index_path):
            die("缺少清单文件：%s" % index_path)
        with open(index_path, "r", encoding="utf-8") as f:
            index = json.load(f)
        for item in index.get("assets", []):
            scene_id = item.get("id")
            if not scene_id:
                continue
            targets.append((os.path.join(args.root, scene_id), scene_id))
    elif args.scene_dir:
        targets.append((args.scene_dir, args.scene_id))
    else:
        parser.error("须指定 --scene-dir 或 --all")

    for scene_dir, scene_id in targets:
        out_path, size, names = pack_scene(scene_dir, scene_id)
        print("[pack_sleep_theme] %s → %s（%d 字节，条目：%s）" %
              (scene_id, os.path.basename(out_path), size, ", ".join(names)))


if __name__ == "__main__":
    main()

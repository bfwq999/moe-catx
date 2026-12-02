# -*- coding: utf-8 -*-
"""时钟主题背景容器（CLKP）的产物契约校验（REQ-28，CLKP 新契约）。

自 REQ-23 起，设备端（`embedded2/main/clock/clock_theme.cc`）与**服务端导入**
（`core/utils/clock_import.py::validate_clkp_file`）统一只接受 `CLKP` 容器：

    0      : magic b"CLKP"               (4)
    4      : uint32 保留（版本/标志）
    8      : uint16 entry_count          (c)
    10     : uint16 design 版本号
    12..20 : uint64 保留（容器总字节数等）
    20     : uint32 body_crc   = crc32(bytes[32:])
    24     : uint32 header_crc = crc32(bytes[0:24])
    28..32 : 保留
    32     : c * 32 字节条目表，每项为：
              name[16] | offset:u32 | size:u32 | reserved:u8[8]
              name 以首个 '\\0' 截断；offset/size 指向容器尾部拼接的 payload 区

    payload 区（紧跟条目表）：每项 = 前述 offset/size 指向的原始字节（如 bg 为 JPEG，
    layout 为 JSON）。设备端只消费其中 name=="bg" 的 JPEG 背景与 name=="layout" 的布局。

> 历史说明：REQ-18/19 时代是「12 字节 gfx 头 + 裸 EAF / esp_mmap_assets」容器，已在
> REQ-23 迁移时废弃。本模块不再认可旧格式，凡是 magic 非 `CLKP` 一律判为过期容器。

校验顺序（先便宜后昂贵、先结构性后语义性）：
    too_short -> legacy_esp_mmap_assets -> body_crc_mismatch -> header_crc_mismatch
              -> empty_entries -> entry_overflow -> missing_bg -> ok
"""
import json
import os
import struct
import zlib

# CLKP 容器固定布局（与 build_clock_theme.pack_container / clock_theme.cc 一致）。
CLKP_MAGIC = b"CLKP"
HEADER_SIZE = 32          # 头部固定 32 字节（含双 CRC 与保留字段）
ENTRY_SIZE = 32           # 每条目 32 字节
NAME_LENGTH = 16          # 条目名固定 16 字节（'\0' 截断）
# 设备端 clock_theme.cc 解析时必读的两条目：背景 JPEG 与布局 JSON。
CLKP_BG_ENTRY = "bg"
CLKP_LAYOUT_ENTRY = "layout"

# 单容器体积上限，纯防御性（避免恶意/损坏数据导致越界计算）。
MAX_CONTAINER = 8 * 1024 * 1024


def validate_container_bytes(data):
    """校验一段容器字节是否为合法 CLKP。返回 `(ok: bool, reason: str)`。

    reason 取值：`ok` / `too_short` / `legacy_esp_mmap_assets` / `body_crc_mismatch` /
    `header_crc_mismatch` / `empty_entries` / `entry_overflow` / `missing_bg` /
    `parse_error`。
    """
    if not isinstance(data, (bytes, bytearray)):
        return False, "too_short"
    if len(data) < HEADER_SIZE:
        return False, "too_short"
    # 非 CLKP 一律视为 REQ-18/19 过期容器（esp_mmap_assets / gfx 头），不再支持。
    if data[:4] != CLKP_MAGIC:
        return False, "legacy_esp_mmap_assets"

    try:
        body_crc = int.from_bytes(data[20:24], "little")
        header_crc = int.from_bytes(data[24:28], "little")
        if len(data) > MAX_CONTAINER:
            return False, "entry_overflow"
        if (zlib.crc32(data[32:]) & 0xFFFFFFFF) != body_crc:
            return False, "body_crc_mismatch"
        if (zlib.crc32(data[:24]) & 0xFFFFFFFF) != header_crc:
            return False, "header_crc_mismatch"

        cnt, _design = struct.unpack_from("<HH", data, 8)
        if cnt < 1:
            return False, "empty_entries"

        names = []
        for i in range(cnt):
            off = HEADER_SIZE + i * ENTRY_SIZE
            if off + ENTRY_SIZE > len(data):
                return False, "entry_overflow"
            name = data[off:off + NAME_LENGTH].split(b"\x00", 1)[0].decode(
                "utf-8", "replace"
            )
            o, s = struct.unpack_from("<II", data, off + 16)
            if s < 0 or o < HEADER_SIZE or o + s > len(data):
                return False, "entry_overflow"
            names.append(name)

        # 设备端必读的背景条目缺失 -> 无法渲染，判非法。
        if CLKP_BG_ENTRY not in names:
            return False, "missing_bg"
        return True, "ok"
    except Exception:  # noqa: BLE001 - 任何解析异常都归为结构损坏
        return False, "parse_error"


def validate_container_file(path):
    """校验磁盘上的容器文件。文件缺失返回 `(False, "not_found")`。"""
    if not os.path.isfile(path):
        return False, "not_found"
    with open(path, "rb") as f:
        return validate_container_bytes(f.read())


def iter_registered_themes(clock_dir):
    """遍历 `data/clock/index.json` 登记的主题，产出 `(clock_id, theme_dir, manifest)`。

    index.json 缺失或非法时返回空列表（与 `ClockHandler._load_index` 的容错一致）。
    """
    index_path = os.path.join(clock_dir, "index.json")
    if not os.path.isfile(index_path):
        return []
    try:
        with open(index_path, "r", encoding="utf-8") as f:
            index = json.load(f)
    except (OSError, ValueError):
        return []

    themes = []
    for entry in index.get("clocks", []):
        clock_id = entry.get("id")
        if not clock_id:
            continue
        sub = entry.get("path") or clock_id
        theme_dir = os.path.join(clock_dir, sub)
        themes.append((clock_id, theme_dir, _load_manifest(theme_dir)))
    return themes


def _load_manifest(theme_dir):
    manifest_path = os.path.join(theme_dir, "manifest.json")
    if not os.path.isfile(manifest_path):
        return {}
    try:
        with open(manifest_path, "r", encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def validate_manifest_bg(theme_dir, manifest):
    """校验主题清单 `bg.path` 指向的文件是否为合法 CLKP 容器。

    返回 `(ok, reason)`；`bg.path` 缺失时返回 `(False, "no_bg_path")`。
    """
    bg = (manifest or {}).get("bg") or {}
    rel = bg.get("path")
    if not rel:
        return False, "no_bg_path"
    target = os.path.normpath(os.path.join(theme_dir, os.path.basename(rel)))
    return validate_container_file(target)

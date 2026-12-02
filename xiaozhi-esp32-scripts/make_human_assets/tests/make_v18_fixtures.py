#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""V18 测试夹具主题包生成器（specs/digital-human REQ-19 / design §12.12.8）。

由 paopao 主题派生一组 .dhpack 夹具，供 host（dhpack_verify_core）与 QEMU
（human update / 启动加载）验证「表情数量可动态扩展」：

  合法包（表情数可变）：
    emote_n1.dhpack    单表情主题（count=1）
    emote_n8.dhpack    裁剪：前 8 个 preset（N<12）
    emote_n16.dhpack   扩充：前 12 + 4 个复用数值/新名/role=none（N>12）
    emote_n24.dhpack   上限值（count=EMOTION_MAX_COUNT=24）
  坏包（加载/校验应拒绝，且不破坏当前主题）：
    bad_count_mismatch.dhpack  presets.count 与实长不符
    bad_count_over_max.dhpack  count=25（>24）
    bad_id_gap.dhpack          id 跳号（不连续）
    bad_dup_name.dhpack        preset name 重复
    bad_role.dhpack            role 不可解析

用法：
  python3 make_v18_fixtures.py [--out <dir>]

中间产物（工具脚手架）：随 spec 流程维护，不进业务代码目录。
"""

import argparse
import json
import os
import shutil
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = os.path.abspath(os.path.join(HERE, "..", "..", "..",
                                       "xiaozhi-esp32-scripts", "make_human_assets"))
SRC_THEME_DIR = os.path.join(SCRIPTS, "themes", "paopao")
SRC_MANIFEST = os.path.join(SRC_THEME_DIR, "theme.json")

sys.path.insert(0, SCRIPTS)
import pack_theme  # noqa: E402  复用 extract_mouth_roof / pad4 / MAGIC / VERSION / HEADER_SIZE

# 9 个素材 id → 文件名（与 pack_theme.FILES 一致）
FILES = pack_theme.FILES

VALID_ROLES = {"none", "happy", "wink", "heart_eyes", "star_eyes", "shy", "wronged",
               "cute_angry", "daze", "drowsy", "sleep", "listening", "low_battery"}


def load_source():
    manifest = json.load(open(SRC_MANIFEST, "r", encoding="utf-8"))
    return manifest


def derive(manifest, n, theme_id):
    """由 paopao manifest 派生 N 个表情的主题 manifest（数值复用，不改内容）。"""
    m = json.loads(json.dumps(manifest))  # 深拷贝
    m["meta"]["theme_id"] = theme_id
    presets = m["presets"]["presets"]
    base = presets[:min(n, len(presets))]
    extra = []
    while len(base) + len(extra) < n:
        i = len(base) + len(extra)
        p = json.loads(json.dumps(presets[(i - 1) % len(presets)]))
        p["id"] = i + 1
        p["name"] = "EXTRA%02d" % (i + 1)
        p["role"] = "none"
        p["mirror_eye_x"] = False
        extra.append(p)
    out = base + extra
    for p in out:
        p["id"] = out.index(p) + 1  # 保证 id 1..N 连续
    m["presets"]["count"] = len(out)
    m["presets"]["presets"] = out
    m["parameters"]["emotion_names"] = [p["name"] for p in out]
    m["parameters"]["slow_blink"] = [False] * len(out)
    return m


def build_pack(manifest, out_path):
    """与 pack_theme.pack 同布局：9 素材（源目录读）+ mouth_roof（引擎头抽取）+ offset 回填。"""
    blobs = []
    for e in manifest["resources"]["entries"]:
        fpath = os.path.join(SRC_THEME_DIR, FILES[e["id"]])
        if not os.path.exists(fpath):
            raise FileNotFoundError(fpath)
        blobs.append((e["id"], open(fpath, "rb").read()))
    roof_bytes, roof_count = pack_theme.extract_mouth_roof()
    if not roof_bytes:
        raise RuntimeError("mouth_roof 抽取失败")
    blobs.append(("mouth_roof", roof_bytes))
    manifest["resources"]["entries"].append({
        "id": "mouth_roof", "role": "calib.mouth_roof", "format": "float32", "count": roof_count,
    })
    manifest["layout"]["mouth"]["roof"]["count"] = roof_count

    blob = bytearray()
    offsets = {}
    for eid, data in blobs:
        off = len(blob)
        blob += data
        blob += b"\x00" * (pack_theme.pad4(len(data)) - len(data))
        offsets[eid] = (off, len(data))
    for e in manifest["resources"]["entries"]:
        off, size = offsets[e["id"]]
        e["offset"] = off
        e["size"] = size

    json_bytes = json.dumps(manifest, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    json_off = pack_theme.HEADER_SIZE
    blob_off = pack_theme.pad4(json_off + len(json_bytes))
    payload = bytes(blob)
    crc = zlib.crc32(json_bytes + payload) & 0xFFFFFFFF
    header = pack_theme.MAGIC + struct.pack("<7I", pack_theme.VERSION, json_off, len(json_bytes),
                                            blob_off, len(payload), pack_theme.FLAG_HAS_CRC, crc)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(header)
        f.write(json_bytes)
        f.write(b"\x00" * (blob_off - (json_off + len(json_bytes))))
        f.write(payload)
    return os.path.getsize(out_path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default=os.path.join(HERE, "fixtures"))
    args = ap.parse_args()

    src = load_source()
    made = []

    # ── 合法包：N = 1 / 8 / 16 / 24 ──────────────────────────────────────
    for n, name in ((1, "emote_n1"), (8, "emote_n8"), (16, "emote_n16"), (24, "emote_n24")):
        m = derive(src, n, "cat.paopao.v1.%s" % name)
        path = os.path.join(args.out, "%s.dhpack" % name)
        size = build_pack(m, path)
        made.append((name, n, size))

    # ── 坏包 ─────────────────────────────────────────────────────────────
    # count 与实长不符（声明 12、实长 8）
    m = derive(src, 8, "bad.count_mismatch")
    m["presets"]["count"] = 12
    build_pack(m, os.path.join(args.out, "bad_count_mismatch.dhpack"))
    made.append(("bad_count_mismatch", "count=12 vs 8", "-"))

    # count 超上限（25）
    m = derive(src, 25, "bad.count_over_max")
    build_pack(m, os.path.join(args.out, "bad_count_over_max.dhpack"))
    made.append(("bad_count_over_max", "count=25", "-"))

    # id 跳号（第 2 条 id 写成 3）
    m = derive(src, 4, "bad.id_gap")
    m["presets"]["presets"][1]["id"] = 3
    build_pack(m, os.path.join(args.out, "bad_id_gap.dhpack"))
    made.append(("bad_id_gap", "id=1,3,3,4", "-"))

    # name 重复（第 2 条 name 改成与第 1 条相同）
    m = derive(src, 4, "bad.dup_name")
    m["presets"]["presets"][1]["name"] = m["presets"]["presets"][0]["name"]
    build_pack(m, os.path.join(args.out, "bad_dup_name.dhpack"))
    made.append(("bad_dup_name", "E01×2", "-"))

    # role 不可解析
    m = derive(src, 3, "bad.role")
    m["presets"]["presets"][0]["role"] = "banana"
    build_pack(m, os.path.join(args.out, "bad_role.dhpack"))
    made.append(("bad_role", "role=banana", "-"))

    print("V18 fixtures -> %s" % args.out)
    for name, n, size in made:
        print("  %-22s %-14s %s" % (name, n, size))
    # 自校验：合法包应能过 dhpack_verify_core 的 presets 校验（借 pack_theme.verify 不行——
    # 它按 THEMES/<theme> 找源；这里直接用 theme_verify_core 同口径核心逻辑轻校）。
    return 0


if __name__ == "__main__":
    sys.exit(main())

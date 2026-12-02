#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""导出睡眠主题的场景定义（scene.json）到服务端托管目录。

场景表的**唯一来源是设备端引擎源码** `main/sleep/sleep_fx.c`（引擎内置场景表），
本脚本按参考工程 `sleep-os/tools/export_scenes.py` 的同构解析规则把场景表导出为 JSON，
作为主题包容器条目 `scene.json` 的素材（data-model §5.3）——实现「服务端新增主题、
设备不改代码不重新烧录」。

用法：
    python3 export_sleep_scene_def.py                     # 用默认引擎源码路径导出全部场景
    python3 export_sleep_scene_def.py --engine <sleep_fx.c> --out-root <data/sleep>
"""
import argparse
import json
import os
import re
import sys

# 效果类型枚举值（与引擎 sleep_fx.h 的 sfx_type_t 一一对应）
TYPES = {
    "SFX_FIRE": 1, "SFX_GLOW": 2, "SFX_BREATH": 3, "SFX_BEND": 4, "SFX_FACE": 5,
    "SFX_SKY": 6, "SFX_FLOOR": 7, "SFX_LAMP": 8, "SFX_WATER": 9, "SFX_SURF": 10,
    "SFX_SWAY": 11, "SFX_CURTAIN": 12, "SFX_HALO": 13, "SFX_CLOUD": 14, "SFX_PURR": 15,
    "SFX_PERSON": 16, "SFX_STEAM": 17, "SFX_WIND": 18, "SFX_FIREFLY": 19, "SFX_RAIN": 20,
    "SFX_WASH": 21, "SFX_VEIL": 22, "SFX_LIGHTS": 23, "SFX_SHEET": 24, "SFX_TRAIL": 25,
    "SFX_FLASH": 26,
}

# 引擎源码默认路径（相对本脚本：../../../../xiaozhi-esp32-embedded2/main/sleep/sleep_fx.c）
DEFAULT_ENGINE = os.path.normpath(os.path.join(
    os.path.dirname(os.path.abspath(__file__)),
    "..", "..", "..", "..", "xiaozhi-esp32-embedded2", "main", "sleep", "sleep_fx.c"))


def nums(text):
    """解析 C 初始化列表中的整数（字符字面量 'P' 转其码值）。"""
    text = re.sub(r"'(.)'", lambda m: str(ord(m.group(1))), text)
    return [int(v) for v in re.findall(r"-?\d+", text)]


def parse_scenes(src_path):
    """从引擎源码解析场景表 → {scene_id: {id, effects[]}}。"""
    with open(src_path, encoding="utf-8") as f:
        src = f.read()

    tables = {}
    for kind, name, body in re.findall(r"static const sfx_(star|key)_t (\w+)\[\] = \{(.*?)\n\};", src, re.S):
        body = re.sub(r"//[^\n]*", "", body)
        tables[name] = [nums(g) for g in re.findall(r"\{([^{}]*)\}", body)]

    scenes = {}
    for _var, sid, body in re.findall(
            r"static const sfx_scene_t (\w+) = \{\s*\"(\w+)\",\s*\d+,\s*\{(.*?)\n    \},\n\};", src, re.S):
        body = re.sub(r"//[^\n]*", "", body)
        effects = []
        for m in re.finditer(
                r"\{(SFX_\w+), \{([^}]*)\}, \{([^}]*)\},\s*(\w+),\s*([^,]*?),\s*(\w+),\s*([^}]*?)\}", body):
            effects.append({
                "type": TYPES[m.group(1)],
                "rect": nums(m.group(2)),
                "p": (nums(m.group(3)) + [0] * 16)[:16],
                "stars": tables.get(m.group(4), []),
                "keys": tables.get(m.group(6), []),
            })
        scenes[sid] = {"id": sid, "effects": effects}
    if not scenes:
        raise SystemExit("未从引擎源码解析出任何场景（格式是否变化？）")
    return scenes


def main():
    parser = argparse.ArgumentParser(description="导出睡眠主题场景定义 scene.json")
    parser.add_argument("--engine", default=DEFAULT_ENGINE, help="引擎源码路径（main/sleep/sleep_fx.c）")
    parser.add_argument("--out-root", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                        help="睡眠资源根目录（默认 data/sleep）")
    args = parser.parse_args()

    if not os.path.isfile(args.engine):
        raise SystemExit("引擎源码不存在：%s" % args.engine)

    scenes = parse_scenes(args.engine)
    for sid, scene in scenes.items():
        scene_dir = os.path.join(args.out_root, sid)
        if not os.path.isdir(scene_dir):
            os.makedirs(scene_dir, exist_ok=True)
        payload = {"schema": 1, "id": scene["id"], "effects": scene["effects"]}
        out_path = os.path.join(scene_dir, "scene.json")
        with open(out_path, "w", encoding="utf-8") as f:
            json.dump(payload, f, ensure_ascii=False, indent=1, sort_keys=True)
            f.write("\n")
        print("[export_sleep_scene_def] %s → %s（%d 个效果）" %
              (sid, os.path.relpath(out_path, args.out_root), len(scene["effects"])))


if __name__ == "__main__":
    main()

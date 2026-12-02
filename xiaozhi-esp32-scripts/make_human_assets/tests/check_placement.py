#!/usr/bin/env python3
"""AC-23：按 design §10.3 口径复算 3 个 emotion_0*.json 的屏上尺寸并断言部件级量化阈值。

口径（与固件 digital_human.cc DrawPart 的 DHN1 分支一致）：
    S      = min(screen / canvas_w, screen / canvas_h)
    oy_    = (screen - canvas_h * S) / 2
    ref_tex: tw = round(canvas_w * SX_max * S)   # SX_max = 该 res_id 在全部表情中的最大 scale_x
             th = round(canvas_h * SY_max * S)
    disp   = canvas_w * scale_x * S / tw          # LVGL zoom 各向同性，横纵共用
    部件框 = (tw * disp) x (th * disp)            # 框宽 == 466 * scale_x（与纹理尺寸解耦）
    墨迹   = contain(源裁剪图 -> tw x th) 后按 disp 缩放
    屏中心 = (x * S + ox_, y * S + oy_)

断言（AC-23）：眼宽跨度>=6px / 眉长跨度>=6px / 嘴宽跨度>=15px / 头宽跨度>=15px /
    头中心纵位移>=21px / 头中心横位移>=9px / 身宽跨度>=13px / 眼 |rot|<=12 / 眉 |rot|<=40

用法：
    python3 check_placement.py [--emotion-dir <dir>] [--images-dir <dir>] [--screen 466]
退出码 0 = 全部通过；1 = 有未达标项；2 = 数据缺失/解析失败。
"""
import argparse
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SCRIPTS = REPO / "xiaozhi-esp32-scripts" / "make_human_assets"
sys.path.insert(0, str(SCRIPTS))

import make_human_assets as M  # noqa: E402  （复用打包脚本的 decode_raw / resolve_image）

THRESHOLDS = [
    # (指标名, 阈值, 比较符, 说明)
    ("眼宽跨度(px)", 6.0, ">=", "三表情单眼框宽 max-min"),
    ("眉长跨度(px)", 6.0, ">=", "三表情眉框宽 max-min"),
    ("嘴宽跨度(px)", 15.0, ">=", "三表情嘴框宽 max-min"),
    ("头宽跨度(px)", 15.0, ">=", "三表情头框宽 max-min"),
    ("头纵位移(px)", 21.0, ">=", "三表情头中心屏幕 y 的 max-min"),
    ("头横位移(px)", 9.0, ">=", "三表情头中心屏幕 x 的 max-min"),
    ("身宽跨度(px)", 13.0, ">=", "三表情身框宽 max-min"),
    ("眼|rot|(°)", 12.0, "<=", "全部眼部件旋转绝对值上限"),
    ("眉|rot|(°)", 40.0, "<=", "全部眉部件旋转绝对值上限"),
]

PART_KEY = {
    "PART_BODY": "BODY", "PART_HEAD": "HEAD",
    "PART_EYE_L": "EYE_L", "PART_EYE_R": "EYE_R",
    "PART_BROW_L": "BROW_L", "PART_BROW_R": "BROW_R",
    "PART_MOUTH": "MOUTH",
}


def span(vals):
    return max(vals) - min(vals)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--emotion-dir", default=str(SCRIPTS / "assets" / "emotion"))
    ap.add_argument("--images-dir", default=str(SCRIPTS / "assets" / "images"))
    ap.add_argument("--screen", type=int, default=466)
    args = ap.parse_args()

    emo_dir = Path(args.emotion_dir)
    images_dir = Path(args.images_dir)
    screen = args.screen

    res = json.loads((emo_dir / "resource.json").read_text(encoding="utf-8"))
    canvas = res.get("canvas", {})
    cw, ch = int(canvas.get("width", 1080)), int(canvas.get("height", 810))
    s = min(screen / float(cw), screen / float(ch))
    oy = (screen - ch * s) / 2.0

    emos = [json.loads(p.read_text(encoding="utf-8"))
            for p in sorted(emo_dir.glob("emotion_*.json"))]
    if len(emos) != 3:
        print("✗ 期望 3 个 emotion_*.json，实得 %d" % len(emos))
        return 2

    # 各 res_id 的最大 scale → ref_tex 尺寸（与 collect_res_demand 同口径）
    demand, paths = {}, {}
    for it in res.get("res_map", []):
        paths[it["res_id"]] = M.resolve_image(it.get("path", ""), images_dir)
    for e in emos:
        for part in e["parts"]:
            pl = part.get("placement") or {}
            sc = float(pl.get("scale", 1.0))
            rid = part.get("res_id")
            cur = demand.get(rid, (0.0, 0.0))
            demand[rid] = (max(cur[0], float(pl.get("scale_x", sc))),
                           max(cur[1], float(pl.get("scale_y", sc))))
    tex = {}
    for rid, (sx, sy) in demand.items():
        tw = max(1, min(512, int(round(cw * sx * s))))
        th = max(1, min(512, int(round(ch * sy * s))))
        src = paths.get(rid)
        if src is None:
            print("✗ res_id %s 无可用图片" % rid)
            return 2
        scw, sch, _ = M.decode_raw(src)
        k = min(tw / scw, th / sch)
        tex[rid] = (tw, th, max(1, int(round(scw * k))), max(1, int(round(sch * k))))
    print("S=%.6f oy_=%.2f" % (s, oy))
    for rid, (tw, th, iw, ih) in sorted(tex.items()):
        print("  ref_tex %-8s %dx%d  墨迹 %dx%d" % (rid, tw, th, iw, ih))

    # 逐表情逐部件复算
    per = {}
    for e in emos:
        name = e.get("name", "?")
        print("\n== %s (id=%s)" % (name, e.get("emotion_id")))
        for part in e["parts"]:
            pl = part.get("placement") or {}
            rid = part.get("res_id")
            sc = float(pl.get("scale", 1.0))
            sx = float(pl.get("scale_x", sc))
            tw, th, iw, ih = tex[rid]
            disp = (cw * sx * s) / tw
            fw, fh = tw * disp, th * disp
            cx = pl.get("x", 0) * s
            cy = pl.get("y", 0) * s + oy
            rot = float(pl.get("rotation", 0))
            print("   %-12s rot=%-6.1f 中心=(%.1f,%.1f) 框=%.1fx%.1f 墨迹=%.1fx%.1f"
                  % (part["name"], rot, cx, cy, fw, fh, iw * disp, ih * disp))
            key = PART_KEY.get(part["name"], part["name"])
            per.setdefault(key, []).append((fw, cx, cy, rot))

    def widths(k):
        return [v[0] for v in per[k]]

    metrics = {
        "眼宽跨度(px)": span(widths("EYE_L") + widths("EYE_R")),
        "眉长跨度(px)": span(widths("BROW_L") + widths("BROW_R")),
        "嘴宽跨度(px)": span(widths("MOUTH")),
        "头宽跨度(px)": span(widths("HEAD")),
        "头纵位移(px)": span([v[2] for v in per["HEAD"]]),
        "头横位移(px)": span([v[1] for v in per["HEAD"]]),
        "身宽跨度(px)": span(widths("BODY")),
        "眼|rot|(°)": max(abs(v[3]) for v in per["EYE_L"] + per["EYE_R"]),
        "眉|rot|(°)": max(abs(v[3]) for v in per["BROW_L"] + per["BROW_R"]),
    }

    print("\n── AC-23 部件级量化 ──")
    ok = True
    for name, thr, op, note in THRESHOLDS:
        v = metrics[name]
        good = (v >= thr) if op == ">=" else (v <= thr)
        ok = ok and good
        print("  %s %-14s = %7.2f   阈值 %s %.1f   %s   (%s)"
              % ("✓" if good else "✗", name, v, op, thr,
                 "PASS" if good else "FAIL", note))
    print("\n结论：AC-23 %s" % ("PASS（退出码 0）" if ok else "FAIL（退出码 1）"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""AC-94（20261106_dh-expr-pack-ui）：表情预览图资产链的部署产物检查。

断言（scripts 侧主闸；asset 路由读取由 server pytest 守护、移动端 URL 由 mobile jest 守护——
三段合一即 IT-12）：
  ① 服务端仓库 index.json 每个登记主题的 expressions[].icon 与磁盘文件一一对应
     （无缺登记、无悬空路径），每项含 id/name/icon 三键；
  ② 每个表情预览图是合法 PNG（magic 8 字节）且非空（>0 字节）；
  ③ 预览图**不进设备 bin**：部署的主题 bin 字节面不含 "previews/" 路径串；
  ④ 预览图生成失败语义：generate_previews 对无 levels 主题抛异常（部署链据此整体失败）。

用法：
    python3 tests/check_expr_previews.py [--data-dir ../../xiaozhi-esp32-server/data]
退出码 0 = 全部通过；1 = 有未达标项。
"""
import argparse
import json
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SCRIPTS = REPO / "xiaozhi-esp32-scripts" / "make_human_assets"
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"

RESULTS = []


def chk(ok, label, detail=""):
    print("  %s %-58s %s" % ("✓" if ok else "✗", label, detail))
    RESULTS.append(ok)
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default=str(REPO / "xiaozhi-esp32-server" / "data"))
    args = ap.parse_args()

    xz_root = Path(args.data_dir) / "xiaozhi"
    index_path = xz_root / "index.json"
    if not index_path.is_file():
        print("跳过：服务端主题仓库未部署（%s 不存在）" % index_path)
        return 1

    index = json.loads(index_path.read_text(encoding="utf-8"))
    themes = [t for t in index.get("themes", []) if isinstance(t, dict)]

    print("== ① 索引 expressions[].icon 与磁盘文件一一对应 ==")
    for entry in themes:
        exprs = entry.get("expressions")
        if not isinstance(exprs, list) or not exprs:
            chk(False, "主题 %s expressions 登记" % entry.get("id"), "缺失或为空")
            continue
        ok_all = True
        for item in exprs:
            if not (isinstance(item, dict) and item.get("id")
                    and item.get("name") is not None and item.get("icon")):
                ok_all = chk(False, "主题 %s 表情项三键齐备" % entry.get("id"), str(item)[:60])
                continue
            icon_path = xz_root / item["icon"]
            if not icon_path.is_file():
                ok_all = chk(False, "icon 悬空路径 %s" % item["icon"], "文件不存在")
        chk(ok_all, "主题 %s：%d 个表情 icon 全部对应磁盘文件"
            % (entry.get("id"), len(exprs)))

    print("== ② 预览图 PNG 合法且非空 ==")
    for entry in themes:
        for item in entry.get("expressions", []) or []:
            icon_path = xz_root / (item.get("icon") or "")
            if not icon_path.is_file():
                continue
            data = icon_path.read_bytes()
            chk(data[:8] == PNG_MAGIC and len(data) > 0,
                "%s" % item["icon"], "%d bytes" % len(data))

    print("== ③ 预览图不进设备 bin ==")
    for entry in themes:
        bin_path = xz_root / (entry.get("file") or "")
        if not bin_path.is_file():
            chk(False, "主题 %s 资源包存在" % entry.get("id"), str(bin_path))
            continue
        blob = bin_path.read_bytes()
        chk(b"previews/" not in blob,
            "主题 %s bin 不含 previews/ 路径串" % entry.get("id"),
            "%d bytes" % len(blob))

    print("== ④ 生成失败语义（无 levels 主题 → 抛异常） ==")
    sys.path.insert(0, str(SCRIPTS))
    from tools.make_expr_previews import generate_previews  # noqa: E402

    import tempfile
    import os
    with tempfile.TemporaryDirectory() as td:
        (Path(td) / "theme.json").write_text(
            json.dumps({"meta": {}, "expressions": {}}), encoding="utf-8")
        try:
            generate_previews(td, os.path.join(td, "out"))
            chk(False, "无 levels 主题生成应抛异常", "未抛出")
        except RuntimeError:
            chk(True, "无 levels 主题生成应抛异常", "RuntimeError")

    print()
    total, passed = len(RESULTS), sum(1 for r in RESULTS if r)
    print("AC-94 部署产物检查：%d/%d 项通过" % (passed, total))
    return 0 if passed == total else 1


if __name__ == "__main__":
    sys.exit(main())

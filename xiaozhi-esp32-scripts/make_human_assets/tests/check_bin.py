#!/usr/bin/env python3
"""AC-24：校验 human.bin（DHN1 自包含包）与数据源齐备性。

断言：
  ① assets/emotion 4 个 json（resource.json + emotion_01..03.json）与 assets/images 5 张 png 齐备；
  ② magic = DHN1、format_ver = 1、emotion_count = 3、名称恰为 微笑/哭/生气；
  ③ res_map 恰 5 项（HEAD/BODY/EYE/EYEBROW/MOUTH），每项 res_id/path/ref_tex_w/h/blob_offset/blob_len 齐备；
  ④ 长度自洽（16 + json_len + blob_len == 文件长度），每个 blob 段是合法 PNG（magic 8 字节）。

用法：
    python3 check_bin.py [--bin <human.bin>] [--emotion-dir <dir>] [--images-dir <dir>]
退出码 0 = 全部通过；1 = 有未达标项。
"""
import argparse
import json
import struct
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SCRIPTS = REPO / "xiaozhi-esp32-scripts" / "make_human_assets"
FW = REPO / "xiaozhi-esp32-embedded2"

EXPECT_RES = ["HEAD", "BODY", "EYE", "EYEBROW", "MOUTH"]
EXPECT_EMO = ["微笑", "哭", "生气"]
PNG_MAGIC = b"\x89PNG\r\n\x1a\n"


def chk(ok, label, detail=""):
    print("  %s %-42s %s" % ("✓" if ok else "✗", label, detail))
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default=str(FW / "main" / "assets" / "human" / "human.bin"))
    ap.add_argument("--emotion-dir", default=str(SCRIPTS / "assets" / "emotion"))
    ap.add_argument("--images-dir", default=str(SCRIPTS / "assets" / "images"))
    args = ap.parse_args()

    emo_dir, img_dir = Path(args.emotion_dir), Path(args.images_dir)
    bin_path = Path(args.bin)

    print("── ① 数据源齐备 ──")
    ok = True
    jsons = ["resource.json", "emotion_01.json", "emotion_02.json", "emotion_03.json"]
    for j in jsons:
        p = emo_dir / j
        ok = chk(p.is_file(), "emotion/%s" % j, "%dB" % p.stat().st_size if p.exists() else "缺失") and ok
    for r in EXPECT_RES:
        p = img_dir / ("%s.png" % r.lower())
        ok = chk(p.is_file(), "images/%s.png" % r.lower(),
                 "%dB" % p.stat().st_size if p.exists() else "缺失") and ok

    print("\n── ② 产物 human.bin ──")
    if not bin_path.is_file():
        print("  ✗ 产物不存在：%s" % bin_path)
        return 1
    d = bin_path.read_bytes()
    ok = chk(d[:4] == b"DHN1", "magic == DHN1", repr(d[:4])) and ok
    ver, rsv = struct.unpack_from("<HH", d, 4)
    ok = chk(ver == 1, "format_ver == 1", str(ver)) and ok
    jlen = struct.unpack_from("<I", d, 8)[0]
    header = json.loads(d[12:12 + jlen].decode("utf-8"))
    blob_len = struct.unpack_from("<I", d, 12 + jlen)[0]
    ok = chk(16 + jlen + blob_len == len(d), "长度自洽 16+json+blob == size",
             "%d vs %dB" % (16 + jlen + blob_len, len(d))) and ok
    ok = chk(header.get("format") == "DHN1", "header.format == DHN1", str(header.get("format"))) and ok
    ok = chk(header.get("format_ver") == 1, "header.format_ver == 1", str(header.get("format_ver"))) and ok

    emos = header.get("emotions") or []
    names = [e.get("name") for e in emos]
    ok = chk(header.get("emotion_count") == 3, "emotion_count == 3",
             str(header.get("emotion_count"))) and ok
    ok = chk(len(emos) == 3, "emotions 数组长度 == 3", str(len(emos))) and ok
    ok = chk(names == EXPECT_EMO, "表情名 == 微笑/哭/生气", "/".join(map(str, names))) and ok

    print("\n── ③ res_map ──")
    rmap = header.get("res_map") or []
    ok = chk(len(rmap) == 5, "res_map 恰 5 项", str(len(rmap))) and ok
    ok = chk([it.get("res_id") for it in rmap] == EXPECT_RES,
             "res_id 顺序 == HEAD/BODY/EYE/EYEBROW/MOUTH",
             "/".join(str(it.get("res_id")) for it in rmap)) and ok
    blob_ok = True
    for it in rmap:
        need = all(k in it for k in ("res_id", "path", "ref_tex_w", "ref_tex_h",
                                     "blob_offset", "blob_len"))
        seg = d[16 + jlen + it["blob_offset"]:16 + jlen + it["blob_offset"] + it["blob_len"]]
        is_png = seg[:8] == PNG_MAGIC
        in_range = it["blob_offset"] + it["blob_len"] <= blob_len
        good = need and is_png and in_range and it["ref_tex_w"] > 0 and it["ref_tex_h"] > 0
        blob_ok = blob_ok and good
        ok = chk(good, "%-8s 纹理%dx%d" % (it.get("res_id"), it.get("ref_tex_w", 0),
                                           it.get("ref_tex_h", 0)),
                 "%dB  PNG=%s  区间=%s  字段=%s" % (it.get("blob_len", 0), is_png, in_range, need)) and ok

    print("\n产物：%s（%dB，纹理 blob %dB）" % (bin_path, len(d), blob_len))
    print("结论：AC-24 %s" % ("PASS（退出码 0）" if ok else "FAIL（退出码 1）"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

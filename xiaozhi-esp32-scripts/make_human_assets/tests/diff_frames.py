#!/usr/bin/env python3
"""AC-22：数字人三表情整屏帧差异量化（纯标准库，读 BMP 24/32bpp）。

口径（design §10.8）：
  - 同一渲染实现（human_preview 复用固件 digital_human.cc）、同一 --shot 时刻导出的单帧；
  - 逐通道容差 8/255：任一通道 |Δ| > tol 即计为差异像素；
  - 占比 = 差异像素数 / (466 * 466) = 差异像素数 / 217156。

用法：
    # 两两比对（三对）
    python3 diff_frames.py --pair smile.bmp cry.bmp --pair cry.bmp angry.bmp \
                           --pair smile.bmp angry.bmp --min 8.0
    # 噪声本底（同表情两次独立渲染）
    python3 diff_frames.py --self smile_1.bmp smile_2.bmp --self-max 0.5
退出码 0 = 全部达标；1 = 有未达标项；2 = 读图/参数错误。
"""
import argparse
import struct
import sys
from pathlib import Path


def read_bmp(path):
    """读 BMP（24bpp / 32bpp，BI_RGB），返回 (w, h, 自上而下的 RGB 三元组列表 bytes)。"""
    d = Path(path).read_bytes()
    if d[:2] != b"BM":
        raise ValueError("不是 BMP：%s" % path)
    off = struct.unpack_from("<I", d, 10)[0]
    hdr = struct.unpack_from("<I", d, 14)[0]
    if hdr != 40:
        raise ValueError("仅支持 BITMAPINFOHEADER(40)：%s" % path)
    w, h = struct.unpack_from("<ii", d, 18)
    bpp = struct.unpack_from("<H", d, 28)[0]
    comp = struct.unpack_from("<I", d, 30)[0]
    if comp != 0 or bpp not in (24, 32):
        raise ValueError("仅支持 BI_RGB 的 24/32bpp：%s（bpp=%d comp=%d）" % (path, bpp, comp))
    top_down = h < 0
    h = abs(h)
    bpx = bpp // 8
    row = (w * bpx + 3) & ~3
    px = bytearray(w * h * 3)
    for y in range(h):
        src_y = y if top_down else (h - 1 - y)
        base = off + src_y * row
        dst = y * w * 3
        line = d[base:base + w * bpx]
        for x in range(w):
            px[dst + x * 3 + 0] = line[x * bpx + 2]   # R
            px[dst + x * 3 + 1] = line[x * bpx + 1]   # G
            px[dst + x * 3 + 2] = line[x * bpx + 0]   # B
    return w, h, bytes(px)


def diff_pct(a, b, tol):
    """两帧逐通道容差比对，返回 (差异像素占比 %, 差异像素数, 总像素数)。"""
    wa, ha, pa = a
    wb, hb, pb = b
    if (wa, ha) != (wb, hb):
        raise ValueError("尺寸不一致：%dx%d vs %dx%d" % (wa, ha, wb, hb))
    n = wa * ha
    cnt = 0
    for i in range(0, n * 3, 3):
        if (abs(pa[i] - pb[i]) > tol or abs(pa[i + 1] - pb[i + 1]) > tol
                or abs(pa[i + 2] - pb[i + 2]) > tol):
            cnt += 1
    return cnt * 100.0 / n, cnt, n


def main():
    ap = argparse.ArgumentParser(description="数字人表情帧差异量化（AC-22）")
    ap.add_argument("--pair", nargs=2, action="append", default=[],
                    metavar=("A", "B"), help="两两比对的一对帧（可重复）")
    ap.add_argument("--self", nargs=2, action="append", default=[],
                    metavar=("A", "B"), help="同表情两次渲染的自差（可重复）")
    ap.add_argument("--tol", type=int, default=8, help="逐通道容差（默认 8/255）")
    ap.add_argument("--min", type=float, default=8.0, help="两两差异占比下限 %%")
    ap.add_argument("--self-max", type=float, default=0.5, help="自差占比上限 %%")
    args = ap.parse_args()

    if not args.pair and not args.self:
        print("✗ 至少给一组 --pair 或 --self")
        return 2

    cache = {}

    def load(p):
        if p not in cache:
            cache[p] = read_bmp(p)
        return cache[p]

    ok = True
    print("容差 tol=%d/255，分母 = 屏像素数" % args.tol)
    if args.pair:
        print("\n── 两两整屏差异（阈值 ≥ %.2f%%）──" % args.min)
        for a, b in args.pair:
            pct, cnt, n = diff_pct(load(a), load(b), args.tol)
            good = pct >= args.min
            ok = ok and good
            print("  %s %-28s vs %-28s = %6.2f%%  (%d/%d)  %s"
                  % ("✓" if good else "✗", Path(a).name, Path(b).name, pct, cnt, n,
                     "PASS" if good else "FAIL"))
    if args.self:
        print("\n── 噪声本底：同表情两次渲染自差（阈值 < %.2f%%）──" % args.self_max)
        for a, b in args.self:
            pct, cnt, n = diff_pct(load(a), load(b), args.tol)
            good = pct < args.self_max
            ok = ok and good
            print("  %s %-28s vs %-28s = %6.2f%%  (%d/%d)  %s"
                  % ("✓" if good else "✗", Path(a).name, Path(b).name, pct, cnt, n,
                     "PASS" if good else "FAIL"))
    print("\n结论：AC-22 %s" % ("PASS（退出码 0）" if ok else "FAIL（退出码 1）"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())

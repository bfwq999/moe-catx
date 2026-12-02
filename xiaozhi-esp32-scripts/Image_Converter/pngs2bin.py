#!/usr/bin/env python3
"""
One-click converter: read all static images (PNG / JPEG / BMP / GIF / WebP /
TIFF ...) from ./images and convert them to LVGL .bin files (with LVGL image
header) into ./output.

Usage:
    # convert everything in images/ with default settings
    python pngs2bin.py

    # custom color format / resize / compress
    python pngs2bin.py --cf RGB565 --size 466x466 --compress RLE

    # custom input / output directories
    python pngs2bin.py --input my_icons --output build

Color format (--cf):
    RGB565A8  - 16bpp + 8bpp alpha map (for images with transparency) [default]
    RGB565     - 16bpp, no alpha (for opaque images)
    ARGB8888   - 32bpp with alpha
    AUTO       - pick I1/2/4/8 based on palette size (for simple icons)
    ... any other LVGL ColorFormat name is accepted.

The generated .bin files are directly consumable by esp_emote_assets'
process_board_icon_collection (which only collects .bin / listen.eaf).
"""

import argparse
import os
import sys
import tempfile
from pathlib import Path

# LVGLImage lives next to this script
sys.path.insert(0, str(Path(__file__).resolve().parent))
from LVGLImage import LVGLImage, ColorFormat, CompressMethod  # noqa: E402

try:
    from PIL import Image
except ImportError:
    raise ImportError("Need Pillow package, do `pip3 install Pillow`")


# 支持的静态图片后缀（不区分大小写）
SUPPORTED_EXTS = ["png", "jpg", "jpeg", "bmp", "gif", "webp", "tiff", "tif"]


def find_images(directory: str):
    """Return a sorted list of supported static image file paths under directory."""
    p = Path(directory)
    if not p.is_dir():
        return []
    exts = [f"*.{e}" for e in SUPPORTED_EXTS]
    files = []
    for ext in exts:
        files.extend(p.rglob(ext))
        files.extend(p.rglob(ext.upper()))
    return sorted(str(f) for f in files)


def parse_size(text: str):
    if not text:
        return None
    try:
        w, h = text.lower().split("x")
        return int(w), int(h)
    except ValueError:
        raise argparse.ArgumentTypeError(
            f"invalid --size '{text}', expected WxH e.g. 466x466")


def main():
    here = Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(
        description="Convert static images (png/jpg/jpeg/bmp/gif...) in the "
                    "input directory to LVGL .bin files.")
    ap.add_argument("--input", "-i", default=str(here / "images"),
                    help="input directory with images (default: ./images)")
    ap.add_argument("--output", "-o", default=str(here / "output"),
                    help="output directory for .bin files (default: ./output)")
    ap.add_argument("--cf", default="RGB565",
                    help="LVGL color format (default: RGB565, opaque)")
    ap.add_argument("--size", "-s", type=parse_size, default=(466, 466),
                    help="resize to WxH before convert, e.g. 466x466 "
                         "(default: 466x466)")
    ap.add_argument("--compress", default="RLE",
                    choices=["NONE", "RLE", "LZ4"],
                    help="compression method (default: RLE)")
    ap.add_argument("--align", type=int, default=1,
                    help="stride alignment in bytes (default: 1)")
    ap.add_argument("--premultiply", action="store_true",
                    help="pre-multiply color with alpha")
    args = ap.parse_args()

    files = find_images(args.input)
    if not files:
        print(f"No image files found in: {args.input}")
        return 1

    # resolve color format
    try:
        cf = ColorFormat[args.cf]
    except KeyError:
        print(f"Invalid --cf '{args.cf}'. Available: "
              + ", ".join(c.name for c in ColorFormat))
        return 1

    compress = CompressMethod[args.compress]
    os.makedirs(args.output, exist_ok=True)

    print(f"Input : {args.input}")
    print(f"Output: {args.output}")
    size_str = f", size={args.size[0]}x{args.size[1]}" if args.size else ""
    print(f"Found {len(files)} image file(s) "
          f"(cf={cf.name}, compress={compress.name}{size_str})")
    print("-" * 50)

    ok = 0
    for src in files:
        name = os.path.splitext(os.path.basename(src))[0]
        out_path = os.path.join(args.output, name + ".bin")
        try:
            png_src = src
            tmp = None
            # 非 PNG 或需要缩放时，先用 Pillow 解码并转成临时 PNG
            need_raster = not src.lower().endswith(".png")
            if args.size or need_raster:
                with Image.open(src) as im:
                    im = im.convert("RGBA") if cf.has_alpha else im.convert("RGB")
                    if args.size:
                        im = im.resize(args.size, Image.Resampling.LANCZOS)
                    tmp = tempfile.NamedTemporaryFile(
                        suffix=".png", delete=False).name
                    im.save(tmp, "PNG")
                    png_src = tmp
            img = LVGLImage().from_png(png_src, cf)
            if tmp:
                os.unlink(tmp)
            img.adjust_stride(align=args.align)
            if args.premultiply and img.cf.has_alpha:
                img.premultiply()
            img.to_bin(out_path, compress=compress)
            ok += 1
            print(f"  [OK] {name}.bin ({img.w}x{img.h}, {img.data_len} bytes)")
        except Exception as e:
            print(f"  [FAIL] {os.path.basename(src)}: {e}")

    print("-" * 50)
    print(f"Done: {ok}/{len(files)} converted.")
    return 0 if ok == len(files) else 1


if __name__ == "__main__":
    sys.exit(main())

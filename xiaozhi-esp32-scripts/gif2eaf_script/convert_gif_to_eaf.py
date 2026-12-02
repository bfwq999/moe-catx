#!/usr/bin/env python3
"""
Convert all GIF files in gif/ to EAF and drop them into build/,
keeping the original base filename (only the extension changes gif -> eaf).

Resize / bit-depth / split-height are handled SERVER-SIDE by Espressif's
online service (https://esp32-gif.espressif.com/), so no local Pillow or
gif_resize dependency is needed. The client just forwards the target
parameters in the API query string, e.g.:

    https://esp32-gif.espressif.com/api/v1/convert
        ?split_height=32&bit_depth=4&resize_w=466&resize_h=466&filename=clock2.gif

Examples (run with the system python3 that has `requests` installed):
    python3 convert_gif_to_eaf.py
    python3 convert_gif_to_eaf.py --input gif --output ../emoji_large \
        --bit-depth 8 --encoding rle --resize 466x466
    python3 convert_gif_to_eaf.py --resize off        # keep original size
"""

import sys
import time
import argparse
import requests
from pathlib import Path


API_URL = "https://esp32-gif.espressif.com/api/v1/convert"


def parse_resize(value):
    """Parse a 'WxH' resize string; 'off'/'none' return None (no resize)."""
    if value is None:
        return None
    v = value.strip().lower()
    if v in ("off", "none", ""):
        return None
    try:
        w, h = v.split("x")
        return (int(w), int(h))
    except ValueError:
        raise SystemExit(
            f"Error: invalid --resize '{value}', expected WxH (e.g. 466x466) "
            f"or 'off' to skip resizing.")


def convert_file(input_path, output_path, bit_depth, split_height, resize):
    """Convert a single GIF to EAF via the online service. Returns True on success."""
    input_path = Path(input_path)
    if not input_path.exists():
        print(f"Error: file not found: {input_path}")
        return False
    if output_path is None:
        output_path = input_path.with_suffix(".eaf")
    output_path = Path(output_path)

    params = {
        "bit_depth": bit_depth,
        "split_height": split_height,
        "filename": input_path.name,
    }
    if resize:
        params["resize_w"] = resize[0]
        params["resize_h"] = resize[1]

    print(f"Converting: {input_path.name} -> {output_path.name}")
    if resize:
        print(f"  resize: {resize[0]}x{resize[1]} (server-side)")
    print(f"  bit_depth={bit_depth} split_height={split_height}")

    try:
        with open(input_path, "rb") as f:
            gif_data = f.read()

        session = requests.Session()
        session.headers.update({
            "User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36",
            "Accept": "*/*",
            "Origin": "https://esp32-gif.espressif.com",
            "Referer": "https://esp32-gif.espressif.com/",
        })

        response = session.post(
            API_URL,
            params=params,
            data=gif_data,
            headers={"Content-Type": "image/gif"},
            timeout=120,
        )
    except requests.exceptions.Timeout:
        print("  Error: request timeout")
        return False
    except requests.exceptions.RequestException as e:
        print(f"  Error: network error - {e}")
        return False

    if response.status_code != 200 or len(response.content) <= 16:
        print(f"  Error: HTTP {response.status_code}")
        if response.text:
            print(f"  Response: {response.text[:200]}")
        return False
    if response.content[0] != 0x89:  # EAF magic byte
        print("  Error: response is not valid EAF format")
        print(f"  First bytes: {response.content[:20].hex()}")
        return False

    with open(output_path, "wb") as f:
        f.write(response.content)
    print(f"  Success: {len(response.content)} bytes saved")
    return True


def main():
    parser = argparse.ArgumentParser(
        description="Convert GIF files in gif/ to EAF in build/ via Espressif online service")
    parser.add_argument("--input", "-i",
                        help="Input dir with GIF files (default: <script>/gif)")
    parser.add_argument("--output", "-o",
                        help="Output dir for EAF files (default: <script>/build)")
    parser.add_argument("--bit-depth", "-b", type=int, choices=[4, 8, 24], default=8,
                        help="Color bit depth (default: 8)")
    parser.add_argument("--encoding", "-e", choices=["rle", "huffman", "jpeg"], default="rle",
                        help="(kept for compatibility; not forwarded to the API)")
    parser.add_argument("--split-height", type=int, default=32,
                        help="Server-side split height (default: 32)")
    parser.add_argument("--resize", "-s", default="466x466",
                        help="Resize to WxH server-side (default: 466x466). "
                             "Use 'off' to keep original size.")
    parser.add_argument("--recursive", "-r", action="store_true",
                        help="Search the input dir recursively")
    args = parser.parse_args()

    script_dir = Path(__file__).resolve().parent
    input_dir = Path(args.input) if args.input else (script_dir / "gif")
    output_dir = Path(args.output) if args.output else (script_dir / "build")

    try:
        resize = parse_resize(args.resize)
    except SystemExit as e:
        print(str(e))
        return 1

    if not input_dir.is_dir():
        print(f"Error: input dir not found: {input_dir}")
        return 1
    output_dir.mkdir(parents=True, exist_ok=True)

    gif_files = (list(input_dir.rglob("*.gif")) if args.recursive
                 else list(input_dir.glob("*.gif")))
    if not gif_files:
        print(f"No GIF files found in {input_dir}")
        return 0

    print(f"Input : {input_dir}")
    print(f"Output: {output_dir}")
    print(f"Found {len(gif_files)} GIF file(s) "
          f"(bit_depth={args.bit_depth}, split_height={args.split_height}, "
          f"resize={args.resize})")
    print("-" * 50)

    ok = 0
    for i, gif_file in enumerate(gif_files, 1):
        out_path = output_dir / gif_file.with_suffix(".eaf").name
        print(f"[{i}/{len(gif_files)}] ", end="", flush=True)
        if convert_file(gif_file, out_path, args.bit_depth,
                        args.split_height, resize):
            ok += 1
        # Rate limiting to avoid overwhelming the server
        if i < len(gif_files):
            time.sleep(0.5)

    print("-" * 50)
    print(f"Done: {ok}/{len(gif_files)} converted.")
    return 0 if ok == len(gif_files) else 1


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""
Convert all GIF files under clock input dir to EAF and drop them into
clock/build/.

This script uses the offline converter (no network): it imports convert_file
directly from gif_to_eaf_offline.py and performs the conversion in-process.

Layout (relative to this script, .../scripts/gif2eaf_script):
    input  : ./clock          (clock sources; create it and drop GIFs in)
    output : ./clock/build    (EAF output for clock assets)

Examples:
    python3 convert_clock.py
    python3 convert_clock.py --recursive --resize 360x360 --debug
    python3 convert_clock.py --bit-depth 8
"""

import sys
import argparse
from pathlib import Path

# Offline converter (no network). Imported in-process.
_OFFLINE_ENCODINGS = {"raw", "rle"}


def main():
    parser = argparse.ArgumentParser(
        description='Convert clock GIF files to EAF into clock/build/')
    parser.add_argument('--input', '-i',
                        help='Input dir with GIF files (default: <script>/clock)')
    parser.add_argument('--output', '-o',
                        help='Output dir for EAF files (default: <script>/clock/build)')
    parser.add_argument('--bit-depth', '-b', type=int, choices=[4, 8, 24], default=8,
                        help='Color bit depth (default: 8)')
    parser.add_argument('--encoding', '-e', choices=['raw', 'rle', 'huffman'], default='huffman',
                        help='Compression encoding for offline converter (default: huffman, matches official service)')
    parser.add_argument('--resize', '-s', default='466x466',
                        help='Resize to WxH (server-side, default: 466x466). '
                             'Use "off" to keep original size.')
    parser.add_argument('--split-height', type=int, default=32,
                        help='Server-side split height (default: 32)')
    parser.add_argument('--recursive', '-r', action='store_true',
                        help='Search the input dir recursively')
    parser.add_argument('--debug', '-d', action='store_true', help='Show debug info')
    args = parser.parse_args()

    script_dir = Path(__file__).resolve().parent
    sys.path.insert(0, str(script_dir))
    try:
        from gif_to_eaf_offline import convert_file
    except ImportError as e:
        print(f"Error: failed to import convert_file from gif_to_eaf_offline: {e}")
        print("Make sure Pillow is installed (`pip install pillow`).")
        return 1

    input_dir = Path(args.input) if args.input else (script_dir / 'clock')
    output_dir = Path(args.output) if args.output else (script_dir / 'clock' / 'build')

    resize = None
    if args.resize and args.resize.lower() != 'off':
        try:
            w, h = args.resize.lower().split('x')
            resize = (int(w), int(h))
        except ValueError:
            print(f"Error: invalid --resize '{args.resize}', expected WxH (e.g. 360x360)")
            return 1

    if not input_dir.is_dir():
        print(f"Error: input dir not found: {input_dir}")
        return 1
    output_dir.mkdir(parents=True, exist_ok=True)

    gif_files = (list(input_dir.rglob('*.gif')) if args.recursive
                 else list(input_dir.glob('*.gif')))
    if not gif_files:
        print(f"No GIF files found in {input_dir}")
        return 0

    print(f"Clock -> EAF (offline, no network)")
    print(f"Input : {input_dir}")
    print(f"Output: {output_dir}")
    print(f"Found {len(gif_files)} GIF file(s) "
          f"(bit_depth={args.bit_depth}, encoding={args.encoding}"
          f"{', resize=' + args.resize if resize else ''})")
    print("-" * 50)

    ok = 0
    for i, gif_file in enumerate(gif_files, 1):
        out_path = output_dir / gif_file.with_suffix('.eaf').name
        print(f"[{i}/{len(gif_files)}] ", end="")
        if convert_file(gif_file, out_path,
                        bit_depth=args.bit_depth,
                        encoding=args.encoding,
                        resize=resize,
                        split_height=args.split_height):
            ok += 1

    print("-" * 50)
    print(f"Done: {ok}/{len(gif_files)} converted.")
    if ok != len(gif_files):
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())

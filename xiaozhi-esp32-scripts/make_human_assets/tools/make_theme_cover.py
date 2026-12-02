"""从主题源合成移动端封面（零第三方依赖）。

封面不入主题源目录（打包要求「目录内不得有未被主题描述引用的 PNG」），单放在
`covers/<id>.png`，由 make_human_assets.py 的 `--deploy-server-data` 一并部署。

合成口径：按主题描述的 parts 顺序，把每个部件的当前图片（image 或首帧）按其 place
做最近邻缩放后 alpha-over 到主题逻辑画布上，并以 CALM 表情对应的可见性为准。
不追求与设备渲染逐像素一致——封面只用于移动端列表辨识度。

用法：
    python3 tools/make_theme_cover.py --theme paopao
"""

import argparse
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..'))
sys.path.insert(0, ROOT)
sys.path.insert(0, HERE)

import pngio  # noqa: E402
from gen_robot_theme_src import write_png  # noqa: E402


def first_frame(part):
    """取部件的首帧图片与摆位：(image_rel, place) 或 None。"""
    if part.get('type') == 'mask':
        return None
    img = part.get('image')
    if isinstance(img, str) and isinstance(part.get('place'), list):
        return img, part['place']
    frames = part.get('frames')
    if isinstance(frames, dict) and frames:
        for _, v in frames.items():
            if isinstance(v, str) and isinstance(part.get('place'), list):
                return v, part['place']
            if isinstance(v, dict) and v.get('image') and isinstance(v.get('place'), list):
                return v['image'], v['place']
            break
    return None


def scale(img, dw, dh):
    """最近邻缩放（素材尺寸与 place 不一致时兜底）。"""
    if img.w == dw and img.h == dh:
        return img
    out = bytearray(dw * dh * 4)
    for y in range(dh):
        sy = min(img.h - 1, y * img.h // dh)
        for x in range(dw):
            sx = min(img.w - 1, x * img.w // dw)
            s = (sy * img.w + sx) * 4
            d = (y * dw + x) * 4
            out[d:d + 4] = img.data[s:s + 4]
    return pngio.PngImage(dw, dh, bytes(out))


def compose(theme_dir, size=None):
    theme = json.load(open(os.path.join(theme_dir, 'theme.json'), encoding='utf-8'))
    lw, lh = theme['meta']['logic_size']
    canvas = bytearray(lw * lh * 4)
    drawn = 0
    for part in theme.get('parts', []):
        got = first_frame(part)
        if not got:
            continue
        rel, place = got
        px, py, pw, ph = [int(v) for v in place[:4]]
        src = pngio.decode_rgba(os.path.join(theme_dir, rel))
        src = scale(src, pw, ph)
        for y in range(max(0, py), min(lh, py + ph)):
            for x in range(max(0, px), min(lw, px + pw)):
                s = ((y - py) * pw + (x - px)) * 4
                a = src.data[s + 3]
                if a == 0:
                    continue
                d = (y * lw + x) * 4
                if a == 255:
                    canvas[d:d + 4] = src.data[s:s + 4]
                else:
                    af = a / 255.0
                    inv = 1.0 - af
                    for c in range(3):
                        canvas[d + c] = int(src.data[s + c] * af + canvas[d + c] * inv)
                    canvas[d + 3] = 255
        drawn += 1
    return lw, lh, bytes(canvas), drawn


def main():
    ap = argparse.ArgumentParser(description='从主题源合成移动端封面')
    ap.add_argument('--theme', required=True, help='主题源目录名')
    ap.add_argument('--out', default=None, help='输出 PNG，默认 covers/<id>.png')
    args = ap.parse_args()

    theme_dir = os.path.join(ROOT, 'themes', args.theme)
    if not os.path.isdir(theme_dir):
        print('失败：找不到主题源目录 %s' % theme_dir)
        return 1
    out = args.out or os.path.join(ROOT, 'covers', args.theme + '.png')
    os.makedirs(os.path.dirname(out), exist_ok=True)

    lw, lh, data, drawn = compose(theme_dir)

    def pixel_fn(x, y):
        i = (y * lw + x) * 4
        return tuple(data[i:i + 4])

    write_png(out, lw, lh, pixel_fn)
    print('封面 OK  %s  （%dx%d，合成 %d 个部件）' % (out, lw, lh, drawn))
    return 0


if __name__ == '__main__':
    sys.exit(main())

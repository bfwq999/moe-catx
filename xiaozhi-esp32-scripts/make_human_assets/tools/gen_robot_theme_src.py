"""生成第二个数字人主题「机器人 ROBOT」的主题源（零第三方依赖）。

为什么用程序生成而不是画素材：本主题的目的是验证「多主题共存 + 用户端切换」链路，
不是做美术；程序化生成可入仓、可复现、不引入美术资产依赖，且天然满足 V20 的
主题源形态（图片部件 + 单一主题描述，无中间二进制产物）。

产物（均基于脚本自身位置推导，可在任意工作目录运行）：
    <make_human_assets>/themes/robot/theme.json    主题描述（v3 / rig/v3）
    <make_human_assets>/themes/robot/assets/*.png  被引用的部件 PNG（无多余图）
    <make_human_assets>/covers/robot.png           移动端封面（不入主题源，避免被打包。
                                                   打包要求「目录内不得有未被 theme.json
                                                   引用的 PNG」，故封面放在主题源之外）

用法：
    python3 tools/gen_robot_theme_src.py
"""

import json
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..'))
THEME_ROOT = os.path.join(ROOT, 'themes')
COVER_ROOT = os.path.join(ROOT, 'covers')

OUT_SIZE = 360  # 与出厂主题一致的逻辑画布尺寸

# ─────────────────────────────── 最小 PNG 编码 ───────────────────────────────
def _chunk(typ, data):
    return (struct.pack('>I', len(data)) + typ + data
            + struct.pack('>I', zlib.crc32(typ + data) & 0xFFFFFFFF))


def write_png(path, w, h, pixel_fn):
    """写 8bit RGBA 非隔行 PNG。pixel_fn(x, y) -> (r, g, b, a)。"""
    rows = bytearray()
    for y in range(h):
        rows.append(0)  # filter: None
        for x in range(w):
            r, g, b, a = pixel_fn(x, y)
            rows.extend((max(0, min(255, int(r))), max(0, min(255, int(g))),
                         max(0, min(255, int(b))), max(0, min(255, int(a)))))
    raw = _chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
    raw += _chunk(b'IDAT', zlib.compress(bytes(rows), 9))
    raw += _chunk(b'IEND', b'')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + raw)


# ─────────────────────────── 几何绘制小工具 ───────────────────────────
def _in_rr(x, y, w, h, r):
    """圆角矩形判定（局部坐标 0..w,0..h）。"""
    r = max(0, min(int(r), min(w, h) // 2))
    if x < 0 or y < 0 or x >= w or y >= h:
        return False
    cx = min(max(x, r), w - 1 - r)
    cy = min(max(y, r), h - 1 - r)
    return (x - cx) ** 2 + (y - cy) ** 2 <= r * r


def _in_ellipse(x, y, w, h, cx, cy, rx, ry):
    if rx <= 0 or ry <= 0:
        return False
    return ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0


def _lerp(c0, c1, t):
    t = max(0.0, min(1.0, t))
    return tuple(int(round(a + (b - a) * t)) for a, b in zip(c0, c1))


# ─────────────────────────── 各部件绘制（局部坐标） ───────────────────────────
STEEL_TOP = (196, 214, 244)
STEEL_BOT = (108, 132, 176)
VISOR = (16, 24, 44)
CYAN = (86, 240, 255)
BG_TOP = (16, 22, 42)
BG_BOT = (40, 56, 94)


def part_bg(w, h):
    def fn(x, y):
        if not _in_rr(x, y, w, h, 36):
            return (0, 0, 0, 0)
        c = _lerp(BG_TOP, BG_BOT, y / float(h))
        # 细网格：若隐若现的金属底板
        if x % 24 == 0 or y % 24 == 0:
            c = tuple(min(255, v + 14) for v in c)
        return c + (255,)
    return fn


def part_head(w, h):
    """机器人头壳：竖向渐变的圆角方块 + 左上高光 + 下缘暗边。"""
    def fn(x, y):
        if not _in_rr(x, y, w, h, 54):
            return (0, 0, 0, 0)
        c = _lerp(STEEL_TOP, STEEL_BOT, y / float(h))
        # 左上高光椭圆
        if _in_ellipse(x, y, w, h, w * 0.30, h * 0.20, w * 0.22, h * 0.13):
            c = tuple(min(255, v + 34) for v in c)
        # 下缘暗边
        if y > h * 0.88:
            c = tuple(int(v * 0.78) for v in c)
        return c + (255,)
    return fn


def part_visor(w, h):
    """护目镜：深色圆角条 + 内嵌高光边。"""
    def fn(x, y):
        if not _in_rr(x, y, w, h, 26):
            return (0, 0, 0, 0)
        edge = x < 3 or y < 3 or x > w - 4 or y > h - 4
        if edge:
            return (108, 132, 176, 255)
        if _in_rr(x, y, w, h, 26) and y < h * 0.22:
            return tuple(min(255, v + 60) for v in VISOR) + (255,)
        return VISOR + (255,)
    return fn


def part_eye_open(w, h):
    def fn(x, y):
        if not _in_ellipse(x, y, w, h, w / 2.0, h / 2.0, w / 2.0 - 1, h / 2.0 - 1):
            return (0, 0, 0, 0)
        c = CYAN
        # 瞳孔核 + 高光点
        if _in_ellipse(x, y, w, h, w / 2.0, h / 2.0, w * 0.22, h * 0.22):
            c = (10, 40, 70)
        if _in_ellipse(x, y, w, h, w * 0.36, h * 0.32, w * 0.12, h * 0.10):
            c = (240, 255, 255)
        return c + (255,)
    return fn


def part_eye_shut(w, h):
    def fn(x, y):
        band = abs(y - h / 2.0) <= max(2.0, h * 0.10)
        if band and abs(x - w / 2.0) <= w * 0.42:
            return CYAN + (255,)
        return (0, 0, 0, 0)
    return fn


def part_mouth_line(w, h):
    def fn(x, y):
        if abs(y - h / 2.0) <= max(2.0, h * 0.16) and abs(x - w / 2.0) <= w * 0.40:
            return (60, 220, 240, 255)
        return (0, 0, 0, 0)
    return fn


def part_mouth_smile(w, h):
    """笑：向下弯的弧带（中心低、两端高）。"""
    def fn(x, y):
        t = (x - w / 2.0) / (w / 2.0)
        cy = h * 0.34 + (t * t) * h * 0.34
        if abs(y - cy) <= max(2.0, h * 0.16) and abs(t) <= 0.86:
            return (120, 245, 200, 255)
        return (0, 0, 0, 0)
    return fn


def part_mouth_open(w, h):
    def fn(x, y):
        if _in_ellipse(x, y, w, h, w / 2.0, h / 2.0, w * 0.34, h * 0.40):
            return (28, 60, 96, 255)
        if _in_ellipse(x, y, w, h, w / 2.0, h * 0.62, w * 0.26, h * 0.22):
            return (255, 140, 150, 255)
        return (0, 0, 0, 0)
    return fn


def part_cheek(w, h):
    def fn(x, y):
        if _in_ellipse(x, y, w, h, w / 2.0, h / 2.0, w / 2.0 - 1, h / 2.0 - 1):
            return (255, 132, 168, 200)  # 半透明：覆盖 AC-47 的半透明像素存在性
        return (0, 0, 0, 0)
    return fn


def part_bulb(w, h):
    def fn(x, y):
        if not _in_ellipse(x, y, w, h, w / 2.0, h / 2.0, w / 2.0 - 1, h / 2.0 - 1):
            return (0, 0, 0, 0)
        if _in_ellipse(x, y, w, h, w * 0.36, h * 0.34, w * 0.14, h * 0.12):
            return (255, 240, 210, 255)
        return (255, 96, 76, 255)
    return fn


def part_antenna(w, h):
    def fn(x, y):
        if abs(x - w / 2.0) <= max(1.0, w * 0.22):
            return (150, 168, 200, 255)
        return (0, 0, 0, 0)
    return fn


def part_bolt(w, h):
    def fn(x, y):
        if not _in_ellipse(x, y, w, h, w / 2.0, h / 2.0, w / 2.0 - 1, h / 2.0 - 1):
            return (0, 0, 0, 0)
        cross = (abs(x - w / 2.0) <= max(1.0, w * 0.06)
                 or abs(y - h / 2.0) <= max(1.0, h * 0.06))
        return ((96, 112, 148, 255) if cross else (168, 186, 216, 255))
    return fn


# ─────────────────────────── 部件清单（绘制函数 + 尺寸 + 摆位） ───────────────────────────
# place = [x, y, w, h]，坐标基于 OUT_SIZE 的逻辑画布
PARTS = [
    # (素材相对名, 绘制函数, 素材宽, 素材高)
    ('assets/bg.png', part_bg, 360, 360),
    ('assets/antenna.png', part_antenna, 12, 44),
    ('assets/bulb.png', part_bulb, 28, 28),
    ('assets/head.png', part_head, 280, 280),
    ('assets/visor.png', part_visor, 250, 100),
    ('assets/eye_open.png', part_eye_open, 72, 72),
    ('assets/eye_shut.png', part_eye_shut, 72, 72),
    ('assets/mouth_line.png', part_mouth_line, 120, 40),
    ('assets/mouth_smile.png', part_mouth_smile, 120, 40),
    ('assets/mouth_open.png', part_mouth_open, 120, 40),
    ('assets/cheek.png', part_cheek, 60, 30),
    ('assets/bolt.png', part_bolt, 20, 20),
]

PLACE = {
    'assets/bg.png': [0, 0, 360, 360],
    'assets/antenna.png': [174, 12, 12, 44],
    'assets/bulb.png': [166, 0, 28, 28],
    'assets/head.png': [40, 40, 280, 280],
    'assets/visor.png': [55, 118, 250, 100],
    'assets/eye_open.png': [98, 146, 72, 72],
    'assets/eye_shut.png': [98, 146, 72, 72],
    'assets/mouth_line.png': [120, 236, 120, 40],
    'assets/mouth_smile.png': [120, 236, 120, 40],
    'assets/mouth_open.png': [120, 236, 120, 40],
    'assets/cheek.png': [72, 214, 60, 30],
    'assets/bolt.png': [54, 56, 20, 20],
}


def build_theme():
    params = [
        {'name': 'RoboEyeOpen', 'min': 0, 'max': 1, 'neutral': 1},
        {'name': 'RoboBlink', 'min': 0, 'max': 1, 'neutral': 0, 'discrete': True},
        {'name': 'RoboMouth', 'min': 0, 'max': 2, 'neutral': 0, 'discrete': True},
        {'name': 'RoboCheek', 'min': 0, 'max': 1, 'neutral': 0},
        {'name': 'RoboLean', 'min': -1, 'max': 1, 'neutral': 0},
        {'name': 'RoboGlow', 'min': 0, 'max': 1, 'neutral': 1},
    ]
    base = {'RoboEyeOpen': 1, 'RoboBlink': 0, 'RoboMouth': 0,
            'RoboCheek': 0, 'RoboLean': 0, 'RoboGlow': 1}

    def expr(**over):
        p = dict(base)
        p.update(over)
        return {'levels': {'H': {'params': dict(p)}}}

    return {
        'meta': {'theme_id': 'robot', 'name': 'ROBOT', 'version': 3,
                 'engine': 'rig/v3', 'logic_size': [OUT_SIZE, OUT_SIZE]},
        'parameters': params,
        'derived': [{'name': 'RoboEyeEff', 'op': 'mul', 'of': ['RoboEyeOpen']}],
        'parts': [
            {'id': 'bg', 'image': 'assets/bg.png', 'place': PLACE['assets/bg.png'],
             'z': 0, 'locked': True},
            {'id': 'botgrp', 'z': 5},
            {'id': 'antenna', 'parent': 'botgrp', 'image': 'assets/antenna.png',
             'place': PLACE['assets/antenna.png'], 'z': 6},
            {'id': 'bulb', 'parent': 'botgrp', 'image': 'assets/bulb.png',
             'place': PLACE['assets/bulb.png'], 'z': 7},
            {'id': 'head', 'parent': 'botgrp', 'image': 'assets/head.png',
             'place': PLACE['assets/head.png'], 'z': 10},
            {'id': 'visor', 'parent': 'botgrp', 'image': 'assets/visor.png',
             'place': PLACE['assets/visor.png'], 'z': 20},
            {'id': 'bolt_l', 'parent': 'botgrp', 'image': 'assets/bolt.png',
             'place': PLACE['assets/bolt.png'], 'z': 15},
            {'id': 'bolt_r', 'parent': 'botgrp', 'image': 'assets/bolt.png',
             'place': [286, 56, 20, 20], 'z': 15},
            {'id': 'cheek_l', 'parent': 'botgrp', 'image': 'assets/cheek.png',
             'place': PLACE['assets/cheek.png'], 'z': 22},
            {'id': 'cheek_r', 'parent': 'botgrp', 'image': 'assets/cheek.png',
             'place': [228, 214, 60, 30], 'z': 22},
            {'id': 'eye_l', 'parent': 'botgrp', 'z': 30, 'frame': 'open', 'fade_ms': 60,
             'frames': {
                 'open': {'image': 'assets/eye_open.png',
                          'place': PLACE['assets/eye_open.png']},
                 'shut': {'image': 'assets/eye_shut.png',
                          'place': PLACE['assets/eye_shut.png']}}},
            {'id': 'eye_r', 'parent': 'botgrp', 'z': 30, 'frame': 'open', 'fade_ms': 60,
             'frames': {
                 'open': {'image': 'assets/eye_open.png', 'place': [190, 146, 72, 72]},
                 'shut': {'image': 'assets/eye_shut.png', 'place': [190, 146, 72, 72]}}},
            {'id': 'mouth', 'parent': 'botgrp', 'z': 30, 'frame': 'line', 'fade_ms': 40,
             'frames': {
                 'line': {'image': 'assets/mouth_line.png',
                          'place': PLACE['assets/mouth_line.png']},
                 'smile': {'image': 'assets/mouth_smile.png',
                           'place': PLACE['assets/mouth_smile.png']},
                 'open': {'image': 'assets/mouth_open.png',
                          'place': PLACE['assets/mouth_open.png']}}},
        ],
        'bindings': [
            {'param': 'RoboEyeEff', 'part': 'eye_l', 'prop': 'alpha',
             'curve': [[0, 0], [1, 1]]},
            {'param': 'RoboEyeEff', 'part': 'eye_r', 'prop': 'alpha',
             'curve': [[0, 0], [1, 1]]},
            {'param': 'RoboBlink', 'part': 'eye_l', 'prop': 'frame',
             'map': ['open', 'shut']},
            {'param': 'RoboBlink', 'part': 'eye_r', 'prop': 'frame',
             'map': ['open', 'shut']},
            {'param': 'RoboMouth', 'part': 'mouth', 'prop': 'frame',
             'map': ['line', 'smile', 'open']},
            {'param': 'RoboCheek', 'part': 'cheek_l', 'prop': 'alpha', 'scale': 1},
            {'param': 'RoboCheek', 'part': 'cheek_r', 'prop': 'alpha', 'scale': 1},
            {'param': 'RoboLean', 'part': 'botgrp', 'prop': 'tx', 'scale': 12},
            {'param': 'RoboGlow', 'part': 'bulb', 'prop': 'alpha', 'scale': 1},
        ],
        'expressions': {
            'CALM': expr(RoboEyeOpen=1, RoboMouth=0, RoboGlow=1),
            'HAPPY': expr(RoboMouth=1, RoboCheek=1),
            'SAD': expr(RoboEyeOpen=0.6, RoboLean=-1),
            'ANGRY': expr(RoboEyeOpen=0.8, RoboLean=1, RoboCheek=0.4),
            'SURPRISED': expr(RoboEyeOpen=1, RoboMouth=2, RoboGlow=1),
            'SLEEP': expr(RoboBlink=1, RoboEyeOpen=0, RoboGlow=0.2),
        },
        'behaviors': [{'id': 'robo_blink', 'type': 'pulse', 'param': 'RoboEyeOpen',
                       'interval_ms': [1800, 3200], 'dur_ms': 120, 'rise': 0.35}],
        'commands': {'touch:left': {'expression': 'SURPRISED', 'level': 'H'}},
    }


def render_parts(theme_dir):
    """写出全部被 theme.json 引用的 PNG（不多写一张）。"""
    for rel, fn, w, h in PARTS:
        write_png(os.path.join(theme_dir, rel), w, h, fn(w, h))


def render_cover(path):
    """封面：把头壳 / 护目镜 / 睁眼 / 笑脸 / 腮红 / 灯泡按同一摆位合成一张图。"""
    items = [
        (part_bg(360, 360), (0, 0)),
        (part_bulb(28, 28), (166, 0)),
        (part_antenna(12, 44), (174, 12)),
        (part_head(280, 280), (40, 40)),
        (part_bolt(20, 20), (54, 56)),
        (part_bolt(20, 20), (286, 56)),
        (part_visor(250, 100), (55, 118)),
        (part_cheek(60, 30), (72, 214)),
        (part_cheek(60, 30), (228, 214)),
        (part_eye_open(72, 72), (98, 146)),
        (part_eye_open(72, 72), (190, 146)),
        (part_mouth_smile(120, 40), (120, 236)),
    ]

    def pixel(x, y):
        out = [0, 0, 0, 0]
        for fn, (ox, oy) in items:
            r, g, b, a = fn(x - ox, y - oy)
            if a <= 0:
                continue
            af = a / 255.0
            inv = 1.0 - af
            out = [r * af + out[0] * inv, g * af + out[1] * inv,
                   b * af + out[2] * inv, 255.0 * af + out[3] * inv]
        return tuple(int(round(v)) for v in out)

    write_png(path, OUT_SIZE, OUT_SIZE, pixel)


def main():
    theme_dir = os.path.join(THEME_ROOT, 'robot')
    os.makedirs(os.path.join(theme_dir, 'assets'), exist_ok=True)
    os.makedirs(COVER_ROOT, exist_ok=True)

    render_parts(theme_dir)
    theme = build_theme()
    with open(os.path.join(theme_dir, 'theme.json'), 'w', encoding='utf-8') as f:
        json.dump(theme, f, ensure_ascii=False, indent=2)

    cover = os.path.join(COVER_ROOT, 'robot.png')
    render_cover(cover)

    print('主题源生成 OK  %s' % theme_dir)
    print('  部件 %d 个 / 参数 %d 个 / 表情 %d 个'
          % (len(theme['parts']), len(theme['parameters']), len(theme['expressions'])))
    print('封面生成 OK  %s' % cover)
    return 0


if __name__ == '__main__':
    sys.exit(main())

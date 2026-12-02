"""生成 V20 的资源包夹具（正反面），供打包自校验、反向校验与设备端 host 测试共用（AC-48 / AC-52）。

为什么不重复实现校验逻辑：Python（打包）、TypeScript（预览）、C（设备）三侧的校验规则无法
在语言层面共用同一份代码，但可以**共用同一组夹具**。本脚本产出夹具并写出 `index.json`
描述每个夹具的期望结论，三侧各自对自己的实现跑这组夹具，任一侧结论不符即暴露规则漂移
（见 design §18.11 H2 与 §18.12 偏差 1）。

用法：
    python3 specs/digital-human/artifacts/make_rig_fixtures.py

产物：
    specs/digital-human/artifacts/fixtures/
    ├── themes/min/            最小合法主题源（第一个：rigtest-min）
    ├── themes/alt/            第二个主题源（部件/参数/表情名全部不同）
    ├── src_missing_ref/       坏：主题缺 parts
    ├── src_extra_png/         坏：目录里有未被引用的素材
    ├── src_missing_png/       坏：引用的素材不存在
    ├── min.bin / alt.bin      合法包
    ├── bad_magic.bin          合法包改坏 magic
    ├── bad_version.bin        合法包改错版本号
    ├── bad_crc.bin            合法包篡改 CRC
    ├── truncated.bin          截断文件体
    ├── bad_entry_size.bin     条目 size 与 w*h*4 不符
    └── index.json             每个夹具的期望结论
"""

import json
import os
import shutil
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPTS = os.path.abspath(os.path.join(HERE, '..', '..', '..', 'xiaozhi-esp32-scripts',
                                       'make_human_assets'))
sys.path.insert(0, SCRIPTS)
import pack_rig  # noqa: E402

OUT = os.path.join(HERE, 'fixtures')
THEME_ROOT = os.path.join(OUT, 'themes')


# ─────────────────────────────── 最小 PNG 编码 ───────────────────────────────
def _chunk(typ, data):
    return (struct.pack('>I', len(data)) + typ + data
            + struct.pack('>I', zlib.crc32(typ + data) & 0xFFFFFFFF))


def write_png(path, w, h, pixel_fn):
    """写一个 8bit RGBA、非隔行的 PNG。pixel_fn(x, y) -> (r, g, b, a)。"""
    rows = bytearray()
    for y in range(h):
        rows.append(0)  # filter type None
        for x in range(w):
            rows.extend(pixel_fn(x, y))
    raw = _chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
    raw += _chunk(b'IDAT', zlib.compress(bytes(rows), 9))
    raw += _chunk(b'IEND', b'')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + raw)


def checker(size, c0, c1, alpha=255):
    return lambda x, y: (c0 if ((x // 4) + (y // 4)) % 2 == 0 else c1) + (alpha,)


# ─────────────────────────────── 主题描述 ───────────────────────────────
def min_theme():
    """最小合法主题：覆盖 image / frames / mask / group / clip / follow / 离散参数 / 派生参数。"""
    return {
        'meta': {'theme_id': 'rigtest-min', 'name': 'MIN', 'version': 3,
                 'engine': 'rig/v3', 'logic_size': [64, 64]},
        'parameters': [
            {'name': 'OpenAmt', 'min': 0, 'max': 1, 'neutral': 1},
            {'name': 'ShiftX', 'min': -1, 'max': 1, 'neutral': 0, 'group': 'lid'},
            {'name': 'WhichFace', 'min': 0, 'max': 1, 'neutral': 0, 'discrete': True},
        ],
        'derived': [{'name': 'OpenEff', 'op': 'mul', 'of': ['OpenAmt']}],
        'parts': [
            {'id': 'plate', 'image': 'assets/plate.png', 'place': [0, 0, 64, 64], 'z': 0,
             'locked': True},
            {'id': 'lidgrp', 'z': 5},
            {'id': 'window', 'type': 'mask', 'parent': 'lidgrp', 'z': 10, 'feather': 1,
             'columns': {'x0': 8, 'step': 1, 'n': 16},
             'shapes': {'open': {'top': [16] * 16, 'bot': [48] * 16},
                        'shut': {'top': [32] * 16, 'bot': [32] * 16}},
             'base': 'open'},
            {'id': 'pupil', 'parent': 'lidgrp', 'image': 'assets/pupil.png',
             'place': [16, 24, 32, 16], 'clip': 'window', 'z': 11},
            {'id': 'brows', 'parent': 'lidgrp', 'frames': {
                'a': {'image': 'assets/brow_a.png', 'place': [8, 8, 16, 8]},
                'b': {'image': 'assets/brow_b.png', 'place': [8, 8, 16, 8]}},
             'frame': 'a', 'fade_ms': 80, 'z': 12, 'follow': {'mask': 'window', 'edge': 'top'}},
        ],
        'bindings': [
            {'param': 'WhichFace', 'part': 'brows', 'prop': 'frame', 'map': ['a', 'b']},
            {'param': 'OpenEff', 'part': 'window', 'prop': 'shape', 'key': 'shut',
             'curve': [[0, 1], [1, 0]]},
            {'param': 'ShiftX', 'part': 'pupil', 'prop': 'tx', 'scale': 8},
        ],
        'expressions': {
            'CALM': {'levels': {'H': {'params': {'OpenAmt': 1, 'ShiftX': 0, 'WhichFace': 0}}}},
            'BLINKish': {'levels': {'H': {'params': {'OpenAmt': 0, 'WhichFace': 1}}},
                         'timing': {'in_ms': 100, 'hold_ms': 200, 'out_ms': 100}},
        },
        'behaviors': [{'id': 'tick', 'type': 'pulse', 'param': 'OpenAmt',
                       'interval_ms': [1000, 2000], 'dur_ms': 100, 'rise': 0.5}],
        'commands': {'touch:left': {'expression': 'BLINKish', 'level': 'H'}},
    }


def alt_theme():
    """第二个主题：部件名 / 参数名 / 表情名 / 素材名与第一主题全部不同（换角色不改代码）。"""
    return {
        'meta': {'theme_id': 'rigtest-alt', 'name': 'ALT', 'version': 3,
                 'engine': 'rig/v3', 'logic_size': [32, 32]},
        'parameters': [
            {'name': 'WingOpen', 'min': 0, 'max': 1, 'neutral': 1},
            {'name': 'TailWave', 'min': 0, 'max': 1, 'neutral': 0.5},
        ],
        'parts': [
            {'id': 'body', 'image': 'art/body.png', 'place': [0, 0, 32, 32], 'z': 0},
            {'id': 'wing', 'image': 'art/wing.png', 'place': [4, 6, 16, 16], 'z': 3,
             'pivot': [12, 14]},
        ],
        'bindings': [
            {'param': 'WingOpen', 'part': 'wing', 'prop': 'rot', 'scale': 30},
            {'param': 'TailWave', 'part': 'wing', 'prop': 'alpha', 'curve': [[0, 0.2], [1, 1]]},
        ],
        'expressions': {
            'SOAR': {'levels': {'H': {'params': {'WingOpen': 1, 'TailWave': 1}}}},
        },
    }


def write_theme_src(dirname, theme, extra_png=None, drop_png=None, root=THEME_ROOT):
    d = os.path.join(root, dirname)
    if os.path.isdir(d):
        shutil.rmtree(d)
    for rel, size, c0, c1 in [
            ('assets/plate.png', 64, (40, 40, 40), (200, 200, 200)),
            ('assets/pupil.png', 32, (10, 10, 60), (90, 90, 220)),
            ('assets/brow_a.png', 16, (120, 60, 20), (160, 100, 40)),
            ('assets/brow_b.png', 16, (20, 120, 60), (40, 160, 100)),
    ]:
        if rel == drop_png:
            continue
        write_png(os.path.join(d, rel), size, size, checker(size, c0, c1))
    if extra_png:
        write_png(os.path.join(d, extra_png), 8, 8, checker(8, (1, 2, 3), (4, 5, 6)))
    if extra_png or drop_png is None:
        pass
    with open(os.path.join(d, 'theme.json'), 'w', encoding='utf-8') as f:
        json.dump(theme, f, ensure_ascii=False, indent=2)
    return d


def main():
    if os.path.isdir(OUT):
        shutil.rmtree(OUT)
    os.makedirs(OUT)

    # 1) 两个合法主题源 + 打包
    min_dir = write_theme_src('min', min_theme())
    alt_dir = os.path.join(OUT, 'themes', 'alt')
    os.makedirs(alt_dir, exist_ok=True)
    write_png(os.path.join(alt_dir, 'art/body.png'), 32, 32, checker(32, (30, 30, 30), (210, 210, 210)))
    write_png(os.path.join(alt_dir, 'art/wing.png'), 16, 16, checker(16, (255, 80, 80), (255, 180, 180)))
    with open(os.path.join(alt_dir, 'theme.json'), 'w', encoding='utf-8') as f:
        json.dump(alt_theme(), f, ensure_ascii=False, indent=2)

    min_bin = pack_rig.build(min_dir)
    alt_bin = pack_rig.build(alt_dir)
    open(os.path.join(OUT, 'min.bin'), 'wb').write(min_bin)
    open(os.path.join(OUT, 'alt.bin'), 'wb').write(alt_bin)

    # 2) 坏包（对合法包做最小变形）
    def mutate(name, fn):
        raw = bytearray(min_bin)
        fn(raw)
        open(os.path.join(OUT, name), 'wb').write(bytes(raw))

    mutate('bad_magic.bin', lambda r: r.__setitem__(slice(0, 4), b'BAD!'))
    mutate('bad_version.bin', lambda r: r.__setitem__(slice(4, 8), struct.pack('<I', 99)))
    mutate('bad_crc.bin', lambda r: r.__setitem__(slice(12, 16), struct.pack('<I', 0)))

    def _cut(r):
        del r[len(r) // 2:]
    mutate('truncated.bin', _cut)

    def _bad_size(r):
        eo, ec = struct.unpack('<II', bytes(r[24:32]))
        # v3：size 为压缩后字节数，须 ≤ w*h*4；改成远超展开上限以触发 RIG_ERR_FORMAT
        struct.pack_into('<I', r, eo + 12, 999999)
    mutate('bad_entry_size.bin', _bad_size)

    # 3) 坏主题源（打包阶段应失败）
    # 坏主题源直接落在 fixtures/ 根下（便于按 index.json 的 dir 直接定位）
    bad_missing_ref = min_theme()
    del bad_missing_ref['parts']
    write_theme_src('src_missing_ref', bad_missing_ref, root=OUT)
    write_theme_src('src_extra_png', min_theme(), extra_png='assets/unused.png', root=OUT)
    write_theme_src('src_missing_png', min_theme(), drop_png='assets/pupil.png', root=OUT)

    # 4) 期望结论
    index = {
        'good_bins': [
            {'file': 'min.bin', 'expect': 'PASS', 'theme_id': 'rigtest-min'},
            {'file': 'alt.bin', 'expect': 'PASS', 'theme_id': 'rigtest-alt'},
        ],
        'bad_bins': [
            {'file': 'bad_magic.bin', 'expect': 'FAIL', 'reason': 'magic'},
            {'file': 'bad_version.bin', 'expect': 'FAIL', 'reason': 'version'},
            {'file': 'bad_crc.bin', 'expect': 'FAIL', 'reason': 'CRC'},
            {'file': 'truncated.bin', 'expect': 'FAIL', 'reason': '越界/截断'},
            {'file': 'bad_entry_size.bin', 'expect': 'FAIL', 'reason': 'size 与图像尺寸不符'},
        ],
        'bad_src': [
            {'dir': 'src_missing_ref', 'expect': 'FAIL', 'reason': '缺少顶层字段 parts'},
            {'dir': 'src_extra_png', 'expect': 'FAIL', 'reason': '存在未被引用的素材'},
            {'dir': 'src_missing_png', 'expect': 'FAIL', 'reason': '引用的素材缺失'},
        ],
    }
    with open(os.path.join(OUT, 'index.json'), 'w', encoding='utf-8') as f:
        json.dump(index, f, ensure_ascii=False, indent=2)

    print('夹具生成 OK  %s' % OUT)
    print('  合法包 %d 个（min %.1f KB / alt %.1f KB）、坏包 %d 个、坏主题源 %d 个'
          % (len(index['good_bins']), len(min_bin) / 1024.0, len(alt_bin) / 1024.0,
             len(index['bad_bins']), len(index['bad_src'])))
    return 0


if __name__ == '__main__':
    sys.exit(main())

"""从参考实现的主题源目录提取「被引用的图片 + 主题描述」，落成 make_human_assets 的主题源目录。

用法：
  python3 import_theme_src.py --src <参考实现主题目录> --dst <themes/<主题名>> [--theme-id <id>]

规则（REQ-21.1）：主题源目录里只允许存在「主题描述引用的图片 + 主题描述本身」，
未被引用的素材一律不复制 —— 否则打包的「存在未引用素材」自校验会失败（REQ-21.4）。
"""
import argparse
import json
import os
import shutil
import sys

APPEND_DEFAULT = 'themes'


def frame_image(f):
    return f if isinstance(f, str) else f['image']


def referenced_images(t):
    """与引擎侧的引用口径完全一致：parts[].image + parts[].frames[*]"""
    s = []
    for p in t.get('parts', []):
        if p.get('image'):
            s.append(p['image'])
        for f in (p.get('frames') or {}).values():
            s.append(frame_image(f))
    # 去重保序
    out = []
    for x in s:
        if x not in out:
            out.append(x)
    return out


def main():
    ap = argparse.ArgumentParser(description='导入外部主题源为 make_human_assets 主题源')
    ap.add_argument('--src', required=True, help='参考实现的主题源目录（含 theme.json 与 assets/）')
    ap.add_argument('--dst', required=True, help='目标主题源目录（make_human_assets/themes/<主题名>）')
    ap.add_argument('--theme-id', default=None, help='覆盖 meta.theme_id（默认沿用原值）')
    args = ap.parse_args()

    src = os.path.abspath(args.src)
    dst = os.path.abspath(args.dst)
    src_json = os.path.join(src, 'theme.json')
    if not os.path.isfile(src_json):
        print('导入失败：源目录缺少 theme.json（%s）' % src_json)
        return 1

    theme = json.load(open(src_json, encoding='utf-8'))
    meta = theme.get('meta') or {}
    if meta.get('version') != 3 or meta.get('engine') != 'rig/v3':
        print('导入失败：主题描述不是 rig/v3（version=%s engine=%s）'
              % (meta.get('version'), meta.get('engine')))
        return 1

    refs = referenced_images(theme)
    missing = [r for r in refs if not os.path.isfile(os.path.join(src, r))]
    if missing:
        print('导入失败：主题引用的素材缺失 %d 个，例如 %s' % (len(missing), missing[:3]))
        return 1
    if not refs:
        print('导入失败：主题未引用任何素材')
        return 1

    if args.theme_id:
        theme['meta']['theme_id'] = args.theme_id

    if os.path.isdir(dst):
        shutil.rmtree(dst)
    os.makedirs(dst)

    total = 0
    for r in refs:
        s = os.path.join(src, r)
        d = os.path.join(dst, r)
        os.makedirs(os.path.dirname(d), exist_ok=True)
        shutil.copyfile(s, d)
        total += os.path.getsize(d)

    with open(os.path.join(dst, 'theme.json'), 'w', encoding='utf-8') as f:
        json.dump(theme, f, ensure_ascii=False, indent=2)

    print('导入 OK  %s' % dst)
    print('  主题 id=%s name=%s logic_size=%s' % (meta.get('theme_id'), meta.get('name'), meta.get('logic_size')))
    print('  引用素材 %d 张（%.2f MB）· 未引用素材已按规范丢弃' % (len(refs), total / 1048576.0))
    return 0


if __name__ == '__main__':
    sys.exit(main())

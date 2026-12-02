"""数字人主题资源构建与部署工具（V20：单文件 RGBA 资源包体系）。

链路比旧体系短一层：旧体系要先由美术数据抽出 9 个中间二进制精灵、再二次打包成容器；
本工具直接把主题源（theme.json + PNG 部件）打成**一个文件**，再部署到设备活动槽。

  1) 打包 themes/<theme>/（theme.json + 全部引用的 PNG）→ themes/<theme>/emote.bin（pack_rig.py）
  2) 部署到 <embedded2>/main/assets/xiaozhi/0/emote.bin（出厂活动槽，沿用 §15 双槽契约）
  3) 反向校验已部署的包

路径全部基于脚本自身位置推导，可在任意工作目录运行：
  python3 make_human_assets.py                       # 打包 + 部署 + 校验（默认 paopao）
  python3 make_human_assets.py --no-deploy           # 只打包校验，不写进固件资源目录
  python3 make_human_assets.py --verify-only         # 仅校验已部署的 emote.bin
  python3 make_human_assets.py --theme <name>        # 指定主题
  python3 make_human_assets.py --proj <embedded2根>  # 自定义固件工程根
  python3 make_human_assets.py --theme robot --no-deploy \
          --deploy-server-data <server>/data [--title 机器人]   # 部署到服务端主题仓库（多主题）
"""

import argparse
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
# 工程根：make_human_assets/ -> xiaozhi-esp32-scripts/ -> 仓库根
PROJ_DEFAULT = os.path.abspath(os.path.join(HERE, '..', '..', 'xiaozhi-esp32-embedded2'))
THEMES_DIR = os.path.join(HERE, 'themes')

sys.path.insert(0, HERE)
import pack_rig  # noqa: E402


def _read_json(path):
    with open(path, 'r', encoding='utf-8') as f:
        return json.load(f)


def _register_theme(index_path, theme_id, name, file_name, cover_rel,
                    expressions=None, status=None, member_only=None, cards=None):
    """把本主题登记进服务端主题仓库索引；同 id 覆盖、其余条目原样保留。

    20261106_dh-expr-pack-ui：条目增 `expressions`（[{id,name,icon}]，icon 为预览图
    相对路径）/ `status`（factory/free/coming_soon）/ `member_only`（布尔）。
    status/member_only 未显式给出时保留既有条目取值（无既有 → free/False），
    重复部署不丢人工口径。索引损坏时不改写任何既有条目（原样抛出）。

    20261116_standard-emotion-set（AC-112）：主题源声明顶层 `cards[]`（表情卡
    {symbol,name,desc,expr,standard}）时原样登记进条目（不加工、不排序、不改字段名）；
    主题未声明 cards（cards=None）则条目不含 cards 字段（不写空数组），
    同 id 重复部署随条目整体覆盖为最新份。
    """
    index = {'themes': []}
    if os.path.isfile(index_path):
        try:
            loaded = _read_json(index_path)
            if isinstance(loaded, dict) and isinstance(loaded.get('themes'), list):
                index = loaded
        except Exception as e:  # 损坏的索引不能静默吞掉：宁可失败也不丢既有登记
            raise RuntimeError('读取主题索引失败（未改动既有条目）：%s' % e)

    prev = next((it for it in index['themes']
                 if isinstance(it, dict) and it.get('id') == theme_id), None)
    entry = {
        'id': theme_id, 'name': name, 'file': file_name, 'cover': cover_rel,
        'expressions': expressions or [],
        'status': status or (prev or {}).get('status') or 'free',
        'member_only': bool(member_only) if member_only is not None
        else bool((prev or {}).get('member_only', False)),
    }
    if cards is not None:
        entry['cards'] = cards
    themes = index['themes']
    for i, it in enumerate(themes):
        if isinstance(it, dict) and it.get('id') == theme_id:
            before = list(themes)
            themes[i] = entry
            if before != themes:
                print('索引更新  %s → %s' % (theme_id, before[i].get('name')))
            break
    else:
        themes.append(entry)

    tmp = index_path + '.tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        json.dump(index, f, ensure_ascii=False, indent=2)
    os.replace(tmp, index_path)  # 原子替换：失败不影响原索引
    return len(themes)


def deploy_server_data(args, theme_src, pack_out):
    """把主题包与封面部署进服务端主题仓库，并登记/更新索引条目。"""
    data_root = os.path.abspath(args.deploy_server_data)
    xz_root = os.path.join(data_root, 'xiaozhi')
    if not os.path.isdir(xz_root):
        print('部署失败：服务端主题仓库目录不存在 %s（请确认传入的是服务端 data 目录）' % xz_root)
        return 1

    theme_id = args.theme
    file_name = (args.server_file or theme_id) + '.bin'
    cover_src = args.cover or os.path.join(HERE, 'covers', theme_id + '.png')
    if not os.path.isfile(cover_src):
        print('部署失败：找不到封面 %s（封面是移动端可见性的必需产物）' % cover_src)
        return 1

    try:
        theme_data = _read_json(os.path.join(theme_src, 'theme.json'))
        meta = theme_data['meta']
    except Exception as e:
        print('部署失败：读取主题描述失败 %s' % e)
        return 1
    title = args.title or meta.get('name') or theme_id
    # 20261116_standard-emotion-set（AC-112）：主题源顶层 cards[]（表情卡）随部署
    # 原样登记进索引条目；未声明则登记项不含 cards 字段（键不存在 → None → 不写）。
    cards = theme_data.get('cards')

    covers_dir = os.path.join(xz_root, 'covers')
    os.makedirs(covers_dir, exist_ok=True)
    theme_bin = os.path.join(xz_root, file_name)
    cover_dst = os.path.join(covers_dir, theme_id + '.png')
    shutil.copyfile(pack_out, theme_bin)
    shutil.copyfile(cover_src, cover_dst)
    print('部署 OK  %s  (%d bytes)' % (theme_bin, os.path.getsize(theme_bin)))
    print('封面 OK  %s' % cover_dst)

    # 20261106_dh-expr-pack-ui（AC-94）：部署时同步生成表情预览图（不进设备 bin），
    # 落主题仓库 previews/<theme_id>/，索引 expressions[].icon 登记相对路径。
    # 生成失败 → 部署整体失败（非零退出、索引未动，不留半登记态）。
    previews_dir = os.path.join(xz_root, 'previews', theme_id)
    try:
        from tools.make_expr_previews import generate_previews
        expressions = generate_previews(theme_src, previews_dir, level='M')
    except Exception as e:
        print('部署失败：表情预览图生成失败（索引未改动）：%s' % e)
        return 1
    for item in expressions:
        item['icon'] = 'previews/%s/%s.png' % (theme_id, item['id'])
    print('预览图 OK  %s  （%d 个表情）' % (previews_dir, len(expressions)))

    try:
        n = _register_theme(os.path.join(xz_root, 'index.json'), theme_id, title,
                            file_name, 'covers/%s.png' % theme_id,
                            expressions=expressions, status=args.status,
                            member_only=args.member_only, cards=cards)
    except RuntimeError as e:
        print('部署失败：%s' % e)
        return 1
    print('索引登记 OK  %s（共 %d 个主题）' % (title, n))
    return pack_rig.verify_file(theme_bin)


def main():
    ap = argparse.ArgumentParser(description='数字人主题资源构建与部署（单文件资源包）')
    ap.add_argument('--theme', default='paopao', help='主题名（默认 paopao）')
    ap.add_argument('--proj', default=PROJ_DEFAULT, help='embedded2 工程根')
    ap.add_argument('--no-deploy', action='store_true', help='只打包校验，不部署')
    ap.add_argument('--verify-only', action='store_true', help='仅校验已部署的资源包')
    ap.add_argument('--deploy-server-data', default=None,
                    help='部署到服务端主题仓库（通常为 xiaozhi-esp32-server/data）')
    ap.add_argument('--server-file', default=None,
                    help='服务端仓库内的资源文件名（不含后缀），默认取主题 id')
    ap.add_argument('--cover', default=None,
                    help='封面 PNG，默认 covers/<id>.png（封面放在主题源之外，避免被打包收取）')
    ap.add_argument('--status', default=None, choices=('factory', 'free', 'coming_soon'),
                    help='主题状态（AC-86 三态，缺省保留既有条目取值，无既有则 free）')
    ap.add_argument('--member-only', default=None, type=int, choices=(0, 1),
                    help='是否会员专属（缺省保留既有条目取值，无既有则 0）')
    ap.add_argument('--title', default=None,
                    help='登记进索引的展示名，缺省取主题描述的 meta.name')
    args = ap.parse_args()

    proj = os.path.abspath(args.proj)
    theme_src = os.path.join(THEMES_DIR, args.theme)
    pack_out = os.path.join(theme_src, 'emote.bin')
    deploy_dir = os.path.join(proj, 'main', 'assets', 'xiaozhi', '0')
    emote = os.path.join(deploy_dir, 'emote.bin')

    if args.verify_only:
        return pack_rig.verify_file(emote)

    if not os.path.isdir(theme_src):
        print('构建失败：找不到主题源目录 %s' % theme_src)
        return 1

    try:
        data = pack_rig.build(theme_src)
    except RuntimeError as e:
        print('打包失败：%s' % e)
        return 1

    os.makedirs(os.path.dirname(pack_out) or '.', exist_ok=True)
    with open(pack_out, 'wb') as f:
        f.write(data)
    print('打包 OK  %s  (%.2f MB)' % (pack_out, len(data) / 1048576.0))

    rc = pack_rig.verify_file(pack_out)
    if rc != 0:
        return rc

    # 服务端主题仓库部署（多主题链路；与设备出厂槽部署互不冲突）
    if args.deploy_server_data:
        rc = deploy_server_data(args, theme_src, pack_out)
        if rc != 0:
            return rc

    if args.no_deploy:
        return 0

    os.makedirs(deploy_dir, exist_ok=True)
    shutil.copyfile(pack_out, emote)
    print('部署 OK  %s  (%d bytes)' % (emote, os.path.getsize(emote)))
    return pack_rig.verify_file(emote)


if __name__ == '__main__':
    sys.exit(main())

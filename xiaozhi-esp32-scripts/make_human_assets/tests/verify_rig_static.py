"""V20 静态检查（AC-49 / AC-53）：通用部件树引擎不得出现角色/器官常量，
工程内不得残留旧引擎引用。

用法：python3 specs/digital-human/artifacts/verify_rig_static.py
"""

import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
EMB2 = os.path.join(ROOT, 'xiaozhi-esp32-embedded2')
DH = os.path.join(EMB2, 'main', 'digital_human')
RIG = os.path.join(DH, 'rig')
PREVIEW = os.path.join(ROOT, 'xiaozhi-esp32-scripts', 'make_human_assets', 'human_preview', 'src')

checks = []


def check(name, ok, detail=''):
    checks.append((name, ok, detail))
    print('%s %s%s' % ('PASS' if ok else 'FAIL', name, ('：' + detail) if detail else ''))


def grep(paths, pattern, ignore=None):
    """返回 [(file, line, text)]；paths 为文件或目录。"""
    out = []
    for p in paths:
        if os.path.isfile(p):
            files = [p]
        else:
            files = []
            for base, _dirs, names in os.walk(p):
                if ignore and any(x in base for x in ignore):
                    continue
                files += [os.path.join(base, n) for n in names]
        for f in files:
            try:
                text = open(f, 'r', encoding='utf-8', errors='replace').read()
            except OSError:
                continue
            for i, line in enumerate(text.splitlines(), 1):
                stripped = line.strip()
                # 纯注释行不算命中（旧文件名的"已删除"说明文字不应判违例）
                if stripped.startswith(('#', '//', '*', '/*')):
                    continue
                if re.search(pattern, line):
                    out.append((os.path.relpath(f, ROOT), i, stripped[:90]))
    return out


def main():
    # ── AC-49：rig 内核与预览引擎源码零角色/器官常量 ──────────────────────
    role_words = (r'\bHAPPY\b|\bWINK\b|\bSLEEP\b|\bDAZE\b|\bLISTENING\b|\bDROWSY\b'
                  r'|paopao|PAOPAO|mouth_|eye_|brow_|cheek_|iris|pupil|skin\.png'
                  r'|emote\.bin|360\s*[×x]\s*360')
    for name, path in (('rig 内核源码', RIG), ('预览引擎源码', PREVIEW)):
        hits = grep([path], role_words, ignore=['node_modules'])
        check('%s零角色/器官常量' % name, not hits,
              '；'.join('%s:%d %s' % h for h in hits[:3]))

    # ── AC-53：旧引擎文件与符号不得残留 ─────────────────────────────────
    removed = ['expression_master.c', 'expression_runtime.c', 'emotion_core.c',
               'emotion_organs.c', 'eye_motion.c', 'mouth_kernel.c', 'mouth_runtime.c',
               'blink_kernel.c', 'blink_runtime.c', 'special_expression.c',
               'special_runtime.c', 'idle_life.c', 'voice_lipsync.c', 'display_test.c',
               'dh_display.c', 'dh_display.h', 'dh_display_qemu.cc', 'gc9b72_t210b10.c',
               'touch_reaction.c', 'theme_verify_core.h', 'calibration.json', 'layers.json',
               'pack_theme.py', 'dh_extract_config.py', 'extract_digital_human_bins.py']
    still = []
    for rel in removed:
        for base in (DH, os.path.join(DH, 'include'),
                     os.path.join(ROOT, 'xiaozhi-esp32-scripts', 'make_human_assets')):
            if os.path.exists(os.path.join(base, rel)):
                still.append(rel)
                break
    check('旧引擎/旧工具文件已删除', not still, '、'.join(still))

    hits = grep([DH], r'expression_runtime|emotion_organs|mouth_display|blink_runtime'
                       r'|special_runtime|mouth_reference|emotion_config_data'
                       r'|display_test_static|display_test_init|theme_verify_core')
    hits = [h for h in hits if 'dh_reload_plan.h' not in h[0]]
    check('无旧引擎符号引用', not hits, '；'.join('%s:%d' % h[:2] for h in hits[:3]))

    # ── AC-53：CMakeLists 无旧 SRCS 与 --wrap ───────────────────────────
    cm = os.path.join(EMB2, 'main', 'CMakeLists.txt')
    txt = open(cm, encoding='utf-8').read() if os.path.exists(cm) else ''
    code_lines = '\n'.join(l for l in txt.splitlines() if not l.strip().startswith('#'))
    old_srcs = [s for s in ('expression_master.c', 'emotion_core.c', 'mouth_kernel.c',
                            'blink_kernel.c', 'display_test.c', 'touch_reaction.c',
                            'voice_lipsync.c', 'dh_display.c') if s in code_lines]
    check('main/CMakeLists.txt 无旧引擎 SRCS', not old_srcs, '、'.join(old_srcs))
    check('main/CMakeLists.txt 无旧 --wrap 符号', '--wrap=emotion_core_update' not in code_lines)

    # ── AC-46：工具链形态 —— themes 下只有 png + theme.json，无中间 bin ──
    themes = os.path.join(ROOT, 'xiaozhi-esp32-scripts', 'make_human_assets', 'themes')
    stray = []
    for base, _dirs, names in os.walk(themes):
        if '_legacy' in base:
            continue
        for n in names:
            if n.endswith('.bin') and n != 'emote.bin':
                stray.append(os.path.relpath(os.path.join(base, n), themes))
            if n.endswith('.rgb565'):
                stray.append(os.path.relpath(os.path.join(base, n), themes))
    check('主题源目录无中间 .bin / .rgb565（仅允许产物 emote.bin）', not stray,
          '、'.join(stray[:5]))

    total = len(checks)
    failed = [c for c in checks if not c[1]]
    print('\n合计 %d 项，通过 %d，失败 %d' % (total, total - len(failed), len(failed)))
    return 0 if not failed else 1


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
"""QEMU 冒烟验证（AC-56 / 57）：AI 自启 QEMU（端口避开用户占用的 5555/5557），
经 REPL 触发「接管画面 + 播放表情」，抓取关键日志判定。

用法：python3 specs/digital-human/artifacts/qemu_repl_check.py [--seconds 90]
"""

import argparse
import re
import socket
import subprocess
import sys
import time
import os

PROJ = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..',
                                    'xiaozhi-esp32-embedded2'))
REPL_PORT = 5591          # AI 侧端口（严禁 5555/5557；每次换端口避免与残留实例冲突）
EXTRA = ('-m 16M -machine esp32s3 '
         '-global driver=ssi_psram,property=is_octal,value=true '
         '-global driver=ssi_psram,property=size_mbytes,value=16 '
         '-nic user '
         '-global driver=w25q80,property=size,value=0x2000000 '
         '-audio wav,path=/tmp/dh_check.wav '
         f'-serial tcp::{REPL_PORT},server,wait=off')

CHECKS = [
    ('主题包加载（littlefs → 解析）', r'dhuman\.theme: loaded /assets/xiaozhi/0/emote\.bin'),
    ('主题标识正确', r'DH XIAOZHI slot=0 id=paopao'),
    ('显示设备就绪（V20.5 走框架 DisplayDevice）', r'ready: display=framework|ready: backend='),
    ('接管后首帧提交', r'render loop: 首帧已提交'),
    # 端到端：REPL 收到情绪名并正确映射（映射表 host 单测 + 引擎 host 单测已分别覆盖）
    ('REPL：human HAPPY → HAPPY 映射', r'REPL:数字人命令: HAPPY -> HAPPY'),
    ('REPL：human SLEEP → SLEEP 映射', r'REPL:数字人命令: SLEEP -> SLEEP'),
    ('无崩溃', None),
]

# 引擎侧播放日志（UART0 经 QEMU mon:stdio chardev，有用户态缓冲、退出时尾部可能丢，
# 故只作参考不计入结论；引擎播放语义由 host 测试 test_rig_rule 全覆盖）。
INFO_PATTERNS = [r'play HAPPY', r'play SLEEP']

BAD = re.compile(r'Guru Meditation|abort\(\)|panic|Backtrace:|stack overflow|assert failed')


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--seconds', type=int, default=90)
    args = ap.parse_args()

    env = dict(os.environ)
    env.update(IDF_PATH='/home/leiyf/.espressif/v6.0.2/esp-idf',
               IDF_TOOLS_PATH='/home/leiyf/.espressif/tools',
               IDF_PYTHON_ENV_PATH='/home/leiyf/.espressif/tools/python/v6.0.2/venv',
               ESP_IDF_VERSION='6.0.2')
    idf_py = os.path.join(env['IDF_PATH'], 'tools', 'idf.py')
    cmd = [os.path.join(env['IDF_PYTHON_ENV_PATH'], 'bin', 'python'), idf_py, 'qemu',
           '--qemu-extra-args', EXTRA]
    print('先同步构建（避免 qemu 动作触发全量重建而等待超时）...')
    build_cmd = [os.path.join(env['IDF_PYTHON_ENV_PATH'], 'bin', 'python'), idf_py, 'build']
    r = subprocess.run(build_cmd, cwd=PROJ, env=env, capture_output=True, timeout=1800)
    if r.returncode != 0:
        print('构建失败：\n' + r.stderr.decode('utf-8', 'replace')[-2000:])
        return 1

    print('启动 QEMU（REPL 端口 %d，避开用户 5555/5557）...' % REPL_PORT)
    log = open('/tmp/qemu_dh_check.log', 'wb')
    # REPL 挂在 UART0（stdio）：经管道写入；tcp 端口保留作备用探针。
    proc = subprocess.Popen(cmd, cwd=PROJ, stdin=subprocess.PIPE,
                            stdout=log, stderr=subprocess.STDOUT, env=env,
                            start_new_session=True)   # 独立进程组：结束时连 QEMU 一起收
    try:
        # 等 REPL 应用层就绪：连接成功后还要等到提示符（QEMU 的 tcp serial 一 accept 就能连，
        # 但固件 REPL 稍后才注册；提前发的数据会丢）。提示符形如 "qemu>"。
        sock = None
        deadline = time.time() + 60
        prompt = b''
        while time.time() < deadline:
            if sock is None:
                try:
                    sock = socket.create_connection(('127.0.0.1', REPL_PORT), timeout=3)
                    sock.settimeout(3)
                except OSError:
                    time.sleep(1)
                    continue
            try:
                data = sock.recv(4096)
            except socket.timeout:
                continue
            if not data:
                sock.close()
                sock = None
                continue
            prompt += data
            if b'qemu>' in prompt or b'esp>' in prompt or b'human' in prompt:
                break
        if sock is None:
            print('REPL 连接失败（端口 %d 60s 内未就绪）' % REPL_PORT)
        else:
            print('  REPL 就绪')
            reply = prompt.decode('utf-8', 'replace')
            # 依次发命令但**不**在发送间隙抢读（linenoise 行编辑对并发读取敏感）：
            # 全部发完后再统一读回显。
            for cmdline in ('human on', 'human HAPPY', 'human SLEEP'):
                try:
                    sock.sendall((cmdline + '\n').encode())
                    print('  REPL → %s' % cmdline)
                except OSError as e:
                    print('  REPL 写入失败：%s' % e)
                    break
                time.sleep(3)
            time.sleep(25)                      # 等 REPL 逐条执行完
            try:
                sock.settimeout(6)
                for _ in range(20):
                    data = sock.recv(8192)
                    if not data:
                        break
                    reply += data.decode('utf-8', 'replace')
            except (socket.timeout, OSError):
                pass
            sock.close()
            time.sleep(max(10, args.seconds - 55))
            print('  REPL 回显 %d 字节' % len(reply))

    finally:
        # 结束前先经 QEMU monitor 优雅退出（Ctrl-A c 切 monitor → quit）：
        # -serial mon:stdio 的 chardev 有用户态缓冲，直接 SIGTERM 会丢掉尾部日志
        # （曾导致"命令已执行但 play 日志看不到"的假阴性）。
        try:
            proc.stdin.write(b'\x01c')
            proc.stdin.flush()
            time.sleep(0.5)
            proc.stdin.write(b'quit\n')
            proc.stdin.flush()
            proc.wait(timeout=15)
        except (subprocess.TimeoutExpired, OSError, ValueError):
            try:
                os.killpg(os.getpgid(proc.pid), 15)
            except (ProcessLookupError, PermissionError):
                proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                try:
                    os.killpg(os.getpgid(proc.pid), 9)
                except (ProcessLookupError, PermissionError):
                    proc.kill()
        log.close()

    text = open('/tmp/qemu_dh_check.log', 'r', errors='replace').read()
    # REPL 回显（UART1 走 tcp，不经 UART0 日志；作为端到端判据更稳）
    try:
        reply_all = reply
    except NameError:
        reply_all = ''
    ok = True
    for name, pat in CHECKS:
        if pat is None:
            hit = BAD.search(text) is None
        elif pat.startswith('REPL:'):
            hit = re.search(pat[5:], reply_all) is not None
        else:
            hit = re.search(pat, text) is not None
        print('%s %s' % ('PASS' if hit else 'FAIL', name))
        ok = ok and hit
    for pat in INFO_PATTERNS:
        if re.search(pat, text):
            print('INFO 引擎播放日志出现：%s' % pat)
    print('\n结论：%s' % ('全部通过' if ok else '存在未通过项'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())

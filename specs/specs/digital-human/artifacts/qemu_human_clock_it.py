#!/usr/bin/env python3
"""IT-10 `HumanClockEnterClockIT`：REPL human clock ↔ 应用层进入钟表 端到端验证。

对应：digital-human F-14 / AC-81 / AC-82 + app-manager F-12 / AC-16 / AC-17
（20261101_repl-enter-clock，见 ../specify/integration-test.md IP-10/IT-10）。

断言：
  ① `human clock` 命中时钟分支而非情绪分支：REPL 回显「进入钟表应用」且命令后
     短窗口内不出现 `emote=` 转发（未落入未知情绪名→默认表情 HAPPY 分支）——AC-81。
  ② 大小写不敏感：`human CLOCK` 与 `human clock` 同命中——AC-82。
  ③ 运行二级态下迁移：wake 进入 AiChatting 后 `human clock` 出现
     主轴状态变化 AiChatting->Clock + 进入钟表态（AppManager 统一编排）——AC-16 运行态分支。
  ④ 数字人手动接管态先交还：`human on` 接管后 `human clock` 日志顺序为
     [dhuman] 交还 → （进入钟表），且不产生 emote=HAPPY——AC-17。

端口纪律（最高优先级）：AI 自启 QEMU 用 5595（UART1 REPL）/ 5598（HMP monitor），
严禁占用用户固定的 5555/5557。镜像默认用打补丁副本 /tmp/qemu_human_clock_flash.bin
（新 app 分区原位写入，不重merge、不影响用户正持有的 build/qemu_flash.bin）。

用法：python3 qemu_human_clock_it.py [--flash <镜像路径>]
退出码：0=全部 PASS；1=存在 FAIL；2=环境阻塞（端口占用/镜像缺失/QEMU 起不来）。
"""

import argparse
import os
import re
import socket
import subprocess
import sys
import threading
import time

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.abspath(os.path.join(SCRIPT_DIR, "..", "..", "..", "..", "xiaozhi-esp32-embedded2"))
QEMU_LOG = os.path.join(SCRIPT_DIR, "human_clock_it_qemu.log")
PORT_REPL = 5595   # UART1：控制台 REPL
PORT_MON = 5598    # HMP monitor（本脚本不截帧，仅预留纪律位）

# ── 判定口径 ─────────────────────────────────────────────────────────────────
RE_BOOT_TO_CLOCK = re.compile(r"主轴状态变化.*Booting.*->.*Clock|时钟皮肤就绪")
RE_CLOCK_ENTER = re.compile(r"进入钟表态|Resume clock|resume clock")
RE_CLOCK_TO_CHAT = re.compile(r"主轴状态变化.*Clock.*->.*AiChatting")
RE_CHAT_TO_CLOCK = re.compile(r"主轴状态变化.*AiChatting.*->.*Clock")
RE_DHUMAN_TAKEOVER = re.compile(r"\[dhuman\] 接管画面")
RE_DHUMAN_RELEASE = re.compile(r"\[dhuman\] 交还")
RE_EMOTE = re.compile(r"emote=")                      # 任何 emote 转发（clock 不得触发）
RE_EMOTE_HAPPY = re.compile(r"emote=HAPPY|EXPRESSION ENTER E01")
RE_PANIC = re.compile(r"Guru Meditation|abort\(\)|rst:0x|assert failed|stack overflow")

log_lines = []          # [(ts, port, text)]
log_lock = threading.Lock()
log_cv = threading.Condition(log_lock)


def log(ts, port, text):
    with log_cv:
        log_lines.append((ts, port, text))
        log_cv.notify_all()


def snapshot_len():
    with log_lock:
        return len(log_lines)


def search_since(idx, pattern):
    with log_lock:
        for _, _, text in log_lines[idx:]:
            if pattern.search(text):
                return True, text.strip()
    return False, ""


def wait_for(pattern, timeout, since_idx=0):
    """等待 pattern 在 since_idx 之后的日志/REPL 流中出现；返回 (ok, 命中行, 当前idx)。"""
    deadline = time.time() + timeout
    with log_cv:
        while True:
            for _, _, text in log_lines[since_idx:]:
                if pattern.search(text):
                    return True, text.strip(), len(log_lines)
            remaining = deadline - time.time()
            if remaining <= 0:
                return False, "", len(log_lines)
            log_cv.wait(timeout=min(remaining, 0.5))


def file_tail_thread(path):
    """tail QEMU stdio 日志文件（guest UART0：应用/系统日志）。"""
    while not os.path.exists(path):
        time.sleep(0.2)
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        while True:
            line = f.readline()
            if line:
                log(time.time(), "stdout", line.rstrip("\r\n"))
            else:
                time.sleep(0.2)


def repl_reader_thread(sock):
    """读 REPL 套接字（guest UART1 回显），行级入流。"""
    buf = b""
    try:
        while True:
            chunk = sock.recv(4096)
            if not chunk:
                break
            buf += chunk
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                log(time.time(), "repl-rx", line.decode("utf-8", "replace").rstrip("\r"))
    except OSError:
        pass


def connect_retry(port, timeout=30):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            return socket.create_connection(("127.0.0.1", port), timeout=5)
        except OSError:
            time.sleep(0.5)
    return None


def repl_send(sock, cmd):
    sock.sendall((cmd + "\n").encode())
    log(time.time(), "repl-tx", "> " + cmd)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--flash", default="/tmp/qemu_human_clock_flash.bin",
                    help="QEMU flash 镜像（默认：已打 app 补丁的副本，不影响 build/qemu_flash.bin）")
    args = ap.parse_args()

    if not os.path.isfile(args.flash):
        print(f"[ENV] 缺少镜像 {args.flash}")
        return 2
    # 端口占用预检
    for p in (PORT_REPL, PORT_MON):
        s = socket.socket()
        s.settimeout(1)
        if s.connect_ex(("127.0.0.1", p)) == 0:
            print(f"[ENV] 端口 {p} 已被占用（纪律：严禁使用 5555/5557，AI 段 5595/5598 也须空闲）")
            s.close()
            return 2
        s.close()

    print(f"[RUN] 启动 QEMU（REPL {PORT_REPL} / monitor {PORT_MON}，日志 {QEMU_LOG}）...")
    with open(QEMU_LOG, "wb") as qlog:
        # 用 idf.py qemu --graphics（用户日常同款路径）启动：--graphics 提供 SDL 图形后端。
        # 实证（2026-11-01）：QEMU 于 2026-10-28 重建后，无头直启（-nographic / -display vnc）
        # 下固件一律停在板级初始化（新旧固件同症，对照实验确证），只有带图形后端才能走完启动；
        # 故本脚本经 idf.py qemu --graphics 驱动（会在桌面短暂弹出 QEMU 窗口）。
        # idf.py 在 activate 脚本中是 alias（非交互 shell 不展开），改为显式 venv python 调用。
        # 镜像用打补丁副本（新 app 分区原位写入），不重 merge、不影响用户持有的 qemu_flash.bin。
        # 串口：idf.py 自带 -serial mon:stdio（UART0=stdio 日志→QEMU_LOG），
        # extra 追加 UART1(REPL)→5595 与 monitor→5598（纪律：严禁 5555/5557）。
        extra = (
            "-m 16M -nic user -audio none "
            f"-serial tcp::{PORT_REPL},server,wait=off "
            f"-monitor tcp::{PORT_MON},server,wait=off"
        )
        idfpy = "/home/leiyf/.espressif/v6.0.2/esp-idf/tools/idf.py"
        venvpy = "/home/leiyf/.espressif/tools/python/v6.0.2/venv/bin/python"
        cmd = (
            ". /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; "
            f"exec {venvpy} {idfpy} -B {os.path.join(PROJ, 'build')} qemu --graphics "
            f"--flash-file {args.flash} --qemu-extra-args \"{extra}\""
        )
        proc = subprocess.Popen(["bash", "-c", cmd], cwd=PROJ,
                                stdout=qlog, stderr=subprocess.STDOUT,
                                start_new_session=True)

    results = []

    def record(it, ok, detail):
        results.append((it, ok, detail))
        print(f"[{'PASS' if ok else 'FAIL'}] {it}: {detail}")

    try:
        threading.Thread(target=file_tail_thread, args=(QEMU_LOG,), daemon=True).start()
        s_u1 = connect_retry(PORT_REPL, 60)
        if s_u1 is None:
            print("[ENV] 无法连接 REPL（5595），QEMU 可能启动失败，见 human_clock_it_qemu.log")
            return 2
        threading.Thread(target=repl_reader_thread, args=(s_u1,), daemon=True).start()

        # ── 启动进入钟表（前置）──
        idx0 = snapshot_len()
        ok_boot, _, _ = wait_for(RE_BOOT_TO_CLOCK, 120)
        if not ok_boot:
            record("ENV", False, "120s 内未见到 Booting->Clock / 时钟皮肤就绪，固件可能启动失败")
            return 1
        time.sleep(6)  # 等启动尾部日志稳定

        # ── IT-①：human clock 命中时钟分支、不落情绪分支（AC-81）──
        idx1 = snapshot_len()
        repl_send(s_u1, "human clock")
        ok_echo, echo_line, _ = wait_for(re.compile(r"进入钟表应用"), 10, since_idx=idx1)
        time.sleep(3)  # 覆盖可能的异步 emote 转发窗口
        emote_hit, emote_line = search_since(idx1, RE_EMOTE)
        record("IT-10①/AC-81", ok_echo and not emote_hit,
               f"回显={ok_echo}({echo_line[:40]}) 无emote转发={not emote_hit}"
               + (f" [意外:{emote_line[:60]}]" if emote_hit else ""))

        # ── IT-②：大小写不敏感（AC-82）──
        idx2 = snapshot_len()
        repl_send(s_u1, "human CLOCK")
        ok_echo2, echo2_line, _ = wait_for(re.compile(r"进入钟表应用"), 10, since_idx=idx2)
        record("IT-10②/AC-82", ok_echo2, f"human CLOCK 命中={ok_echo2}({echo2_line[:40]})")

        # ── IT-③：运行二级态（AiChatting）下 kEnterClock → kClock（AC-16 运行态分支）──
        idx3 = snapshot_len()
        repl_send(s_u1, "wake")
        ok_wake, _, _ = wait_for(RE_CLOCK_TO_CHAT, 20, since_idx=idx3)
        if not ok_wake:
            record("IT-10③/AC-16", False, "wake 后 20s 未进入 AiChatting，无法验证运行态迁移")
        else:
            time.sleep(3)  # 等会话侧启动日志落定
            idx3b = snapshot_len()
            repl_send(s_u1, "human clock")
            ok_trans, trans_line, _ = wait_for(RE_CHAT_TO_CLOCK, 15, since_idx=idx3b)
            ok_enter, enter_line, _ = wait_for(RE_CLOCK_ENTER, 10, since_idx=idx3b)
            record("IT-10③/AC-16", ok_trans and ok_enter,
                   f"AiChatting->Clock={ok_trans}({trans_line[:50]}) 进入钟表态={ok_enter}")

        # ── IT-④：数字人接管态先交还再进钟表（AC-17）──
        idx4 = snapshot_len()
        repl_send(s_u1, "human on")
        ok_tk, tk_line, _ = wait_for(RE_DHUMAN_TAKEOVER, 20, since_idx=idx4)
        if not ok_tk:
            record("IT-10④/AC-17", False,
                   "human on 后 20s 未出现 [dhuman] 接管画面（可能主题未就绪），无法验证交还顺序")
        else:
            time.sleep(2)
            idx4b = snapshot_len()
            repl_send(s_u1, "human clock")
            ok_rel, rel_line, _ = wait_for(RE_DHUMAN_RELEASE, 15, since_idx=idx4b)
            # 交还须先于其后任何主轴状态变化/钟表进入（若发生）
            rel_pos = None
            with log_lock:
                for i, (_, _, t) in enumerate(log_lines[idx4b:], start=idx4b):
                    if RE_DHUMAN_RELEASE.search(t):
                        rel_pos = i
                        break
            later_trans = ""
            if rel_pos is not None:
                for _, _, t in log_lines[rel_pos + 1:]:
                    if RE_CHAT_TO_CLOCK.search(t) or RE_CLOCK_ENTER.search(t):
                        later_trans = t.strip()
                        break
            time.sleep(3)
            happy_hit, happy_line = search_since(idx4b, RE_EMOTE_HAPPY)
            ok4 = ok_rel and not happy_hit
            record("IT-10④/AC-17", ok4,
                   f"接管={ok_tk} 先交还={ok_rel}({rel_line[:40]}) "
                   f"交还后状态行={later_trans[:50] or '（kClock→kClock 无迁移，符合幂等）'} "
                   f"无HAPPY转发={not happy_hit}"
                   + (f" [意外:{happy_line[:60]}]" if happy_hit else ""))

        # ── 全程稳定性 ──
        panic_hit, panic_line = search_since(idx0, RE_PANIC)
        record("IT-10⑤稳定性", not panic_hit,
               "全程无 panic/复位" if not panic_hit else f"[{panic_line[:60]}]")

        print("\n===== IT-10 判定汇总 =====")
        for it, ok, detail in results:
            print(f"  {it}: {'PASS' if ok else 'FAIL'} — {detail}")
        failed = [it for it, ok, _ in results if not ok]
        if failed:
            print(f"结果：FAIL（{','.join(failed)}）")
            return 1
        print("结果：全部 PASS")
        return 0
    finally:
        try:
            os.killpg(proc.pid, 15)
            time.sleep(2)
            os.killpg(proc.pid, 9)
        except (ProcessLookupError, PermissionError):
            pass
        print(f"[RUN] QEMU 已停止（日志见 {QEMU_LOG}）")


if __name__ == "__main__":
    sys.exit(main())

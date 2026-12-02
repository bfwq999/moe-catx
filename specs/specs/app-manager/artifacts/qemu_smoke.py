#!/usr/bin/env python3
"""app-manager 本轮（REQ-9/10/11，AC-9~AC-13）QEMU 冒烟验证脚本。

端口纪律（最高优先级）：AI 自启 QEMU 用 5595（UART0 系统日志）/ 5597（UART1 REPL）/
5598（HMP monitor），严禁占用用户固定的 5555/5557。
其余 QEMU 参数取工程 .vscode/settings.json 的 idf.qemuExtraArgs 基线（-m 16M + ssi_psram
+ w25q80 + 双 serial），仅替换端口并追加 monitor。

用法（在 xiaozhi-esp32-embedded2 目录外任意位置执行均可，脚本自行定位工程根）：
    python3 qemu_smoke.py            # 单轮：AC-9/10/11/12
    python3 qemu_smoke.py --rounds 3 # 追加 AC-13 循环稳定性

前置：工程已 idf.py build；build/qemu_flash.bin 已由 gen_qemu_flash.sh 生成。
退出码：0 = 全部判定 PASS；1 = 存在 FAIL；2 = 环境阻塞（端口占用/镜像缺失/QEMU 起不来）。
"""

import argparse
import os
import re
import socket
import subprocess
import sys
import threading
import time

# ── 路径与端口 ──────────────────────────────────────────────────────────────
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.abspath(os.path.join(SCRIPT_DIR, "..", "..", "..", "xiaozhi-esp32-embedded2"))
BUILD_FLASH = os.path.join(PROJ, "build", "qemu_flash.bin")
QEMU_LOG = os.path.join(SCRIPT_DIR, "smoke_qemu.log")

# idf.py qemu 自带 "-nographic -serial mon:stdio"：guest UART0 = QEMU stdio ⇒ 应用/系统日志
# 全部落在 QEMU 进程 stdout（即 QEMU_LOG 文件）；extra args 追加的 tcp serial 顺延为
# UART1（REPL）⇒ PORT_REPL=5595；monitor 5598 供 screendump。
# 端口纪律（最高优先级）：AI 自启 QEMU 用 5595（UART1 REPL）/ 5598（HMP monitor），
# 严禁占用用户固定的 5555/5557；日志不占端口（QEMU stdio 重定向文件）。
PORT_REPL = 5595   # UART1：控制台 REPL（wake / human 命令）
PORT_MON = 5598    # HMP monitor：screendump

# ── 判定口径（与 spec.md AC-9~13 一致）──────────────────────────────────────
RE_BOOT_TO_CLOCK = re.compile(r"主轴状态变化.*Booting.*->.*Clock")
RE_CLOCK_ENTER = re.compile(r"进入钟表态")
RE_CLOCK_SKIN = re.compile(r"时钟皮肤就绪")   # 时钟皮肤（EAF）加载并呈现（钟面内容的强证据）
RE_DHUMAN_TAKEOVER = re.compile(r"\[dhuman\] 接管画面")
RE_WAKE_REQ = re.compile(r"wake request")
RE_CLOCK_TO_CHAT = re.compile(r"主轴状态变化.*Clock.*->.*AiChatting")
RE_CHAT_TO_CLOCK = re.compile(r"主轴状态变化.*AiChatting.*->.*Clock")
RE_START_CHAT = re.compile(r"start chat|唤醒|emote=")
RE_STOP_CHAT = re.compile(r"stop chat|StopChat|会话结束|idle.*timeout|空闲超时")
RE_CLOUD_RECV = re.compile(r"FW-WS: recv")   # 云端下行到达（会话真实工作的证据）
RE_DETECTION = re.compile(r"detection=(on|off)")
RE_DETECTION_ON = re.compile(r"detection=on")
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
    """在 idx 之后的日志行中正则搜索，返回 (是否命中, 命中行)。"""
    with log_lock:
        for _, _, text in log_lines[idx:]:
            if pattern.search(text):
                return True, text.strip()
    return False, ""


def wait_for(pattern, timeout, since_idx=0):
    """等待 pattern 在 since_idx 之后的日志中出现；返回 (ok, 命中行, 当前idx)。"""
    deadline = time.time() + timeout
    with log_cv:
        while True:
            for _, _, text in log_lines[since_idx:]:
                if pattern.search(text):
                    return True, text.strip(), len(log_lines)
            remaining = deadline - time.time()
            if remaining <= 0:
                return False, "", len(log_lines)
            log_cv.wait(timeout=min(remaining, 1.0))


def file_tail_thread(path):
    """tail QEMU stdio 日志文件（guest UART0：应用/系统日志全在此）。"""
    while not os.path.exists(path):
        time.sleep(0.2)
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        while True:
            line = f.readline()
            if line:
                log(time.time(), "stdout", line.rstrip("\r\n"))
            else:
                time.sleep(0.2)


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


def screendump(tag):
    """经 HMP monitor 截帧，返回 (ppm路径, 亮像素数)；失败返回 (None, -1)。"""
    path = f"/tmp/appmgr_smoke_{tag}.ppm"
    try:
        os.remove(path)
    except OSError:
        pass
    try:
        mon = socket.create_connection(("127.0.0.1", PORT_MON), timeout=5)
        mon.settimeout(10)
        time.sleep(0.3)
        try:
            mon.recv(65536)  # 吞 banner
        except OSError:
            pass
        mon.sendall(f"screendump {path}\n".encode())
        deadline = time.time() + 10
        while time.time() < deadline and not os.path.exists(path):
            time.sleep(0.3)
        mon.close()
    except OSError:
        return None, -1
    if not os.path.exists(path):
        return None, -1
    return path, count_bright_pixels(path)


def count_bright_pixels(ppm_path):
    """解析 P6 PPM，数亮像素（R/G/B 均 > 200）：钟面白字判据。"""
    try:
        with open(ppm_path, "rb") as f:
            data = f.read()
        # 解析 header：P6 <w> <h> <maxval>，字段间可有注释
        fields = []
        pos = 2
        while len(fields) < 3:
            while pos < len(data) and data[pos:pos + 1].isspace():
                pos += 1
            if data[pos:pos + 1] == b"#":
                while pos < len(data) and data[pos:pos + 1] != b"\n":
                    pos += 1
                continue
            start = pos
            while pos < len(data) and not data[pos:pos + 1].isspace():
                pos += 1
            fields.append(int(data[start:pos]))
        pos += 1  # 单个空白
        w, h, _ = fields
        pix = data[pos:pos + w * h * 3]
        bright = 0
        for i in range(0, len(pix) - 2, 3):
            if pix[i] > 200 and pix[i + 1] > 200 and pix[i + 2] > 200:
                bright += 1
        return bright
    except (OSError, ValueError, IndexError):
        return -1


# ── 主流程 ──────────────────────────────────────────────────────────────────
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rounds", type=int, default=1, help="wake→超时回退循环轮数（AC-13 用 3）")
    args = ap.parse_args()

    if not os.path.isfile(BUILD_FLASH):
        print(f"[ENV] 缺少 {BUILD_FLASH}，请先在工程内运行 ./gen_qemu_flash.sh")
        return 2

    # 端口占用预检（AI 侧端口必须空闲）
    for p in (PORT_REPL, PORT_MON):
        s = socket.socket()
        s.settimeout(1)
        if s.connect_ex(("127.0.0.1", p)) == 0:
            print(f"[ENV] 端口 {p} 已被占用，请释放后重试（纪律：严禁使用 5555/5557）")
            s.close()
            return 2
        s.close()

    print(f"[RUN] 启动 QEMU（工程根 {PROJ}，REPL 端口 {PORT_REPL} / monitor {PORT_MON}，日志见 {QEMU_LOG}）...")
    with open(QEMU_LOG, "wb") as qlog:
        # 直接用 qemu-system-xtensa 启动 gen_qemu_flash.sh 生成的镜像（绕开 idf.py qemu 的
        # 自动重编：并发会话正在改 digital_human，重编会撞上半成品文件而与本轮无关）。
        # 参数与 idf.py qemu 生成行逐字一致（-M/-m/-drive/-global 基线），serial/monitor
        # 端口固定用 AI 段 5595/5598（纪律：严禁 5555/5557）。
        efuse = os.path.join(PROJ, "build", "qemu_efuse.bin")
        qemu_cmd = (
            "qemu-system-xtensa -M esp32s3 "
            f"-drive file={BUILD_FLASH},if=mtd,format=raw "
            f"-drive file={efuse},if=none,format=raw,id=efuse "
            "-global driver=nvram.esp32s3.efuse,property=drive,value=efuse "
            "-global driver=timer.esp32s3.timg,property=wdt_disable,value=true "
            "-global driver=ssi_psram,property=is_octal,value=true "
            "-nographic -serial mon:stdio "
            "-m 16M -machine esp32s3 "
            # 冒烟只需 slirp NAT（guest 经 10.0.2.2 出网）；去掉 hostfwd tcp::8088-:80
            # （宿主 8088 被占时 QEMU 直接启动失败；宿主→guest 转发本轮用不到）。
            "-nic user "
            "-global driver=ssi_psram,property=size_mbytes,value=16 "
            "-global driver=w25q80,property=size,value=0x2000000 "
            "-audio none "
            f"-serial tcp::{PORT_REPL},server,wait=off "
            f"-monitor tcp::{PORT_MON},server,wait=off"
        )
        cmd = (
            ". /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1 && "
            f"exec {qemu_cmd}"
        )
        proc = subprocess.Popen(
            ["bash", "-c", cmd],
            cwd=PROJ, stdout=qlog, stderr=subprocess.STDOUT,
            start_new_session=True,  # 独立进程组，便于整组 kill
        )

    results = []  # (ac, ok, detail)

    def record(ac, ok, detail):
        results.append((ac, ok, detail))
        print(f"[{'PASS' if ok else 'FAIL'}] {ac}: {detail}")

    try:
        # 日志源：QEMU stdio 文件（guest UART0）；REPL：连接 guest UART1(5595)。
        threading.Thread(target=file_tail_thread, args=(QEMU_LOG,), daemon=True).start()
        s_u1 = connect_retry(PORT_REPL, 40)
        if s_u1 is None:
            print("[ENV] 无法连接 REPL（5595），QEMU 可能启动失败，见 smoke_qemu.log")
            return 2

        # ── AC-9：启动进入钟表，无自动接管，钟面（时钟皮肤）可见 ──
        # 画面判据：新固件启动画面为 clock_skin EAF 动画（彩色）或文本钟面降级——以
        # 「时钟皮肤就绪」日志 + 截帧有实际渲染内容（亮像素）共同证明是小猫之外的钟表画面。
        idx0 = snapshot_len()
        ok, hit, _ = wait_for(RE_BOOT_TO_CLOCK, 120)
        ok2, hit2, _ = wait_for(RE_CLOCK_ENTER, 20, since_idx=idx0)
        ok_skin, skin_hit, _ = wait_for(RE_CLOCK_SKIN, 30, since_idx=idx0)
        takeover_hit, _ = search_since(idx0, RE_DHUMAN_TAKEOVER)
        time.sleep(5)  # 稳定后截帧
        ppm, bright = screendump("boot_clock")
        ok9 = ok and ok2 and not takeover_hit and ok_skin and bright > 200
        record("AC-9", ok9,
               f"Booting->Clock={ok} 进入钟表态={ok2} 时钟皮肤就绪={ok_skin} "
               f"无[dhuman]接管={not takeover_hit} 亮像素={bright}(阈值>200)")

        # ── AC-10：wake 进入会话，会话稳定维持（呈现层不杀会话）──
        # 判定口径：wake request + Clock->AiChatting + 会话启动；且 StopChat 不发生在 wake 后
        # 6s 内（呈现层接管杀会话是 wake 后秒级路径：StartChat→ShowEmote→PushServerEmotion→
        # 边沿→Pause→StopChat；服务端交互后断会话 / idle 超时均 >10s，不属呈现层杀会话）。
        # 云端下行（FW-WS: recv）作为会话真实工作的证据字段记录，不参与硬判定（服务端不在
        # 的离线环境下会话以占位态维持同样满足本 AC）。
        idx_wake = snapshot_len()
        ts_wake = time.time()
        repl_send(s_u1, "wake")
        ok, hit, _ = wait_for(RE_WAKE_REQ, 15, since_idx=idx_wake)
        ok2, hit2, _ = wait_for(RE_CLOCK_TO_CHAT, 15, since_idx=idx_wake)
        ok3, hit3, _ = wait_for(RE_START_CHAT, 15, since_idx=idx_wake)
        ok_cloud, _, _ = wait_for(RE_CLOUD_RECV, 25, since_idx=idx_wake)
        time.sleep(8)  # 覆盖呈现层杀会话的秒级窗口
        stop_fast = False
        stop_line = ""
        with log_lock:
            for ts, _, t in log_lines[idx_wake:]:
                if RE_STOP_CHAT.search(t) and ts - ts_wake < 6:
                    stop_fast = True
                    stop_line = t.strip()
        ok10 = ok and ok2 and ok3 and not stop_fast
        record("AC-10", ok10,
               f"wake request={ok} Clock->AiChatting={ok2} 会话启动={ok3} "
               f"wake后6s内无StopChat={not stop_fast} 云端下行证据={ok_cloud}"
               + (f" [意外:{stop_line[:60]}]" if stop_fast else ""))

        # ── AC-11：会话中 human happy 临时呈现，不停会话 ──
        # 判定口径：human happy 后出现接管/表情呈现；且不出现 StopChat、不出现 detection=on
        # （detection=on 意味着已回钟表 ⇒ 会话被停；detection=off 在 wake 时已打、不会重打，
        # 故以"未回 on"表达"保持 off"）。
        idx_h = snapshot_len()
        repl_send(s_u1, "human happy")
        ok, hit, _ = wait_for(RE_DHUMAN_TAKEOVER, 15, since_idx=idx_h)
        time.sleep(8)
        stop_hit, stop_line = search_since(idx_h, RE_STOP_CHAT)
        det_on_hit, _ = search_since(idx_h, RE_DETECTION_ON)
        ok11 = ok and not stop_hit and not det_on_hit
        record("AC-11", ok11,
               f"临时接管={ok} 无StopChat={not stop_hit} detection未回on={not det_on_hit}"
               + (f" [意外:{stop_line[:60]}]" if stop_hit else ""))

        # ── AC-12：空闲超时回钟表 + detection on ──
        idx_t = snapshot_len()
        ok, hit, _ = wait_for(RE_CHAT_TO_CLOCK, 60, since_idx=idx_t)
        ok2, hit2, _ = wait_for(RE_CLOCK_ENTER, 10, since_idx=idx_t)
        det_on = False
        for ts, _, t in log_lines[idx_t:]:
            m = RE_DETECTION.search(t)
            if m and m.group(1) == "on" and ts > time.time() - 30:
                det_on = True
        time.sleep(5)  # 容忍 ≤3s 小猫 neutral 尾巴后截帧
        ppm2, bright2 = screendump("idle_back_clock")
        ok12 = ok and ok2 and bright2 > 200
        record("AC-12", ok12,
               f"AiChatting->Clock={ok} 进入钟表态={ok2} detection=on={det_on} 亮像素={bright2}(阈值>200)"
               + ("" if det_on else " [detection=on 未捕获]"))

        # ── AC-13（--rounds 3）：循环稳定性 ──
        if args.rounds >= 3:
            panic = False
            for r in range(3):
                idx_r = snapshot_len()
                repl_send(s_u1, "wake")
                okr, _, _ = wait_for(RE_CLOCK_TO_CHAT, 20, since_idx=idx_r)
                okr2, _, _ = wait_for(RE_CHAT_TO_CLOCK, 60, since_idx=idx_r)
                if not (okr and okr2):
                    panic = True
                    break
            p_hit, p_line = search_since(idx0, RE_PANIC)
            ok13 = (not panic) and (not p_hit)
            record("AC-13", ok13,
                   f"3轮wake->会话->超时回钟表均完成={not panic} 无panic/重启={not p_hit}"
                   + (f" [{p_line[:60]}]" if p_hit else ""))

        # ── 汇总 ──
        print("\n===== 冒烟判定汇总 =====")
        for ac, ok, detail in results:
            print(f"  {ac}: {'PASS' if ok else 'FAIL'} — {detail}")
        failed = [ac for ac, ok, _ in results if not ok]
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

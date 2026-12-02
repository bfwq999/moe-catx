#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""数字人口型开合像素级对照（绑 REQ-20.2 / AC-41 像素级部分）。

用途：在**有真实图形消费者**的 QEMU 实例（如用户侧 SDL 窗口实例）或任何能截帧的目标上，
自动判定「数字人接管画面期间，嘴部确实在开合」，补足 QEMU 无图形消费者时无法采集的
像素级证据（design §14.8.1 偏差 4）。

原理（对照实验，排除眨眼/器官等其它动画干扰）：
  1. REPL `human on` 进入接管（数字人上屏、RenderTask 全速 tick）；
  2. `human speakoff` → 连拍 N 帧作**基线**（嘴应静止）；
  3. `human speakon`  → 连拍 N 帧作**对照**（talk_anim 每 110–200ms 切形，嘴应变化）；
  4. 取嘴区（引擎逻辑坐标 MRX/MRY/MRW/MRH）计算帧间灰度平均差：
     对照均值显著大于基线均值 ⇒ 口型动画确实被渲染消费 ⇒ PASS。

坐标换算：数字人逻辑空间固定 360×360 居中映射到面板（466×466，offset=(466-360)/2=53），
见 main/digital_human/dh_display_qemu.cc（kLogicSize / qemu_off）。面板尺寸从截帧实际
读取，嘴区按「offset + 逻辑坐标」换算，若面板非 466 则 offset 按比例推导。

端口纪律：本脚本**不内置任何端口**，必须由调用方显式传入；AI 自跑请避开用户占用的
5555/5557，用 5590–5599 段（见工作区规则）。

用法：
    python3 verify_mouth_lipsync.py --repl 5597 --monitor 5598 [--frames 4] [--out /tmp/dh_mouth]

退出码：0=PASS（嘴在动），1=FAIL/INCONCLUSIVE，2=环境错误（连不上/截帧失败）。
"""

import argparse
import os
import socket
import sys
import time

# 引擎嘴区逻辑坐标（main/digital_human/include/mouth_display.h：MRX/MRY/MRW/MRH）
MOUTH_LOGIC = (145, 212, 69, 56)
# 引擎左眼区逻辑坐标（对照区：证明不是整屏在动），来自 BLINK RUNTIME dirty rects
EYE_LOGIC = (75, 153, 89, 84)
LOGIC_SIZE = 360


def read_ppm(path):
    """读 QEMU screendump 产出的 P6 PPM，返回 (w, h, 像素字节)。"""
    with open(path, "rb") as f:
        data = f.read()
    parts = data.split(b"\n", 3)
    if parts[0].strip() != b"P6":
        raise ValueError("非 P6 PPM: %r" % parts[0])
    w, h = map(int, parts[1].split())
    return w, h, parts[3][: w * h * 3]


def gray(p, i):
    return (p[i] * 299 + p[i + 1] * 587 + p[i + 2] * 114) // 1000


def region_diff(pa, pb, w, h, box):
    """两帧指定矩形内的平均灰度差（步长 2 抽样，兼顾速度与代表性）。"""
    x0, y0, x1, y1 = box
    x0, y0 = max(0, x0), max(0, y0)
    x1, y1 = min(w, x1), min(h, y1)
    total = n = 0
    for y in range(y0, y1, 2):
        base = y * w * 3
        for x in range(x0, x1, 2):
            i = base + x * 3
            total += abs(gray(pa, i) - gray(pb, i))
            n += 1
    return (total / n) if n else 0.0


def panel_boxes(w, h):
    """按实际面板尺寸把逻辑坐标换算为面板坐标。"""
    off = (min(w, h) - LOGIC_SIZE) // 2
    off = max(0, off)
    mouth = (off + MOUTH_LOGIC[0], off + MOUTH_LOGIC[1],
             off + MOUTH_LOGIC[0] + MOUTH_LOGIC[2],
             off + MOUTH_LOGIC[1] + MOUTH_LOGIC[3])
    eye = (off + EYE_LOGIC[0], off + EYE_LOGIC[1],
           off + EYE_LOGIC[0] + EYE_LOGIC[2],
           off + EYE_LOGIC[1] + EYE_LOGIC[3])
    return mouth, eye


class Target:
    def __init__(self, repl_port, mon_port, host="127.0.0.1"):
        self.repl = socket.create_connection((host, repl_port), 10)
        self.repl.settimeout(3)
        self.mon = socket.create_connection((host, mon_port), 10)
        self.mon.settimeout(3)
        try:
            self.mon.recv(4096)  # 丢弃 QEMU monitor banner
        except Exception:
            pass

    def cmd(self, s, wait=4.0):
        self.repl.sendall(s.encode())
        time.sleep(wait)
        try:
            return self.repl.recv(8192)
        except Exception:
            return b""

    def dump(self, path):
        self.mon.sendall(("screendump %s\n" % path).encode())
        time.sleep(1.5)
        try:
            self.mon.recv(4096)
        except Exception:
            pass
        return os.path.exists(path) and os.path.getsize(path) > 0


def shoot(t, tag, n, out):
    frames = []
    for i in range(n):
        p = os.path.join(out, "%s_%d.ppm" % (tag, i))
        if not t.dump(p):
            print("[error] 截帧失败：%s（目标无图形消费者？）" % p)
            return None
        frames.append(p)
        time.sleep(1.2)
    return frames


def avg_pair_diff(frames, w, h, box):
    vals = []
    for a, b in zip(frames, frames[1:]):
        _, _, pa = read_ppm(a)
        _, _, pb = read_ppm(b)
        vals.append(region_diff(pa, pb, w, h, box))
    return (sum(vals) / len(vals)) if vals else 0.0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repl", type=int, required=True, help="REPL/控制台串口 TCP 端口")
    ap.add_argument("--monitor", type=int, required=True, help="QEMU monitor TCP 端口")
    ap.add_argument("--frames", type=int, default=4, help="每组连拍帧数（默认 4）")
    ap.add_argument("--out", default="/tmp/dh_mouth", help="截帧输出目录")
    ap.add_argument("--ratio", type=float, default=1.5,
                    help="对照/基线 嘴区差异倍数阈值（默认 1.5）")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    try:
        t = Target(args.repl, args.monitor)
    except Exception as e:
        print("[error] 连接失败：%r（端口是否正确？AI 自跑请避开 5555/5557）" % e)
        return 2

    print("== 进入数字人接管 ==")
    t.cmd("\r\n", 1.5)
    t.cmd("human on\r\n", 8.0)

    print("== 基线：speakoff（嘴应静止） ==")
    t.cmd("human speakoff\r\n", 4.0)
    off = shoot(t, "off", args.frames, args.out)
    print("== 对照：speakon（嘴应开合） ==")
    t.cmd("human speakon\r\n", 4.0)
    on = shoot(t, "on", args.frames, args.out)
    if not off or not on:
        return 2

    w, h, _ = read_ppm(off[0])
    mouth, eye = panel_boxes(w, h)
    print("\n面板 %dx%d  嘴区面板坐标=%s  眼区(对照)=%s" % (w, h, mouth, eye))

    off_mouth = avg_pair_diff(off, w, h, mouth)
    on_mouth = avg_pair_diff(on, w, h, mouth)
    off_eye = avg_pair_diff(off, w, h, eye)
    on_eye = avg_pair_diff(on, w, h, eye)

    print("\n=== 帧间平均灰度差 ===")
    print("嘴区  speakoff=%.3f   speakon=%.3f" % (off_mouth, on_mouth))
    print("眼区  speakoff=%.3f   speakon=%.3f（对照区）" % (off_eye, on_eye))

    # 静止检测：基线本身若完全为 0 而对照也为 0 ⇒ 面板根本没刷新（无图形消费者）
    if on_mouth < 0.01 and off_mouth < 0.01:
        print("\n[INCONCLUSIVE] 嘴区与基线均为 0：面板未刷新（无图形消费者），"
              "本环境无法采集像素级证据（design §14.8.1 偏差 4）。")
        return 1

    passed = on_mouth > max(off_mouth * args.ratio, 0.5)
    print("\n[%s] 嘴区 speakon/speakoff = %.2f×（阈值 %.1f×）"
          % ("PASS" if passed else "FAIL",
             on_mouth / off_mouth if off_mouth > 0.01 else 999.0, args.ratio))
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())

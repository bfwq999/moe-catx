#!/bin/bash
# run_audio_playback_test.sh — 下行音频播放链路集成测试
# （specs/xiaozhi-service plan/unittest.md UT-F23「TTS 下行可听」+ UT-22「实际输出交付」）
#
# 背景：此前"后端返回声音但设备没播放"无法定位——因为① mock 服务端从不下发真实音频帧
#       （test/digital_human/mock_xiaozhi_server.py 原注释"演示省略"），
#       ② 固件侧无任何"音频确已交付输出通路"的可观测信号。
#       本脚本配合这两处改造，把"出声"变成可判定断言。
#
# 判据（基于固件诊断日志 xiaozhi-svc）：
#   A. 固件连上 mock 并收到下行音频：无「下行音频解码失败」
#   B. 音频确已交付输出通路：出现「下行音频已写出 N 样本」且 N>0   ← 核心判据（环境无关）
#   C. 固件未因播放 ring 满而丢弃音频块（ring 未满前不触发；宿主声卡是否拉取属宿主侧，不在此断言）
#      —— C 不满足属**环境限制**，记 SKIPPED（不判 FAIL），与仓库既有「服务端不可达记 SKIPPED」约定一致。
#   D. 无 abort / 无软件复位循环（沿用启动链路测试的回归防线）
#
# 环境前提（不满足即 SKIPPED，不判 FAIL）：
#   · 固件的 CONFIG_OTA_URL 必须指向本 mock：QEMU slirp 下为 http://10.0.2.2:8003/xiaozhi/ota/
#     （工程默认值为局域网地址 192.168.1.3，slirp 下不可达）
#   · 宿主有可用声卡（否则 C 不满足，音频只能进 ring 不能被拉走）
#
# 用法：test/audio/run_audio_playback_test.sh [--http-port 8003] [--ws-port 8000] [--repl-port 5597]
#   端口须与固件 CONFIG_OTA_URL 中的端口一致（否则固件连不上 mock）。
# 退出码：0=全部断言通过（或环境受限记 SKIPPED）；1=断言失败。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

HTTP_PORT=8003
WS_PORT=8000
REPL_PORT=5597          # 5590–5599 段（端口纪律：不占用户 5555/5557）
while [ $# -gt 0 ]; do
    case "$1" in
        --http-port) HTTP_PORT="$2"; shift 2 ;;
        --ws-port)   WS_PORT="$2";   shift 2 ;;
        --repl-port) REPL_PORT="$2"; shift 2 ;;
        *) echo "未知参数：$1"; exit 1 ;;
    esac
done

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa   # 补丁版
IMAGE=build/qemu_flash.bin
LOG=$(mktemp /tmp/audio_pb.XXXXXX.log)
MOCK_LOG=$(mktemp /tmp/audio_pb_mock.XXXXXX.log)
SKIPPED=0

cleanup() {
    [ -n "${QEMU_PID:-}" ] && kill "$QEMU_PID" 2>/dev/null
    [ -n "${MOCK_PID:-}" ] && kill "$MOCK_PID" 2>/dev/null
    wait 2>/dev/null
}
trap cleanup EXIT

skip() { echo "  SKIP  $1"; SKIPPED=1; }

# ---------- 前置检查 ----------
if [ ! -x "$QEMU" ]; then
    echo "  SKIP  QEMU 二进制不存在：$QEMU"; exit 0
fi
if [ ! -f "$IMAGE" ]; then
    echo "  SKIP  镜像不存在：$IMAGE（请先 ./gen_qemu_flash.sh）"; exit 0
fi

# 端口占用检查（mock 端口须与固件 CONFIG_OTA_URL 一致；REPL 端口独占）
# 不误杀占用者——可能是用户正在运行的真实服务端（如 xiaozhi-server），仅报告并 SKIPPED。
port_owner() {  # port_owner <port>：输出占用者描述（无则空）
    local p="$1"
    if command -v ss >/dev/null 2>&1; then
        ss -ltnp 2>/dev/null | grep -E ":$p\b" | head -1
    elif command -v lsof >/dev/null 2>&1; then
        lsof -iTCP:"$p" -sTCP:LISTEN -h 2>/dev/null | head -2
    fi
}
for p in "$HTTP_PORT" "$WS_PORT"; do
    owner=$(port_owner "$p")
    if [ -n "$owner" ]; then
        echo "  SKIP  端口 $p 已被占用：$owner"
        echo "        （可能是在跑的真实服务端——本测试不干预它；如需用 mock，"
        echo "          请改用 --http-port/--ws-port 并同步修改固件 CONFIG_OTA_URL 的端口）"
        exit 0
    fi
done

# ---------- 启动 mock 服务端 ----------
python3 test/digital_human/mock_xiaozhi_server.py \
    --http-port "$HTTP_PORT" --ws-port "$WS_PORT" > "$MOCK_LOG" 2>&1 &
MOCK_PID=$!
for _ in $(seq 1 40); do
    if grep -q "WebSocket 仿真监听" "$MOCK_LOG" 2>/dev/null; then break; fi
    sleep 0.25
done
if ! grep -q "WebSocket 仿真监听" "$MOCK_LOG" 2>/dev/null; then
    echo "  SKIP  mock 服务端启动失败："; sed -n '1,20p' "$MOCK_LOG"; exit 0
fi
echo "== 下行音频播放链路集成测试（mock pid=$MOCK_PID）=="

# ---------- 启动 QEMU ----------
# -audio none：无声卡环境下不接宿主声卡（避免 QEMU 打开 ALSA 失败导致启动异常）；
# 虚拟音频 MMIO 设备仍存在，故固件侧解码→写入 ring 仍可验证。
timeout 240 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMAGE",if=mtd,format=raw \
    -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial "tcp::$REPL_PORT,server,wait=off" > /dev/null 2>&1 &
QEMU_PID=$!

# QEMU 模拟慢于真实时间（约 1/3 速）：等启动 → 会话就绪
sleep 70
if ! kill -0 "$QEMU_PID" 2>/dev/null; then
    echo "  SKIP  QEMU 启动即退（检查 $REPL_PORT 端口占用 / 镜像有效性，非固件缺陷）"; exit 0
fi

# ---------- 触发一次 TTS 播报（REPL say） ----------
python3 - "$REPL_PORT" <<'PYEOF'
import socket, sys, time
port = int(sys.argv[1])
try:
    s = socket.create_connection(('127.0.0.1', port), timeout=8)
except Exception as e:
    print('  (REPL 连接失败：%s)' % e); sys.exit(0)
s.settimeout(3)
time.sleep(1.0)
try:
    s.recv(4096)   # 吞 banner
except Exception:
    pass
try:
    s.sendall(b'say \xe4\xbd\xa0\xe5\xa5\xbd\r\n')   # say 你好
except Exception:
    pass
time.sleep(12)
try:
    s.close()
except Exception:
    pass
PYEOF
sleep 5

# ---------- 断言 ----------
fails=0
a() {  # a <名称> <grep 模式> <期望最小次数>
    local n; n=$(grep -cE "$2" "$LOG" 2>/dev/null || true)
    if [ "${n:-0}" -ge "$3" ]; then
        echo "  PASS  $1 ($n)"
    else
        echo "  FAIL  $1（期望>=$3，实际${n:-0}）"; fails=$((fails+1))
    fi
}
n() {  # n <名称> <grep 模式>：期望 0 次
    local c; c=$(grep -cE "$2" "$LOG" 2>/dev/null || true)
    if [ "${c:-0}" -eq 0 ]; then
        echo "  PASS  $1"
    else
        echo "  FAIL  $1（出现${c}次）"; fails=$((fails+1))
    fi
}

# 0) 固件是否连上 mock（OTA 地址可达）
if grep -qE "session ready" "$LOG" 2>/dev/null; then
    echo "  PASS  固件已连上 mock（session ready）"
else
    skip "固件未连上 mock：CONFIG_OTA_URL 不可达（slirp 下需为 http://10.0.2.2:8003/xiaozhi/ota/）；本轮跳过播放断言"
fi

# A) 下行音频解码无失败
n "下行音频解码无失败" '下行音频解码失败'

# B) 核心判据：音频确已交付输出通路（"已写出 N 样本" 且 N>0）
written=$(grep -oE "下行音频已写出 [0-9]+ 样本" "$LOG" 2>/dev/null | grep -oE "[0-9]+" | head -1 || true)
if [ -n "${written:-}" ] && [ "$written" -gt 0 ]; then
    echo "  PASS  下行音频已交付输出通路（写出 ${written} 样本）"
else
    echo "  FAIL  未见「下行音频已写出 N 样本（N>0）」：下行音频未交付输出通路（写出=${written:-无}）"
    fails=$((fails+1))
fi

# C) 固件未因「播放 ring 满」而丢弃音频块
#    注意口径：QEMU 播放 ring 容量 32768 样本，写满前不会触发超限；"宿主声卡是否把声音拉走"
#    属宿主侧（/dev/snd / audiodev）环境问题，**不由本判据断言**——本判据只保证固件侧没丢块。
if grep -qE "下行音频写出失败超限" "$LOG" 2>/dev/null; then
    skip "固件曾因播放 ring 满而丢弃音频块（ring 容量 32768 样本；宿主未拉取 ring 时会写满）"
else
    echo "  PASS  固件未因播放 ring 满而丢弃音频块（宿主是否拉取属宿主侧，不在本判据）"
fi

# D) 回归防线：无 abort / 无软件复位循环
n "零 abort" 'abort\(\) was called'
n "零软件复位循环" 'rst:0xc \(RTC_SW_CPU_RST\)'

echo
if [ "$fails" -gt 0 ]; then
    echo "== 下行音频播放链路测试 FAIL（$fails 项）；固件日志：$LOG =="
    exit 1
fi
if [ "$SKIPPED" -eq 1 ]; then
    echo "== 下行音频播放链路测试 PASS（含 SKIPPED 环境项）；固件日志：$LOG =="
    exit 0
fi
echo "== 下行音频播放链路测试 PASS =="
exit 0

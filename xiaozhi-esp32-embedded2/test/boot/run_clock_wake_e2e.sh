#!/bin/bash
# 端到端通测（2026-10-29）：钟表默认显示 → REPL `wake` 唤起小智 → 数字人接管并真的出帧。
#
# 与既有脚本的分工：
#   - test/boot/run_dh_render_ut.sh：UT 固件上的**像素级**比对（golden / 送显通道 / 送显饿死回归）；
#   - 本脚本：跑**正式固件**，测**业务链路的行为含义** —— 开机默认是不是钟表、REPL wake 后
#     是不是真的迁移到会话态、小智应用是否真的起了会话、数字人是否真的接管画面并提交了首帧。
#     不看 UI，全部以可机器判定的行为锚点为准（2026-10-14「日志有过程 ≠ 结果发生」教训）。
#
# 用法：test/boot/run_clock_wake_e2e.sh
# 退出码：0=全部断言通过；1=断言失败 / 构建失败。
# 端口纪律：REPL 走 TCP 5598（5590–5599 段，不占用户 5555/5557）。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

export XIAOZHI_BOARD=qemu          # QEMU 通测固定 qemu 板
BUILD="$PROJ/build_e2e"            # 独立构建目录，不污染 IDE 用的 build/
export BUILD                       # gen_qemu_flash.sh 读该变量
QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: QEMU 二进制不存在: $QEMU"; exit 1; }
PORT="${PORT:-5598}"
LOG=$(mktemp /tmp/clock_wake_e2e.XXXXXX.log)
REPLOUT=/tmp/clock_wake_e2e_repl.txt

echo "== 1/4 构建正式固件（BOARD=qemu，独立目录 build_e2e）=="
bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; cd "'"$PROJ"'"; idf.py -B "'"$BUILD"'" build' >/tmp/clock_wake_build.log 2>&1
if [ $? -ne 0 ]; then
    echo "FAIL: 构建失败，见 /tmp/clock_wake_build.log"; tail -20 /tmp/clock_wake_build.log; exit 1
fi
echo "  PASS 构建"

echo "== 2/4 合成含 assets 的 QEMU 镜像（含主题 v3 资源包）=="
bash gen_qemu_flash.sh >/tmp/clock_wake_gen.log 2>&1
if [ $? -ne 0 ]; then
    echo "FAIL: 镜像生成失败，见 /tmp/clock_wake_gen.log"; tail -15 /tmp/clock_wake_gen.log; exit 1
fi
IMG="$BUILD/qemu_flash.bin"
[ -f "$IMG" ] || { echo "FAIL: 镜像不存在: $IMG"; exit 1; }
echo "  PASS 镜像 $IMG"

echo "== 3/4 启动 QEMU 并经 REPL 发 wake =="
rm -f "$LOG" "$REPLOUT"
timeout 200 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMG",if=mtd,format=raw \
    -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial tcp::${PORT},server,wait=off >/dev/null 2>&1 &
QEMU_PID=$!

PORT="$PORT" LOG="$LOG" python3 - <<'PYEOF'
import os, socket, sys, time
port = int(os.environ['PORT'])
s = None
for _ in range(90):                       # 等待固件跑到 REPL 就绪
    try:
        s = socket.create_connection(('127.0.0.1', port), timeout=5); break
    except Exception:
        time.sleep(1)
if s is None:
    print('  FAIL  REPL: 90s 内未连上 REPL 端口 %d' % port); sys.exit(1)
s.settimeout(3)

def read():
    data = b''
    try:
        while True:
            b = s.recv(4096)
            if not b: break
            data += b
    except Exception:
        pass
    return data.decode(errors='replace')

time.sleep(3.0); read()                    # 吞 banner
s.sendall(b'tasks\r\n'); time.sleep(2.0)
tasks = read()                             # wake 前的任务基线
s.sendall(b'wake\r\n'); time.sleep(9.0)
after = read()                             # wake 后的回执（CmdInput 归一为事件，可能为空）
s.sendall(b'tasks\r\n'); time.sleep(2.0)
tasks2 = read()
with open('/tmp/clock_wake_e2e_repl.txt', 'w') as f:
    f.write('=== tasks(before wake) ===\n%s\n=== wake ===\n%r\n=== tasks(after wake) ===\n%s\n'
            % (tasks[-1500:], after[-500:], tasks2[-1500:]))
print('  REPL: 已发送 tasks → wake → tasks（回执已落盘 %s）' % '/tmp/clock_wake_e2e_repl.txt')
s.close()
PYEOF
wait $QEMU_PID 2>/dev/null

echo "== 4/4 断言（行为锚点，见 $LOG）=="
fails=0
a() {   # a <描述> <正则> <最小次数>
    local n; n=$(grep -acE "$2" "$LOG" 2>/dev/null || true)
    if [ "${n:-0}" -ge "$3" ]; then echo "  PASS  $1 ($n)"
    else echo "  FAIL  $1（期望>=$3，实际 ${n:-0}）"; fails=$((fails+1)); fi
}
n() {   # n <描述> <正则>  —— 反向断言：不允许出现
    local n; n=$(grep -acE "$2" "$LOG" 2>/dev/null || true)
    if [ "${n:-0}" -eq 0 ]; then echo "  PASS  $1"
    else echo "  FAIL  $1（出现 $n 次）"; fails=$((fails+1)); fi
}

# ① 默认显示钟表：状态迁移落到 Clock + 钟表应用真的在工作（取环球今日主题 / 装载默认主题）
a "默认入口态迁移到 Clock"                  '主轴状态变化 [A-Za-z]+ -> Clock' 1
a "钟表应用在线（装载主题/拉今日主题）"      '(今日主题入口|已装载内置默认主题|外部主题不可用|外部主题装载成功)' 1
a "钟表首帧已提交（接管 Booting 屏，不卡 booting）" '\[clock\] render loop: 首帧已提交' 1
# ② REPL wake 被应用层受理
a "wake 被应用层受理（wake request）"        'wake request:' 1
# ③ 状态迁移到会话态 + 小智会话真的启动（行为结果，不只是日志）
a "状态迁移 Clock -> AiChatting"             '主轴状态变化 Clock -> AiChatting' 1
# 会话层：start chat 依赖 OTA 取到 ws 参数后才装配传输。服务端不可达时（QEMU 沙箱访问不到
# 192.168.1.3:8003，实测 connect_failed）该项不可判定 ⇒ 如实记 SKIP，不算通过也不算失败；
# 一旦 **传输已装配**（日志未出现「通道未装配传输 / 取址失败」），start chat 即硬断言。
if grep -aqE '通道未装配传输|第 [0-9]+ 次取址失败' "$LOG" 2>/dev/null; then
    echo "  SKIP  小智会话启动（start chat）：服务端不可达，传输未装配（需可达的小智服务端）"
else
    a "小智会话启动（start chat）"           'start chat \(running\)' 1
fi
# ④ 数字人接管画面并真的提交了首帧 ——「有小智界面」的行为定义
a "数字人接管画面"                           '(接管画面|Takeover|接管)' 1
a "数字人渲染首帧已提交（真出画面）"          '\[dhuman\] render loop: 首帧已提交' 1
# ⑤ 稳定性：不得出现堆破坏 / panic
n "无 PSRAM 堆破坏（CORRUPT HEAP）"          'CORRUPT HEAP'
n "无 panic / abort"                        '(Guru Meditation|assert failed|abort\(\))'

echo
if [ "$fails" -eq 0 ]; then
    echo "== 钟表→wake→小智链路通测 PASS =="; exit 0
fi
echo "== 钟表→wake→小智链路通测 FAIL（$fails 项）=="
exit 1

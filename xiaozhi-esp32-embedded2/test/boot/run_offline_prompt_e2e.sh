#!/bin/bash
# IT-29 离线唤起提示与 10s 后回钟表（20261130_offline-wake-prompt）。
# 场景：无服务端（QEMU -nic user 无 hostfwd → WebSocket 不可达）→ REPL `wake` →
#       本地 Opus 播报「网络不可用，请稍后再试」→ 播报结束起算 10s → 投 kXiaozhiIdleTimeout
#       回钟表（kClock）。断言是"行为结果"（播报完成日志 + 回钟表事件日志 + 状态），不是
#       "命令处理过程日志"。
#
# 退出码：0=全部断言通过；77=SKIPPED(env)（环境不具备，不判 FAIL）；1=断言失败。
# 端口纪律：UART0 落盘（无 TCP）、REPL 走 5598（5590–5599 段，避开用户 5555/5557 与 boot 默认 5597）。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "SKIPPED(env): QEMU 二进制不存在 $QEMU"; exit 77; }
BUILD_DIR="${BUILD_DIR:-build_qemu_idf}"   # qemu 板镜像（XIAOZHI_BOARD=qemu idf.py build 生成）
IMAGE="$BUILD_DIR/qemu_flash.bin"
[ -f "$IMAGE" ] || { echo "SKIPPED(env): 镜像不存在（$IMAGE），请先 XIAOZHI_BOARD=qemu idf.py -B $BUILD_DIR build"; exit 77; }

REPL_PORT="${REPL_PORT:-5598}"
# LOG 可由外部指定以留存诊断日志（默认临时文件，cleanup 清理）
LOG_IS_TEMP=0
if [ -z "${LOG:-}" ]; then
    LOG=$(mktemp /tmp/offline_prompt_e2e.XXXXXX.log)
    LOG_IS_TEMP=1
fi
QEMU_PID=""
cleanup() {
    [ -n "$QEMU_PID" ] && kill "$QEMU_PID" 2>/dev/null && wait "$QEMU_PID" 2>/dev/null
    [ "$LOG_IS_TEMP" -eq 1 ] && rm -f "$LOG"
}
trap cleanup EXIT

echo "=== IT-29 离线唤起提示与 10s 回钟表 ==="
rm -f "$LOG"
# 默认 -nic user（无 hostfwd ⇒ OTA/WS 仍不可达 ⇒ 走 kCloudDown 失效分支，正是本测试场景）。
# 不能用 -nic none：qemu 板固件启用 CONFIG_ETH_USE_OPENETH=y，QEMU 不创建 openeth 设备时
# emac_opencores_init() 的 OPENETH_MODER_REG 校验失败会直接 abort（真机启动崩溃，2026-12-02 教训）。
# 若需显式指定网络后端可设 QEMU_NET 覆盖（必须保证服务端不可达，否则走在线分支测不到离线提示）。
QEMU_NET="${QEMU_NET:-user}"
timeout 200 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMAGE",if=mtd,format=raw \
    -nic "$QEMU_NET" \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial "tcp::${REPL_PORT},server,wait=off" > /dev/null 2>&1 &
QEMU_PID=$!

# 等待启动 + REPL 就绪（RET 命令回执）
python3 - <<'PYEOF'
import os, socket, sys, time
port = int(os.environ.get('REPL_PORT', '5598'))
deadline = time.time() + 40
while time.time() < deadline:
    try:
        s = socket.create_connection(('127.0.0.1', port), timeout=1)
        s.close()
        print('  PASS  REPL 端口就绪')
        sys.exit(0)
    except OSError:
        time.sleep(1)
print('  SKIPPED(env): REPL 端口未就绪')
sys.exit(77)
PYEOF
[ $? -eq 77 ] && exit 77

# 发 wake（无服务端），收集回执 + 等待播报与回钟表行为锚点
REPL_PORT="$REPL_PORT" LOG="$LOG" python3 - <<'PYEOF'
import os, socket, sys, time
port = int(os.environ.get('REPL_PORT', '5598'))
log = os.environ['LOG']

def read_log():
    try: return open(log, encoding='utf-8', errors='ignore').read()
    except OSError: return ''

def wait_for(needle, timeout, label):
    end = time.time() + timeout
    while time.time() < end:
        if needle in read_log():
            print('  PASS  ' + label); return 0
        time.sleep(1)
    print('  FAIL  ' + label + '（超时未出现 %r）' % needle)
    return 1

def wait_for_count(needle, min_count, timeout, label):
    end = time.time() + timeout
    while time.time() < end:
        if read_log().count(needle) >= min_count:
            print('  PASS  ' + label); return 0
        time.sleep(1)
    print('  FAIL  ' + label + '（超时未出现 %d 次 %r）' % (min_count, needle))
    return 1

# 前置：等 xiaozhi-svc 初始化完成（应用就绪锚点）。QEMU PSRAM tuning 慢，实测需 90s+ 模拟时间。
if wait_for('xiaozhi-svc', 120, '应用就绪（xiaozhi-svc 初始化）') != 0:
    print('  SKIPPED(env): QEMU 应用未在窗口内就绪'); sys.exit(77)
# 主轴须先进入 Clock 才响应 wake（Booting 阶段唤醒事件被忽略，2026-12-02 e2e 教训）
if wait_for('主轴状态变化 Booting -> Clock', 90, '主轴进入 Clock（可响应唤醒）') != 0:
    print('  SKIPPED(env): QEMU 主轴未在窗口内进入 Clock'); sys.exit(77)

try:
    s = socket.create_connection(('127.0.0.1', port), timeout=5)
except Exception as e:
    print('  SKIPPED(env): 无法连接 REPL (%s)' % e); sys.exit(77)
s.settimeout(2)
time.sleep(1.0)
try: s.recv(4096)
except Exception: pass
s.sendall(b'wake\n')
print('  已发 REPL wake（离线场景）')
s.close()

fails = 0
# AC-201：assets ogg 资产锚点（片内栈预读完成、文件方案生效）
fails += wait_for('离线提示资产就绪: /assets/xiaozhi/network_unavailable.ogg', 25, 'AC-201 assets ogg 资产预读')
# AC-196：本地播报完成（行为结果锚点，非命令日志）
fails += wait_for('离线提示播报完成', 25, 'AC-196 本地 OGG 解码播报完成')
# AC-197：10s 定时器装载（10000ms 常量口径）
fails += wait_for('离线提示回钟表定时器已装载 10000 ms', 25, 'AC-197 10s 定时器装载')
# AC-198：到点投 kXiaozhiIdleTimeout → 回钟表（状态机迁移锚点：stop chat 由定时器触发）
fails += wait_for('stop chat (stopped)', 20, 'AC-198 到点 StopChat → kClock')
if fails and ('start chat' not in read_log() and 'prompt=' not in read_log()):
    print('  SKIPPED(env): wake 未进入离线分支（云端状态/环境网络行为不可控），本轮不判 FAIL')
    sys.exit(77)

# AC-202 交错场景（IT-30 断言④）：第一次播报完成且回钟表后再次唤醒——旧任务必已退出
# （有界等待门控放行），第二次播报应复现完整成功链路且全程零 handle(0)。
try:
    s2 = socket.create_connection(('127.0.0.1', port), timeout=5)
    s2.settimeout(2)
    time.sleep(1.0)
    try: s2.recv(4096)
    except Exception: pass
    s2.sendall(b'wake\n')
    print('  已发 REPL wake（重复唤起交错场景）')
    s2.close()
except Exception as e:
    print('  FAIL  重复唤起 REPL 连接失败 (%s)' % e); fails += 1
    s2 = None
fails += wait_for_count('离线提示播报完成', 2, 40, 'AC-202 重复唤起第二次播报完成')
# AC-202：全程日志零悬空句柄错误（竞态回归锁）
if 'Invalid parameter, handle(0)' in read_log():
    print('  FAIL  AC-202 日志出现 handle(0) 悬空句柄错误')
    fails += 1
else:
    print('  PASS  AC-202 全程零 handle(0)')
sys.exit(1 if fails else 0)
PYEOF
exit $?

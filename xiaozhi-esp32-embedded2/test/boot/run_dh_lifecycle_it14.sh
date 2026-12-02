#!/bin/bash
# IT-14（specs/digital-human/specify/integration-test.md IP-14）路径级 QEMU 集成测试：
# 真实渲染任务 + 真实主题包下，注入「重复接管 → 呈现态热替换 → 交还 → 再接管」，
# 验证渲染帧不会解引用已卸载主题（20261109_dh-render-uaf / AC-95、AC-96）。
# 缺陷现场：Core 1 LoadProhibited 于 rig_render_clip（`t->parts` 悬空）。
#
# 用法：REPL_PORT=5598 bash test/boot/run_dh_lifecycle_it14.sh
# 前置：build/qemu_flash.bin（./gen_qemu_flash.sh 生成）+ 补丁版 QEMU；缺任一前置时
#       明确打印 SKIPPED(env) 并退出，不判 FAIL、更不伪造 PASS。
# 端口纪律：UART0 落盘、UART1(REPL) 走 5590–5599 空闲段（避开 IT-7 的 5597 与用户 5555/5557）。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "SKIPPED(env): QEMU 二进制不存在: $QEMU"; exit 0; }
IMAGE="${IMAGE:-build/qemu_flash.bin}"   # 可用环境变量指向独立构建目录（AI 验证隔离）
[ -f "$IMAGE" ] || { echo "SKIPPED(env): 镜像不存在，请先 BUILD=<构建目录> ./gen_qemu_flash.sh"; exit 0; }

REPL_PORT="${REPL_PORT:-5598}"
LOG=$(mktemp /tmp/dh_it14.XXXXXX.log)
export IT14_LOG="$LOG"
QEMU_PID=""
cleanup() {
    if [ -n "$QEMU_PID" ]; then kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null; fi
    rm -f "$LOG"
}
trap cleanup EXIT

timeout 600 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMAGE",if=mtd,format=raw \
    -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial "tcp::${REPL_PORT},server,wait=off" >/dev/null 2>&1 &
QEMU_PID=$!

sleep 65   # QEMU ~1/3 速：覆盖启动 → clock 首帧 → 数字人就绪
if ! kill -0 "$QEMU_PID" 2>/dev/null; then
    echo "FAIL: QEMU 启动即退（检查端口占用 / 镜像）"; exit 1
fi

echo "=== IT-14 断言① 启动期零 abort / 零软件复位 ==="
if grep -qE 'abort\(\) was called|rst:0xc \(RTC_SW_CPU_RST\)' "$LOG"; then
    echo "  FAIL 启动期出现 abort / 复位循环"; exit 1
fi

echo "=== 注入呈现态并发序列（重复接管 / 热替换 / 交还 / 再接管）==="
REPL_PORT="$REPL_PORT" python3 - <<'PYEOF'
import os, re, socket, sys, time

LOG = os.environ['IT14_LOG']
PORT = int(os.environ.get('REPL_PORT', '5598'))


def log_text():
    try:
        with open(LOG, 'r', errors='ignore') as f:
            return f.read()
    except OSError:
        return ''


def count(pattern):
    return len(re.findall(pattern, log_text()))


def wait_log(pattern, timeout_s=150):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if re.search(pattern, log_text()):
            return True
        time.sleep(0.5)
    return False


try:
    s = socket.create_connection(('127.0.0.1', PORT), timeout=15)
except Exception as e:
    print('  FAIL IT-14: 无法连接 REPL %d (%s)' % (PORT, e))
    sys.exit(1)
s.settimeout(1.0)


def send(cmd):
    s.sendall((cmd + '\n').encode())
    time.sleep(0.4)
    try:
        s.recv(8192)
    except socket.timeout:
        pass


# 首次接管：真实渲染任务起帧、真实主题包从活动槽装载。
send('human on')
if not wait_log(r'\[dhuman\] 接管画面: fg='):
    print('  FAIL IT-14: 首次接管未成立'); sys.exit(1)
if not wait_log(r'\[dhuman\] render loop: 首帧已提交'):
    print('  FAIL IT-14: 接管后首帧未提交'); sys.exit(1)

# 断言②：连续第二次 human on（已在接管态的幂等重绘）不得再装载一次主题 / 不得泄漏画布。
loaded_before = count(r'dhuman\.theme: loaded')
free_before = re.findall(r'PSRAM 空闲=(\d+)', log_text())
send('human on')
time.sleep(3)
loaded_after = count(r'dhuman\.theme: loaded')
free_after = re.findall(r'PSRAM 空闲=(\d+)', log_text())
if loaded_after != loaded_before:
    print('  FAIL IT-14 断言②: 重复接管触发第二次主题装载 (%d -> %d)'
          % (loaded_before, loaded_after)); sys.exit(1)
if free_before and free_after:
    drift = abs(int(free_after[-1]) - int(free_before[-1]))
    if drift > 4096:
        print('  FAIL IT-14 断言④: 重复接管后 PSRAM 空闲漂移 %dB > 4KB' % drift)
        sys.exit(1)

# 呈现态下并发驱动表情与热替换（旧实现在此窗口 theme_unload → UAF）。
send('human happy')
send('human reload')          # 对应 ReloadTheme()：停渲染 → 等空闲 → 卸载 → 重建
if not wait_log(r'reload done slot='):
    print('  FAIL IT-14: 呈现态热替换未完成（可能超时拒绝，需查 reload 中止日志）'); sys.exit(1)
send('human laugh')
send('human off')
stat_before = count(r'\[dhuman\] 渲染统计')
loaded_seq_before = count(r'dhuman\.theme: loaded')
send('human on')
# 断言③：交还后再接管资源生命周期收敛。20261110_dh-resident-load 起交还为轻量释放
# （长驻保留压缩流/结构/画布/运行时），再接管零装载零重建——不再断言 ready 计数递增
# （旧全量释放契约下的判据），改为断言「装载计数不增（零重装载）+ 渲染统计继续出」。
deadline = time.time() + 150
while time.time() < deadline and count(r'\[dhuman\] 渲染统计') <= stat_before:
    time.sleep(0.5)
if count(r'\[dhuman\] 渲染统计') <= stat_before:
    print('  FAIL IT-14 断言③: 交还后再接管渲染帧未继续提交（资源生命周期未收敛）'); sys.exit(1)
if count(r'dhuman\.theme: loaded') != loaded_seq_before:
    print('  FAIL IT-14 断言③: 交还后再接触发重装载（%d -> %d，违背长驻）'
          % (loaded_seq_before, count(r'dhuman\.theme: loaded'))); sys.exit(1)
s.close()
PYEOF
PY_EXIT=$?
if [ "$PY_EXIT" -ne 0 ]; then exit 1; fi

echo "=== IT-14 断言③ 渲染持续、合成入口无负值告警 ==="
if grep -qE '合成失败（rig_render_clip' "$LOG"; then
    echo "  FAIL 热替换后出现结构校验失败告警（渲染帧拿到了非法主题）"; exit 1
fi

echo "=== IT-14 断言①（终检）全程零 panic / 零 LoadProhibited ==="
if grep -qE 'Guru Meditation|LoadProhibited|abort\(\) was called|rst:0xc' "$LOG"; then
    echo "  FAIL 序列中出现崩溃 / 复位（UAF 未被消除）"; exit 1
fi

echo "PASS IT-14：呈现态重复接管 / 热替换 / 再接管序列无 panic、装载幂等、渲染持续、heap 漂移达标"
exit 0

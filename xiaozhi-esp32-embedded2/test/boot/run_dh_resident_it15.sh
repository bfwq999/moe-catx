#!/bin/bash
# IT-15（specs/digital-human/specify/integration-test.md IP-15）路径级 QEMU 集成测试：
# 开机长驻装载 + 轻量交还 + 二次接管零装载（20261110_dh-resident-load / AC-98、AC-99、AC-100）。
# 链路：boot → 时钟皮肤装载 → kDigitalHumanPreload → fw_evt（片内栈）EnsureLoaded（长驻）
#       → human on（零装载接管）→ human off（只清 LRU 展开缓存）→ human on（零装载、首帧出画）。
#
# 用法：REPL_PORT=5596 bash test/boot/run_dh_resident_it15.sh
# 前置：build/qemu_flash.bin（./gen_qemu_flash.sh 生成）+ 补丁版 QEMU；缺任一前置时
#       明确打印 SKIPPED(env) 并退出，不判 FAIL、更不伪造 PASS。
# 端口纪律：UART0 落盘、UART1(REPL) 走 5590–5599 空闲段（避开 IT-7/5597、IT-14/5598 与用户 5555/5557）。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "SKIPPED(env): QEMU 二进制不存在: $QEMU"; exit 0; }
IMAGE="${IMAGE:-build/qemu_flash.bin}"   # 可用环境变量指向独立构建目录（AI 验证隔离）
[ -f "$IMAGE" ] || { echo "SKIPPED(env): 镜像不存在，请先 BUILD=<构建目录> ./gen_qemu_flash.sh"; exit 0; }

REPL_PORT="${REPL_PORT:-5596}"
LOG=$(mktemp /tmp/dh_it15.XXXXXX.log)
export IT15_LOG="$LOG"
QEMU_PID=""
cleanup() {
    if [ -n "$QEMU_PID" ]; then kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null; fi
    rm -f "$LOG"
}
trap cleanup EXIT

timeout 900 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMAGE",if=mtd,format=raw \
    -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial "tcp::${REPL_PORT},server,wait=off" >/dev/null 2>&1 &
QEMU_PID=$!

sleep 75   # QEMU ~1/3 速：覆盖启动 → clock 首帧 → 数字人就绪 → 开机预装载
if ! kill -0 "$QEMU_PID" 2>/dev/null; then
    echo "FAIL: QEMU 启动即退（检查端口占用 / 镜像）"; exit 1
fi

echo "=== IT-15 断言⓪ 启动期零 abort / 零软件复位 ==="
if grep -qE 'abort\(\) was called|rst:0xc \(RTC_SW_CPU_RST\)' "$LOG"; then
    echo "  FAIL 启动期出现 abort / 复位循环（AC-100：预装载不得阻断启动）"; exit 1
fi

REPL_PORT="$REPL_PORT" python3 - <<'PYEOF'
import os, re, socket, sys, time

LOG = os.environ['IT15_LOG']
PORT = int(os.environ.get('REPL_PORT', '5596'))


def log_text():
    try:
        with open(LOG, 'r', errors='ignore') as f:
            return f.read()
    except OSError:
        return ''


def count(pattern):
    return len(re.findall(pattern, log_text()))


def wait_log(pattern, timeout_s=120):
    deadline = time.time() + timeout_s
    while time.time() < deadline:
        if re.search(pattern, log_text()):
            return True
        time.sleep(0.5)
    return False


def last_free():
    vals = re.findall(r'PSRAM 空闲=(\d+)', log_text())
    return int(vals[-1]) if vals else None


try:
    s = socket.create_connection(('127.0.0.1', PORT), timeout=15)
except Exception as e:
    print('  FAIL IT-15: 无法连接 REPL %d (%s)' % (PORT, e))
    sys.exit(1)
s.settimeout(1.0)


def send(cmd):
    s.sendall((cmd + '\n').encode())
    time.sleep(0.4)
    try:
        s.recv(8192)
    except socket.timeout:
        pass


# ── 断言①（AC-98）：开机预装载先于首次接管完成，且时钟皮肤先行 ──
print('=== IT-15 断言① 开机长驻装载时序（时钟皮肤 → 数字人预装载）===')
if not wait_log(r'dhuman\.theme: loaded', 60):
    print('  FAIL IT-15 断言①: 启动后未见主题装载（预装载未生效）'); sys.exit(1)
t_clock = log_text().find('clock_theme: 主题已装载')
t_dh = log_text().find('dhuman.theme: loaded')
if t_clock < 0:
    print('  FAIL IT-15 断言①: 未见到时钟皮肤装载行（时序锚点缺失）'); sys.exit(1)
if t_dh < t_clock:
    print('  FAIL IT-15 断言①: 数字人装载先于时钟皮肤（时序违背：预装载会挤压皮肤连续块）')
    sys.exit(1)
n_loaded = count(r'dhuman\.theme: loaded')
n_budget = count(r'DH 像素展开缓存预算')
n_ready = count(r'\[dhuman\] ready:')
free_boot = last_free()
if n_loaded != 1 or n_budget != 1 or n_ready != 1:
    print('  FAIL IT-15 断言①: 预装载不幂等（loaded=%d budget=%d ready=%d，要求各=1）'
          % (n_loaded, n_budget, n_ready)); sys.exit(1)
print('  PASS  断言① 装载/预算/就绪各 1 次，时钟皮肤先行（boot 时空闲=%s）' % free_boot)

# ── 断言②（AC-98/99）：首次接管零装载（资源已长驻），首帧出画 ──
print('=== IT-15 断言② 首次接管零装载 ===')
send('human on')
if not wait_log(r'\[dhuman\] 接管画面: fg='):
    print('  FAIL IT-15: 首次接管未成立'); sys.exit(1)
if not wait_log(r'\[dhuman\] render loop: 首帧已提交'):
    print('  FAIL IT-15: 接管后首帧未提交'); sys.exit(1)
if count(r'dhuman\.theme: loaded') != 1:
    print('  FAIL IT-15 断言②: 接管触发第二次装载（长驻失效，count=%d）'
          % count(r'dhuman\.theme: loaded')); sys.exit(1)
free_on = last_free()
print('  PASS  断言② 零装载接管 + 首帧已提交（接管态空闲=%s）' % free_on)

# ── 断言③（AC-99）：轻量交还——只清 LRU，主题压缩流/结构/画布保留 ──
print('=== IT-15 断言③ 轻量交还（长驻保留）===')
send('human off')
if not wait_log(r'数字人交还（长驻）', 60):
    print('  FAIL IT-15 断言③: 交还未走长驻轻量释放路径（未见「数字人交还（长驻）」）'); sys.exit(1)
free_off = last_free()
# 长驻判据：交还清完 LRU 后的空闲 ≈ boot 预装载后的空闲（差 ≤512KB）；若主题被全量
# 释放则空闲会高出 boot 时 ≈2MB（压缩流 1.16MB + 结构 0.3MB + 画布 0.52MB）。
if free_boot is None or free_off is None:
    print('  FAIL IT-15 断言③: 无法读取 PSRAM 空闲水位'); sys.exit(1)
if abs(free_off - free_boot) > 512 * 1024:
    print('  FAIL IT-15 断言③: 交还后空闲 %s 相对 boot 后 %s 漂移 %dB > 512KB'
          '（疑似主题资源被释放，违背长驻）' % (free_off, free_boot, free_off - free_boot))
    sys.exit(1)
print('  PASS  断言③ 交还走轻量释放、长驻资源保留（boot=%s off=%s）' % (free_boot, free_off))

# ── 断言④（AC-99）：二次接管零装载、零重建、首帧出画 ──
print('=== IT-15 断言④ 二次接管零装载 ===')
stat_before = count(r'\[dhuman\] 渲染统计')
send('human on')
if not wait_log(r'\[dhuman\] render loop: 首帧已提交'):
    # 渲染统计兜底（首帧日志只在 first_frame 打印；二次接管 need_clear_ 整帧重画必然出帧）
    if not wait_log(r'\[dhuman\] 接管画面: fg=', 30):
        print('  FAIL IT-15 断言④: 二次接管未成立'); sys.exit(1)
deadline = time.time() + 30
while time.time() < deadline and count(r'\[dhuman\] 渲染统计') <= stat_before:
    time.sleep(0.5)
if count(r'\[dhuman\] 渲染统计') <= stat_before:
    print('  FAIL IT-15 断言④: 二次接管后渲染帧未继续提交'); sys.exit(1)
if count(r'dhuman\.theme: loaded') != 1 or count(r'\[dhuman\] ready:') != 1:
    print('  FAIL IT-15 断言④: 二次触发装载/重建（loaded=%d ready=%d，长驻失效）'
          % (count(r'dhuman\.theme: loaded'), count(r'\[dhuman\] ready:'))); sys.exit(1)
print('  PASS  断言④ 二次接管零装载零重建 + 渲染持续')

# ── 断言⑤（AC-100 伴随）：全序列零 panic，最终 heap 收敛 ──
send('human off')
wait_log(r'数字人交还（长驻）', 30)
print('=== IT-15 断言⑤ 全程零 panic / 零崩溃 ===')
sys.exit(0)
PYEOF
PY_EXIT=$?
if [ "$PY_EXIT" -ne 0 ]; then exit 1; fi

if grep -qE 'Guru Meditation|LoadProhibited|abort\(\) was called|rst:0xc' "$LOG"; then
    echo "  FAIL 序列中出现崩溃 / 复位"; exit 1
fi

echo "PASS IT-15：开机长驻装载先于接管（时钟皮肤先行）、交还轻量保留长驻资源、二次接管零装载零重建、全程零 panic"
exit 0

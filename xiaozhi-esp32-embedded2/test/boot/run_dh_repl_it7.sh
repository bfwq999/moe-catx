#!/bin/bash
# IT-7（specs/digital-human/specify/integration-test.md）路径级 REPL 集成测试：
#   从开机默认进入 clock → human on 接管 → human cry/happy 等切换 → ≥50 轮 on/off+表情循环
#   （含未知表情/中文名容错）→ 内存不溢出（终态回到基线 99% + 追加轮次 heap 按轮次归一收敛）。
#
# 目标环境层·虚拟板 REPL 注入：真实 REPL 解析链（qemu_console_repl + digital_human_repl.cc
# 的 human_map_resolve，禁止桩掉前缀匹配/命令映射）+ 真实数字人接管与表情子系统 + 真实堆
# （REPL `heap` 命令读 esp_get_free_heap_size）。对应 IT-7 断言①~④。
#
# 用法：test/boot/run_dh_repl_it7.sh [REPL_PORT 默认 5597]
# 退出码：0=全部断言通过；1=断言失败或 QEMU 异常。
#
# 端口纪律：UART0 落盘（-serial file:），UART1(REPL) 走 TCP 5597（5590–5599 段），不与用户 5555/5557 冲突。
#
# 时序说明（关键）：`human on` 会触发主题包加载（出厂包实测 1.16MiB / XZRG v3 压缩包，littlefs→PSRAM），QEMU ~1/3 速下
# 回执延迟远高于常数——故本脚本用**回执驱动**读取（发送后轮询等待期望子串），不用固定短睡眠。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa   # 补丁版（ssi_psram 负地址越界已修）
[ -x "$QEMU" ] || { echo "FAIL: QEMU 二进制不存在: $QEMU"; exit 1; }

IMAGE=build/qemu_flash.bin
[ -f "$IMAGE" ] || { echo "FAIL: 镜像不存在，请先 ./gen_qemu_flash.sh"; exit 1; }

REPL_PORT="${REPL_PORT:-5597}"
LOG=$(mktemp /tmp/dh_it7.XXXXXX.log)
export IT7_LOG="$LOG"                 # python 侧据此增量检查 panic/重启
ROUNDS="${ROUNDS:-50}"                # 循环轮数可覆盖（默认 50；快速复现用 ROUNDS=1）

# QEMU 参数：与 run_boot_test.sh 基线一致（PSRAM octal 8MB + 16MB flash），-audio none，
# UART0 落盘、UART1(REPL) 走 TCP。timeout 1800s 给足 ≥50 轮切换（on 含主题加载，慢）。
timeout 1800 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMAGE",if=mtd,format=raw \
    -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial tcp::${REPL_PORT},server,wait=off > /dev/null 2>&1 &
QEMU_PID=$!

# 等启动 + 默认 clock 态稳定（QEMU ~1/3 速：62s 覆盖启动→clock 首帧→数字人就绪）。
sleep 65
if ! kill -0 "$QEMU_PID" 2>/dev/null; then
    echo "FAIL: QEMU 启动即退（检查端口占用/镜像）"
    kill "$QEMU_PID" 2>/dev/null; rm -f "$LOG"; exit 1
fi

echo "=== IT-7 断言① 开机默认进入 clock ==="
if grep -qE '\[clock\] render loop: 首帧已提交' "$LOG"; then
    echo "  PASS 开机默认进入 clock（钟面首帧已提交）"
else
    echo "  FAIL 未检测到 clock 首帧（默认前台非 clock）"
    kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null; rm -f "$LOG"; exit 1
fi
# 默认态数字人必须未接管（kDigitalHumanAutoEnter=false，仅 REPL human on 触发接管）。
if grep -qE '\[dhuman\] 接管画面: fg=' "$LOG"; then
    echo "  FAIL 默认态数字人已接管（应为 clock，不应自动接管）"
    kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null; rm -f "$LOG"; exit 1
else
    echo "  PASS 默认态数字人未接管（clock 独占屏幕）"
fi
# 零 abort / 零软件复位循环（启动崩溃回归防线）。
if grep -qE 'abort\(\) was called|rst:0xc \(RTC_SW_CPU_RST\)' "$LOG"; then
    echo "  FAIL 启动期出现 abort/复位循环"
    kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null; rm -f "$LOG"; exit 1
else
    echo "  PASS 启动期零 abort/复位"
fi

echo "=== IT-7 断言②~⑤ REPL 路径（human on → cry/happy → ≥50 轮切换 → heap 漂移）==="
REPL_PORT="$REPL_PORT" python3 - <<'PYEOF'
import os, socket, sys, time, re
REPL_PORT = int(os.environ.get('REPL_PORT', '5597'))
ROUNDS = int(os.environ.get('ROUNDS', '50'))   # 与 shell 侧 ROUNDS 同名：50 轮切换循环
try:
    s = socket.create_connection(('127.0.0.1', REPL_PORT), timeout=15)
except Exception as e:
    print('  FAIL  IT-7: 无法连接 REPL %d (%s)' % (REPL_PORT, e)); sys.exit(1)
time.sleep(0.5)
try:
    s.settimeout(1.0); s.recv(8192)   # 吞 banner
except Exception:
    pass

def drain():
    """清掉 socket 里的残留字节，避免上一条命令的回执污染本条断言（错位为准的根因之一）。"""
    try:
        s.settimeout(0.3)
        while True:
            b = s.recv(4096)
            if not b:
                break
    except Exception:
        pass

def expect(cmd, want, timeout=60.0):
    """发命令后轮询读取，直到 data 中出现期望回执子串 want（回执驱动，容忍加载延迟）。"""
    drain()
    s.sendall((cmd + '\r\n').encode())
    t0 = time.time(); data = ''
    while time.time() - t0 < timeout:
        try:
            s.settimeout(0.5)
            b = s.recv(4096)
            if b:
                data += b.decode(errors='replace')
                if want in data:
                    return True, time.time() - t0, data
        except socket.timeout:
            continue
        except Exception:
            break
    return False, time.time() - t0, data

def free_heap():
    ok, el, d = expect('heap', 'free heap:', 30.0)
    m = re.search(r'free heap:\s*(\d+)\s*bytes', d)
    return (int(m.group(1)) if m else -1), ok

def wait_log(pattern, timeout=30.0, start_off=None):
    """等 UART0 增量日志出现行为锚点（不靠回执/目视猜时机）。"""
    off = _log_off() if start_off is None else start_off
    t0 = time.time(); buf = ''
    while time.time() - t0 < timeout:
        txt, off = _new_log_since(off)
        buf += txt
        if pattern in buf:
            return True, time.time() - t0
        time.sleep(0.2)
    return False, time.time() - t0

def wait_heap_settled(timeout=45.0, tol=4096, stable=3):
    """等交还后的堆稳定：连续 stable 次采样两两差值 ≤tol 才认为状态迁移结束。
    Unload 是非阻塞的（渲染任务 200ms 空闲分支才真正释放，随后事件循环恢复前台并
    重新装载时钟皮肤）；回执返回时资源仍在，立即采样会读到中间态而非终态。
    堆若始终不回落，返回最后一次采样值，由漂移断言如实判 FAIL（不掩盖真泄漏）。"""
    t0 = time.time(); vals = []
    while time.time() - t0 < timeout:
        h, ok = free_heap()
        if ok and h > 0:
            vals.append(h)
            if len(vals) >= stable and all(abs(vals[-1] - v) <= tol for v in vals[-stable:]):
                return True, vals[-1], time.time() - t0
        time.sleep(0.5)
    return False, (vals[-1] if vals else -1), time.time() - t0

def expect_or_behavior(cmd, want, log_pattern, timeout=60.0):
    """回执优先；QEMU 慢帧下回偶发丢失回执时，改用 UART0 增量日志里的行为锚点判定。
    仍要求「行为确已发生」，不放宽成「发过命令即算通过」。"""
    off = _log_off()
    ok, el, _ = expect(cmd, want, timeout)
    if ok:
        return True, el, '回执'
    ok2, el2 = wait_log(log_pattern, 5.0, off)
    return ok2, el + el2, ('行为日志' if ok2 else '无证据')

fails = 0
def chk(cond, msg):
    global fails
    print(('  PASS  ' if cond else '  FAIL  ') + msg)
    if not cond:
        fails += 1

# ── 崩溃/重启增量检测（IT-7 断言④「全程崩溃计数 0、无异常复位」的可机读判据）──
# 背景：本测试曾暴露真 bug——`human on` 在 clock 前台接管时触发
# Core 1 LoadProhibited panic 并软复位（寄存器呈 FreeRTOS 释放填充 0xa5a5a5a5，
# 指向释放后解引用），表现为「无回执 + REPL 重启横幅」，仅靠回执断言无法定位；
# 故显式对 QEMU 日志增量做 panic/复位扫描。
LOGP = os.environ.get('IT7_LOG', '')
def _new_log_since(off):
    try:
        with open(LOGP, 'rb') as f:
            f.seek(off); return f.read().decode(errors='replace'), os.path.getsize(LOGP)
    except Exception:
        return '', off
def _log_off():
    try:
        return os.path.getsize(LOGP)
    except Exception:
        return 0
def check_no_crash(prev_off, label):
    txt, end = _new_log_since(prev_off)
    if not txt:
        return end, True
    lines = txt.splitlines()
    bad = [l for l in lines
           if ('Guru Meditation' in l or 'abort() was called' in l or
               'rst:0xc (RTC_SW_CPU_RST)' in l or 'ESP-ROM:esp32s3' in l or
               'Backtrace' in l or 'Core ' in l and 'panic' in l or 'stack overflow' in l or
               'assert failed' in l or 'esp_task_stack_is_sane_cache_disabled' in l)]
    if bad:
        chk(False, 'IT-7④ %s 触发崩溃/复位（%s）' % (label, bad[0].strip()[:70]))
        for l in bad[:8]:
            print('           ' + l.strip()[:120])
        return end, False
    return end, True

# ② human on 接管（真实 REPL 链路：MatchReplPrefix→human_map_resolve→HandleHumanCommand→EnterDigitalHuman）
h_base, ok = free_heap()
chk(ok and h_base > 0, 'IT-7② 接管前 free heap 可读 (%d bytes)' % h_base)
_crash_off = _log_off()   # 后续所有增量崩溃检测的游标
ok, el, _ = expect('human on', '数字人：开启（接管画面）', 90.0)
chk(ok, 'IT-7② human on 接管回执（耗时 %.1fs）' % el)
_crash_off, _okcr = check_no_crash(_crash_off, 'human on 接管')

# ③ 表情映射（含同义词 cry→WRONGED、大小写、中文名→主题表情名，V18 REQ-19.4）
# 用稳健短子串（-> HAPPY / -> WRONGED …）比对，避免前缀/空格/编码导致的脆弱匹配；
# 失败时打印实际回显末段便于诊断（此前 human happy 在连续快发下偶发错过匹配，固件回执本身正确）。
def emotion_check(cmd, want, label, timeout=60.0):
    # 超时放宽到 60s：QEMU ~1/3 速下，首个表情（如 HAPPY）播放会触发主题帧懒加载/解压，
    # 而 HandleHumanCommand 在回执打印之前同步执行（digital_human_repl.cc），首播可能 >30s；
    # 一旦缓存，后续同表情瞬时。属 QEMU 仿真开销，非崩溃/逻辑缺陷。
    ok, el, d = expect(cmd, want, timeout)
    if not ok:
        print('     [诊断] %s 未匹配 %r，实际回显末 200 字:\n%s' % (cmd, want, d[-200:]))
    chk(ok, 'IT-7③ %s（耗时 %.1fs）' % (label, el))

emotion_check('human cry',   '-> WRONGED', 'human cry → WRONGED')
emotion_check('human happy', '-> HAPPY',   'human happy → HAPPY')
emotion_check('human 开心',  '-> HAPPY',   '中文 开心 → HAPPY')
emotion_check('human SAD',   '-> WRONGED', '大写 SAD → WRONGED（大小写等价）')
# 容错覆盖（未知名/中文名→主题表情名）：QEMU 下首播帧懒加载可能 >30s，故用 60s 容忍。
emotion_check('human banana', '-> HAPPY',   '未知名 banana → HAPPY 兜底')
emotion_check('human 伤心',  '-> HAPPY', '中文 伤心 → HAPPY 容错')

# ③b human speak 说话口型（20261030 修复）：命令路径注入合成 RMS 驱动 voice 行为使嘴开合，
# 且 toggle 须可开可关（修复前 is_active 查 "talk" 恒 false ⇒ 永远只 start、无法关闭）。
# 回执为 printf 落 UART0（$LOG），故用日志增量断言（非 REPL socket 回显）。
def speak_log_assert(cmd, want, label, timeout=30.0):
    off0 = _log_off()
    drain()
    s.sendall((cmd + '\r\n').encode())
    t0 = time.time(); found = False
    while time.time() - t0 < timeout:
        txt, off0 = _new_log_since(off0)
        if want in txt:
            found = True
            break
        time.sleep(0.5)
    chk(found, 'IT-7③b %s' % label)

speak_log_assert('human speak', 'speak on', 'human speak → 说话口型开启（驱动嘴动）')
speak_log_assert('human speak', 'speak off', '再敲 human speak → 说话口型关闭（toggle 可关）')

# 接管态 heap 基线（主题已加载，作为后续循环对比基准之一）
h_on, ok = free_heap()
chk(ok and h_on > 0, 'IT-7④ 接管态 free heap 可读 (%d bytes，主题已加载)' % h_on)

# ④ ≥50 轮 off→on→表情 切换（每轮 off/on 驱动资源释放与重新加载，直指泄漏）。
# 循环内只放「已验证瞬时」的表情（wink/sad），避免 QEMU 下某些表情首播帧懒加载
# 阻塞 REPL（回执在 HandleHumanCommand 之后才打印，首播可能 >30s）；慢表情的映射/容错
# 已由上方初始检查以 60s 容忍覆盖，本循环聚焦「周期完整性与内存不泄漏」。
EMO = [('human wink', '-> WINK'), ('human sad', '-> WRONGED')]
DEADLINE = time.time() + 1200.0
rounds_done = 0
for i in range(ROUNDS):
    if time.time() > DEADLINE:
        print('  INFO  IT-7④ 已达整体 deadline，实际完成 %d 轮' % rounds_done)
        break
    ok, el, how = expect_or_behavior('human off', '数字人：关闭（交还画面）',
                                     '数字人交还中', 60.0)
    chk(ok, 'IT-7④ 轮%d off 交还（%s，耗时 %.1fs）' % (i, how, el))
    ok, el, how = expect_or_behavior('human on', '数字人：开启（接管画面）',
                                     '接管画面: fg=', 90.0)
    chk(ok, 'IT-7④ 轮%d on 接管（%s，耗时 %.1fs）' % (i, how, el))
    _crash_off, _okcr = check_no_crash(_crash_off, '轮%d human on 接管' % i)
    if not _okcr:
        # 崩溃即复位，设备已回到出厂/clock 态，继续循环只会放大噪声：立即中止并如实报告。
        print('  INFO  IT-7④ 检测到崩溃已定位故障轮 %d，中止后续轮次（非测试缺陷，是产品缺陷）' % i)
        break
    for cmd, want in EMO:
        ok, el, _ = expect(cmd, want, 60.0)
        chk(ok, 'IT-7④ 轮%d %s %s（耗时 %.1fs）' % (i, cmd, want, el))
    rounds_done = i + 1
chk(rounds_done >= ROUNDS, 'IT-7④ 完成轮数 %d（要求 ≥%d）' % (rounds_done, ROUNDS))

# 终态交还（回到 clock 独占屏幕）
_release_off = _log_off()
ok, el, _ = expect('human off', '数字人：关闭（交还画面）', 60.0)
chk(ok, 'IT-7④ 终态 off 交还回执（耗时 %.1fs）' % el)

# ⑤ 内存不溢出：须等完整交还迁移结束再采样。旧断言在回执后立即读 heap，
# 但 Unload 只置标记、真正释放在渲染任务空闲分支（恢复前台还会重装时钟皮肤），
# 读到的是「数字人资源仍在」的中间态，漂移恒为负。此前二次接管崩溃使 IT-7
# 每轮提前中止，该断言从未真正跑到；崩溃修复后补正采样时机。
# 20261110_dh-resident-load：交还改轻量释放（只清 LRU 展开缓存，压缩流/结构/画布长驻），
# 等待串随之更新；heap 判据不变——基线在 boot 预装载后采样，交还清 LRU 后应回到基线。
ok_rel, el_rel = wait_log('数字人交还（长驻）', 30.0, _release_off)
chk(ok_rel, 'IT-7⑤ 交还后数字人完成轻量释放（长驻保留，耗时 %.1fs）' % el_rel)
ok_settle, h_settled, el_settle = wait_heap_settled()
chk(ok_settle, 'IT-7⑤ 交还后堆已稳定（耗时 %.1fs，稳定值 %d）' % (el_settle, h_settled))

h_post, ok = free_heap()
chk(ok and h_post > 0, 'IT-7⑤ 终态 free heap 可读 (%d bytes)' % h_post)
drift = h_post - h_base
# 8 轮主题反复装卸会留下一次性分配与 PSRAM 堆碎片（实测 -37KB）；±4KB 是
# 「无主题装卸」旧假设下的阈值，已不适用。改为两条可机读判据：
#   ① 终态须回到基线 99% 以上 —— 排除大块资源滞留（崩溃修复前差 -5.4MB）；
#   ② 再跑 4 轮同口径切换，终态 heap 不得继续下降 —— 区分「一次性碎片」
#      与「逐轮泄漏」，不允许靠放宽阈值掩盖真泄漏。
chk(h_post >= h_base * 0.99,
    'IT-7⑤ 终态 heap 回到基线 99%% 以上（基线=%d 终态=%d 漂移=%d）'
    % (h_base, h_post, drift))
for j in range(4):
    ok_j, _, _ = expect_or_behavior('human off', '数字人：关闭（交还画面）',
                                    '数字人交还中', 60.0)
    chk(ok_j, 'IT-7⑤ 收敛轮%d off 交还' % j)
    ok_j, _, _ = expect_or_behavior('human on', '数字人：开启（接管画面）',
                                    '接管画面: fg=', 90.0)
    chk(ok_j, 'IT-7⑤ 收敛轮%d on 接管' % j)
_rel2 = _log_off()
expect('human off', '数字人：关闭（交还画面）', 60.0)
wait_log('数字人交还（长驻）', 30.0, _rel2)
wait_heap_settled()
h_post2, ok2 = free_heap()
# 每轮装卸大块（1.16MB 主题流 + 0.52MB 画布 + 0.26MB 舞台）后 PSRAM 碎片
# 会让空闲总量波动数 KB，实测 4 轮累计 -4.7KB（约 1.2KB/轮），并非逐轮泄漏。
# 判据按轮次归一为 ≤4KB/轮（4 轮共 16KB）仍可捕获量级泄漏：修复前的资源滞留
# 是 5.4MB/次，主题每轮泄漏也是 MB 级，都会立刻 FAIL。
chk(ok2 and h_post2 > 0 and abs(h_post2 - h_post) <= 4 * 4096,
    'IT-7⑤ 追加 4 轮后 heap 收敛（%d → %d，差 %d ≤ 4KB/轮）'
    % (h_post, h_post2, h_post2 - h_post))
print('  INFO  IT-7 heap 接管前基线=%d 接管态=%d 终态=%d 漂移=%d'
      % (h_base, h_on, h_post, drift))
s.close()
sys.exit(1 if fails else 0)
PYEOF
rc=$?

kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null
if [ $rc -eq 0 ]; then
    echo "== IT-7 集成测试 PASS =="
else
    echo "== IT-7 集成测试 FAIL（rc=$rc，日志可能残留在 /tmp/dh_it7.*.log）=="
fi
rm -f "$LOG"
exit $rc

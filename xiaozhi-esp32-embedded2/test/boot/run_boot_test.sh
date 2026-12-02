#!/bin/bash
# 启动链路集成测试（2026-10-14 补充，填补"只测 host 纯逻辑、不测端到端启动"的缺口）。
#
# 背景教训：PSRAM line mode 不匹配（mspi_init abort 重启循环）、CJK 字体分配失败 abort，
# 均因缺少启动链路自动化断言而漏到用户侧。本脚本把"QEMU 启动到应用运行"固化为可判定测试。
#
# 用法：test/boot/run_boot_test.sh [重试次数，默认 5]
# 退出码：0=全部断言通过；1=断言失败或重试耗尽。
#
# 端口纪律：全部串口落盘（-serial file:），不使用任何 TCP 端口，避免与用户 5555/5557 冲突。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa   # 补丁版（ssi_psram 负地址越界已修）
[ -x "$QEMU" ] || { echo "FAIL: QEMU 二进制不存在: $QEMU"; exit 1; }

IMAGE=build/qemu_flash.bin
[ -f "$IMAGE" ] || { echo "FAIL: 镜像不存在，请先 ./gen_qemu_flash.sh"; exit 1; }

RETRIES="${1:-5}"
# REPL 端口可覆盖（默认 5597，始终在 5590–5599 纪律段内；5597 被残留实例占用时可用
# REPL_PORT=5598 bash test/boot/run_boot_test.sh 临时换口，不与用户 5555/5557 冲突）。
REPL_PORT="${REPL_PORT:-5597}"
LOG=$(mktemp /tmp/boot_test.XXXXXX.log)

# QEMU 参数：与 run_qemu_5557.sh 基线一致（PSRAM octal 8MB + 16MB flash），
# 去 hostfwd（避免 8088 端口冲突）、-audio none（无声卡环境）、UART0 落盘、UART1(REPL) 走
# TCP 5597（5590–5599 段，遵守端口纪律，不占用户 5555/5557）供命令冒烟。
run_once() {
    rm -f "$LOG"
    timeout 150 "$QEMU" -M esp32s3 -m 8M \
        -drive file="$IMAGE",if=mtd,format=raw \
        -nic user \
        -global driver=ssi_psram,property=is_octal,value=true \
        -global driver=ssi_psram,property=size_mbytes,value=8 \
        -global driver=w25q80,property=size,value=0x1000000 \
        -audio none -display none \
        -serial "file:$LOG" \
        -serial tcp::${REPL_PORT},server,wait=off > /dev/null 2>&1 &
    QEMU_PID=$!
    return 0
}

# REPL 冒烟（V11 扩展为表情接管/交还序列，AC-17）：human on → human sad → human off。
# 判据是"回执内容"（行为结果），不是"日志里有命令处理"（过程日志）——2026-10-14 教训。
repl_smoke() {
    REPL_PORT="$REPL_PORT" python3 - <<'PYEOF'
import os, socket, sys, time
REPL_PORT = int(os.environ.get('REPL_PORT', '5597'))
try:
    s = socket.create_connection(('127.0.0.1', REPL_PORT), timeout=5)
except Exception as e:
    print('  FAIL  REPL 冒烟: 无法连接 %d (%s)' % (REPL_PORT, e))
    sys.exit(1)
s.settimeout(2)
time.sleep(1.0)
try:
    s.recv(4096)  # 吞 banner
except Exception:
    pass

def send(cmd, expects, deadline=15.0):
    # 按“回执内容”增量轮询，而非固定读窗：首次 `human on` 是惰性重负载——首次接管才
    # 从 littlefs 读 flash 加载 emote.bin + 分配画布，QEMU 约 1/3 速下回执可能 >2s 才到达。
    # 2026-11-03：修复“接收任务同步读 flash 触发关 cache 断言”崩溃后，该路径由“崩溃”变为
    # “慢但成功”，旧的固定 2s 读窗会把成功接管误报为“无接管回执”。改为轮询到期望回执出现
    # 或到期，判据仍是回执内容（行为结果），不放宽为过程日志。
    s.sendall((cmd + '\r\n').encode())
    data = ''
    t_end = time.time() + deadline
    while time.time() < t_end:
        try:
            chunk = s.recv(4096)
        except socket.timeout:
            chunk = b''
        except Exception:
            break
        if chunk:
            data += chunk.decode(errors='replace')
            if any(tok in data for tok in expects):
                break
    return data

fails = 0
# ① human on：接管回执（首次接管惰性加载 littlefs 主题包 + 画布分配，QEMU 1/3 速下可能 >15s；
#    给 30s 轮询窗口，命中即提前返回，不影响快路径耗时）
t1 = send('human on', ('数字人：开启（接管画面）',), 30.0)
if '数字人：开启（接管画面）' in t1:
    print('  PASS  REPL: human on 接管回执')
else:
    print('  FAIL  REPL: human on 无接管回执（%r）' % t1[-100:]); fails += 1
# ② human sad：表情映射回执（sad → WRONGED；V18 REQ-19.4 起映射表产主题表情名，
#    回执由旧命令字口径 "sad -> 06" 改为 "sad -> WRONGED"，design §19.7 偏差 1）
t2 = send('human sad', ('数字人命令: sad -> WRONGED',))
if '数字人命令: sad -> WRONGED' in t2:
    print('  PASS  REPL: human sad → 06 映射回执')
else:
    print('  FAIL  REPL: human sad 映射回执异常（%r）' % t2[-100:]); fails += 1
# ③ human off：交还回执（接管/交还机制在，PushServerEmotion 复用同路径）
t3 = send('human off', ('接管', '交还', '数字人'))
if '接管' in t3 or '交还' in t3 or '数字人' in t3:
    print('  PASS  REPL: human off 交还回执')
else:
    print('  FAIL  REPL: human off 无交还回执（%r）' % t3[-100:]); fails += 1
s.close()
sys.exit(1 if fails else 0)
PYEOF
}

# V11 静态断言（AC-16/AC-39，不依赖 QEMU）：设备侧接入点存在。
static_assertions() {
    local fails=0
    chk() {  # chk <描述> <文件> <pattern>
        if grep -qE "$3" "$2" 2>/dev/null; then
            echo "  PASS  $1"
        else
            echo "  FAIL  $1（$2 缺 `$3`）"
            fails=$((fails+1))
        fi
    }
    chk "llm.emotion 驱动数字猫（REQ-10.3）" main/xiaozhi/xiaozhi_app.cc 'PushServerEmotion\(emo\)'
    # V20.5（design §19.7 偏差 1）：协议层重构后 emote 独立消息通道由
    # channel.Subscribe("emote") 订阅（不再有 "type":"emote" 字面匹配），断言换现行契约。
    chk "emote 独立消息分支（REQ-10.4）" main/xiaozhi/xiaozhi_app.cc 'Subscribe\("emote"'
    chk "emotion 字段提取调用" main/xiaozhi/xiaozhi_app.cc 'emotion_field_extract'
    chk "PushServerEmotion 接管+交还（REQ-10.5）" main/include/application.h 'EnterDigitalHuman\("on"\)'
    chk "交还定时器到点执行" main/application.cc 'EnterDigitalHuman\("off"\)'
    # AC-110（T38-11）：server_emotion_map 硬编码映射表已退役，PushServerEmotion 直连形象名
    # （入参即主题表情名，PlayByName 直查；未知名由引擎拒绝路径忽略不兜底）。
    chk "服务端情绪直连形象名（AC-110）" main/include/application.h 'PlayByName\(name\)'
    return $fails
}

# REPL 冒烟之后的追加断言（V20.5，design §19.7 偏差 1）：数字人接管与首帧提交是
# **行为结果**锚点——kDigitalHumanAutoEnter=false 后仅 REPL `human on` 触发接管，
# 故在 repl_smoke（已发 human on → human sad → human off）成功后对同一落盘 LOG 检查：
# 接管画面日志打印过、渲染循环首帧真正提交过（任务栈创建失败时"接管"日志照打但画面
# 永不动——2026-10-14 教训，此二条必须指向行为而非过程）。
post_repl_assertions() {
    local fails=0
    a() {
        local n; n=$(grep -cE "$2" "$LOG" 2>/dev/null || true)
        if [ "${n:-0}" -ge "$3" ]; then
            echo "  PASS  $1 ($n)"
        else
            echo "  FAIL  $1 (期望>=$3, 实际${n:-0})"
            fails=$((fails+1))
        fi
    }
    a "数字人接管画面(REPL human on 后)" '接管画面: fg=' 1
    a "渲染循环首帧已提交(REPL human on 后)" 'render loop: 首帧已提交' 1
    return $fails
}

# 单次断言：全部通过返回 0；同时输出失败项。
check_assertions() {
    local fails=0
    a() {  # a <断言名> <grep 模式> <期望最小次数>
        local n; n=$(grep -cE "$2" "$LOG" 2>/dev/null || true)
        if [ "${n:-0}" -ge "$3" ]; then
            echo "  PASS  $1 ($n)"
        else
            echo "  FAIL  $1 (期望>=$3, 实际${n:-0})"
            fails=$((fails+1))
        fi
    }
    n() {  # n <断言名> <grep 模式>：期望 0 次
        local c; c=$(grep -cE "$2" "$LOG" 2>/dev/null || true)
        if [ "${c:-0}" -eq 0 ]; then
            echo "  PASS  $1"
        else
            echo "  FAIL  $1 (出现${c}次)"
            fails=$((fails+1))
        fi
    }
    # 1) 无 abort / 无重启循环（PSRAM/字体类启动崩溃的回归防线）
    n "零 abort" 'abort\(\) was called'
    n "零软件复位循环" 'rst:0xc \(RTC_SW_CPU_RST\)'
    # 1.1) WebSocket 连接任务不得创建失败（2026-10-25 教训：片内堆紧张时 fw_ws_conn 创建
    #      失败仅打日志不 abort，连接循环全程缺席、语音/OTA 链路静默断网——修复为栈优先
    #      放 PSRAM + 片内回退，此断言锁死该回归）。
    n "零 WebSocket 连接任务创建失败" 'fw_ws_conn 任务创建失败'
    # 单轮启动：ESP-ROM banner 恰好 1 次（>1 即重启循环；0 即 guest 未启动）
    local rom; rom=$(grep -c 'ESP-ROM:esp32s3' "$LOG" 2>/dev/null || true)
    if [ "${rom:-0}" -eq 1 ]; then
        echo "  PASS  单轮启动(ESP-ROM 恰好 1 次)"
    else
        echo "  FAIL  单轮启动(ESP-ROM 出现 ${rom:-0} 次，期望 1)"
        fails=$((fails+1))
    fi
    # 2) 一级状态机迁出 Booting（核心链路：kBootComplete → 运行入口态）
    a "主轴状态迁移 Booting->运行入口态" '主轴状态变化 Booting -> ' 1
    # 3) PSRAM 正常识别（octal 8MB）——ESP32-S3 八线 PSRAM 硬件上限即 8MB，
    #    moe(N16R8) 真机亦为 8MB；QEMU 以 -m 8M / size_mbytes=8 模拟，固件探测 8192K。
    a "PSRAM 8MB 识别" 'Adding pool of 8192K of PSRAM memory' 1
    # 4) 数字人链路：主题加载 + 接管画面
    # kDigitalHumanAutoEnter=false（REQ-4 2026-10-16 拍板）后启动不再自动接管，数字人采用
    # 惰性加载：主题 / 画布在「首次接管(human on)」时才分配，故启动期只验证：
    #   - 时钟主题已从 littlefs 装载（clock_theme: 主题已装载，design=360 entries=11）——证明
    #     littlefs 主题加载通路正常；
    #   - 数字人子系统已就绪（dhuman: 数字人已就绪，并声明画布/主题首次接管时分配）——证明
    #     数字人引擎初始化成功。
    # 「接管画面 / 首帧已提交 / dhuman 主题加载」等行为锚点在 post_repl_assertions（REPL
    # human on 之后）校验，那是它们真实发生的阶段。
    a "主题加载(littlefs, 启动期时钟主题)" 'clock_theme: 主题已装载' 1
    n "无主题校验失败/双槽损坏" 'verify fail|both slots unavailable'
    a "数字人就绪(显示设备, 画布接管时分配)" '数字人已就绪' 1
    # 6) OTA 地址口径（slirp 宿主机 10.0.2.2，非不可达的局域网 IP）
    n "OTA 未使用不可达局域网地址" 'ota: 调用 ota 接口：POST http://192\.168\.'
    return $fails
}

echo "== 启动链路集成测试（最多 $RETRIES 次，宿主 PSRAM 模拟偶发失败可重试）=="
for i in $(seq 1 "$RETRIES"); do
    run_once
    # 启动探活（3s）：区分「启动即退」（端口占用/参数错误——脚本或环境问题）
    # 与「运行中崩」（宿主 PSRAM 模拟偶发 SIGSEGV——已知外部缺陷）。曾把前者误报为
    # 后者，白重试 6 轮（残留实例占 5597 所致）。
    sleep 3
    if ! kill -0 "$QEMU_PID" 2>/dev/null; then
        if [ ! -s "$LOG" ]; then
            echo "第${i}次: QEMU 启动即退且无 guest 输出——检查 5597 端口被占/参数错误（非固件问题）"
        else
            echo "第${i}次: QEMU 启动后早崩（宿主 SIGSEGV，已知 ssi_psram 偶发缺陷），重试"
        fi
        sleep 3; continue
    fi
    # QEMU 模拟慢于真实时间（约 1/3 速）：再等 62s 覆盖启动→数字人 ready→接管全链路
    sleep 62
    if ! kill -0 "$QEMU_PID" 2>/dev/null; then
        echo "第${i}次: QEMU 运行中退出（宿主 SIGSEGV，已知 ssi_psram 偶发缺陷），重试"
        sleep 3; continue
    fi
    echo "第${i}次: QEMU 存活(65s)，日志断言中..."
    check_assertions; rc=$?
    if [ $rc -eq 0 ]; then
        repl_smoke; rc=$?
    fi
    if [ $rc -eq 0 ]; then
        post_repl_assertions; rc=$?   # V20.5：接管/首帧行为锚点（design §19.7 偏差 1）
    fi
    kill "$QEMU_PID" 2>/dev/null; wait "$QEMU_PID" 2>/dev/null
    if [ $rc -eq 0 ]; then
        echo "--- 静态断言（V11 接入点）---"
        static_assertions; rc=$?
    fi
    if [ $rc -eq 0 ]; then
        echo "== 启动链路测试 PASS =="
        rm -f "$LOG"; exit 0
    fi
    echo "第${i}次: 断言/冒烟/静态检查失败 $rc 项"
    cp "$LOG" "/tmp/boot_test_fail_${i}.log" 2>/dev/null
    sleep 3
done
echo "== 启动链路测试 FAIL（重试 $RETRIES 次未全过，失败日志在 /tmp/boot_test_fail_*.log）=="
rm -f "$LOG"
exit 1

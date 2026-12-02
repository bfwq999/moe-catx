#!/bin/bash
# IT-11 PomodoroFirmwareIT【QEMU 档】一键脚本（moecat-remind 第 5 轮 / integration-test.md IP-11）。
#
# 执行口径：真实固件（-DBUILD_TESTS=1 Unity 注入，与交付同源构建）+ sim 服务端（MCP 消息桩
# 直连固件 MCP 层，只替换服务端网络层，不桩固件任何一层）；真实 littlefs/NVS/阶段状态机/
# AppStateMachine（kPomodoroEnter/Exit）/全屏重绘（共享 QEMU 面板设备）。
# 6 条断言照 IP-11：① 三工具注册 + config 落盘回包 {ok} ② config 参数写入本地配置副本
# ③ start 进入 kPomodoro 运行态 + 屏显倒计时/阶段/轮次 ④ 阶段切换本地推算 + 结束提醒 +
# 上行帧（phase/round/remaining） ⑤ stop 终止并恢复抢占前状态 ⑥ 上行帧捕获 + 出口未绑定
# drops 不影响本地运行。
#
# 镜像：经 gen_qemu_flash.sh 生成**持久化镜像**（BUILD 指向 UT 构建目录，复用镜像跑）——
# assets(littlefs) 分区预格式化进镜像，避免首启格式化噪声；改代码后须重跑本脚本（先重建）。
#
# 端口纪律：UART0（Unity 输出）落盘文件；UART1(REPL) 占位 TCP 端口默认 5592（5590–5599
# 纪律段，可 IT11_PORT 覆盖）——严禁 5555/5557（用户日常端口，见 AGENTS.md 测试端口纪律）。
#
# 用法：test/boot/run_pomodoro_it11.sh   退出码：0=6 断言全 PASS；1=FAIL/无结果/构建失败。
# 隔离：UT 用独立 build_ut_pomodoro 目录（-DBUILD_TESTS=1），不污染主 build/ 与 IT-9/IT-10 构建目录。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

# 本 IT 固定跑 qemu 板（工程根选板变量可能指向真机板；UT 构建必须与 QEMU 板级一致）。
export XIAOZHI_BOARD=qemu

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }

BUILD_UT="$PROJ/build_ut_pomodoro"
LOG=$(mktemp /tmp/pomodoro_it11.XXXXXX.log)
REPL_PORT="${IT11_PORT:-5592}"   # 5590–5599 纪律段（占位 UART1，不占用户 5555/5557）

# 1) 构建全量 UT 固件（IT-11 与 IT-9/IT-10/钟表/睡眠/数字人 UT 同一二进制，本脚本只判 pomodoro 用例）。
(cd "$PROJ" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main -B build_ut_pomodoro build') >/tmp/pomodoro_it11_build.log 2>&1
if [ $? -ne 0 ]; then echo "FAIL: IT-11 UT 固件构建失败（见 /tmp/pomodoro_it11_build.log）"; exit 1; fi

# 2) 生成持久化镜像（gen_qemu_flash.sh 复用：BUILD 指向 UT 构建目录；assets 预格式化）。
#    gen_qemu_flash.sh 内部命令均走子 shell 激活（activate 会 exec，禁在外层 source）。
if ! (cd "$PROJ" && BUILD="$BUILD_UT" ./gen_qemu_flash.sh) >/tmp/pomodoro_it11_gen.log 2>&1; then
    echo "[warn] gen_qemu_flash.sh 未走通（见 /tmp/pomodoro_it11_gen.log），回退 merge-bin（assets 由固件首启格式化）"
    (cd "$BUILD_UT" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; python -m esptool --chip=esp32s3 merge-bin --output=qemu_flash.bin --pad-to-size=16MB @flash_args') >/dev/null 2>&1
fi
IMG="$BUILD_UT/qemu_flash.bin"
[ -f "$IMG" ] || { echo "FAIL: 镜像未生成（$IMG）"; exit 1; }

# 3) fork QEMU 跑 UT 固件（-display none；UART0 串口落盘为 Unity 输出）。
rm -f "$LOG"
timeout 600 "$QEMU" -M esp32s3 -m 8M -drive file="$IMG",if=mtd,format=raw -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial "tcp::${REPL_PORT},server,wait=off" >/dev/null 2>&1

# 4) 判定（聚焦 IT-11 的 6 条断言；同二进制内数字人/睡眠/钟表用例失败为 QEMU 显示环境
#    既有问题，不误判本需求——与 run_alarm_it9.sh 同口径）。
echo "--- Unity 输出（IT-11 pomodoro 用例） ---"
grep -aE "pomodoro_it_|Tests .* Failures" "$LOG"
if grep -aqE ":[0-9]+:pomodoro_it_[A-Za-z0-9_]+:FAIL" "$LOG"; then
    echo "== IT-11 PomodoroFirmwareIT FAIL（pomodoro 用例失败）=="
    exit 1
fi
for t in tools_registered_config_ok config_written_to_store \
         start_enters_pomodoro_and_screen phase_switch_alert_and_uplink \
         stop_exits_and_restores uplink_capture_and_drop_path real_timer_alert \
         screen_pixels; do
    if ! grep -aqE "pomodoro_it_${t}.*PASS" "$LOG"; then
        echo "== IT-11 PomodoroFirmwareIT 无结果（pomodoro_it_${t} 未抓到 PASS）=="
        exit 1
    fi
done
echo "== IT-11 PomodoroFirmwareIT PASS（6 断言全绿：工具注册与 config 落盘/配置副本/kPomodoro 迁移与屏显/阶段切换与结束提醒与上行帧/stop 恢复/上行帧捕获与 drops 降级，均在真实 QEMU 固件验证）=="
echo "（注：同二进制内的数字人/睡眠用例失败为 QEMU 显示环境既有问题，与 moecat-remind 无关）"
exit 0

#!/bin/bash
# IT-9 AlarmFirmwareIT【QEMU 档】一键脚本（moecat-remind F-7 / T21 / integration-test.md IP-9）。
#
# 执行口径：真实固件（-DBUILD_TESTS=1 Unity 注入，与交付同源构建）+ sim 服务端（MCP 消息桩
# 直连固件 MCP 层，只替换服务端网络层，不桩固件任何一层）；真实 littlefs/NVS/状态机/排程/响铃。
# 8 条断言照 IP-9：① 四工具注册 + add 回包槽位 ② 按槽位增删改 + 非法参数拒改副本
# ③ sync 全量覆盖 + 墙钟校正 ④ 到点 kAlarmRinging + 铃声一致 ⑤ 触摸关闭恢复
# ⑥ 贪睡恰 1 次后本轮结束 ⑦ 断网跨日照常响铃 ⑧ NVS 元数据随落盘更新。
#
# 镜像：经 gen_qemu_flash.sh 生成**持久化镜像**（BUILD 指向 UT 构建目录，复用镜像跑）——
# assets(littlefs) 分区预格式化进镜像，避免首启格式化噪声；改代码后须重跑本脚本（先重建）。
#
# 端口纪律：UART0（Unity 输出）落盘文件；UART1(REPL) 占位 TCP 端口默认 5590（5590–5599
# 纪律段，可 IT9_PORT 覆盖）——严禁 5555/5557（用户日常端口，见 AGENTS.md 测试端口纪律）。
#
# 用法：test/boot/run_alarm_it9.sh   退出码：0=8 断言全 PASS；1=FAIL/无结果/构建失败。
# 隔离：UT 用独立 build_ut_alarm 目录（-DBUILD_TESTS=1），不污染主 build/。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

# 本 IT 固定跑 qemu 板（工程根选板变量可能指向真机板；UT 构建必须与 QEMU 板级一致）。
export XIAOZHI_BOARD=qemu

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }

BUILD_UT="$PROJ/build_ut_alarm"
LOG=$(mktemp /tmp/alarm_it9.XXXXXX.log)
REPL_PORT="${IT9_PORT:-5590}"   # 5590–5599 纪律段（占位 UART1，不占用户 5555/5557）

# 1) 构建全量 UT 固件（IT-9 与既有钟表/睡眠/数字人 UT 同一二进制，本脚本只判 alarm 用例）。
(cd "$PROJ" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main -B build_ut_alarm build') >/tmp/alarm_it9_build.log 2>&1
if [ $? -ne 0 ]; then echo "FAIL: IT-9 UT 固件构建失败（见 /tmp/alarm_it9_build.log）"; exit 1; fi

# 2) 生成持久化镜像（gen_qemu_flash.sh 复用：BUILD 指向 UT 构建目录；assets 预格式化）。
#    gen_qemu_flash.sh 内部命令均走子 shell 激活（activate 会 exec，禁在外层 source）。
if ! (cd "$PROJ" && BUILD="$BUILD_UT" ./gen_qemu_flash.sh) >/tmp/alarm_it9_gen.log 2>&1; then
    echo "[warn] gen_qemu_flash.sh 未走通（见 /tmp/alarm_it9_gen.log），回退 merge-bin（assets 由固件首启格式化）"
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

# 4) 判定（聚焦 IT-9 的 8 条断言；同二进制内数字人/睡眠用例失败为 QEMU 显示环境既有问题，
#    不误判本需求——与 run_clock_ut.sh 同口径）。
echo "--- Unity 输出（IT-9 alarm 用例） ---"
grep -aE "alarm_it_|Tests .* Failures" "$LOG"
if grep -aqE ":[0-9]+:alarm_it_[A-Za-z0-9_]+:FAIL" "$LOG"; then
    echo "== IT-9 AlarmFirmwareIT FAIL（alarm 用例失败）=="
    exit 1
fi
for t in tools_registered_add_reply_slot update_delete_and_invalid_params \
         sync_overwrites_and_wall_clock ring_on_fire_tone_and_state \
         touch_close_restores snooze_once_then_round_ends \
         offline_fire_without_server nvs_meta_updated; do
    if ! grep -aqE "alarm_it_${t}.*PASS" "$LOG"; then
        echo "== IT-9 AlarmFirmwareIT 无结果（alarm_it_${t} 未抓到 PASS）=="
        exit 1
    fi
done
echo "== IT-9 AlarmFirmwareIT PASS（8 断言全绿：工具注册/落盘槽位/增删改与非法参数/全量同步与墙钟校正/到点响铃/触摸关闭/贪睡一次/离线跨日/NVS 元数据，均在真实 QEMU 固件验证）=="
echo "（注：同二进制内的数字人/睡眠用例失败为 QEMU 显示环境既有问题，与 moecat-remind 无关）"
exit 0

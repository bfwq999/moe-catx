#!/bin/bash
# 显示送显优化 UT（design §19.4，2026-10-21）——官方栈：IDF 原生 -DBUILD_TESTS 把组件
# board_qemu/test 纳入为 <组件>::test → Espressif fork QEMU 跑 UT 固件 → Unity 串口输出
# PASS/FAIL → 退出码判定。不需要真机、不需要图形窗口：FlushFrameRect→TriggerFlush 同步记录
# 子矩形即返回，面板送显的 busy-wait（draw_bitmap 等取帧）在独立送显任务（core1），不阻塞
# 跑 Unity 的主任务（core0）。
#
# 断言：FlushFrameRect 只推 360² 舞台子矩形（53,53,413,413）、FlushFrame 仍整屏、源偏移前提。
#
# 用法：test/boot/run_display_ut.sh   退出码：0=全 PASS；1=FAIL / 无结果 / 构建失败。
# 隔离：UT 用独立 build_ut 目录（-DBUILD_TESTS=1），不污染主 build/ 的常规构建。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

# 本 UT 固定跑 qemu 板（board_qemu 显示送显）：工程根选板变量可能被切到其它板（如 moe 真机
# 开发），此处显式锁定，避免 UT 构建混入它板配置（曾因混入 moe 的 sdkconfig_moe 关闭
# CONFIG_ETH_USE_OPENETH 致 board_qemu 编译失败，2026-10-24）。
export XIAOZHI_BOARD=qemu

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }

BUILD_UT="$PROJ/build_ut"
LOG=$(mktemp /tmp/display_ut.XXXXXX.log)

# 1) 构建 UT 固件（activate 会 exec/改 shell 上下文，禁传位置参数；cwd 由外层 subshell 设定，
#    bash -c 内 source 后直接写字面命令，与手动验证通过的写法一致）
(cd "$PROJ" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=board_qemu -B build_ut build') >/tmp/display_ut_build.log 2>&1
if [ $? -ne 0 ]; then echo "FAIL: UT 固件构建失败（见 /tmp/display_ut_build.log）"; exit 1; fi

# 2) 合成含 UT app 的 QEMU 镜像
(cd "$BUILD_UT" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; python -m esptool --chip=esp32s3 merge-bin --output=qemu_flash_ut.bin --pad-to-size=16MB @flash_args') >/dev/null 2>&1
IMG="$BUILD_UT/qemu_flash_ut.bin"
[ -f "$IMG" ] || { echo "FAIL: qemu_flash_ut.bin 未生成"; exit 1; }

# 3) fork QEMU 跑 UT 固件（-display none + UART0 串口落盘；约 45s 足够启动到 Unity 摘要）
rm -f "$LOG"
timeout 90 "$QEMU" -M esp32s3 -m 8M -drive file="$IMG",if=mtd,format=raw -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none -serial "file:$LOG" >/dev/null 2>&1

# 4) 判定：Unity "N Tests 0 Failures 0 Ignored" 且无 FAIL 行
echo "--- Unity 输出 ---"
grep -aE "PASS|FAIL|Tests .* Failures" "$LOG"
if grep -aqE ":[0-9]+:[A-Za-z0-9_]+:FAIL" "$LOG"; then
    echo "== 显示送显 UT FAIL =="; rm -f "$LOG"; exit 1
fi
if grep -aqE "[0-9]+ Tests 0 Failures 0 Ignored" "$LOG"; then
    echo "== 显示送显 UT PASS =="; rm -f "$LOG"; exit 0
fi
echo "== 显示送显 UT 无结果（未抓到 Unity 摘要）=="; exit 1

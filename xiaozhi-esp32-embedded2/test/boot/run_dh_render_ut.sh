#!/bin/bash
# 数字人「渲染 vs 预览参考帧 + 送显链路」QEMU 目标端 UT（design §19.5，T-IR6）
# ＋ SleepMode 迁移回归 UT（test_sleep_transition_qemu.cc，2026-10-24 崩溃复盘）。
#
# 官方栈：idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main 编译 UT 固件 → Espressif fork QEMU
# 启动（flash 镜像含 assets 分区 littlefs，故主题可从 /assets/xiaozhi/0/emote.bin 真加载）
# → Unity 断言经 UART0 串口输出 → 退出码判定。不需要真机、不需要图形窗口。
#
# 覆盖 host 测不到的真实链路（跟显示相关的验证一律走 QEMU UT）：
#   ① littlefs 取包 → PSRAM 主题解析；② rig 渲染到 PSRAM 舞台，逐表情 vs 预览 golden；
#   ③ BlitStrip + FlushFrameRect 送显 → 回读面板帧缓冲比对。
#
# 用法：test/boot/run_dh_render_ut.sh
# 退出码：0=全 PASS；1=FAIL / 无结果 / 构建失败。
# 隔离：独立构建目录 build_ut_dh（与 board_qemu 显示 UT 的 build_ut 互不污染）。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

# 本 UT 固定跑 qemu 板（数字人渲染/送显 + 回读 QEMU 面板）：工程根选板变量可能被切到其它板
# （如 moe 真机开发），此处显式锁定，避免 UT 构建混入它板配置（曾因混入 moe 的
# sdkconfig_moe 关闭 CONFIG_ETH_USE_OPENETH 致 board_qemu 编译失败，2026-10-24）。
export XIAOZHI_BOARD=qemu

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }

BUILD_UT="$PROJ/build_ut_dh"
LOG=$(mktemp /tmp/dh_render_ut.XXXXXX.log)

# 1) 构建 UT 固件（只编 main 的测试组件，避免与其它测试组件的 app_main 冲突）。
#    XIAOZHI_BOARD=qemu：QEMU UT 固定用 qemu 板（工程根 BOARD 可能是 moe 等真机板）——
#    否则 CONFIG_ETH_USE_OPENETH（仅 board_qemu/sdkconfig.defaults 承载）不合并，
#    board_qemu/qemu_network.cc 编译失败。SDKCONFIG 指向 build_ut_dh 内独立文件，
#    避免重新生成/污染工程根 sdkconfig（根 sdkconfig 属于当前选板）。
(cd "$PROJ" && XIAOZHI_BOARD=qemu SDKCONFIG_PATH="$BUILD_UT/sdkconfig" bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main -B build_ut_dh -DSDKCONFIG="$SDKCONFIG_PATH" build') >/tmp/dh_render_ut_build.log 2>&1
if [ $? -ne 0 ]; then echo "FAIL: UT 固件构建失败（见 /tmp/dh_render_ut_build.log）"; exit 1; fi

# 2) 合成含 UT app 的 QEMU 镜像（flash_args 含 assets 行 → 主题可从小 littlefs 加载）
(cd "$BUILD_UT" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; python -m esptool --chip=esp32s3 merge-bin --output=qemu_flash_ut.bin --pad-to-size=16MB @flash_args') >/dev/null 2>&1
IMG="$BUILD_UT/qemu_flash_ut.bin"
[ -f "$IMG" ] || { echo "FAIL: qemu_flash_ut.bin 未生成"; exit 1; }

# 3) fork QEMU 跑 UT 固件（-display none + UART0 串口落盘；主题加载 + 16 帧渲染较慢，留足 300s）
rm -f "$LOG"
timeout 600 "$QEMU" -M esp32s3 -m 8M -drive file="$IMG",if=mtd,format=raw -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none -serial "file:$LOG" >/dev/null 2>&1

# 4) 判定：Unity "N Tests 0 Failures 0 Ignored" 且无 FAIL 行
echo "--- Unity 输出 ---"
grep -aE "PASS|FAIL|Tests .* Failures|目标端|整屏|面板|增量" "$LOG"
if grep -aqE ":[0-9]+:[A-Za-z0-9_]+:FAIL" "$LOG"; then
    echo "== 数字人渲染/送显 UT FAIL =="; exit 1
fi
if grep -aqE "[0-9]+ Tests 0 Failures 0 Ignored" "$LOG"; then
    echo "== 数字人渲染/送显 UT PASS =="; rm -f "$LOG"; exit 0
fi
echo "== 数字人渲染/送显 UT 无结果（未抓到 Unity 摘要）=="; exit 1

#!/bin/bash
# 本地唤醒真检测 UT（F-10 / AC-16 / AC-21，2026-11-17）——官方栈：IDF 原生 -DBUILD_TESTS 把
# 组件 board_qemu/test 纳入为 <组件>::test → Espressif fork QEMU 跑 UT 固件 → Unity 串口输出
# PASS/FAIL → 退出码判定。不需要真机、不需要图形窗口、不监听 TCP 端口（UART0 落盘）。
#
# 断言：真实 assets 默认词模型（wake_word/wn9l_nihaoxiaozhi_tts3，随 assets_img 烤入 UT 镜像）
# 加载后 IsAvailable()=true（AC-30 正例）、SetWakeWordModel(默认词) 重装载 ESP_OK（AC-31，
# 实证 deinit→重扫热装载链）、缺失词 ESP_ERR_NOT_FOUND 回退默认词（AC-32/qemu AC-24）；
# 随板级既有 UT（display/codec/brightness）全绿。
#
# 用法：test/boot/run_wake_ut.sh   退出码：0=全 PASS；1=FAIL / 无结果 / 构建失败。
# 隔离：UT 用独立 build_ut 目录（-DBUILD_TESTS=1），不污染主 build/ 的常规构建。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

# 本 UT 固定跑 qemu 板（board_qemu 唤醒检测）：工程根选板变量可能被切到其它板（如 moe 真机
# 开发），此处显式锁定，避免 UT 构建混入它板配置（先例见 run_display_ut.sh 2026-10-24）。
export XIAOZHI_BOARD=qemu

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }

BUILD_UT="$PROJ/build_ut"
LOG=$(mktemp /tmp/wake_ut.XXXXXX.log)

# 1) 构建 UT 固件（activate 会 exec/改 shell 上下文，禁传位置参数；cwd 由外层 subshell 设定）
(cd "$PROJ" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=board_qemu -B build_ut build') >/tmp/wake_ut_build.log 2>&1
if [ $? -ne 0 ]; then echo "FAIL: UT 固件构建失败（见 /tmp/wake_ut_build.log）"; exit 1; fi

# 2) 合成含 UT app 的 QEMU 镜像（flash_args 含 assets 行 ⇒ 模型资产随镜像）
(cd "$BUILD_UT" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; python -m esptool --chip=esp32s3 merge-bin --output=qemu_flash_ut.bin --pad-to-size=16MB @flash_args') >/dev/null 2>&1
IMG="$BUILD_UT/qemu_flash_ut.bin"
[ -f "$IMG" ] || { echo "FAIL: qemu_flash_ut.bin 未生成"; exit 1; }

# 3) fork QEMU 跑 UT 固件（-display none + UART0 落盘；内存/PSRAM 16M 对齐 qemu 板参数基线
#    data-model §1；20261118_wakenet-switch 起镜像仅默认词模型）
rm -f "$LOG"
timeout 120 "$QEMU" -M esp32s3 -m 16M -drive file="$IMG",if=mtd,format=raw -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=16 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none -serial "file:$LOG" >/dev/null 2>&1

# 4) 判定：Unity "N Tests 0 Failures 0 Ignored" 且无 FAIL 行；打印唤醒相关锚点留证
echo "--- Unity 输出 ---"
grep -aE "PASS|FAIL|Tests .* Failures" "$LOG"
echo "--- 唤醒锚点（AC-16/AC-21 运行级留证）---"
grep -aE "本地语音唤醒已就绪|Wake word\(wn9l_nihaoxiaozhi_tts3\)|唤醒词模型切换|唤醒词模型不可用|wake model not found" "$LOG" || echo "（无锚点命中）"
if grep -aqE ":[0-9]+:[A-Za-z0-9_]+:FAIL" "$LOG"; then
    echo "== 本地唤醒 UT FAIL =="; exit 1
fi
if grep -aqE "[0-9]+ Tests 0 Failures 0 Ignored" "$LOG"; then
    echo "== 本地唤醒 UT PASS =="; rm -f "$LOG"; exit 0
fi
echo "== 本地唤醒 UT 无结果（未抓到 Unity 摘要）=="; exit 1

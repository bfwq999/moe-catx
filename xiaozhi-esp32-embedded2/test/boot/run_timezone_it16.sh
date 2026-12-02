#!/bin/bash
# IT-16 ③段 TimezoneDeviceIT【QEMU 档】一键脚本（合入改号：master 侧 20261113_watch-prototype-align 已占 IT-15）（clock-theme 20261114_device-timezone T58 /
# integration-test.md IP-10 · IT-16 ③段）。
#
# 执行口径：真实固件（-DBUILD_TESTS=1 Unity 注入，与交付同源构建）+ 真实 NVS/littlefs/
# newlib TZ/渲染循环；不桩固件任何一层。5 组断言照 IT-16 ③段：
#   ① AC-30 Apply(+480) ⇒ getenv("TZ")=="UTC-8" + 固定 epoch localtime_r 偏移恰 +8h + NVS 读回一致（AC-30）
#   ② AC-30 Apply(-300) ⇒ TZ=="UTC+5" + 偏移 -5h + NVS 读回 -300（AC-30）
#   ③ AC-33 越界(90000) ⇒ 返回 false、TZ 维持既有、NVS 不变（AC-33）
#   ④ AC-31 LoadFromNvs 重启恢复路径：NVS=-300 ⇒ UTC+5；无键 ⇒ 出厂默认 UTC-8（AC-31）
#   ⑤ IT-16③ 真实 ClockApp 渲染循环：切时区后时间文本区像素差异 >0（真实 QemuDisplayDevice）
#
# 镜像：经 gen_qemu_flash.sh 生成**持久化镜像**（BUILD 指向 UT 构建目录，复用镜像跑）——
# assets(littlefs) 分区预格式化进镜像，避免首启格式化噪声；改代码后须重跑本脚本（先重建）。
#
# 端口纪律：UART0（Unity 输出）落盘文件；UART1(REPL) 占位 TCP 端口默认 5591（5590–5599
# 纪律段，可 TZ15_PORT 覆盖）——严禁 5555/5557（用户日常端口，见 AGENTS.md 测试端口纪律）。
#
# 用法：test/boot/run_timezone_it16.sh   退出码：0=5 组断言全 PASS；1=FAIL/无结果/构建失败。
# 隔离：UT 用独立 build_ut_timezone 目录（-DBUILD_TESTS=1），不污染主 build/。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

# 本 IT 固定跑 qemu 板（工程根选板变量可能指向真机板；UT 构建必须与 QEMU 板级一致）。
export XIAOZHI_BOARD=qemu

QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }

BUILD_UT="$PROJ/build_ut_timezone"
LOG=$(mktemp /tmp/timezone_it16.XXXXXX.log)
REPL_PORT="${TZ15_PORT:-5591}"   # 5590–5599 纪律段（占位 UART1，不占用户 5555/5557）

# 1) 构建全量 UT 固件（IT-16 与既有钟表/闹钟/数字人/睡眠 UT 同一二进制，本脚本只判 timezone 用例）。
(cd "$PROJ" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=main -B build_ut_timezone build') >/tmp/timezone_it16_build.log 2>&1
if [ $? -ne 0 ]; then echo "FAIL: IT-16 UT 固件构建失败（见 /tmp/timezone_it16_build.log）"; exit 1; fi

# 2) 生成持久化镜像（gen_qemu_flash.sh 复用：BUILD 指向 UT 构建目录；assets 预格式化）。
#    gen_qemu_flash.sh 内部命令均走子 shell 激活（activate 会 exec，禁在外层 source）。
if ! (cd "$PROJ" && BUILD="$BUILD_UT" ./gen_qemu_flash.sh) >/tmp/timezone_it16_gen.log 2>&1; then
    echo "[warn] gen_qemu_flash.sh 未走通（见 /tmp/timezone_it16_gen.log），回退 merge-bin（assets 由固件首启格式化）"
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

# 4) 判定（聚焦 IT-16 ③段 5 组断言；同二进制内数字人/睡眠用例失败为 QEMU 显示环境既有问题，
#    不误判本需求——与 run_clock_ut.sh / run_alarm_it9.sh 同口径）。
echo "--- Unity 输出（IT-16 timezone 用例） ---"
grep -aE "timezone_it_|Tests .* Failures" "$LOG"
if grep -aqE ":[0-9]+:timezone_it_[A-Za-z0-9_]+:FAIL" "$LOG"; then
    echo "== IT-16 TimezoneDeviceIT FAIL（timezone 用例失败）=="
    exit 1
fi
for t in ac30_apply_positive480 ac30_apply_negative300 ac33_out_of_range_ignored \
         ac31_load_from_nvs_restart ac30_clock_face_rerender_diff; do
    if ! grep -aqE "timezone_it_${t}.*PASS" "$LOG"; then
        echo "== IT-16 TimezoneDeviceIT 无结果（timezone_it_${t} 未抓到 PASS）=="
        exit 1
    fi
done
echo "== IT-16 TimezoneDeviceIT PASS（5 组断言全绿：+480 TZ/偏移/NVS、-300、越界维持、重启恢复与默认、钟面重渲像素证据，均在真实 QEMU 固件验证）=="
echo "（注：同二进制内的数字人/睡眠用例失败为 QEMU 显示环境既有问题，与 device-timezone 无关）"
exit 0

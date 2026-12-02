#!/bin/bash
# 启动参数一致性校验（2026-10-14 补充）。
#
# 背景教训：sdkconfig 固件为 octal 8MB PSRAM（ESP32-S3 八线 PSRAM 上限；moe N16R8 真机同此），
# QEMU 默认 quad 4MB 设备 → 探测失败 → mspi_init abort → 重启循环（用户侧"一直 booting"）。
# 本脚本把"固件配置 ↔ QEMU 参数"的一致性固化为可判定检查，防再次漂移。
#
# 检查项：
#   1) sdkconfig SPIRAM 模式/大小 ↔ run_qemu_5557.sh 的 ssi_psram 参数
#   2) 同上 ↔ .vscode/settings.json 的 idf.qemuExtraArgs
#   3) OTA URL 口径：slirp 网络下必须为 10.0.2.2（宿主机），不可达的 192.168.x.x 判失败
#   4) CONFIG_SPIRAM_IGNORE_NOTFOUND 已开（探测失败降级不 abort 的保底）
#
# 退出码：0=全部一致；1=存在不一致（附修复提示）。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

fails=0

echo "== 1) sdkconfig SPIRAM 模式 =="
spiram_mode=$(grep -E "^CONFIG_SPIRAM_MODE_" sdkconfig_qemu | head -1 | sed 's/CONFIG_SPIRAM_MODE_//;s/=y//')
spiram_speed=$(grep -E "^CONFIG_SPIRAM_SPEED_" sdkconfig_qemu | head -1 | sed 's/CONFIG_SPIRAM_SPEED_//;s/=y//')
echo "  固件: mode=${spiram_mode:-未设} speed=${spiram_speed:-未设}"
if [ "${spiram_mode:-}" = "OCT" ]; then
    echo "  PASS  mode=OCT 与 QEMU is_octal 匹配"
else
    echo "  FAIL: 固件 SPIRAM 模式非 OCT(octal)（与 QEMU ssi_psram is_octal 不匹配）"
    fails=$((fails+1))
fi

echo "== 2) run_qemu_5557.sh 的 ssi_psram 参数 =="
if grep -q "driver=ssi_psram,property=is_octal,value=true" run_qemu_5557.sh; then
    echo "  PASS  is_octal=true 已声明"
else
    echo "  FAIL: run_qemu_5557.sh 缺 -global driver=ssi_psram,property=is_octal,value=true"
    fails=$((fails+1))
fi
if grep -q "driver=ssi_psram,property=size_mbytes,value=8" run_qemu_5557.sh; then
    echo "  PASS  size_mbytes=8 已声明（对齐 MOE-CAT XD N16R8 真机 8MB PSRAM）"
else
    echo "  FAIL: run_qemu_5557.sh 缺 -global driver=ssi_psram,property=size_mbytes,value=8"
    fails=$((fails+1))
fi

echo "== 3) .vscode/settings.json 的 qemuExtraArgs =="
if grep -q "driver=ssi_psram,property=is_octal,value=true" .vscode/settings.json; then
    echo "  PASS  IDE 参数含 ssi_psram(is_octal)"
else
    echo "  FAIL: .vscode/settings.json 的 idf.qemuExtraArgs 缺 ssi_psram(is_octal)"
    fails=$((fails+1))
fi
if grep -q "driver=ssi_psram,property=size_mbytes,value=8" .vscode/settings.json; then
    echo "  PASS  IDE 参数含 size_mbytes=8（与 run_qemu_5557.sh 一致）"
else
    echo "  FAIL: .vscode/settings.json 的 idf.qemuExtraArgs 缺 size_mbytes,value=8（与 run_qemu_5557.sh 不一致）"
    fails=$((fails+1))
fi

echo "== 4) OTA URL 口径（slirp 下须 10.0.2.2）=="
ota_url=$(grep -E "^CONFIG_OTA_URL=" sdkconfig_qemu | head -1 | sed 's/CONFIG_OTA_URL="//;s/"$//')
echo "  OTA_URL=$ota_url"
if echo "$ota_url" | grep -qE "^http://10\.0\.2\.2:"; then
    echo "  PASS  使用 slirp 宿主机地址"
else
    echo "  FAIL: OTA_URL 非 10.0.2.2（slirp 下 192.168.x.x 等局域网 IP 不可达）"
    fails=$((fails+1))
fi

echo "== 5) CONFIG_SPIRAM_IGNORE_NOTFOUND 保底 =="
if grep -qE "^CONFIG_SPIRAM_IGNORE_NOTFOUND=y" sdkconfig_qemu; then
    echo "  PASS  探测失败降级不 abort"
else
    echo "  FAIL: 未开启 CONFIG_SPIRAM_IGNORE_NOTFOUND（探测失败将 abort 重启循环）"
    fails=$((fails+1))
fi

echo "== 6) flash 大小口径（sdkconfig ↔ QEMU w25q80）=="
flash_size=$(grep -E "^CONFIG_ESPTOOLPY_FLASHSIZE_" sdkconfig_qemu | head -1 | grep -oE '[0-9]+MB')
echo "  固件: FLASHSIZE=${flash_size:-未设}"
# 固件 16MB ↔ QEMU w25q80 size=0x1000000（16MB）
if [ "${flash_size:-}" = "16MB" ]; then
    if grep -q "driver=w25q80,property=size,value=0x1000000" run_qemu_5557.sh; then
        echo "  PASS  run_qemu_5557.sh w25q80=16MB 与固件一致"
    else
        echo "  FAIL: run_qemu_5557.sh 的 w25q80 size 非 0x1000000（与固件 16MB 不一致）"
        fails=$((fails+1))
    fi
else
    echo "  FAIL: 固件 FLASHSIZE 非 16MB（当前 ${flash_size:-未设}，与 QEMU 基线 16MB 不一致）"
    fails=$((fails+1))
fi

if [ $fails -eq 0 ]; then
    echo "== 参数一致性校验 PASS =="
    exit 0
fi
echo "== 参数一致性校验 FAIL（$fails 项）=="
exit 1

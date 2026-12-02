#!/bin/bash
# 设备 HTTP 鉴权真实 QEMU 集成 IT（20261109_device-http-auth · IP-10 / IT-10 / AC-96）。
#
# 链路（integration-test.md IP-10）：正式固件（非 UT 框架）以覆盖 sdkconfig 把 OTA 指向
# 本地 stub（10.0.2.2:5593，5590–5599 段，避开用户 5555/5557 与 8000 段常驻端口）→
# 设备 OTA POST 取得 HMAC token → DeviceToken::SetToken 持久化 NVS → 日更触发
# GET /xiaozhi/clock/today（AuthHttp 自动注入 Authorization/Device-Id/Client-Id）→
# stub 捕获请求头供判定。装配同构声明：OTA 解析-写入与 HTTP 注入两缝真实执行
# （真实 NVS、真实装饰器、真实 OTA 解析路径）。
#
# 断言（IP-10 ①③，②④ 直载重启用独立二轮可选）：
#   ① stub 捕获的 today 请求头含 Authorization: Bearer <OTA 下发 token>，
#      且 Device-Id 与 OTA 请求的 Device-Id 一致（stub 只发一次 token，比对原始值）；
#   ③ 设备侧无重启环 / 无 panic，today 请求 ≥1 次命中（today 命中即证明 OTA→NVS→
#      GetToken→注入→网络 全链路贯通）。
# 用法：test/boot/run_device_auth_ut.sh    退出码：0=PASS；1=FAIL/构建失败/环境不满足。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

export XIAOZHI_BOARD=qemu
QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: fork QEMU 不存在: $QEMU"; exit 1; }
PY=python3

BUILD_IT="$PROJ/build_it_auth"
OUT=/tmp/device_auth_it
LOG="$OUT/qemu_serial.log"
rm -rf "$OUT" && mkdir -p "$OUT"

# 1) 生成测试 sdkconfig（sdkconfig_qemu 副本 + OTA 指向本地 stub；SDKCONFIG 被根
#    CMakeLists 按板强制，故经 XIAOZHI_SDKCONFIG 钩子整体替换，不动板级常态配置）
CFG="$PROJ/sdkconfig.it_auth"
sed 's#^CONFIG_OTA_URL=.*#CONFIG_OTA_URL="http://10.0.2.2:5593/xiaozhi/ota/"#' \
    "$PROJ/sdkconfig_qemu" > "$CFG"
grep -q '^CONFIG_OTA_URL=' "$CFG" || echo 'CONFIG_OTA_URL="http://10.0.2.2:5593/xiaozhi/ota/"' >> "$CFG"

# 2) 构建正式固件（独立 build 目录 + XIAOZHI_SDKCONFIG 覆盖）
if [ ! -f "$BUILD_IT/embedded2.bin" ] || [ "${REBUILD:-1}" = "1" ] || [ "${FORCE_CONFIG:-1}" = "1" ]; then
  rm -rf "$BUILD_IT"
  (cd "$PROJ" && XIAOZHI_SDKCONFIG=sdkconfig.it_auth bash -c "source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; \
    idf.py -B build_it_auth build") \
    >"$OUT/build.log" 2>&1
  [ -f "$BUILD_IT/embedded2.bin" ] || { echo "FAIL: 固件构建失败（见 $OUT/build.log）"; exit 1; }
fi

# 2) 合成 QEMU 镜像（assets 分区随 flash_args 一并入镜像）
(cd "$BUILD_IT" && bash -c "source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; \
  python -m esptool --chip=esp32s3 merge-bin --output=qemu_flash_auth.bin --pad-to-size=16MB @flash_args") >/dev/null 2>&1
IMG="$BUILD_IT/qemu_flash_auth.bin"
[ -f "$IMG" ] || { echo "FAIL: 镜像合成失败"; exit 1; }

# 3) 起 stub（后台）→ 跑 QEMU（串口落盘，150s 上限）
$PY test/boot/device_auth_stub.py "$OUT" >"$OUT/stub.log" 2>&1 &
STUB_PID=$!
trap 'kill $STUB_PID 2>/dev/null' EXIT
sleep 1
timeout 150 "$QEMU" -M esp32s3 -m 8M -drive file="$IMG",if=mtd,format=raw -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none -serial "file:$LOG" >/dev/null 2>&1
kill $STUB_PID 2>/dev/null

[ -f "$OUT/capture.jsonl" ] || { echo "FAIL: stub 未捕获任何请求（设备未达 stub？）"; exit 1; }

# 4) 判定
$PY - "$OUT" "$LOG" << 'PYEOF'
import json, sys, re

out_dir, serial_log = sys.argv[1], sys.argv[2]
recs = [json.loads(l) for l in open(f"{out_dir}/capture.jsonl")]

otas = [r for r in recs if r["kind"] == "ota"]
todays = [r for r in recs if r["kind"] == "today"]
downloads = [r for r in recs if r["kind"] == "download"]
if not otas:
    print("FAIL: 设备未发起 OTA 请求"); sys.exit(1)

ota_mac = otas[0]["headers"].get("Device-Id", "")
ota_auth = otas[0]["headers"].get("Authorization", "")
assert ota_mac, "OTA 请求缺 Device-Id"

# stub 签发口径与 core/auth.py AuthManager 一致（client_id|device_id|ts 的 HMAC）
import base64, hashlib, hmac, time
def sign(mac, ts):
    content = f"{mac}|{mac}|{ts}"
    return base64.urlsafe_b64encode(
        hmac.new(b"it-auth-stub-secret", content.encode(), hashlib.sha256).digest()
    ).decode().rstrip("=")

ok = False
for r in todays:
    auth = r["headers"].get("Authorization", "")
    mac = r["headers"].get("Device-Id", "")
    m = re.match(r"Bearer (.+)\.(\d+)$", auth)
    if not m:
        continue
    sig, ts = m.group(1), int(m.group(2))
    if r["headers"].get("Client-Id", "") == mac and mac and \
       hmac.compare_digest(sig, sign(mac, ts)) and mac == ota_mac:
        ok = True
        break
if not ok:
    print(f"FAIL: today 请求未携带与 OTA 同源的设备凭证头（ota_mac={ota_mac}）")
    for r in todays:
        print("  today headers:", json.dumps(r["headers"], ensure_ascii=False))
    sys.exit(1)

serial = open(serial_log, "rb").read().decode("utf-8", "ignore")
if re.search(r"rst:|panic|Guru Meditation|abort\(\)", serial.split("MONITOR")[0]):
    # 排除正常启动首行 reset reason（QEMU 每次启动都有 rst: 行）——只抓 panic/abort
    if re.search(r"Guru Meditation|abort\(\)|panic", serial):
        print("FAIL: 设备运行期出现 panic/abort"); sys.exit(1)

restarts = len(re.findall(r"boot: ESP-ROM", serial))
if restarts > 2:
    print(f"FAIL: 重启环（{restarts} 次启动）"); sys.exit(1)

print(f"PASS: today 携带同源设备凭证（Device-Id={ota_mac}）；"
      f"ota={len(otas)} today={len(todays)} download={len(downloads)}；启动 {restarts} 次、无 panic")
sys.exit(0)
PYEOF

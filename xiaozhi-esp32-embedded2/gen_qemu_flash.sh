#!/bin/bash
# 生成 QEMU flash 镜像，并把 assets(littlefs) 分区预格式化进镜像/flash_args，
# 彻底消除首次启动的 "Corrupted dir pair -> formatting" 噪声。
#
# 根因：IDE 的「启动 QEMU」每次都用 @build/flash_args 重新 merge 一份 qemu_flash.bin，
# 而默认 flash_args 不含 assets 分区的镜像（littlefs 运行时靠 format_if_mount_failed
# 生成），于是 assets 永远是 0xFF 未格式化 -> 必报 Corrupted dir pair。
#
# 本脚本（确定性、无需跑 QEMU）：
#   1) 用 host 端 littlefs 生成器离线烤出 build/assets.bin（几何与运行时一致）；
#   2) 校验 flash_args 已含 assets 行（由 CMake 的 esptool_py_flash_to_partition 注册，
#      偏移按分区表自动计算——partitions.csv 的 assets Offset 为空即自动分配，静态推导不可靠）；
#   3) 合成 build/qemu_flash.bin（bootloader+parttable+app+assets，pad 4MB），
#      供 run_qemu_5557.sh（--flash-file）复用，资产跨重启保留。
#
# 用法：每次 idf.py build 之后跑一次 ./gen_qemu_flash.sh，再点 IDE「启动 QEMU」
#       （或 ./run_qemu_5557.sh）。
set -e

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"   # 工程根 = 本脚本所在目录（不写死绝对路径）
# 构建目录可用环境变量 BUILD 覆盖（AI 验证用独立目录，避免覆盖用户 build/）；默认行为不变。
BUILD=${BUILD:-$PROJ/build}
export BUILD                 # 供下方子 shell 内 cd 回构建目录（flash_args 内为相对路径）
# PART_OFFSET 不写死：在步骤 2 从 partitions.csv 动态推导（见下）——ota 调整后 assets 偏移会变，
# 写死值曾与 CMake 注册的现行偏移失配，导致 flash_args 出现两行 assets、merge-bin overlap 失败。
ASSETS_BIN=$BUILD/assets.bin

cd "$PROJ"
# ⚠ 不要在本脚本里直接 `source activate_idf_v6.0.2.sh`：该脚本内部会 **exec 替换当前 shell**，
# 导致本脚本 source 之后的命令**全部不再执行**（表现为"静默无输出、镜像未更新"）。
# 需要 IDF 环境（esptool / python）的命令一律放到**子 shell** 内「边激活边执行」（见文末 merge-bin）。

# 0) 确保固件已构建（flash_args 存在）
#    FROM_CMAKE=1：由 idf.py build 的 CMake 钩子调用，处于构建中不可再递归 idf.py build，
#    缺失即视为构建顺序异常（依赖已保证 flash_args 先于本脚本生成），直接报错退出。
if [ ! -f "$BUILD/flash_args" ]; then
  if [ -z "$FROM_CMAKE" ]; then
    echo "[gen] flash_args 缺失，先构建固件..."
    idf.py build
  else
    echo "[gen] CMake 模式下 flash_args 缺失（构建顺序异常），请先完整执行 idf.py build"
    exit 1
  fi
fi

# 1) 解析选中板与 assets 几何（无论是否跳过生成都需，供步骤 2 几何校验）
#    几何从**当前选中板**的分区表推导（禁止写死板名）：选中板与工程根 CMake 同口径
#    （XIAOZHI_BOARD 环境变量优先，否则解析 CMakeLists.txt 的 set(BOARD "...")）。曾写死
#    board_qemu 导致在 moe 板构建时用错 assets 大小（qemu 0x9E0000 vs moe 0x800000），
#    镜像超 16MB flash、QEMU 报 Drive size error 拒载（2026-10-25 教训）。
BOARD_SEL="${XIAOZHI_BOARD:-$(sed -n 's/.*set[[:space:]]*(BOARD[[:space:]]*"\([^"]*\)".*/\1/p' "$PROJ/CMakeLists.txt" | head -1)}"
PARTITIONS_CSV="$PROJ/components/board_${BOARD_SEL}/partitions.csv"
if [ ! -f "$PARTITIONS_CSV" ]; then
  echo "[gen] 找不到选中板分区表：board=${BOARD_SEL:-<空>}，期望存在 ${PARTITIONS_CSV}"
  echo "[gen] 请核对 CMakeLists.txt 的 BOARD 或 XIAOZHI_BOARD 环境变量"
  exit 1
fi
echo "[gen] 选中板 = ${BOARD_SEL}（分区表 ${PARTITIONS_CSV}）"
ASSETS_SIZE=$(awk -F',' '$1=="assets" {gsub(/[ \t\r]/, "", $5); print $5}' "$PARTITIONS_CSV")
case "$ASSETS_SIZE" in
  0x*|0X*) ASSETS_SIZE=$((ASSETS_SIZE)) ;;
  *[Kk])   ASSETS_SIZE=$(( ${ASSETS_SIZE%[Kk]} * 1024 )) ;;
  *[Mm])   ASSETS_SIZE=$(( ${ASSETS_SIZE%[Mm]} * 1024 * 1024 )) ;;
esac
if [ -z "$ASSETS_SIZE" ]; then
  echo "[gen] 无法从分区表解析 assets 大小，请检查 ${PARTITIONS_CSV}"
  exit 1
fi

# 1b) 生成（或复用）assets.bin
#     SKIP_ASSETS=1：由 idf.py build 的 CMake 钩子调用，assets.bin 已由 build 内的
#     assets_img target 预生成（几何与分区表一致），跳过以免重复烤制。
#     工具与镜像均由 idf.py build 产出（build/mkstorageimg），源码树不再含
#     build.sh 与预编译二进制。
if [ -n "$SKIP_ASSETS" ]; then
  echo "[gen] SKIP_ASSETS=1：复用既有的 $ASSETS_BIN（由 build 的 assets_img target 预生成）"
else
  MKTOOL_BIN="$BUILD/mkstorageimg"
  if [ ! -x "$MKTOOL_BIN" ]; then
    if [ -n "$FROM_CMAKE" ]; then
      echo "[gen] CMake 模式下 build/mkstorageimg 缺失（构建顺序异常），请先完整执行 idf.py build"
      exit 1
    fi
    echo "[gen] 未找到 build/mkstorageimg，先执行 idf.py build ..."
    idf.py build
  fi
  echo "[gen] 生成 assets.bin（离线 littlefs，工具来自 build/）..."
  "$MKTOOL_BIN" --size "$ASSETS_SIZE" --src "$PROJ/main/assets" "$ASSETS_BIN"
fi

# 2) 校验 flash_args 已含 assets 行（由 CMake 注册，偏移按分区表自动计算）。
#    2026-10-22 前此处按写死偏移（0x860000）追加一行，与 CMake 注册行重复导致 merge-bin
#    overlap 失败、镜像静默不更新（旧镜像被当成新固件测试过——教训）。现只校验不注入。
if ! grep -q ' assets\.bin$' "$BUILD/flash_args"; then
  echo "[gen] flash_args 缺少 assets 行（CMake 注册异常？请重新 idf.py build 后重试）"
  exit 1
fi
echo "[gen] flash_args 已含 assets 分区（CMake 注册，偏移自动计算，IDE 启动 QEMU 直接挂载）"

# 几何越界防线（2026-10-25 补，L3 精神）：flash_args 的 assets 偏移 + 分区表大小不得超过
# flash 容量——超出时 merge 出的镜像被 QEMU 拒载（Drive size error），且此前无校验、
# 静默超界把启动链路测试卡成「启动即退无输出」。
ASSETS_OFF=$(awk '{for(i=1;i<=NF;i++) if($i=="assets.bin") print $(i-1)}' "$BUILD/flash_args" | head -1)
FLASH_SIZE=$(sed -n 's/.*--flash-size[= ]\([0-9]\+\)MB.*/\1/p' "$BUILD/flash_args" | head -1)
if [ -n "$ASSETS_OFF" ] && [ -n "$FLASH_SIZE" ]; then
  ASSETS_OFF_BYTES=$((ASSETS_OFF))
  FLASH_BYTES=$((FLASH_SIZE * 1024 * 1024))
  if [ $((ASSETS_OFF_BYTES + ASSETS_SIZE)) -gt "$FLASH_BYTES" ]; then
    echo "[gen] assets 几何越界：offset=$(printf '0x%X' "$ASSETS_OFF_BYTES") + size=$(printf '0x%X' "$ASSETS_SIZE") > flash ${FLASH_SIZE}MB"
    echo "[gen] 请核对 ${PARTITIONS_CSV} 与选中板 Flash 容量的一致性"
    exit 1
  fi
  echo "[gen] 几何校验通过：assets 结束 $(printf '0x%X' $((ASSETS_OFF_BYTES + ASSETS_SIZE))) <= flash ${FLASH_SIZE}MB"
fi

# 3) 合成持久化镜像（与 idf.py qemu 内部 merge 一致，但带上 storage）
echo "[gen] merge-bin -> $BUILD/qemu_flash.bin"
# flash_args 内是**相对路径**（bootloader/… / partition_table/…），故必须在 $BUILD 目录内执行；
# 在项目根执行会报 "directory: 'bootloader/bootloader.bin'" 且**不更新镜像**（跑的还是旧固件）。
# 注意：activate 脚本会 exec 替换当前 shell 并可能改变工作目录，故在子 shell 内**再 cd 一次**
# $BUILD（flash_args 内的 bootloader/… 为相对路径，必须在 build 目录内执行）。
# pad-to-size 须与 sdkconfig 的 Flash 容量一致（2026-09-26 起 QEMU 对齐 175c 用 16MB）。
(cd "$BUILD" && bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; cd "$BUILD"; exec python3 -m esptool --chip=esp32s3 merge-bin --output=qemu_flash.bin --pad-to-size=16MB @flash_args')

echo "[gen] 就绪："
echo "   - $BUILD/qemu_flash.bin（含已格式化 assets，供 run_qemu_5557.sh）"
echo "   - $BUILD/flash_args 已含 assets（IDE「启动 QEMU」直接干净挂载）"

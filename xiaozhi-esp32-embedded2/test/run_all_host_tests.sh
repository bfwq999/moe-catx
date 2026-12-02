#!/bin/bash
# 统一 host 单元测试入口（全量跑 L1 纯逻辑层）——反补 2026-10-25「DeliverPcm 变异体滞留」事故。
#
# 事故背景：test/<module>/ 下各 host 工程彼此独立（各自 cmake 工程），仓库既无统一 runner 也无 CI，
# "跑单测"退化为纯手工、可整体跳过的动作。某次重构把**故意写坏**的变异体
#（const int written = 0;  // 变异：模拟"样本没被写出"）留在生产代码里，
# 而配套单测 test/codec/test_deliver_pcm.cc 从未被执行过 → 不出声回归直达用户侧。
#
# 本脚本把"跑单测"从"人自觉"变成**单一命令 + 机器可核验退出码 + 报告产物**：
#   - 遍历 test/*/ 下所有独立 host 工程（有 CMakeLists.txt，排除 boot/）；
#   - 逐个 configure/build/ctest，单模块失败不中断其余模块；
#   - 报告落 build/test_reports/<module>.xml（ctest --output-junit）+ 终端汇总表；
#   - 任一模块测试失败或编译失败 ⇒ 退出码非 0（供 implement / converge 当门禁用）。
#
# 用法：
#   ./test/run_all_host_tests.sh                 # 全量
#   ./test/run_all_host_tests.sh codec message   # 仅跑指定模块
#
# 注意：
#   ① host 层**不需要**激活 IDF 环境（各工程 CMakeLists 内已有 IDF_PATH 回退）；
#      不得在本脚本内 source activate_idf_v6.0.2.sh（它会 exec 替换当前 shell）。
#   ② 本脚本只覆盖 L1 纯逻辑层；L2 启动链路 / L3 配置一致性 / L4 静态检查 / L5 宿主侧
#      走 test/boot/ 下各自的脚本（部分需起 QEMU，耗时较长，不并入本 runner）。
set -u

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TEST_DIR="$PROJ/test"
BUILD_ROOT="$PROJ/build/host_tests"
REPORT_DIR="$PROJ/build/test_reports"

mkdir -p "$BUILD_ROOT" "$REPORT_DIR"

# 选模块：命令行给了就只跑这些；否则跑全部含 CMakeLists.txt 的子目录（排除 boot/）
if [ "$#" -gt 0 ]; then
  MODULES="$*"
else
  MODULES=$(for d in "$TEST_DIR"/*/; do
    m="$(basename "$d")"
    [ "$m" = "boot" ] && continue
    [ -f "$d/CMakeLists.txt" ] && echo "$m"
  done)
fi

# ctest --output-junit 需 CMake ≥ 3.21；老版本退回普通 ctest（无 junit 产物）
JUNIT_ARG=()
if ctest --help 2>/dev/null | grep -q -- "--output-junit"; then
  JUNIT_ARG=(--output-junit)
else
  echo "[warn] 当前 ctest 不支持 --output-junit，本次不产出 junit 报告"
fi

FAILED=""
BUILD_ERR=""
PASSED=""
TOTAL=0

for m in $MODULES; do
  src="$TEST_DIR/$m"
  if [ ! -f "$src/CMakeLists.txt" ]; then
    echo "[skip] $m：非 host 工程（无 CMakeLists.txt）"
    continue
  fi
  bld="$BUILD_ROOT/$m"
  TOTAL=$((TOTAL + 1))
  echo "=== [host-test] $m ==="

  if ! cmake -S "$src" -B "$bld" >"$REPORT_DIR/$m.configure.log" 2>&1; then
    echo "[FAIL] $m：cmake configure 失败（$REPORT_DIR/$m.configure.log）"
    BUILD_ERR="$BUILD_ERR $m"
    continue
  fi
  if ! cmake --build "$bld" -j"$(nproc)" >"$REPORT_DIR/$m.build.log" 2>&1; then
    echo "[FAIL] $m：编译失败（$REPORT_DIR/$m.build.log）"
    BUILD_ERR="$BUILD_ERR $m"
    continue
  fi

  if [ "${#JUNIT_ARG[@]}" -gt 0 ]; then
    ctest --test-dir "$bld" --output-on-failure "${JUNIT_ARG[@]}" "$REPORT_DIR/$m.xml" \
      >"$REPORT_DIR/$m.ctest.log" 2>&1
  else
    ctest --test-dir "$bld" --output-on-failure >"$REPORT_DIR/$m.ctest.log" 2>&1
  fi
  if [ $? -eq 0 ]; then
    echo "[ OK ] $m"
    PASSED="$PASSED $m"
  else
    echo "[FAIL] $m：ctest 未全绿（$REPORT_DIR/$m.ctest.log）"
    FAILED="$FAILED $m"
  fi
done

echo
echo "==================== host 单测汇总 ===================="
echo "总计模块: $TOTAL"
echo "通过    : $PASSED"
[ -n "$FAILED" ]    && echo "测试失败: $FAILED"
[ -n "$BUILD_ERR" ] && echo "编译失败: $BUILD_ERR"
echo "报告目录: $REPORT_DIR"
echo "======================================================"

if [ -n "$FAILED" ] || [ -n "$BUILD_ERR" ]; then
  exit 1
fi
exit 0

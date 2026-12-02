#!/usr/bin/env python3
"""specs/qemu 自检脚本（REQ-1 / REQ-2 / REQ-6 / REQ-7 / REQ-8）。

逐项 PASS / FAIL，全部通过退出 0，任一失败退出 1。

检查项：
  C1  spec 五件套就位 + specs/specs/specs.md 已登记 qemu（子工程 embedded2）
  C3  design.md §2 知识库 QEMU-ISSUE-n ≥ 5 条，每条含「现象 / 根因 / 方案 / 反例 / 状态」五小节
  C4  端口纪律：spec 内出现的 5555 / 5557 仅属豁免（参数基线配置值 / 纪律描述文字）
  C5  REPL 归属板级：实现文件在 components/board_qemu/，且板级目录不引用 main/ 头
  C6  REPL 可开关：Kconfig 含 BOARD_QEMU_CONSOLE_REPL（默认 y），实现以该宏条件编译
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

# 本脚本位于 specs/qemu/artifacts/ → parents: [0]=artifacts [1]=qemu [2]=specs [3]=仓库根
ROOT = Path(__file__).resolve().parents[3]
SPEC = ROOT / "specs" / "qemu"
EMBEDDED2 = ROOT / "xiaozhi-esp32-embedded2"
BOARD_QEMU = EMBEDDED2 / "components" / "board_qemu"

# 端口纪律豁免：配置基线里 tcp::5555/5557 是用户侧固定端口的**配置值**，以及纪律描述文字。
PORT_EXEMPT_PAT = re.compile(
    r"tcp::(5555|5557)"          # 配置值本身
    r"|5555\s*[（(]monitor"       # 说明性文字
    r"|禁止|严禁|避开|豁免|用户侧|日常端口|端口纪律"
)

results: list[tuple[str, bool, str]] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    results.append((name, ok, detail))


def read(path: Path) -> str:
    return path.read_text(encoding="utf-8") if path.is_file() else ""


def check_spec_files() -> None:
    need = ["requirements.md", "design.md", "spec.md", "tasks.md", ".loop-state.json"]
    missing = [f for f in need if not (SPEC / f).is_file()]
    check("C1-1 spec 五件套", not missing, f"缺失: {missing}" if missing else "齐全")

    readme = read(ROOT / "specs" / "specs" / "specs.md")
    ok = "| qemu |" in readme and "embedded2" in readme
    check("C1-2 索引登记 qemu(embedded2)", ok, "" if ok else "specs/specs/specs.md 未登记 qemu")


def check_knowledge_base() -> None:
    design = read(SPEC / "design.md")
    if not design:
        check("C3 知识库条目", False, "design.md 不存在")
        return

    issues = re.findall(r"###\s*QEMU-ISSUE-(\d+)｜(.+)", design)
    if len(issues) < 5:
        check("C3-1 知识库条数 ≥ 5", False, f"仅 {len(issues)} 条")
    else:
        check("C3-1 知识库条数 ≥ 5", True, f"{len(issues)} 条")

    # 按条目切块，逐条校验五小节
    blocks = re.split(r"\n###\s*QEMU-ISSUE-", design)[1:]
    required = ["现象", "根因", "方案", "反例", "状态"]
    bad: list[str] = []
    for blk in blocks:
        title = blk.split("\n", 1)[0][:28]
        miss = [k for k in required if f"- {k}" not in blk and f"{k}：" not in blk]
        if miss:
            bad.append(f"{title} 缺 {miss}")
    check("C3-2 每条含五小节", not bad, "; ".join(bad) if bad else "齐全")


def check_port_discipline() -> None:
    violations: list[str] = []
    for md in sorted(SPEC.glob("*.md")):
        for lineno, line in enumerate(md.read_text(encoding="utf-8").splitlines(), 1):
            if "5555" not in line and "5557" not in line:
                continue
            if PORT_EXEMPT_PAT.search(line):
                continue
            violations.append(f"{md.name}:{lineno}: {line.strip()[:80]}")
    check("C4 端口纪律（仅豁免命中）", not violations, "\n     ".join(violations))


def check_board_ownership() -> None:
    hdr = BOARD_QEMU / "include" / "qemu_console_repl.h"
    impl = BOARD_QEMU / "qemu_console_repl.cc"
    check("C5-1 REPL 头文件/实现在位", hdr.is_file() and impl.is_file(),
          "" if hdr.is_file() and impl.is_file() else f"{hdr} / {impl}")

    bad: list[str] = []
    for f in BOARD_QEMU.rglob("*.cc"):
        for lineno, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
            if re.search(r'#include\s+"(application|app_events|main/|\.\./main)', line):
                bad.append(f"{f.name}:{lineno}: {line.strip()}")
    for f in BOARD_QEMU.rglob("*.h"):
        for lineno, line in enumerate(f.read_text(encoding="utf-8").splitlines(), 1):
            if re.search(r'#include\s+"(application|app_events|main/|\.\./main)', line):
                bad.append(f"{f.name}:{lineno}: {line.strip()}")
    check("C5-2 板级不依赖 main/", not bad, "; ".join(bad) if bad else "无 main/ 依赖")


def check_switch() -> None:
    kconfig = read(BOARD_QEMU / "Kconfig")
    ok = "BOARD_QEMU_CONSOLE_REPL" in kconfig
    check("C6-1 Kconfig 开关在位", ok, "" if ok else "Kconfig 缺 BOARD_QEMU_CONSOLE_REPL")

    impl = read(BOARD_QEMU / "qemu_console_repl.cc")
    ok = "#ifdef CONFIG_BOARD_QEMU_CONSOLE_REPL" in impl
    check("C6-2 实现条件编译", ok, "" if ok else "未以 CONFIG_BOARD_QEMU_CONSOLE_REPL 条件编译")

    cmake = read(BOARD_QEMU / "CMakeLists.txt")
    ok = "qemu_console_repl.cc" in cmake and "console" in cmake
    check("C6-3 CMake 纳入源文件与 console 依赖", ok,
          "" if ok else "CMakeLists 未含 qemu_console_repl.cc / console")


def main() -> int:
    check_spec_files()
    check_knowledge_base()
    check_port_discipline()
    check_board_ownership()
    check_switch()

    failed = [n for n, ok, _ in results if not ok]
    for name, ok, detail in results:
        print(f"{'PASS' if ok else 'FAIL'}  {name}" + (f"  -> {detail}" if detail and not ok else ""))
    print(f"\nOVERALL {'PASS' if not failed else 'FAIL'}（{len(results) - len(failed)}/{len(results)}）")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

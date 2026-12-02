# 20261110_dh-resident-load — 交付报告

## 需求概述
数字人主题资源开机长驻装载 + 轻量交还（F-12 口径换代：懒展开+门禁右尺寸化后稳态占用 ≈2MB，"时钟皮肤与数字人不可同驻"前提失效）。

## 变更记录
- **F-CHA-02** ｜ 状态 `done` ｜ F-12 口径换代（开机长驻装载 + 轻量交还；AC-69 改写；新增 AC-98~100）
- **D-CHA-02** ｜ design.md §12（装载生命周期口径换代）
- **API-CHA-02** ｜ embedded2-api.md §3.4（开机预装载 + 轻量交还 API）
- **TC-CHA-02** ｜ IP-15 / IT-15 / 集成点矩阵（启动链新耦合点）

## 任务清单
| 任务 | 描述 | 状态 | 证据 |
|---|---|---|---|
| T29-1 | rig 清缓存 API（AC-99） | ✅ | host test_dh_resident 用例 1~3 |
| T29-2 | 轻量交还路径（AC-99） | ✅ | QEMU IT-15 断言②③ |
| T29-3 | 开机预装载接线（AC-98/AC-100） | ✅ | QEMU IT-15 断言①；L2 启动链路 20/20 |
| T29-4 | host 单测（AC-99） | ✅ | test/run_all_host_tests.sh digital_human 全绿 |
| T29-5 | QEMU IT-15 脚本（AC-98/99/100） | ✅ | run_dh_resident_it15.sh 退出码 0，5/5 断言 PASS |
| T29-6 | 回归与构建（AC-98/AC-100） | ✅ | host 全量 + L2 run_boot_test.sh 20/20 + idf.py build EXIT=0 |

## 验收标准覆盖
| AC | 描述 | 验证手段 | 状态 |
|---|---|---|---|
| AC-98 | 开机长驻装载先于首次接管完成 | QEMU IT-15 断言①② | ✅ PASS |
| AC-99 | 轻量交还：长驻保留、只清展开缓存、二次接管零装载 | host test_dh_resident + QEMU IT-15 断言③④ | ✅ PASS |
| AC-100 | 预装载失败不阻断启动、不污染后续装载 | L2 启动链路 20/20 + QEMU IT-15 断言⓪ | ✅ PASS |

## 集成点矩阵
| IP | 描述 | IT | 状态 |
|---|---|---|---|
| IP-15 | 启动链 ↔ 开机预装载 ↔ 轻量交还 ↔ 二次接管 | IT-15 | ✅ PASS（2026-11-10 实跑 5/5） |

## 验证证据
### Host 单测
```
test/run_all_host_tests.sh digital_human
[ OK ] digital_human
```

### L2 启动链路
```
test/boot/run_boot_test.sh
20/20 PASS（零 abort、零复位、主题加载、数字人就绪、REPL 接管/交还、首帧提交、静态断言全过）
```

### QEMU IT-15
```
REPL_PORT=5596 bash test/boot/run_dh_resident_it15.sh
PASS IT-15：开机长驻装载先于接管（时钟皮肤先行）、交还轻量保留长驻资源、二次接管零装载零重建、全程零 panic
5/5 断言 PASS
```

### 固件构建
```
idf.py build → Project build complete EXIT=0
qemu_flash.bin: 16MB
```

## 已知限制（SKIPPED(env)）
- 真机烧录复核（长驻 footprint / 最大连续块 / 低水位注入）：本环境无真机，不伪造 PASS
- 真机像素级验证（居中构图/边框/非黑/花屏）：QEMU 无图形消费者，待真机

## 代码位置
- 需求分支 `xiaozhi-esp32-digital-human` 已自动合并主干（`34fb590`），worktree 已清理；`loop-state.json` 的 `codeLocation.state=merged`
- 提交链：`f96e2fa` 实现 → `4494833` SPEC 回流 → `81b3877` 交付证据回填 → `34fb590` 合并 → `0950729` 收口

## 交付闸门状态
- AC 全覆盖：✅（AC-98/99/100 全覆盖）
- 集成点全覆盖：✅（IP-15/IT-15 已覆盖，集成点矩阵现状列已回填 PASS）
- 任务证据：✅（T29-1~T29-6 全附证据，快照见 `specs/specs/digital-human/review/review.md` 本需求分节）
- 一致性自检：✅（缺口四分类 0）
- **状态：已交付**（③ 阶段 C 归档完成；④ 代码审核 / ⑤ UAT 待人工执行）

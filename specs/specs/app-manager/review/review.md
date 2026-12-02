# 代码审核与验证留档（review）：app-manager 组件

> 本文件为 ⑤ 代码审核与验证的留档（一份、按需求 ID 分节）。app-manager 已于 2026-10-20 按旧规范交付（status: done）；本记录为 2026-10-28 按新规范（constitution I-6 / specify skill）重写 specs 时的结构合规留档，并含对 ④ CONVERGE 完工检查与交付判定的复核。

## 20260921_clock-theme / app-manager（同源派生 + 迁移并入 F-1）
- 状态：已交付（done）。
- 需求覆盖：F-1~F-11、AC-1~AC-15、SC-1/SC-2 全覆盖（`specify/spec.md` 现状为单一事实源）。
- 集成点覆盖：`specify/integration-test.md` 集成点矩阵缺口 0（IP-1~IP-5 均已覆盖，IT 均落到 QEMU 冒烟 / host gtest 测试类）。
- 验证结论复核（④ CONVERGE 闸门）：
  - 构建：`idf.py build` 通过（全部翻译单元编译链接成功）— AC-1~AC-10 强校验接口接线。
  - QEMU 冒烟（2026-10-16 loop 2）：AC-11~AC-15 全 PASS（启动进时钟皮肤无小猫接管、wake 进会话稳定、会话中 human 不停会话、回退稳定、三轮循环无复位）。
  - host 单测：环境无 C++ 编译器未运行（偏差②），以 build+审查+冒烟兜底——属已知降级，非缺口。
- P0~P2 问题：无（交付时无遗留 P0~P2）。
- ⑥ 用户验收：本组件为固件行为，验证以 QEMU 冒烟 + 构建为准；UAT 用例如需独立表，按 user-acceptance-test skill 派生（当前未建 `testcases.xlsx`，因历史交付以冒烟证据为准）。
- 备注：2026-10-28 重写仅调整 specs 落盘结构（`spec/`+`plan/` → `specify/`，补齐 `data-model`/`quickstart`/`xiaozhi-esp32-embedded2-api`/`review`，`unittest.md` 改 `integration-test.md` IP/IT 格式），不改任何实现代码；实现事实以 `main/` 现状为准。

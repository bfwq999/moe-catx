# 可运行端到端验证（quickstart）：app-manager 组件（xiaozhi-esp32-embedded2）

> 本组件端到端验证 = ESP-IDF 构建 + QEMU 真实固件冒烟（替代 host 单测，因本环境无 C++ 编译器，见 `design.md` 偏差②）。

## 前置（setup）
- 进入工程目录：`xiaozhi-esp32-embedded2/`（`idf.py` 必须在本目录执行）。
- 选板：默认 QEMU（`BOARD=qemu` 或 `XIAOZHI_BOARD=qemu`，见 `AGENTS.md` 选板机制 REQ-19）。
- 构建：`idf.py build`（QEMU 目标，`CONFIG_BOARD_TYPE_QEMU=y`）。预期：全部新增/改造翻译单元（`application.cc`/`clock_app.cc`/`xiaozhi_app.cc`/`app_manager.cc`）编译并链接成功，退出码 0。

## 运行验证（QEMU 冒烟，覆盖 AC-11~AC-15 / SC-2）
- 脚本：`specs/specs/app-manager/artifacts/qemu_smoke.py`（直启 `qemu-system-xtensa`，端口纪律见 `design.md` §8.4；日志从 QEMU stdio 文件 tail 收集）。
- 命令：
  - 单轮：`python3 specs/specs/app-manager/artifacts/qemu_smoke.py`（观测启动→钟面、wake→会话、回钟表）
  - 三轮循环：`python3 specs/specs/app-manager/artifacts/qemu_smoke.py --rounds 3`
- 预期（断言口径见 `integration-test.md` IT-4/IT-5）：
  - 启动：`主轴状态变化 Booting -> Clock` + `clock: 进入钟表态` + `clock_skin: 时钟皮肤就绪`；全程无 `[dhuman] 接管画面`；screendump 亮像素 > 200（AC-11）。
  - wake：`wake request` + `主轴状态变化 Clock -> AiChatting` + 会话启动；6s 内无 `StopChat=True`（AC-12）。
  - 会话中 `human happy`：`[dhuman] 接管画面` + `EXPRESSION ENTER E01 HAPPY`；无由接管引起的 `StopChat`（AC-13）。
  - 回退：`主轴状态变化 AiChatting -> Clock` + `进入钟表态` + `detection=on`（AC-12 收尾）。
  - 三轮循环：均完成、无 Guru Meditation/abort/重启、终态稳定钟表钟面（AC-15 / SC-2）。

## host 单测（AC-1~AC-10 逻辑，待环境具备）
- 载体：`specs/specs/app-manager/artifacts/app_manager_test.cc`（g++ + 桩 `esp_err` 验证 AppManager 三分支）。
- 命令（环境具备 g++ 后）：`g++ -std=c++17 artifacts/app_manager_test.cc -o /tmp/app_mgr_test && /tmp/app_mgr_test`。
- 当前状态：本环境无 C++ 编译器未运行，已用 `idf.py build` + 代码审查 + QEMU 冒烟兜底（`design.md` 偏差②）。

## 预期与判定
- 构建退出 0 且 QEMU 冒烟全绿 ⇒ 应用切换主链路与显示可见性/共存边界成立。
- 详细日志与历史验证结论见 `../tasks/tasks.md` 与 `.loop-state.json`。

# 任务清单：ambient-light（在途）

> 路径基准：`xiaozhi-esp32-embedded2/` 工程根；规格现状见 `../specify/`。

> 历史分节（20261106_split-device-settings 批 1+2+B3，T 编号曾用至 T13）已于 2026-11-07 交付归档清除，任务历史查 git 与 `specs/changes/20261106_split-device-settings/review/20261107_batch-b3-delivery-evidence.md`。

## 20261115_ambient-state-off 撤销氛围灯一级状态联动亮灯

本需求目标：氛围灯只跟表情走——会话切出主动灭 `(0,0,0)`、启动恢复不 push、会话态写入暂缓标注不补发、进会话补发表情色保留；清除 `ClearEmotion` 死代码；配套单测 / IT-2 / 表情联动测试断言同步改写。
本需求独立验证：`bash test/run_all_host_tests.sh ambient_light` 全绿（含改写后 AC-5 派生单测 + IT-2 + 表情联动用例）+ `idf.py build`（moe 板）退出码 0 + QEMU 组件级 UT（如有改动承载）随统一入口执行。

依赖顺序：T20/T21/T22（测试先行红）→ T23/T24（实现转绿）→ T25（全量验证）。

> 交付记录（2026-11-15）：T20~T25 全部完成——红阶段取证（单测 3 断言 + IT-2 4 断言失败落于新断言）→ 实现转绿（ambient_light 统一入口 4/4 全绿）→ host 全量对账（22 模块：20 绿 + clock 既有失败 + digital_human 既有 fixture 不同步，均非本轮引入）→ `idf.py build`（moe 板）EXIT=0。顺带修复既有接线缺陷：`test_ambient_light_light_it` 批 B3 交付时缺 `add_test`，IT-2 从未进统一入口统计（T20 轮补接线）。

- [x] T20 改写 AC-5 派生单测断言（先红）
  - 输入: 冻结口径（CHK-1=A 切出恰一次 `SetRgb(0,0,0)`、CHK-2 暂缓标注不补发、启动不 push、DEC-1 进会话补发表情色）；输出: `test/ambient_light/test_ambient_light_light.cc` 断言与新仲裁语义一致且实跑失败（旧实现）；不变量: 不删用例、不放宽断言、测试名带 AC 号；验收点: ↔ AC-5①②④⑤（切出灭灯 / 暂缓不补发 / 失败不重试 / 交错单决策序列 `{(1,1,1),(0,0,0),(3,3,3)}`）+ 新增启动恢复零下发断言；文件范围: 允许 `test/ambient_light/test_ambient_light_light.cc`，禁止改 `main/`；验证命令: `ctest --test-dir build/host_tests/ambient_light -R light --output-on-failure`（预期红）。
  - 依赖: 无
- [x] T21 改写 IT-2 集成断言（先红）
  - 输入: `integration-test.md` IP-2 冻结断言①~⑥；输出: `test/ambient_light/test_ambient_light_light_it.cc` IT2-2/IT2-3/IT2-5 断言改写（回空闲恰一次 `(0,0,0)`、启动恢复无任何下发、交错序列含 `(0,0,0)`）且实跑失败（旧实现）；不变量: 装配同构声明不降级（真实仲裁单点 + 下发桩序列）、断言条数不少于设计；验收点: ↔ IP-2 / IT-2 断言②③⑤；文件范围: 允许 `test/ambient_light/test_ambient_light_light_it.cc`；验证命令: 同 T20（预期红）。
  - 依赖: 无
- [x] T22 [P] 改写表情联动测试回落断言（先红）
  - 输入: AC-97 新口径（退出会话 → 灭 `(0,0,0)`，非回落用户色）；输出: `test/ambient_light/test_emoji_ambient_link.cc` `test_idle_falls_back` 切出断言改 `calls_==2` 且 `last_==(0,0,0)`；空闲态表情缓存 / 进会话补发断言保持；不变量: 纯 assert 风格与文件既有约定一致；验收点: ↔ AC-97（F-17 回链）；文件范围: 允许 `test/ambient_light/test_emoji_ambient_link.cc`；验证命令: 同 T20（预期红）。
  - 依赖: 无（与 T20/T21 文件不重叠）
- [x] T23 会话切出主动灭灯 + pending_ 退化（实现，转绿 T20/T21）
  - 输入: T20/T21 红用例；输出: `main/ambient_light/ambient_light_light.cc` `OnStateChanged` 切出分支改 `TryPush(Rgb{0,0,0})`（恰一次、无论成败不重试）、`pending_=false`（标注失效）；`OnAmbientWritten` 会话态仍置 `pending_` 并返回 `kHeldForStatus`（纯标注、无补发消费点）；不变量: 进会话补发表情色分支保留（DEC-1）；非会话态间切换零下发；线程模型不变（生产装配互斥串行化）；验收点: ↔ AC-5①⑤、T20/T21 转绿；文件范围: 允许 `main/ambient_light/ambient_light_light.cc`；验证命令: 同 T20（转绿）。
  - 依赖: T20, T21
- [x] T24 启动恢复不 push + ClearEmotion 死代码清理（实现，转绿 T22）
  - 输入: T20/T22 红用例；输出: `OnRestored` 只赋 `value_` 不下发、不置 `pending_`；删除 `ClearEmotion`（`.cc` 实现 + `.h` 声明 + 头注释按 F-CHA-09 口径改写——"只跟表情走"、`kHeldForStatus` 注释改"纯回执标注"）；不变量: 全工程无 `ClearEmotion` 残留引用（grep 为空）；验收点: ↔ AC-5③、T20/T22 转绿；文件范围: 允许 `main/ambient_light/ambient_light_light.cc`、`main/ambient_light/include/ambient_light_light.h`；验证命令: 同 T20 转绿 + `grep -rn ClearEmotion main/ test/`（空）。
  - 依赖: T20, T22, T23
- [x] T25 全量验证与交付闸门
  - 输入: T23/T24 完成后的代码；输出: `bash test/run_all_host_tests.sh`（全量）退出码 0 + `build/test_reports/` 本次 ambient_light 报告 + `idf.py build`（moe 板）退出码 0；不变量: 全量对账零新增失败（对照 master 基线）、不以日志当通过证据；验收点: ↔ AC-5 全分支 + IP-2 全断言 + 本需求独立验证出口；文件范围: 允许 `specs/specs/ambient-light/`（回填 loop-state lastVerify / integration-test 实跑记录），禁止改 `main/`；验证命令: `bash test/run_all_host_tests.sh` + `idf.py build`。
  - 依赖: T23, T24

可并行组：{T20, T21, T22}；依赖顺序：T20/T21/T22 → T23 → T24 → T25。

## 20261122_user-brightness-two-dimensions 亮灭与亮度两独立维度改写

本需求目标：用户澄清亮灭与亮度是两个方面——亮/灭与颜色由 chat 是否激活决定（表情色驱动 / 切出灭灯 / 启动恢复不亮，口径承袭 `20261115_ambient-state-off` 不变）；氛围灯写入只更新亮度幅值系数（三分量最大值）、不参与亮灭不触发点灯（废止"会话态写入暂缓标注不补发"，`kHeldForStatus` / `pending_` 链整体废止，新增 `kNotLit`="not-lit"）；表情联动色按用户亮度幅值等比缩放（`ScaleToBrightness` 峰值对齐），会话中调亮度立即按新亮度重发当前表情色（改亮度不改颜色）；启动恢复同时恢复亮度幅值（恢复值全零回落满幅 255）。
本需求独立验证：ambient_light 统一入口（ctest 5 目标：`test_ambient_light` / `test_ambient_light_light` / `test_ambient_light_setting_it` / `test_ambient_light_light_it` / `test_emoji_ambient_link`）全绿 + `idf.py build`（moe 板）退出码 0。

依赖顺序：T26/T27（测试先行改写）→ T28（实现转绿）→ T29（全量验证）。

> 交付记录（2026-11-22）：T26~T29 全部完成——三个测试文件（`test_ambient_light_light.cc` / `test_emoji_ambient_link.cc` / `test_ambient_light_light_it.cc`）按两维度语义改写（新增亮度缩放用例）+ `test_ambient_light_setting_it.cc` 回执标注断言改 `not-lit` → 实现转绿（`ambient_light_light.h/.cc` 仲裁器两维度化：`OnAmbientWritten` 亮度系数 + 会话中表情活跃重发缩放色 / `ScaleToBrightness` / 回执四态 `applied/not-lit/no-lamp/failed` / `pending_` 成员删除；`xiaozhi_app.cc/.h` 注释与回执文案同步）→ ambient_light 统一入口 5/5 全绿 → `idf.py build`（moe 板）EXIT=0。服务端 `ai_settings_fetch.py` 尾注正则天然兼容 `not-lit`（仅注释枚举更新），移动端零改动。

- [x] T26 改写 AC-5 派生单测与表情联动测试断言（先改）
  - 输入: 冻结口径（`F-CHA-10` 两维度：写入零下发 `not-lit` / 会话中表情活跃重发缩放表情色 / 表情色按用户亮度缩放 / 回执四态）；输出: `test/ambient_light/test_ambient_light_light.cc` + `test/emoji_ambient_link.cc`（新增 `test_emotion_scaled_by_user_brightness` 缩放用例）；不变量: 断言不放宽、测试名带 AC 号、`SessionOccupied` 判定表不变；验收点: ↔ AC-5①②④⑥ + AC-96（缩放）；文件范围: `test/ambient_light/`；验证命令: ctest ambient_light。
  - 依赖: 无
- [x] T27 改写 IT-2 / IT-1 集成断言（先改）
  - 输入: `integration-test.md` IP-2 两维度断言①~⑥；输出: `test_ambient_light_light_it.cc` 装配类补 `EntryPushEmotion` 入口、断言①~⑥改写 + `test_ambient_light_setting_it.cc` 回执标注改 `not-lit`；不变量: 装配同构声明不降级（真实仲裁单点 + 下发桩序列）、断言条数不少于设计；验收点: ↔ IP-2 / IT-2 断言①~⑥；文件范围: `test/ambient_light/`；验证命令: ctest ambient_light。
  - 依赖: 无
- [x] T28 仲裁器两维度化（实现，转绿 T26/T27）
  - 输入: T26/T27 断言；输出: `main/ambient_light/ambient_light_light.h/.cc`（`OnAmbientWritten` 两维度化 / `ScaleToBrightness` / 回执四态 / `pending_` 删除）+ `main/xiaozhi/xiaozhi_app.cc/.h` 注释与回执文案同步；不变量: 亮灭维度口径不变（切出灭 `(0,0,0)` / 启动恢复不亮 / 非会话态切换零下发）、单写入者互斥不变；验收点: ↔ AC-5①~⑥、T26/T27 转绿；文件范围: `main/ambient_light/`、`main/xiaozhi/`；验证命令: ctest ambient_light。
  - 依赖: T26, T27
- [x] T29 全量验证与交付闸门
  - 输入: T28 完成后的代码；输出: ambient_light 统一入口 5/5 全绿 + `idf.py build`（moe 板）EXIT=0 + 服务端注释枚举同步；不变量: 服务端解析链零改判（尾注正则天然兼容）、移动端零改动；验收点: ↔ AC-5 全分支 + IP-2 全断言 + 本需求独立验证出口；文件范围: `main/`、`test/`、`xiaozhi-esp32-server/core/providers/tools/device_mcp/ai_settings_fetch.py`（仅注释）；验证命令: ctest ambient_light + idf.py build。
  - 依赖: T28

可并行组：{T26, T27}；依赖顺序：T26/T27 → T28 → T29。

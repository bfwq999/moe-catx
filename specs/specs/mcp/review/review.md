# review.md — mcp 代码审核与验证留档（按需求 ID 分节）

> **测试追溯指针**：本留档中的 `TP-n` 与旧 `UT-n` 编号映射见 `../specify/integration-test.md` 末尾「旧 TP/UT → 新落点映射」表。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此；组件现状以 `specify/` 为准。命令判据见 `specify/quickstart.md`。

## 首轮：框架层 MCP Server + 协议处理（REQ-1~10，2026-10-17）
- **AI 初审**：`idf.py build` 退出码 0（V1）；host `test/mcp` ctest 7/7 PASS（V2，AC-2/4/5/6/7/8/10，断言指向响应 JSON 字段/错误码/isError，非过程日志）。AC-1 框架模块 + CMake/组件登记 grep 命中；AC-3 负向扫描（无自建连接/无全局 Application 回发）返回空；AC-8 Connected→Activate 调用点在位 + 未激活忽略用例。
- **偏差**：D1 订阅点位移——MCP 服务不自订阅、由应用层统一订阅 `mcp` 并转发（避免重复消费）；D2 serverInfo.name 由板级宏改固定 `"xiaozhi"`（框架不依赖 board）。均属落地方式，不改契约与 AC。
- **SKIPPED**：V3 `test/boot` SKIPPED(environment-flaky，WSL QEMU 易卡 boot/signal 11)；V4 AC-11 运行 SKIPPED(server-unreachable)。不判 FAIL、不伪造 PASS。

## 音量业务工具增量（REQ-11，2026-10-17）
- **AI 初审**：`idf.py build` 0（V6）；host `test/mcp` 8/8 PASS（V7，`test_set_volume_tool` 断言 list 含 0-100、call(150)→100 夹紧、call(30)→30、isError false）。框架层 SetVolume/ApplyVolume/kDefaultVolume + board_moe(写寄存器)/board_qemu(样本缩放) 落点 grep 命中；NVS `SetInt<int32_t>("volume")`/`GetInt` + `volume_restored_` 守卫在位。
- **SKIPPED**：V8 运行侧 SKIPPED(server-unreachable)。

## 清单随握手上报 + 服务端缓存增量（REQ-12~20，2026-10-18）VERIFY **PASS（条件项 SKIPPED）**
- **AI 初审**：设备侧 host `test/mcp` 1/1 ctest、10 用例全绿（V9，含 AC-13 同源 / AC-14 空/超限返回空）；服务端 `pytest tests/test_mcp_hello_tools.py` 11/11、全量 141 passed 不回归（V10，AC-15 缓存与覆写 / AC-16 跨连接复用与回退 / AC-18③ 纯函数双路径一致）；`idf.py build` 0 + 四项 host 回归（test/message、test/xiaozhi 2/2、test/digital_human 13/13、test/mcp）全绿（V11，AC-19）；L2 启动链路 10/12（V12）——2 项渲染 FAIL 与 2026-10-16 记录同一两项、git diff 核证与本轮零交集，判为既有数字人渲染遗留（非 MCP 引入），零 abort/零复位循环/单轮启动 PASS；AC-17 跨侧契约比对 PASS。
- **偏差**：D9-A 清除 `mcp_handler.py` 重复 MCPClient 死类（既有分叉修复，改单一导入使两路径口径共用有唯一落点）；D9-B 回退路径 pytest 替身补 config/headers + 事件循环让出（产品行为零变更）；D9-C `adopt_tools` 入口即归一化（与缓存 update 同纯函数，双路径逐字段一致）。
- **SKIPPED**：V13 QEMU 联调（hello 携带 mcp_tools、零 initialize/tools/list 往返）SKIPPED(server-unreachable)。
- **跨 spec**：hello 触发/承载/多源载荷注入归 transport REQ-17~22（其 AddHelloProvider 即本增量注入通道，已实现 done）；入口拍平归 xiaozhi-service REQ-48。本组件仅承载清单载荷语义与服务端受理。

## 20261020_mcp 结构迁移 + 实现对齐（2026-10-20）
- **AI 初审**：
  - 五件套齐套（plan/unittest.md/checklists + plan 六份含双后端 api + tasks + review + `.loop-state.json` + artifacts×2）；REQ-1~20 全量映射 F-1~F-7 + 跨功能基线；AC-1~19 原号零变更，补录 AC-20；TP-1~20 迁移新建回链 AC。
  - 对齐核实（代码为事实源）：REQ-1~20 **全部在码**（与 ota 有未落地项不同，本组件无未实现功能）；三处口径漂移按现码重述并记 xiaozhi-esp32-embedded2-api 偏差①/②/③——订阅点位移=D1、serverInfo 固定取值=D2、AC-10「零 ESP」判定重述为「门控段外无 ESP 依赖、host 可纯编译」；base64 本地实现=D 偏差④；服务端死类清除=D 偏差⑤。补录 AC-20（信封/通知/缺参健壮，现码 `ParseMessage`/`DoToolCall` 已落地、旧 AC-7 未承载本组）。
  - artifact 陈旧点（serverInfo 示例值、未注册工具文案示例）列观察项、不改判据（偏差⑤观察项）。
  - 状态口径：旧 requirements/spec frontmatter 与 `.loop-state.json` 一致为 done，**无自相矛盾**（区别于 ota）；迁移据实保留 done，并明确 done 指「机制 + host/pytest 双门禁收敛」，运行级/L2 条件项 SKIPPED 不计 FAIL（checklist DEC-1）。
- **不产新执行结果**：本轮为规格资产迁移，**未执行**任何 idf.py build / ctest / pytest；历史轮 PASS/PARTIAL/SKIPPED 照旧文件留档如实迁移。悬空引用核查：跨组件引用改指 `specs/specs/transport/`、`specs/specs/xiaozhi-service/`（后者已迁移、前者并行迁移中预指新路径）；artifacts 两文件复制至本组件后核实存在。
- **遗留（转 tasks 未闭环节）**：V-RT 运行级联调补跑、V-L2 既有渲染遗留（非 MCP）、热变更上报时机增量、AC-20 host 用例穷尽候选。
- **人工终审**：待用户复核本迁移（结构变更 + 口径对齐；除 AC-10 判定重述、订阅/取值漂移按现码对齐外，需求语义无变更，REQ-1~20 全落地属实）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射（F-1~F-7 / AC-1~20 / REQ-1~20 / TP-1~20 编号全部未变）。

- 旧→新映射：
  - `spec/spec.md` → `specify/spec.md`（正文原样、status: done 原值保留；路径/名称引用改写 25 处）
  - `spec/checklists.md` + `plan/checklist.md` → `specify/checklists.md`（合并：CHK 四节 + DEC-1~3 + 已闭环决策摘要；无新增待答项；改写 9 处）
  - `plan/plan.md` → `specify/design.md`（原文迁入，宪法符合性结论行保留；改写 6 处：双 db-schema 回链、分文件清单改名、偏差③/变更记录 api 全名）
  - `plan/data-model.md` → `specify/data-model.md`（原样迁入；改写 1 处）
  - `plan/quickstart.md` → `specify/quickstart.md`（命令一字未改；改写 3 处，均指针对接）
  - `plan/unittest.md` → `specify/integration-test.md`（按 IP-1~4/IT-1~4 改写；旧 TP-1~20/UT-1~20 一一映射固化为末表；承接版「待细化」的 U-n/UT 登记由「单元测试自 AC 就地派生」口径退役，豁免 4 项入其「本期不做与执行策略」表）
  - `plan/embedded2-api.md` → `specify/xiaozhi-esp32-embedded2-api.md`（改名迁入，前缀=子工程目录全名；改写 2 处）
  - `plan/xiaozhi-esp32-server-api.md` → `specify/xiaozhi-esp32-server-api.md`（已是全名，同名迁入；改写 1 处）
  - `tasks/tasks.md`、`review/review.md`：正文不动，仅同步活指针与 api 名（各 4/5 处），文末追加 20261028_specs-rewrite 节
  - `artifacts/` 两份报文样例原样保留；`.loop-state.json` 按剧本 §6 模板重写（status=done 同值，历史大块未带入）
- 核验结论：旧 spec/（2 份）+ plan/（7 份）共 9 份全部有落点；路径/名称引用改写合计 56 处（token 级：spec 25、design 6、data-model 1、quickstart 3、embedded2-api 2、server-api 1、checklists 9、tasks 4、review 5）；specify 与 tasks/review 无指向 `spec/`、`plan/` 的活引用（历史语境的变更记录除外，如 T21/T24 五件套记述）；`.loop-state.json` 可解析且 status=done 与 `specify/spec.md` 头部同值。
- 遗留：旧 `spec/`、`plan/` 目录本执行轮未删除（任务边界），**待主控删除**；运行级联调（AC-11/AC-12 运行侧/AC-19 冒烟/V13）与 L2 环境受限 SKIPPED 沿旧留档，非本次迁移引入。

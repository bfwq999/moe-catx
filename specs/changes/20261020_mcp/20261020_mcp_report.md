# MCP 服务完成报告（合并总工单 20261020_mcp）

> 本文件聚合 4 个需求/增轮的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/mcp/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。历史轮 PASS/PARTIAL/SKIPPED 为旧文件留档事实照迁；2026-10-20 迁移轮不执行构建/门禁、不产新执行结果。

## 20261017_mcp

#### [specify→implement] 2026-10-17 首轮（VERIFY V-1/V-2：AC-1~8、10 全 PASS）

- **实现**：从老 embedded `mcp_server.*` 提炼、抽取为框架层独立模块 `components/framework/mcp/`（`mcp_server.{h,cc}` 单例 + `mcp_tool.{h,cc}` 工具模型，板级无关、仅依赖框架 MessageChannel）；`ParseMessage` 路由 initialize/tools/list/tools/call，响应回带 id、未知方法/未注册工具 ReplyError、回调异常 host 段 try/catch 转 isError；tools/call 经 FreeRTOS worker 异步执行（`SetExecutor` 抽象）脱离 WS 收数任务；`Activate`/`Deactivate` 可服务态进出、未激活忽略消息。新建 `test/mcp/` host 纯逻辑 Unity ctest（7 用例）。框架 CMake SRCS/INCLUDE/cjson + `idf_component.yml` espressif/cjson + `PRIV_REQUIRES esp_app_format`。应用层 `main/xiaozhi` 装配：`kConnected`→Activate、断开→Deactivate、Init 注册示例工具。
- **验证**：`idf.py build` 0（V1）；host ctest 7/7 PASS（V2，AC-2/4/5/6/7/8/10）；AC-1/3/8 结构 grep 命中 + AC-3 负向解耦扫描空。
- **偏差**：D1 订阅点位移——`mcp` 订阅由应用层统一承担并转发 `OnMcpMessage`，服务不自订阅（避免重复消费），回发经 `SetupEspTransport` 绑 `MessageChannel::Send("mcp")`；D2 serverInfo.name 由板级宏改固定 `"xiaozhi"`、version 取 `esp_app_get_description()->version`。
- **SKIPPED**：V3 `test/boot` SKIPPED(environment-flaky)、V4 AC-11 运行 SKIPPED(server-unreachable)，不判 FAIL、不伪造 PASS。

## 20261017_mcp-volume

#### [implement] 2026-10-17 音量工具轮（VERIFY：AC-12 结构/构建/host PASS，运行 SKIPPED）

- **实现**：框架层 `CodecDevice` 增 `SetVolume`(0-100 夹紧 + 调 `ApplyVolume`)/`volume()`/`kDefaultVolume=60`/`virtual ApplyVolume()`；`board_moe` 落 `esp_codec_dev_set_out_vol`（写 ES8311 寄存器）、`board_qemu` 落 `out_volume_scale_` 样本缩放；`main/xiaozhi::RegisterMcpTools` 注册 `device.set_volume`（回调 `SetVolume` + NVS `SetInt<int32_t>("volume")` + 返回实际音量，codec 未就绪返回错误文本），`EnsureCodec` 首次从 NVS 恢复一次（`volume_restored_` 守卫）；`test_set_volume_tool` 断言 list 含 0-100、call(150)→100 夹紧、call(30)→30、isError false。
- **验证**：`idf.py build` 0（V6）；host `test/mcp` 8/8 PASS（V7）；V8 运行侧 SKIPPED(server-unreachable)。

## 20261018_mcp-hello-tools

#### [implement] 2026-10-18 清单上报 + 服务端缓存轮（VERIFY：PASS，条件项 SKIPPED）

- **实现（设备侧）**：`mcp_server.{h,cc}` 加 `kHelloToolsMaxJsonBytes=3072` 与 `SerializeToolsJson()`（与 `GetToolsList` 共用 `tool->to_json()` 渲染保证同源，空注册/超限返回空串）；`Activate` 内 `MessageChannel::AddHelloProvider`（产出 `{"mcp_tools":[...]}` 或空串）、`Deactivate` 内 `RemoveHelloProvider(token)`。
- **实现（服务端）**：新增 `device_mcp/mcp_tool_cache.py`（`DeviceMcpToolCache` 进程内单例/锁/get/update/clear + 纯函数 `normalize_reported_tools`）；`mcp_client.py` MCPClient 加 `adopt_tools`（入口即归一化 + 批量 + 描述替换私有方法共用 + set_ready）；`helloHandle.handleHelloMessage` 三分支（上报⇒更新缓存+adopt；空且缓存命中⇒adopt 缓存；空且无缓存⇒既有 initialize），key=`device_id or session_id`。
- **验证**：V9 host `test/mcp` 1/1 ctest、10 用例全绿（含 AC-13 同源 / AC-14 空/超限）；V10 服务端 `pytest tests/test_mcp_hello_tools.py` 11/11 + 全量 141 passed 不回归（AC-15/16/18）；V11 build 0 + test/message、test/xiaozhi 2/2、test/digital_human 13/13、test/mcp 不回归（AC-19）；V12 L2 10/12（2 项数字人渲染 FAIL 为既有遗留、与本轮零交集）；AC-17 跨侧契约比对 PASS；V13 运行 SKIPPED(server-unreachable)。
- **偏差**：D9-A 清除 `mcp_handler.py` 重复 MCPClient 死类、改单一导入（既有分叉修复，使两路径口径共用有唯一落点）；D9-B 回退路径 pytest 替身补 config/headers + 事件循环让出（产品行为零变更）；D9-C `adopt_tools` 入口即归一化（双路径逐字段一致）。
- **跨 spec**：hello 触发/承载/多源载荷注入归 transport REQ-17~22（其 AddHelloProvider 即本增量通道，已实现 done）；入口拍平归 xiaozhi-service REQ-48。
- **说明**：本轮把组件状态置 done——指 REQ-12~20 增量收敛（机制 + 双门禁），运行级为条件项 SKIPPED。

## 20261020_mcp 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS，不执行构建/门禁）

- **交付**：旧四文件（`specs/mcp/` requirements/spec/design/tasks + `.loop-state.json` + `artifacts/`×2）→ 聚合根五件套 `specs/specs/mcp/`（spec：F-1~F-7 + 跨功能基线 + 工程约束 + P-1/P-2 + 验证状态汇总；unittest TP-1~20；checklists；plan 六份：plan.md/data-model.md/embedded2-api.md/xiaozhi-esp32-server-api.md/quickstart.md/checklist.md；tasks T1~T24 + 未闭环；review 四节归档；`.loop-state.json` 迁移轮）+ 本合并总工单 + `artifacts/` 两份样例复制。
- **对齐修正**（代码为事实源，逐项 grep/read 核实 REQ-1~20 全在码，无未落地功能项）：AC-10「零 ESP」判定按现码重述为「ESP 符号全在 `#ifdef` 门控段、host 可纯编译」（偏差③，不改号/行为）；订阅点位移（D1→偏差①）、serverInfo 固定取值（D2→偏差②）、base64 本地实现（偏差④）、服务端重复 MCPClient 死类清除（D9-A→偏差⑤）既有偏差续记归位；artifact 样例陈旧点（serverInfo 示例、未注册文案示例）列观察项。
- **补录**：入参/信封健壮性（非 2.0/缺字段/通知忽略、缺必填实参报错）现码已落地、旧 AC-7 未承载本组 → 新 AC-20 + TP-12（沿 ota AC-16~18 方式向后新增）。
- **编号纪律**：REQ→F 映射表置 spec.md 开头；AC-1~19 原号零变更、新增 AC-20；正文按能力域 F-n 重切、AC 就近挂载；F 正文与 AC 判定句只写可观测结果，实现符号单点真源在 plan、命令只在 quickstart。
- **验证**：本轮为规格资产迁移，**未执行** idf.py build/ctest/pytest，不产新执行结果；历史 PASS/PARTIAL/SKIPPED 照旧留档迁移。状态口径：旧三处 frontmatter（requirements/spec）+ loop-state 一致为 done、**无自相矛盾**（区别于 ota done vs implementing 冲突），据实保留 done 并明确含义（机制 + 双门禁收敛；运行级/L2 条件项 SKIPPED 不计 FAIL）。
- **硬约束遵守**：仅新建 `specs/specs/mcp/**` 与 `specs/changes/20261020_mcp/**`；未编辑 `specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md`、旧 `specs/mcp/`、其他组件目录；跨组件引用改指 `specs/specs/transport/`、`specs/specs/xiaozhi-service/`（transport 并行迁移中预指新路径）。旧目录删除与索引更新由主会话收口。
- **遗留（转 tasks 未闭环）**：V-RT 运行级联调补跑（服务端可达 + 空闲 QEMU）、V-L2 既有数字人渲染遗留（非 MCP）、热变更上报时机增量（REQ-16 后续）、AC-20 host 用例穷尽候选。

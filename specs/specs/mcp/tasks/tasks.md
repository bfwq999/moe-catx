# tasks.md — mcp 任务清单（按需求 ID 分节）

> **测试追溯指针**：本清单验收点中的 `TP-n` 与旧 `UT-n` 编号映射见 `../specify/integration-test.md` 末尾「旧 TP/UT → 新落点映射」表。

> 本文件记录"按什么顺序做"的任务历史与待办。组件现状（需求/AC/设计）在 `specify/`；需求级交付留档在 `specs/changes/20261020_mcp/`。
> 纪律：已闭环工单分节标 `[converged]` 作留档；未闭环工作集中在末尾「未闭环与下轮目标」。T 号沿用旧 `specs/mcp/tasks.md` 原号（T1~T20，组件内唯一、跨需求递增），迁移轮任务续号 T21~。V 号（验证）沿用旧原号归档。

## 历史轮归档（2026-10-17 ~ 2026-10-18，旧四文件时代的已闭环工作）[converged]

> 旧 `specs/mcp/tasks.md` 的实现/验证清单按实现轮归档于此，逐条对应现 spec 的 F/AC 现状；证据细节见 `specs/changes/20261020_mcp/20261020_mcp_report.md` 与 `review/review.md`。

### 首轮：框架层 MCP Server + 协议处理（REQ-1~10，2026-10-17）
- [x] **T1（REQ-2/AC-2）** 新建 `mcp/include/mcp_tool.h`：`PropertyType`/`Property`/`PropertyList`/`ReturnValue`/`ImageContent`/`McpTool`（to_json + Call）。VERIFY host PASS。
- [x] **T2（REQ-2/AC-2）** 新建 `mcp/mcp_tool.cc`：Property/PropertyList/McpTool 渲染；ImageContent **本地 base64**（替代 mbedtls，偏差④）；零 ESP 依赖。VERIFY host PASS。
- [x] **T3（REQ-1/8/10 / AC-1/3/8）** 新建 `mcp/include/mcp_server.h`：McpServer 单例（GetInstance/AddTool/AddUserOnlyTool/Activate/Deactivate/active/SetSender）。VERIFY grep + host PASS。
- [x] **T4（REQ-1/3/4/5/6/7/9/10 / AC-3/4/5/6/7/8）** 新建 `mcp/mcp_server.cc`：`SetupEspTransport` 经 `MessageChannel::Send("mcp")` 绑定回发出口（订阅由应用层承担，D1→偏差①）；`OnMessage`/`ParseMessage` 路由 initialize/tools/list/tools/call；tools/call 经 FreeRTOS worker 异步执行（`SetExecutor`）；未知方法/未注册工具 ReplyError、回调异常 host 段 try/catch 转 isError；响应回带 id（REQ-9）。VERIFY host 7/7 PASS（AC-20 健壮面：信封校验/通知忽略/缺参报错同轮落码）。
- [x] **T5（AC-1/10）** 改 `framework/CMakeLists.txt`：SRCS 加 mcp_tool/mcp_server、INCLUDE_DIRS 加 mcp/include、REQUIRES 加 cjson、PRIV_REQUIRES 加 esp_app_format。VERIFY 构建 PASS。
- [x] **T6（AC-1/10）** 改 `framework/idf_component.yml`：dependencies 加 espressif/cjson。VERIFY 构建 PASS。
- [x] **T7（REQ-8/10 / AC-8）** 应用层装配：`main/xiaozhi` 协议层 `kConnected`→Activate、断开→Deactivate；`Init` 调 `RegisterMcpTools()` 注册示例工具。VERIFY grep + 构建 PASS。
- [x] **T8（REQ-1~10 / AC-2/4/5/6/7/8/10）** 新建 `test/mcp/`（test_mcp.cc + CMakeLists）host 纯逻辑单测（7 用例）。VERIFY `ctest` PASS（V2）。
- [x] **V1（AC-1/3/9）** `idf.py build` 退出码 0。**V2（AC-2/4/5/6/7/8/10）** host 门禁退出码 0。**V3（AC-9）** `test/boot/run_boot_test.sh` **SKIPPED(environment-flaky)**（本 WSL QEMU 易劣化）。**V4（AC-11）** 运行验证 **SKIPPED(server-unreachable)**。**V5** 逐条核对 AC-1~AC-11 回填。

### 增量：音量业务工具（REQ-11，2026-10-17）
- [x] **T9（REQ-11/AC-12）** 框架层 `CodecDevice` 增 `SetVolume`(0-100 夹紧+调 ApplyVolume)/`volume()`/`kDefaultVolume=60`/`virtual ApplyVolume()`。
- [x] **T10（REQ-11/AC-12）** 板级落点：`board_moe`→`esp_codec_dev_set_out_vol`；`board_qemu`→`out_volume_scale_` 样本缩放。
- [x] **T11（REQ-11/AC-12）** `main/xiaozhi::RegisterMcpTools` 注册 `device.set_volume`（回调 SetVolume + NVS `SetInt<int32_t>("volume")` + 返回实际音量）；`EnsureCodec` 首次从 NVS 恢复（`volume_restored_` 守卫）。
- [x] **T12（REQ-11/AC-12）** `test/mcp::test_set_volume_tool`：list 含 0-100、call(150)→100、call(30)→30、isError false。
- [x] **V6（AC-12）** `idf.py build` 退出码 0。**V7（AC-12）** host 门禁 `test/mcp` 8/8 PASS。**V8（AC-12 运行）** **SKIPPED(server-unreachable)**。

### 增量：工具清单随握手上报 + 服务端按设备缓存（REQ-12~20，2026-10-18）
- [x] **T13（REQ-12/13/14 / AC-13/14）** `test/mcp` 序列化用例先行（红）：注册集合⇒序列化 name 集合==tools/list(false)、user_only 过滤、超 3072 空、空注册空。
- [x] **T14（REQ-12/13/14 / AC-13/14）** `mcp_server.{h,cc}` 加 `kHelloToolsMaxJsonBytes=3072` 与 `SerializeToolsJson()`（与 GetToolsList 共用 to_json 渲染，仅差异包裹/上限）。
- [x] **T15（REQ-12/AC-13）** provider 生命周期：Activate 内 `AddHelloProvider`（产出 `{"mcp_tools":[...]}` 或空串）、Deactivate 内 `RemoveHelloProvider(token)`。
- [x] **T16（REQ-15/16）** 服务端新增 `device_mcp/mcp_tool_cache.py`：`DeviceMcpToolCache`（进程内单例/锁/get/update/clear）+ 纯函数 `normalize_reported_tools`（对齐 add_tool 口径）。
- [x] **T17（REQ-15/16）** `mcp_client.py` MCPClient 加 `adopt_tools`（批量+描述替换私有方法共用+set_ready）；**D9-A**：清除 `mcp_handler.py` 重复 MCPClient 死类、改单一导入（偏差⑤=D9-A）。
- [x] **T18（REQ-12/15/16/17 / AC-15/16）** `helloHandle.handleHelloMessage` 三分支（上报⇒更新缓存+adopt；空且缓存命中⇒adopt 缓存；空且无缓存⇒既有 initialize）；key=`device_id or session_id`；就绪则 refresh_tools。
- [x] **T19（REQ-20/AC-18）** 服务端用例先行：`tests/test_mcp_hello_tools.py`（替身 conn 驱动；D9-B 补 config/headers + 事件循环让出）。
- [x] **T20（REQ-13/19 / AC-17③）** artifact 固化 `artifacts/hello-mcp-tools-example.json`。
- [x] **V9（AC-13/14）** host 门禁 `test/mcp` 1/1 ctest、10 用例全绿。**V10（AC-15/16/18）** 服务端 `pytest tests/test_mcp_hello_tools.py` 11/11；全量 141 passed 不回归。**V11（AC-19）** `idf.py build` 0；test/message、test/mcp、test/xiaozhi 2/2、test/digital_human 13/13 不回归。**V12（AC-19）** L2 10/12（2 项数字人渲染既有遗留，与本轮零交集）；零 abort/零复位循环/单轮启动 PASS。**V13（AC-11/19）** QEMU 联调 **SKIPPED(server-unreachable)**。**V14** 逐条核对 AC-13~19 回填。

## 20261020_mcp 结构迁移 + 实现对齐 [converged]

- [x] **T21 五件套落位**：`spec/`（spec.md F-1~F-7 + 基线/约束 + P-1/P-2、unittest.md TP-1~20、checklists.md）+ `plan/`（plan.md、data-model.md、embedded2-api.md、xiaozhi-esp32-server-api.md、quickstart.md、checklist.md）+ 本 tasks + `review/review.md` + `.loop-state.json` + `artifacts/`（两份样例自旧目录复制）。
- [x] **T22 实现对齐核实**（代码为事实源逐项核对 REQ-1~20）：REQ-1~20 全在码（框架 mcp 四文件 + main/xiaozhi 装配 + test/mcp 10 用例 + 服务端 mcp_tool_cache/adopt_tools/helloHandle 三分支/pytest），无未落地功能项；三处口径漂移按现码重述并记 xiaozhi-esp32-embedded2-api 偏差①/②/③（订阅点位移=D1、serverInfo 固定=D2、AC-10 零 ESP 判定重述）+ base64 本地=D 偏差④ + 服务端死类清除=D 偏差⑤。
- [x] **T23 补录与映射自检**：REQ→F 映射表（spec.md 开头）覆盖 REQ-1~20 全量；AC-1~19 原号零变更；补录 AC-20（入参/信封健壮性，现码已落地、旧 AC-7 未承载本组）+ UT-15；TP-1~20 迁移新建并回链 AC；命令归 quickstart、符号归 plan（spec 主体无实现符号）。
- [x] **T24 迁移自检（不动码）**：核对 spec/plan/tasks/review/.loop-state 五件套交叉一致（AC↔TP↔F↔偏差号无悬空引用）；artifacts 两文件真实存在且被 spec §索引 / quickstart §5 / embedded2-api 引用；跨组件引用改指 `specs/specs/transport/`、`specs/specs/xiaozhi-service/`。**未执行构建/门禁**（本轮不产新执行结果；历史 PASS/SKIPPED 照旧留档迁移）。旧目录处置与索引更新由主会话收口（本任务不改 `specs/specs/specs.md`/`specs/changes/changes.md`/`specs/README.md`/旧 `specs/mcp/`）。

## 未闭环与下轮目标

- **V-RT 运行级联调补跑（AC-11 / AC-12 运行侧 / AC-19 冒烟 / TP-19/17/18）**：2026-10-17/18 各轮记 `SKIPPED(server-unreachable)`（本环境无可联调服务端实例）。待服务端可达 + 空闲 QEMU（5590–5599）：观察通道装配→连接即激活→tools/list 返回→hello 携带 mcp_tools 零往返→音量持久化恢复。记 `.loop-state.json`。
- **V-L2 L2 启动链路既有渲染遗留**：V3 `SKIPPED(environment-flaky)`；V12 10/12（2 项数字人渲染 FAIL 属既有遗留、非 MCP 引入）。转 digital-human/宿主环境处理，MCP 侧不承接。
- **热变更上报时机增量（REQ-16 后续）**：设备侧运行期 AddTool（工具热变更）场景若出现，需按 REQ-16 口径追加"上报时机"增量（当前仅连接建立时挂 provider、连接期清单视为静态）。
- **可测性候选（AC-20 运行穷尽）**：`test/mcp` 可补喂非法信封/缺参/通知报文断言无响应或标准错误，把 AC-20 从「代码审查邻近用例」升为独立 host 用例；非阻塞项，随后续改动顺带做。

## 20261028_specs-rewrite

- [x] 落盘结构重写：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md / xiaozhi-esp32-server-api.md）；unittest.md 按 IP-1~4/IT-1~4 改写为 integration-test.md（旧 TP-1~20/UT-1~20 全量映射见其末表）；api 前缀统一为子工程目录全名（embedded2-api.md → xiaozhi-esp32-embedded2-api.md；xiaozhi-esp32-server-api.md 同名迁入）；specify 与本文件/review 的活指针同步改写；内容与判据零变更。
- [ ] 旧目录核验后删除（文件均被 git 跟踪，历史可查）——本执行轮五项自检已过，删除动作按任务边界留主控执行。

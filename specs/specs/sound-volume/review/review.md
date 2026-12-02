# 代码审核与验证留档：sound-volume（声音大小设置）
> 一份 review.md、按需求 ID 分节；随组件长期保留、交付不清除。全文纯文本列表、不用表格。

## 20261106_split-device-settings 设备三数值设置拆分
- 需求/PR：20261106_split-device-settings（批 1 设备端 2026-11-06 交付 + 批 2 服务端增量 2026-11-07 交付）；本组件批 2 diff：`core/providers/tools/device_mcp/volume_fetch.py`（新增）、`core/providers/tools/device_mcp/__init__.py`（导出）、`tests/test_device_volume_fetch.py`（新增）
- 覆盖：`specify/spec.md` AC-1~AC-8（AC-8 为批 2 新增）· 冻结契约 `specify/xiaozhi-esp32-server-api.md` API-0~3 / `xiaozhi-esp32-embedded2-api.md` C-0~C-2 · `integration-test.md` IP-1/IT-1、IP-2/IT-2 · `xiaozhi-esp32-server/AGENTS.md`（异步优先/日志 loguru bind/迁移前向-only/插件机制等工程特有条款；本工程无「跨工程基线 CB-n」小节）
- **评审人**：
- **日期**：

### 1. AI 初审问题与人工裁决（逐条块，只列有问题项）

#### Q1 [P3·联调一致性] API-1 契约未登记封装的 keyword-only `timeout` 形参
- 关联：`specify/xiaozhi-esp32-server-api.md` API-1「签名语义：入参为设备连接上下文（conn 与其 mcp_client）」· IT-2 断言③「超时（等待超时路径触发）⇒ TimeoutError」
- 证据：`core/providers/tools/device_mcp/volume_fetch.py:24-27`（`*, timeout: int = 30`）；`tests/test_device_volume_fetch.py:131`（`timeout=0.05` 触发既有超时路径）
- 背景：API-1 签名语义只写了 conn 与 mcp_client 两个入参；IT-2 断言③又要求「等待超时路径触发」可测——`call_mcp_tool` 默认 30s，不可控时长则该断言要么等 30s、要么测不到生产路径。
- 代码现状：封装增加 keyword-only `timeout` 形参透传既有 `call_mcp_tool`，默认 30 沿用既有口径，不新增超时策略；按契约调用方只传 conn/mcp_client 不受影响。
- 为何是问题：实现与冻结契约字面存在一处未登记的形参偏差；若不补记，后续按 API-1 字面实现的调用方/复核者会误判为契约违反。
- AI 建议：属 SPEC 工件表述缺口——在 API-1 补一行「keyword-only timeout 透传既有 30s 默认，仅为测试可控触发超时路径」（语义不变、非契约变更）；若人认为不应有此形参则打回改实现（删除后 IT-2③ 需另行设计触发手段）。
- **评审结论**：

#### Q2 [P3·联调一致性] 封装以 sanitize 名 `device_get_volume` 调用，与 API-1 字面 `"device.get_volume"` 不一致
- 关联：`specify/xiaozhi-esp32-server-api.md` API-1「经既有 call_mcp_tool(conn, mcp_client, "device.get_volume", "{}") 下发」＋同一 API-1 失败语义「工具不存在 ⇒ 异常上抛（既有 ValueError）」
- 证据：`core/providers/tools/device_mcp/volume_fetch.py:19-22`（VOLUME_TOOL_NAME = "device_get_volume" 及口径注释）；`core/providers/tools/device_mcp/mcp_handler.py:465-466`（has_tool 按客户端 sanitize 键检索）；`tests/test_device_volume_fetch.py:105-108`（帧断言 params.name == "device.get_volume"）
- 背景：`call_mcp_tool` 的 `has_tool` 按客户端内 sanitize 后的键检索（tools dict 键为 sanitize 名）；若按 API-1 字面传 `"device.get_volume"`，`has_tool` 恒 False，与 API-1 自己要求的「工具不存在 ⇒ ValueError」失败语义矛盾（该语义要求检索真实生效）。生产两口径：LLM 路径传 sanitize 名（has_tool 生效）、REST 内部路径传原名＋`skip_has_tool=True`（绕开检索）。
- 代码现状：封装取 LLM 路径口径——传 sanitize 名 `device_get_volume`，线帧经既有 `name_mapping` 映射回 `device.get_volume`；IT-2 断言①的下发帧捕获恰好守住了「映射回原名」这一跳。
- 为何是问题：API-1 契约字面与可实现的口径二选一未写清（传原名则必须 skip_has_tool、其「工具不存在」语义失效）；实现已按唯一自洽口径落地，但契约文档未澄清，属术语/口径漂移。
- AI 建议：属 SPEC 工件歧义——在 API-1 行为条目补注「调用经客户端 sanitize 别名（同 LLM 执行路径），线帧映射回 device.get_volume，has_tool 语义保持生效」；实现不变。
- **评审结论**：

- 覆盖声明：其余 AC-1~AC-7（批 1 设备端，测试函数 `test_AC1_*`~`test_AC7_*` 带号全命中）、AC-8 正常/异常三分支（`test_ac8_*` 10 例）、IP-1/IT-1 与 IP-2/IT-2 集成断言、编码规范（async/await、`logger.bind(tag=TAG)`、PEP8、注释风格与 `mcp_handler.py` 同构）、性能（单次 await、无循环/无缓存/既有 30s 超时）均已逐项核验通过、无问题。
- 覆盖度小结：无覆盖缺口（AC-1~AC-8 全部有带号测试可 `grep` 定位；IP-1/IP-2 均有在册 `*IT` 类且实跑通过）。

### 2. 功能验证（开发负责人）
- 本批为服务端内部能力（无界面、无 UI 变更），界面验证不涉及；设备端批 1 无界面改动（音量沿用既有扬声器链路）。
- **评审结论**：

### 3. 跟踪代码执行（动态核查 · AI 能跑的先跑并落结论+证据）
- **[AI ✓] 先红达成**：T-7 落地时 `pytest tests/test_device_volume_fetch.py -v` → collection 期 `ModuleNotFoundError: volume_fetch`（封装未实现即红）。
- **[AI ✓] IT-2 全绿**：实现后同命令 **10 passed**（Python 3.10.20 / pytest 9.1.1）：正常回执解析 80/帧结构精确断言、isError→RuntimeError、超时→TimeoutError（0.05s 触发既有 wait_for 路径）、解析失败参数化 5 例（"abc"/"-1"/"150"/""/缺 text）、零留存（get_session 计数 0 + open 计数 0 + 无残留 Future + 二次获取实时回传新值 30）。
- **[AI ✓] 零回归**：`pytest tests/test_mcp_hello_tools.py -v` **11 passed**（既有 MCP hello/缓存链路未受影响）。
- **[AI ✓] 全量**：`pytest tests`（除存量收集错误文件）**282 passed / 3 failed**；3 失败为存量与本批零交集（`test_db_migration` 期望版本集未随其他需求后续迁移更新 ×2、`test_clock_package_resolve` clock 域 ×1；另有 `test_clock_package_import` 存量收集错误被 `--ignore`）。
- 人工异议（仅当不认同上述执行结果时填）：

### 4. 合规检查（可用 grep/git/读文件客观判定的项，AI 已实跑并落 `[AI ✓]`+证据、不占人工位）
- **[AI ✓] 凭据未硬编码**：`grep -rnE "password|secret|token|api_key"` 于本批 3 文件 0 命中。
- **[AI ✓] 不阻塞事件循环**：`grep "\.block()|time\.sleep|requests\."` 于 volume_fetch.py 0 命中（全 async/await）。
- **[AI ✓] 零新增端点/表/迁移**：`grep "CREATE TABLE|ALTER TABLE|add_route|add_post|add_get"` 0 命中；本批未触碰 `sql/`、`models.py`、`core/api/**`。
- **[AI ✓] 敏感信息不留存**：AC-8③ 由 IT-2 断言⑤机器判定（DB/文件/缓存三计数 0），日志仅输出音量整数值、无敏感字段。
- 人工异议（仅当不认同某条 AI 判定时填，附 文件:行）：

### 5. 阶段 C 结果复核（AI 给推荐结论+证据+「怎么查」 · 人工据此独立核验后确认/否决，不轻信机器结论）
> 缺口四分类（有 gap 才登记）：阶段 C 判定 missing 0 / partial 0 / contradicts 0 / unrequested 0。

#### C1 AC 全覆盖 + 集成点全覆盖判定
- AI 推荐：属实——AC-1~7 由 embedded2 `test_AC1_*`~`test_AC7_*`（函数名带号）覆盖；AC-8 由 server `test_ac8_*` 10 例覆盖；IP-1 `VolumeSettingIT`（批 1 全绿）、IP-2 `TestDeviceVolumeFetchIT`（本次 10 passed）均回填 `integration-test.md` 矩阵。
- 证据：`grep -n "test_AC" xiaozhi-esp32-embedded2/test/sound_volume/*.cc`；`grep -rn "AC-8" xiaozhi-esp32-server/tests/test_device_volume_fetch.py`（8 处注释锚点 + 用例 ID）；`specs/specs/sound-volume/specify/integration-test.md` 矩阵两行现状均「已落」。
- 怎么查：打开 `integration-test.md` 看集成点矩阵缺口是否 0、IT-1/IT-2 承载锚点是否已回填类名；再 `grep -rn "class TestDeviceVolumeFetchIT\|test_ac8" xiaozhi-esp32-server/tests/test_device_volume_fetch.py` 确认类与用例存在；`grep -rn "test_AC1\|test_AC7" xiaozhi-esp32-embedded2/test/sound_volume/` 确认设备端带号用例。任一 AC 在实现/声明/端到端三处都找不到 → 误判。
- **评审结论**：

#### C2 缺口四分类（含 unrequested 判定）
- AI 推荐：成立——本批 diff 3 文件逐一回链：`volume_fetch.py`↔T-8/API-1、`__init__.py` 导出↔API-3 落点登记范围（`core/providers/tools/device_mcp/**` 允许）、`test_device_volume_fetch.py`↔T-7；无回链不到的多做项。Q1/Q2 两处契约字面偏差已按「登记待裁定」处理、未被机器静默放行（见上方问题块）。
- 怎么查：`git diff --stat -- xiaozhi-esp32-server/core/providers/tools/device_mcp/` 与 `git status --porcelain -- xiaozhi-esp32-server/tests/`（本批足迹仅 3 文件；git status 中其余 server 改动源自其他需求在途工作、不属本批）；逐文件对照 tasks.md 批 2 分节（证据快照 `specs/changes/20261106_split-device-settings/review/20261107_delivery-evidence.md`）。
- **评审结论**：

#### C3 交付闸门/交付物
- AI 推荐：成立——AC 全覆盖 ✓、集成点全覆盖 ✓、IT 全部落地且实跑通过 ✓（IT-2 10 passed、IT-1 批 1 全绿）、交付物齐备 ✓（业务代码 + 测试代码 + 接口契约 `xiaozhi-esp32-server-api.md` + quickstart/integration-test 回填）。④ P0–P2 关闭与 ⑤ UAT 为本节点/后置动作（真实跨端获取在「本期不做」表有升级条件）。
- 怎么查：本文件块 3 的 [AI ✓] 实跑记录 + `pytest tests/test_device_volume_fetch.py -v` 复跑；五件套现状 `specs/specs/sound-volume/specify/` 各份变更记录。
- **评审结论**：

#### C4 归档动作
- AI 推荐：一致——`changes.md` 本需求状态置「已交付（批 2 增量…）」与三组件 `tasks/tasks.md` 分节清除同步完成（2026-11-07）；删前证据快照落 `review/20261107_delivery-evidence.md`；三组件 loop-state 已删（sync 即删）。
- 怎么查：`specs/changes/changes.md` 第 65 行状态列；`ls specs/specs/{sound-volume,screen-brightness,ambient-light}/tasks/` 后打开 tasks.md 应无 `20261106_split-device-settings` 分节；`specs/changes/20261106_split-device-settings/review/` 应有证据快照。分节未清/状态未置/快照缺失任一 → 误判。
- **评审结论**：

### 6. 评审结论与关闭状态
- P0–P2 关闭：本批无 P0–P2 问题；Q1(P3)/Q2(P3) 待人工裁决（不阻断，P3 非门禁级）。
- **评审结论**（总结论由人签、随意填写，AI 不给“通过”）：

### 7. 规则回补（每条 P0–P2 关闭必附“是否沉淀”判定；落点：skill / AGENTS·docs（含 CB-n 基线小节）/ 本组件 specify/）
- 本批无 P0–P2，无强制沉淀项。候选（待人对 Q1/Q2 裁定后决定）：若裁定为 SPEC 工件漏洞 → 就地澄清 `specify/xiaozhi-esp32-server-api.md` API-1 两处表述（落点＝本组件 specify/，源自 Q1/Q2）；若认为是通用纪律（「契约中的调用示例须写明 sanitize 别名口径」）→ 登记 `specs/feedback/` 候选由用户挑选。
- 回补失效复查：本组件无历史 review.md（首轮建份），无从复查同类。

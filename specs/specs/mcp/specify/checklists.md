# 确认区（CHK 澄清 + DEC 决策）：mcp（固件侧 MCP Server）

> 门禁：SPEC 设计出口卡点前，本组件所有 CHK/DEC 均已闭环、答复已回写 spec/design 各份且无待答项（当前状态 done；运行级联调条件项 SKIPPED 属环境限制、非需求歧义；过程查 git 与 `specs/changes/20261020_mcp/`）。

## 历史已闭环汇总（无待答项）

### 20261017_mcp CHK：初版角色与范围（已闭环）

- 结论：① **角色**=固件为 MCP Server（暴露本地工具、云端经通道调用），不做 Client；② **原语范围**=仅 Tools（initialize/tools/list/tools/call），不做 Resources/Prompts/Sampling、不做服务端主动 notifications；③ **对接方式**=复用既有消息通道 `mcp` 类型消息，不自建连接、不重复实现传输/信封层；④ **激活时机**=传输 Connected 即注册/进入可服务态，不等 hello 声明、不依赖 hello 能力字段。均已回写 `./spec.md` F-1/F-2/F-3 与工程约束。

### 20261017_mcp CHK：音量工具增量（已闭环）

- 结论：将 `device.set_volume` 作为「机制→业务工具」范本纳入本 spec（其余业务工具非目标）；参数整型 0-100、默认 60、**越界自动夹紧而非忽略**（固件禁异常口径）、持久化键 `volume`、重启仅恢复一次。已回写 `./spec.md` F-5/AC-12 与 `./xiaozhi-esp32-embedded2-api.md`。

### 20261018_mcp CHK：清单随握手上报（已闭环）

- 结论：① **边界切分**=hello 触发时机/承载/信封归 `specs/specs/transport/`（REQ-17~22 多源载荷注入），本组件只管工具清单载荷语义与服务端受理；② **缓存范围**=进程内内存、按设备标识缓存、服务重启失效由下次连接重新取得、**不落库**（`specs/specs/db-schema/` 不介入，用户拍板）；③ **兼容口径**=两侧成对演进、单侧升级不断联（REQ-19）；④ **验收方式**=设备侧并入既有 host 门禁、服务端侧并入既有 pytest 门禁，禁止人工看日志（REQ-20）。均已回写 `./spec.md` F-6/F-7 与跨功能基线。

### 20261020_mcp 结构迁移 + 实现对齐（CHK + DEC 已闭环）

- 核查结论（CHK）：来源=旧四文件结构 → 聚合根五件套迁移，按当前实现重新对齐——仅组织重切（REQ→F 映射表见 `./spec.md` 开头）与实现符号分层下沉（判据路径/符号真源归 specify 设计份）。AC-1~19 编号全保留，补录 AC-20（入参/信封健壮性，有既有落码行为支撑）；REQ-1~20 逐项在码核实，**无未落地功能项**（与 ota F-5「未落地保留」不同，本组件旧 `status: done` 与现码一致）。
- **DEC-1 REQ-1~20 落地性核实与状态口径**：裁定 **status=done 属实保留**——done 仅指「机制 + host/pytest 双门禁收敛」；运行级联调（AC-11/AC-12 运行侧/AC-19 冒烟/V13）因服务端不可达记 SKIPPED、L2 因宿主环境记 SKIPPED/PARTIAL，条件项不计 FAIL；旧三处 frontmatter 与 `.loop-state.json` 一致为 done，无自相矛盾。结论回写：`./spec.md` status 头 + 验证状态汇总表、`.loop-state.json`。
- **DEC-2 AC-10「零 ESP」判定口径**：旧文 `grep esp_log 返回空`，现码 `mcp_server.cc` 门控段内含 `esp_log.h`（未使用）。裁定：**按现码重述**为「ESP 符号全在 `#ifdef ESP_PLATFORM` 门控段、门控段外无 ESP 依赖、host 可纯编译 + ctest 退出码 0」（偏差③），AC 号与行为不变，判据命令归 quickstart §3。**不选**「改回真删 esp_log include」（属实现微调、非迁移范围）。
- **DEC-3 订阅点/取值/文案漂移处置**：订阅由应用层统一转发（D1）、serverInfo.name 固定 xiaozhi（D2）、错误文案与样例陈旧——均为既有偏差，迁移仅在 `./xiaozhi-esp32-embedded2-api.md` §1/§4、`./xiaozhi-esp32-server-api.md` §4 偏差段续记对齐、不重开需求；样例陈旧列观察项不动 AC。**不选**「本次迁移改码」或「改样例措辞」（越范围）。

### 已闭环决策摘要（历史留档，非待答项）

- **角色与原语范围**（2026-10-17 澄清）：固件=MCP Server、仅 Tools；不做 Client、不做 Resources/Prompts/Sampling、不做服务端主动 notifications。
- **激活不等 hello**（2026-10-17 澄清）：传输 Connected 即注册/进入可服务态，MCP 可用性不依赖 hello 能力声明。
- **越界夹紧而非忽略、无异常**（2026-10-17，REQ-11）：固件禁异常，音量与整数参数越界一律夹紧到边界。
- **清单随握手上报 + 进程内缓存**（2026-10-18 用户拍板）：工具清单属连接期静态信息，设备随 hello 一次上报、服务端按 device_id 进程内缓存跨连接复用、每次覆写；**缓存不落库**（`specs/specs/db-schema/` 不介入）；未携带清单回退既有 tools/list。
- **边界切分**（2026-10-18）：hello 触发时机/承载/信封归 transport REQ-17~22（其多源载荷注入即本增量通道）、入口拍平归 xiaozhi-service REQ-48；本组件只管 mcp_tools 载荷语义与服务端受理，两侧不重复定义同一字段。
- **服务端重复 MCPClient 死类清除**（2026-10-18，D9-A）：`mcp_handler.py` 副本删除、改单一导入，属既有分叉修复。

# 集成测试设计：mcp（跨单元集成点 · 现状）

> **20261028_specs-rewrite 注记**：自 plan/unittest.md 改写为跨单元集成测试设计（IP-n/IT-n）；旧 TP-n/UT-n 编号保留映射，见下。
> 宪法符合性：沿袭 design.md 门禁结论（通过）。命令判据与环境纪律一律见 `quickstart.md`，本份不复述。

## 1. 分工与边界

- **单元测试**：自 spec.md 各 AC 就地派生——设备侧 host `test/mcp` ctest 10 用例、服务端 `test_mcp_hello_tools.py` pytest，登记见 quickstart §1/§4；旧 unittest.md「承接版·待细化」的 U-n/UT 逐条登记就此退役，不再另立承接清单。
- **本份测什么**：跨单元集成点——应用层装配链、服务↔通道边界、hello 载荷↔服务端受理、音量工具跨层落点。
- **不测什么**：单元内逻辑（协议路由、缓存覆写语义、纯函数归一化等）归各 AC 的 host/pytest 用例；运行级联调（虚拟板 + 服务端可达）为条件项，见 §4 执行策略。
- **谁跑**：host/pytest/静态断言由改动者按 quickstart §1~§4 执行；运行级补跑待服务端可达后按 quickstart §6/§7（主控或人工）。

## 2. 集成点矩阵

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | 应用层装配（main/xiaozhi）↔ 框架 MCP 服务（framework/mcp） | 单例公开入口三点：注册（AddTool/AddUserOnlyTool）、激活（Connected→Activate / 断开→Deactivate）、转发（OnMcpMessage→OnMessage） | 已实现（AC-1/2/3/8） | IT-1 |
| IP-2 | 框架 MCP 服务 ↔ 消息通道（message，transport 契约） | `mcp` 类型回发出口（SetSender→MessageChannel::Send）+ hello provider 挂/卸（AddHelloProvider/RemoveHelloProvider） | 已实现（AC-3/8/13/14） | IT-2 |
| IP-3 | hello `mcp_tools` 载荷（设备产出）↔ 服务端受理（helloHandle 三分支/缓存/adopt） | hello 多源载荷注入（transport）+ 入口拍平（xiaozhi-service）+ 字段存在性协商 | 已实现（AC-13~18；运行级条件项） | IT-3 |
| IP-4 | 业务工具 device.set_volume 跨层落点 | main 注册 → framework codec 夹紧/默认值 → board_moe/board_qemu 硬件落点 → NVS `volume` 键 | 已实现（AC-12；运行侧条件项） | IT-4 |

## 3. 集成点设计（每个 IP 一节）

### IP-1 应用层装配 ↔ 框架 MCP 服务 ｜ P1 ｜ 静态断言 + host 用例（IT-1）
- 链路：应用层 `Init`→`RegisterMcpTools()` 注册工具（含范本）→ 传输 `kConnected`→`McpServer::Activate()`、断开→`Deactivate()`；通道收到 `mcp` 类型 → `OnMcpMessage` 转发 → `OnMessage`。
- 真实依赖：装配调用点在 `main/xiaozhi`（应用→框架方向）；服务侧无反向依赖（不自建连接、不回依全局 Application）。
- 断言（IT-1）：装配三点 grep（`kConnected|McpServer::GetInstance().Activate|OnMcpMessage|Subscribe("mcp")` 命中 main/xiaozhi）+ 框架模块/登记断言（TP-2/UT-1）+ 服务侧负向扫描为空（TP-3/UT-7）+ host 未激活忽略用例（TP-1 组内 `test_inactive_ignored`）；对应 AC-1/2/3/8。
- 为什么单元测试抓不到：服务单测以注入件自跑，证明不了应用层真的在 Connected 时序里完成注册→激活→转发装配，也证不了「连接建立即服务、不等 hello」的时序。

### IP-2 框架 MCP 服务 ↔ 消息通道（transport 契约） ｜ P1 ｜ 静态断言 + host 用例（IT-2）
- 链路：回发经 `MessageChannel::Send("mcp")`（ESP 段 `SetupEspTransport` 装配）；清单产出经 `AddHelloProvider(→{"mcp_tools":[…]} 或空串)` / `RemoveHelloProvider(token)` 随激活/断开挂卸。
- 真实依赖：通道层为另一组件的对外契约（transport 多源载荷注入 REQ-17~22）；本侧只消费其接口，不重复实现装订。
- 断言（IT-2）：回发符号正向命中 + 负向扫描（自建连接/全局回发）为空（TP-3/UT-7）+ provider 生命周期符号与通道侧抽象在位（TP-10/UT-12：Activate 挂 / Deactivate 卸 / 重连再挂，代码审查双锚）+ 序列化同源与超限缺席 host 用例（TP-7/UT-11、TP-11/UT-14：`test_serialize_tools_json*`）；对应 AC-3/8/13/14。
- 为什么单元测试抓不到：provider 挂/卸与通道组包时机是两个单元间的时序契约（Activate 完成后才组握手、组包时清单必就绪），单侧用例无法证；序列化与 tools/list 的同源同义也是跨接口约束。

### IP-3 hello `mcp_tools` 载荷 ↔ 服务端受理 ｜ P1 ｜ pytest + 契约比对（IT-3）
- 链路：设备 provider 产出 `mcp_tools` 数组（空/超限缺席）→ 通道装订 hello → 服务端入口拍平取字段 → 三分支（上报命中/缓存命中/回退 initialize）→ `adopt_tools` 就绪（零 initialize 往返）。
- 真实依赖：两侧跨子工程（embedded2 产出 / server 受理）；协商信号 = 字段存在性（非空数组采纳、缺失/空/非数组回退）。
- 断言（IT-3）：服务端 pytest 六项覆盖（TP-8/UT-3 上报⇒缓存+就绪+不发 initialize、覆写不残留；TP-9/UT-4 二次不带⇒adopt 缓存、全新设备⇒发 initialize、device-id 缺失回落 session_id；TP-14/UT-17 纯函数双路径一致；TP-15/UT-18 artifact 与 tools/list 元素字段集合一致）；对应 AC-13~18。
- 为什么单元测试抓不到：设备序列化与服务端受理分属两个工程，只有跨侧契约用例能证「同构同源 + 缺席回退不断联」；单侧单测各自绿不等于两侧字段口径一致。
- 运行级注记：TP-16/UT-19（QEMU 装配→激活→tools/list）、TP-18/UT-5（hello 携带清单零往返联调）为条件项，见 §4。

### IP-4 音量工具跨层落点 ｜ P1 ｜ 静态断言 + host 用例（IT-4）
- 链路：`main/xiaozhi` 注册 `device.set_volume`（int 0-100、默认 60）→ worker 执行 → framework `CodecDevice::SetVolume` 夹紧（存 `volume_` + 调板级 `ApplyVolume`）→ `board_moe`（写 ES8311 寄存器）或 `board_qemu`（样本缩放）→ NVS `volume` 写入 + `EnsureCodec` 启动恢复一次（`volume_restored_` 守卫）。
- 真实依赖：三层各持一段（main 装配 / framework 语义与夹紧 / board 硬件落点）+ storage 持久化。
- 断言（IT-4）：三层符号 grep（TP-6/UT-10：`device.set_volume`、`SetVolume|ApplyVolume|kDefaultVolume`、板级落点、NVS 读写与守卫）+ host 夹紧用例（150→100、30→30、isError false）；对应 AC-12。
- 为什么单元测试抓不到：host 用例只证服务侧夹紧语义，证不了「注册→framework→board→NVS」三层真的串成一条落点链、且重启恢复只发生一次。

## 4. 本期不做与执行策略

| 项 | 处置 | 理由 |
| --- | --- | --- |
| 运行级联调 TP-16/UT-19、TP-17/UT-20、TP-18/UT-5（QEMU+服务端：装配→激活→tools/list→hello 零往返→音量持久化恢复） | 条件项，沿历史留档 SKIPPED(server-unreachable)；待服务端可达 + 空闲 QEMU（5590–5599）按 quickstart §6 补跑 | 本环境无可联调服务端实例（2026-10-17/18 各轮如实留档，不判 FAIL） |
| L2 启动链路 TP-19/UT-2（12 项断言） | 沿留档 10/12：2 项数字人渲染 FAIL 属既有遗留（与本轮零交集），转 digital-human/宿主环境处理；环境劣化记 SKIPPED(environment-flaky)（quickstart §7；豁免记录沿旧清单） | provider 挂 Activate/Deactivate 不触碰启动链路 |
| 旧 unittest.md 承接版「待细化」的 U-n/UT 逐条登记与覆盖对账缺口 | 退役：单元测试自 spec.md 各 AC 就地派生（现码 10 host 用例 + pytest 用例已在 quickstart §1/§4 登记，即逐 AC 承载），不再维持第二份待细化清单 | 剧本 §2 迁移口径：unittest 改写为集成测试设计，避免双清单漂移；TP-12/UT-15 的 AC-20 穷尽用例保留为 tasks 可测性候选 |

## 5. 旧 TP/UT → 新落点映射（承接索引，编号不变）

> TP-1~20 与承接版 UT-1~20 一一对应（旧 unittest.md「原 TP」列）；映射于此固化，编号不再演进。

| 旧 TP | 承接 UT | 内容（一句话） | 新落点 |
| --- | --- | --- | --- |
| TP-1 | UT-6 | 宿主 `test/mcp` 门禁全量（AC-2/4/5/6/7/8/10/12/13/14/20） | quickstart §1（10 用例已实现） |
| TP-2 | UT-1 | 框架模块与构建登记静态断言（AC-1） | quickstart §3 + IT-1 |
| TP-3 | UT-7 | 通道对接且解耦应用层（AC-3） | IT-1 / IT-2（正向命中 + 负向扫描） |
| TP-4 | UT-8 | 激活时机 Connected→Activate、未激活忽略（AC-8） | IT-1 + quickstart §1（`test_inactive_ignored`） |
| TP-5 | UT-9 | 协议响应：initialize/tools/list/tools/call（AC-4/5/6） | quickstart §1（`test_initialize`/`test_tools_list`/`test_tools_call`） |
| TP-6 | UT-10 | 音量工具 schema/夹紧/三层落点符号（AC-12） | quickstart §1 + §3 + IT-4 |
| TP-7 | UT-11 | 清单序列化同源同义（AC-13） | quickstart §1（`test_serialize_tools_json`）+ IT-2 |
| TP-8 | UT-3 | 服务端受理与缓存覆写（AC-15） | IT-3（pytest） |
| TP-9 | UT-4 | 服务端跨连接复用与回退（AC-16） | IT-3（pytest） |
| TP-10 | UT-12 | provider 生命周期挂/卸/重挂（AC-13/14） | IT-2（静态断言 + 审查双锚） |
| TP-11 | UT-14 | 缺席容错：空注册/超 3072 返回空（AC-14） | quickstart §1（`test_serialize_tools_json_limits`）+ IT-2 |
| TP-12 | UT-15 | 信封/通知/缺参健壮（AC-7/20） | quickstart §3 审查判据 + §1 邻近用例（穷尽列 tasks 候选） |
| TP-13 | UT-16 | host 纯编译：门控段外 ESP 扫描为空（AC-10） | quickstart §3（门控段扫描） |
| TP-14 | UT-17 | 纯函数归一化双路径一致（AC-18） | IT-3（pytest 同文件） |
| TP-15 | UT-18 | artifact 元素契约比对（AC-17） | IT-3 + quickstart §5 |
| TP-16 | UT-19 | QEMU 运行：装配→激活→tools/list（AC-11） | quickstart §6（条件项）+ IP-1 运行注记 |
| TP-17 | UT-20 | 音量端到端运行（AC-12 运行侧） | quickstart §6（条件项）+ IT-4 |
| TP-18 | UT-5 | hello 联调零往返（AC-11/19） | quickstart §6（条件项）+ IT-3 运行注记 |
| TP-19 | UT-2 | L2 启动链路 12 项断言（AC-9/19） | quickstart §7（条件项；豁免沿旧） |
| TP-20 | UT-13 | 构建 + 既有 host/pytest 全量不回归（AC-9/19） | quickstart §2 / §4 |

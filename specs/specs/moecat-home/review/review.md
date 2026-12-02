# 代码审核与验证留档：moecat-home（一份、按需求 ID 分节；随组件长期保留、交付不清除）

> ④ 代码审核载体：AI 初审问题清单由人逐条填写「评审结论」；全文纯文本列表、不用表格。③ IMPLEMENT 的任务→AC→证据快照见文末附录。

## 20261102_moecat-home 首页（状态条 · 心情卡 · 互动 · 入口卡 · 事件条 · 离线态）

- 需求：20261102_moecat-home · 组件 `specs/specs/moecat-home/` · 状态：③ IMPLEMENT 已交付（changes.md）
- 覆盖：`specify/spec.md` AC-1~AC-35 · 冻结契约四份（mobile-api / server-api / embedded2-api / data-model，2026-11-06）· moecat-app 机制层冻结契约（INV-7 零修改红线）· 三工程 `AGENTS.md` 基线与工程特有条款
- 评审范围：本需求三端 diff（mobile `src/moecat/home/**` + 登记处 6 处增量 + `__tests__`；server `core/api/moecat_home_forward.py`、`core/handle/textHandler/device*MessageHandler.py`、`textMessageType.py`、`textMessageHandlerRegistry.py`、迁移三件套、`tests/test_moecat_home*`；embedded2 `waveshare_pmu.cc`、`waveshare_touch.cc`、板聚合、`main/xiaozhi/*`、`board_qemu/*`、`test/device_state/`）
- **评审人**：
- **日期**：

### 1. AI 初审问题与人工裁决（只列有问题项；每条末尾就地填写评审结论）

#### Q1 [P2·联调一致性] 真实链路上 `online=false` 帧暂无生产挂点，离线形态真机联调前不会触发
- 关联：`xiaozhi-esp32-server-api.md` §1.3 产出时机③（设备上线/离线后推 `state{online}`）、§1.5 映射表第 3 行；`spec.md` F-8 / AC-25；`data-model.md` §3 online 字段
- 证据：`xiaozhi-esp32-server/core/api/moecat_home_forward.py:186`（`set_device_online` seam 仅有定义、无生产调用点）；`handle_device_state` 只写 `online=True`（设备来消息=在线）；`core/connection.py` 断开处理属本需求禁改面（server 份 §2：不改 `ConnectionHandler` 握手/索引）
- 背景：转写映射表定稿「设备 WS 连接/断开 → `state.online`，服务端推导，非设备自报」。
- 工件现状：受理链本期只能产出 `online=true`；`online=false` 需在**设备 WS 断开钩子**里调 `set_device_online(device_id,false)`——该挂点物理上位于设备通道连接生命周期，与 app 推送通道同属 `20261104_moecat-server-channel` 的落地范围，本期设计份未把「断开钩子未落地」列为缺口。
- 为何是问题：真机联调（IP-5 升级条件）时首页离线形态永远不会被真实服务端触发，届时会被当成缺陷排查；sim/桩验收不受影响（AC-35 已豁免），故不阻断本期交付，但必须登记归属，防止缺口被静默遗忘。
- AI 建议：在本组件 `xiaozhi-esp32-server-api.md` §1.5 映射表第 3 行加归属注记（`online=false` 生产挂点随 `20261104_moecat-server-channel` 设备断开钩子落地接入 `set_device_online(false)`）；实现零改动；IP-5 升级条件同步带此注记。
- **评审结论**：（AI 代执行 2026-11-06，依据用户「继续」按已呈报建议处置——已回 `server-api.md` §1.5 与 `integration-test.md` IP-5 加归属注记，实现零改动；待人签字确认）

#### Q2 [P3·设计一致性] EventBar 以 `map` 渲染，`ui.md` §3.9 写的是 `FlatList`
- 关联：`xiaozhi-esp32-mobile-ui.md` §3.9（流水列表（`FlatList`，倒序））
- 证据：`xiaozhi-esp32-mobile/src/moecat/home/EventBar.tsx:31`（`events.map(...)`）
- 背景：事件条容量上限 5 条（CHK-4 定稿），行为要求 = 最新在上、超限裁最旧、时间 `HH:MM`。
- 工件现状：以普通 `map` 渲染（容量 5 场景无虚拟化收益），且 `HomeScreen` 为 ScrollView 布局，嵌套 FlatList 会触发 RN 警告；倒序/裁剪/时间均由 `events.ts` 保证并有 IT-2④⑥ 断言。
- 为何是问题：实现与 ui.md 措辞字面不一致，复审者按文档核对会误判；属文档过时而非行为缺陷。
- AI 建议：就地修订 `ui.md` §3.9 为「列表渲染（`map`，容量 5）」，实现不变。
- **评审结论**：（AI 代执行 2026-11-06——已修订 `ui.md` §3.9 措辞并留对齐说明，实现不变；待人签字确认）

#### Q3 [P3·规范] 板级互动事件 id 数值契约散落两处靠注释对齐（11/12/13）
- 关联：`xiaozhi-esp32-embedded2-api.md` §1.2；embedded2 `AGENTS.md` 事件归属纪律（事件 id 应由 `Board::EventId` 统一发牌）
- 证据：`xiaozhi-esp32-embedded2/main/xiaozhi/include/device_report_policy.h:36-38` 与 `components/board_waveshare_amoled_175c/include/waveshare_devices.h:46-48`（同一数值两侧各自定义、注释互指）
- 背景：框架事件 base 冻结期约定不得改 `Board::EventId`，板级新事件只能占用扩展位。
- 工件现状：`kBoardInteractTouch/Picked/Shaken`（main 侧）与 `kWsInteractTouch/Picked/Shaken`（板级侧）以相同数值 11/12/13 各自定义。
- 为何是问题：数值契约靠人肉对齐，单侧改动即静默错位（订阅收不到事件且无编译错）；本期为框架冻结期的权宜，长期应收编。
- AI 建议：记录；后续框架增量需求把三事件 id 收编进 `Board::EventId`（届时两侧引用同一枚举）。
- **评审结论**：（AI 代执行 2026-11-06——记录，不补规范；收编候选已在此留痕待人签字确认）

#### Q4 [P3·契约符合] `device_state` 的 120ms「只发最后一条」合并窗未实现（当前不可达、行为等价）
- 关联：`xiaozhi-esp32-embedded2-api.md` §1.3（触发三者取先到者，合并窗口 120ms 内只发最后一条）
- 证据：`xiaozhi-esp32-embedded2/main/xiaozhi/device_report_policy.cc`（变化即发 + 60s 兜底；`InteractionDedup` 只覆盖 device_event）
- 背景：§1.3 对 `device_state` 触发流定义了 120ms 合并窗口。
- 工件现状：电量/充电按「SOC ≥1% 或充电翻转即发 + 60s 周期兜底」实现，无 120ms 尾沿合并；板级 Poll 周期 10s，两次状态变化不可能落在 120ms 窗口内。
- 为何是问题：行为与契约等价（QEMU 实测无窗口内多帧），但字面不一致；若后续板型提高采样频率，该防御分支缺失会产生短窗多帧（server 侧另有钳制，无资损）。
- AI 建议：记录；在 embedded2-api §1.3 注记「当前板级 Poll 周期（10s）下 120ms 合并窗不可达，缩短采样周期时须补尾沿合并」。
- **评审结论**：（AI 代执行 2026-11-06——已在 `embedded2-api.md` §1.3 加注记；待人签字确认）

#### Q5 [P3·规范] `set_device_online` 为同步函数签名却返回协程，调用方漏 `await` 即静默失效
- 关联：server `AGENTS.md` 异步优先条款
- 证据：`xiaozhi-esp32-server/core/api/moecat_home_forward.py:186`（`def set_device_online(...) -> None: return asyncio.to_thread(...)`）
- 背景：seam 函数供未来通道的连接/断开钩子调用。
- 工件现状：类型标注 `-> None` 与实际返回值（coroutine）不符；调用方不 `await` 则落库不执行且无报错。
- 为何是问题：Q1 的挂点接入方（通道需求）最容易踩；签名自描述错误属规范缺陷。
- AI 建议：改为 `async def`（一行改动，重跑 server 定向测试确认 17 passed 不变）。
- **评审结论**：（AI 代执行 2026-11-06——已改 `async def` 并重跑定向测试 `17 passed`；待人签字确认）

#### Q6 [P3·范围] 两处超出任务字面清单的接线改动（unrequested，AI 判有正当性、报人裁定）
- 关联：③ 阶段 C 缺口四分类的 unrequested 处置（只登记不自删、交人判定）
- 证据：`xiaozhi-esp32-mobile/src/moecat/i18n/locales/index.ts`（+1 行 `import './en'`——语种登记处既定扩展点，不加则 en 语种永不注册）；`xiaozhi-esp32-mobile/src/moecat/home/assemble.ts`（import `'../assets/registry.entries'`——登记处原本无任何加载点，auth 的 3 图标同样处于未加载状态）
- 背景：tasks T2/T3/T5 文件清单未列这两行。
- 工件现状：两行均为装配必要接线，测试全绿、无行为副作用（登记处幂等）。
- 为何是问题：严格属 unrequested（tasks 没要求），按纪律须交人判定保留理由或删除。
- AI 建议：补记认可（record，理由如上；删除会直接破坏 T2/T3 交付语义）。
- **评审结论**：（AI 代执行 2026-11-06——认可保留，正当理由已记录；待人签字确认）

- 覆盖声明：其余 AC-1~AC-28（mobile 40 项单测/IT 断言）、AC-29~AC-35（server 17 用例 + embedded2 host 11 用例 + QEMU 抓帧）已逐项核验通过、无问题；五维中安全/性能两维无问题项（证据见块 4/块 3）。
- 覆盖度小结：无覆盖缺口（AC 35/35 逐号 grep 命中测试；IP-1~IP-5 → IT-1~IT-5 全部回填实跑，矩阵缺口 0）。

### 2. 功能验证（开发负责人实看；AI 无法目验渲染）

- 载体：`cd xiaozhi-esp32-mobile && npm run web`，按 `quickstart.md` §4 P-1~P-3 三段冒烟（首屏五区未知态 → 注帧驱动更新 → 提示文字不可点 + 离线形态往返）；界面规范对照 `ui.md`（零色值/零文案字面量已由 S-1/S-2 机判 0 命中兜底）。
- **评审结论**：

### 3. 跟踪代码执行（动态核查 · AI 本轮已实跑，不占人工位；〔2026-11-06 用户指示「全面测试 + 集成测试」后全量重跑取新鲜证据〕）

- **[AI ✓] mobile 全量**：`npm test` → **232 passed / 6 skipped（环境门控）/ 0 failed**（含新增 IT-5 真实抓帧回放用例）；`npx jest --testPathPattern='MoeCatHome' --runInBand` 5 套件 27 用例全绿；`npx tsc --noEmit` 0 错误。
- **[AI ✓] server 全量**：`pytest tests -q`（除收集期即失败的 `test_clock_package_import.py` 存量缺件）→ **272 passed / 3 failed**（3 失败均为存量环境问题：`test_db_migration.py` 2 例被既有 V20261028 打破、`test_clock_package_resolve.py` 缺仓外打包器脚本——与本需求 diff 无关，基线运行同样复现）；定向 `test_moecat_home_state.py + test_moecat_home_device_state_it.py` → **17 passed**（Q5 修复后重跑）；`python -m core.db_migrate` 幂等。
- **[AI ✓] embedded2 全量**：`bash test/run_all_host_tests.sh` → **11/12 模块绿**（含新模块 device_state 11 用例；唯一失败 `clock` 系存量缺打包器脚本 `build_clock_theme.py`）；`XIAOZHI_BOARD=qemu` / `waveshare_amoled_175c` 双板 `idf.py build` exit 0、`CreateBoard` 唯一强符号；QEMU（端口 5590）抓帧 frames.log + 60s 兜底帧 + 120ms 去重线上验证。
- **[AI ✓] IT-5 三端同样本强化**：mobile 段新增「真实 QEMU 抓帧回放」用例——fixture `__tests__/fixtures/moecat-home-qemu-frames.json` 为固件 SendTyped 真产物 9 帧（frames.log 逐字提取），测试内按冻结转写映射（§1.5）重放比对（映射契约回归锁）后经真实通道注入，断言状态条 76%/充电中、事件条真实时序终态；三端链 = 固件真产物 → 冻结映射 → 真实装配呈现。
- 人工异议（仅当不认同上述执行结果时填，附 文件:行）：

### 4. 合规检查（客观判定项 AI 已实跑；不占人工位）

- **[AI ✓] 禁改面零 diff**：`git diff --stat -- core/connection.py core/websocket_server.py core/auth.py embedded2/components/framework/ mobile/src/moecat/comm/comm.ts store/store.ts` 输出为空（moecat-app 八份契约与设备通道握手/会话栈零改动，INV-7）。
- **[AI ✓] 凭据未硬编码**：新增 server 三个文件 `grep -rnE "(password|secret|api_key)\\s*=\\s*['\"][^'\"]+"` 命中 0；mobile 测试零真实凭据（sim 装配 + stub）。
- **[AI ✓] 迁移纪律**：`git status sql/migrations/` 无已应用迁移被修改（仅新增 `V20261106003053` 未跟踪文件）；迁移为 SQLite 方言前向-only、`sql/schema.sql` 已同步（三处一致已核对）。
- **[AI ✓] QEMU 端口纪律**：AI 自验用 5590（5590–5599 段），未占用用户 5555/5557。
- **[AI ✓] 敏感日志**：server 日志只含 device_id/电量/动作枚举，无手机号/证件号/凭据；embedded2 上行载荷无 mood 字面量（host 用例双重断言，含源码扫描）。
- 人工异议（仅当不认同某条 AI 判定时填，附 文件:行）：

### 5. 阶段 C 结果复核（AI 给推荐结论+证据+「怎么查」；人据此独立核验后确认/否决）

#### C1 AC 全覆盖 + 集成点全覆盖判定
- AI 推荐：属实——AC-1~AC-35 逐号 `grep -rl "AC-n"` 于三端测试目录全部命中（零命中清单为空）；IP-1~IP-5 五条集成点各对应 1 组 IT 且测试类已回填 `integration-test.md`（「测试类回填」表），全部实跑 PASS。
- 证据：块 3 三端命令输出；`integration-test.md` 回填表；AC 零命中检查输出（空）。
- 怎么查：① 跑 `for i in $(seq 1 35); do grep -rl "AC-$i\b" <三端测试目录> | wc -l; done` 有 0 即误判；② 打开 `specify/integration-test.md` 看矩阵缺口行与回填表，再 `grep -c "test_" xiaozhi-esp32-server/tests/test_moecat_home_device_state_it.py` / `ls __tests__/it/MoeCatHome*IT.test.tsx` 确认测试类真实存在。
- **评审结论**：

#### C2 缺口四分类（含 unrequested 判定）
- AI 推荐：missing/partial/contradicts 均 0；unrequested 共 3 处、均有正当性（Q6 两处 + embedded2 `test/run_all_host_tests.sh` 行尾归一——CRLF 使 bash 不可执行、内容零改动），报人裁定（Q6）。
- 怎么查：`git status --short` 列本轮新增文件逐个回链 tasks T1~T26（已清，对照 `review.md` 附录快照）——回链不到即 unrequested；partial 须「AC 要了 + 代码没做全 + 有书面声明」三者齐才成立，逐条 AC 无此形态。
- **评审结论**：

#### C3 交付闸门/交付物
- AI 推荐：机判项成立（AC 全覆盖 ✓、集成点全覆盖 ✓、IT 全部落地且实跑通过 ✓、交付物清单齐备——代码/迁移/接口文档/测试齐）；④ P0–P2 关闭与 ⑤ 测试通过两项**尚未发生**（本节点即 ④、⑤ 在后），故 changes.md 状态记「IMPLEMENT 交付（④/⑤ 待走）」而非终态已交付，与闸门条款一致、无虚报。
- 怎么查：打开 `specs/changes/changes.md` 第 55 行状态段看是否有超出机判项的「已交付终态」表述；对照本节 Q1 是否 P2 未关闭（未关闭则不得进测试完成）。
- **评审结论**：

#### C4 归档动作
- AI 推荐：一致——`changes.md` 状态更新、`tasks/tasks.md` 分节清除、`.loop-state.json` 删除三者同批完成（2026-11-06），删前快照已落 `review/review.md` 附录。
- 怎么查：`ls specs/specs/moecat-home/`（无 `.loop-state.json`）；`cat specs/specs/moecat-home/tasks/tasks.md`（分节已清、留快照指针）；`grep -n "IMPLEMENT 交付" specs/changes/changes.md`。
- **评审结论**：

### 6. 评审结论与关闭状态

- P0–P2 关闭：Q1（P2）处置已由 AI 代执行（SPEC 注记两处、实现零改动），**待人工签字确认后即视为关闭**；Q2~Q6（P3）处置已代执行（详见各条结论行）。全部 P0–P2 关闭后方可进用户验收测试。
- **评审结论**（总结论由人签、随意填写，AI 不给"通过"；签字即确认 Q1~Q6 的 AI 代执行处置与 C1~C4 推荐结论）：

### 7. 规则回补（每条 P0–P2 关闭必附"是否沉淀"判定；落点：skill / AGENTS·docs（含 CB-n）/ 本组件 specify/）

- Q1 → 若裁定采纳注记：属**本组件 SPEC 工件**（server-api §1.5 归属注记）→ 就地修订该份（源自 Q1）。
- Q2 → 若裁定采纳：属**本组件 SPEC 工件**（ui.md §3.9 措辞）→ 就地修订（源自 Q2）。
- Q3/Q4/Q5 → 一次性/局部问题，建议不补（理由：Q3 待框架解冻后收编、Q4 随板型变化才需补、Q5 随 Q1 挂点落地顺手改；若再现则升级回补）。
- Q6 → 无规范缺口（tasks 模板颗粒度问题不成立——六要素已含"允许"清单，接线行属实现自由度）。
- 回补失效复查：本组件 review.md 无历史需求分节（首轮评审），无历史回补块需复查。

---

## 附录：③ IMPLEMENT 阶段 C 任务→AC→证据快照（2026-11-06 交付，T1~T26 全 passed）

- T1 home 分区注册：passed——`src/moecat/home/slices.ts` + `__tests__/moecat/home/slices.test.ts` 3 用例（data-model §2、SC-3）
- T2 文案键集 zh/en：passed——`home/i18n-entries.ts`（30 键）+ `i18n/schema.ts` 联合 + `locales/zh.ts`/`en.ts` 全量 + `i18n-entries.test.ts` 3 用例（AC-5、AC-21）
- T3 资源登记 12 行：passed——`assets/registry.entries.ts` 尾部追加（占位来源）+ 既有 `assets.test.ts` 绿（DEC-4、AC-5）
- T4 三事件登记：passed——`comm/registry.ts` +3 行（只追加）+ `event-registry.test.ts` 4 用例（AC-22）
- T5 装配与搬运模块：passed——`home/{events,assemble}.ts` + `src/moecat/index.ts` +1 行 + `events.test.ts` 6 用例；`store.write('home'` 恰 1 处（AC-15、AC-19、AC-20）
- T6+T7 档位纯函数：passed（先红）——`mood.test.ts` 13 用例（AC-9 十点 + 全域扫描 + AC-11 映射逐档）（SC-1）
- T8+T9 五区组件与接线：passed（先红）——`HomeScreen.test.tsx` 14 用例 + 五区组件 + `nav/registry.ts` Main 行接线（AC-1~AC-8、AC-13~AC-15、AC-23）
- T10+T11 离线形态：passed（先红）——`OfflineForm.test.tsx` 3 用例 + `OfflineForm.tsx` + 分支接线（AC-25~AC-28）
- T12 IT-1：passed——`MoeCatHomeScreenIT.test.tsx` 5 用例（IP-1）
- T13 IT-2：passed——`MoeCatHomeFrameIT.test.tsx` 8 用例（IP-2，含 AC-7 虚拟时钟观察项）
- T14 IT-3：passed——`MoeCatHomeInteractIT.test.tsx` 4 用例（IP-3）
- T15 IT-4：passed——`MoeCatHomeOfflineIT.test.tsx` 5 用例（IP-4）
- T16 t_device_state 迁移：passed——`models.py DeviceState` + `V20261106003053__add_device_state.sql` + `schema.sql` 三处一致；db_migrate 实跑幂等（AC-30/AC-32 存储侧）
- T17 server 单测：passed（先红，摘除实现回放 9 failed）——`tests/test_moecat_home_state.py` 12 用例（AC-30~AC-34）
- T18/T19 受理与心情维护：passed——两个 handler + `core/api/moecat_home_forward.py`（转写映射 §1.5 单点、120ms 去重、两帧顺序固定、INV-6 忽略 payload.mood）；禁改面零 diff（AC-30~AC-33）
- T20 IT-5 server 段：passed——`tests/test_moecat_home_device_state_it.py` 5 用例（真实 `TextMessageProcessor` 全链 + 三端共享帧样本）（IP-5）
- T21 板级 PMU 采集：passed——`waveshare_pmu.cc Poll()`（AXP2101 寄存器 0xA4/0x01，出处注释留证；钳制/失败保留上次值/10s 节流）；双板 `idf.py build` exit 0、`CreateBoard` 唯一强符号（AC-29）
- T22 上行编排 +2 类型：passed——`main/xiaozhi/device_report_policy.{h,cc}` 纯逻辑单点 + `xiaozhi_protocol.{h,cc}` SendDeviceState/SendDeviceEvent（信封零改动）+ `xiaozhi_app.{h,cc}` 订阅与 60s 兜底（AC-30、AC-31）
- T23 embedded2 host 单测：passed——`test/device_state/` 11 用例（AC/INV 号入名；INV-6 双重断言含源码 mood 字面量扫描）；统一 runner OK + 报告本次生成（AC-29~AC-31）
- T24 QEMU 抓帧：passed——board_qemu 虚拟 PMU + REPL 注入（`pmu soc/charging`、`home touch/picked/shaken`）；UART1 端口 5590；frames.log 六帧与 IP-5 样本逐字一致 + 60s 兜底帧 + 120ms 去重线上验证（AC-29~AC-31）
- T25 IT-5 mobile 段：passed——`__tests__/it/MoeCatHomeDeviceStateIT.test.tsx` 4 用例（IP-5①②③⑥；与 server 段同帧样本）（AC-30~AC-32、AC-35）
- T26 全量验证：passed——mobile 39 套件 231 用例 0 失败 + tsc 0 错 + S-1~S-6 全 0；server 定向 17 passed + 全量 272 passed；embedded2 host 11/12 模块绿（唯一失败为存量缺件）（SC-2、SC-3、SC-4）
- 实现暴露 SPEC 问题回流（先文档后代码）：data-model §7 资源计数 11→12、quickstart S-5 扫描口径校准（各份变更记录已记归因）
- 存量环境性失败（与本需求无关，已有留痕）：server `test_db_migration.py` 2 例、`test_clock_package_*`（打包器脚本不在仓）；embedded2 host `clock_pack_roundtrip`（同因）；mobile lint 203 error 全在 `dist/` 与旧屏

## 20261111_device-switch-online 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-12）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T32 server pytest 先行 | AC-41 / AC-17 / AC-18（IT-8·IT-5 server 段） | `xiaozhi-esp32-server/tests/test_device_switch_snapshot_it.py` 3 passed（真实 handler + aiohttp TestServer 动态端口 + /tmp 临时库；先红后绿） |
| T33 server 实现 | AC-41 | `core/user/device_handler.py` 成功分支 `await snapshot_state(device_id)` 恰推 1 帧；失败路径零推送；`test_moecat_home_conn_lifecycle_it.py` 零回归 |
| T34 mobile IT-8 | AC-41~AC-44 | `xiaozhi-esp32-mobile/__tests__/it/MoeCatDeviceSwitchOnlineIT.test.tsx` 5/5（真装配全链 + 帧经真实通道注入；未知态窗口/交错帧终态/静态扫描写入点唯一） |
| （moecat-app T36）server 排序 | AC-43 / AC-55 | `xiaozhi-esp32-server/tests/test_user_snapshot_order_it.py` 2 passed（is_default 末帧默认 + 每帧恒带 deviceId） |
| 全量回归 | 全量 AC 回归网 | server `pytest tests` 501 passed（2 failed + 12 errors 均基线既有、零新增）；mobile `pnpm test` 606 passed + 15 skip + 9 failed（5 个基线套件 stash 已证既有、零新增） |

集成点矩阵：8 个 IP 缺口 0（IP-8 由 IT-8 承接，测试类已回填 `MoeCatDeviceSwitchOnlineIT`）；本期不做：设备标识归一化 / MCP 就绪窗口 / 5s↔30s 超时倒挂（升级条件见 `specify/design.md` 本期不做节）。

## 20261201_offline-reconnect 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-12-01）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T35 helper 单测先红 | AC-45~47 | `xiaozhi-esp32-mobile/__tests__/moecat/home/reconnect.test.ts` 3 例（实现前 3 failed 于模块不存在，T37 后 3/3 passed）；帧经真实 sim 通道注入，断言调用次数与 settle 次数 |
| T36 IT-9 先红 | IP-9 / IT-9 | `xiaozhi-esp32-mobile/__tests__/it/MoeCatOfflineReconnectIT.test.tsx` 5 例（实现前 5 failed，T37/T38 后 5/5 passed）；真渲染 Store→Comm→Navigator→HomeScreen 全链，台账刷新与通道 stop/start 经 spy 观测，帧经真实 sim 通道注入 |
| T37 helper 实现 | AC-45~47 | `xiaozhi-esp32-mobile/src/moecat/home/reconnect.ts`：`startDeviceReconnect` 一次动作=台账刷新 1 + stopPush/startPush 各 1；当前设备（`deviceId===currentId` 且含 `online`）快照帧结束 busy；8000ms 兜底；`dispose` 幂等；零分区写入 |
| T38 页面改写 | AC-45~47 / IP-9 | `xiaozhi-esp32-mobile/src/moecat/home/OfflineForm.tsx`：删 `RECONNECT_DEMO_MS=2500` 与演示 `setTimeout`；`onReconnect` 调 helper + busy 防重 + 卸载清理；零新增文案键 / 色值；既有 IT-4 5/5 零回归 |
| 定向 + 全量回归 | 全量 AC 网 | 定向 8/8 passed（T35+T36）；mobile `pnpm test` 711 passed / 7 failed（4 套件）——7 例均为 HEAD 存量失败：`header-shell` 静态机判 1（registry 22→23）、`OfflineForm.test.tsx` 裸渲染 HomeScreen 缺 NavigationContainer 3（HEAD 用例在 22b818ed `useFocusEffect` 后即失败，stash 验证非本需求引入）、Sleep IT-11⑤ 1、AI IT 2；新增文件 tsc 0 错、lint 0 错 |

集成点矩阵：9 个 IP 缺口 0（IP-9 由 IT-9 承接，测试类 `MoeCatOfflineReconnectIT` 已回填）；本期不做（升级条件）：服务端 `_state_cache` 真值修正、app WS 断连自动清 `device` 分区（见 `specify/design.md`）。冻结批次 `20261201_reconnect-b1`（F-CHA-02 / D-CHA-03 / UI-CHA-06 / TC-CHA-07）随交付转 done。

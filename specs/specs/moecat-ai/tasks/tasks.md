# 任务清单：moecat-ai（在途）

> 阶段 A 派生（2026-11-07，契约冻结批 `20261107_moecat-ai_freeze` 后自动派生、无人工门）。按需求 ID 分节；T-n 组件内唯一、跨需求递增；交付由阶段 C 清除分节（历史看 git）。

## 20261102_moecat-ai AI 设置（设备状态三端链路 · 服务端按需拉取 + 移动端呈现）

本需求目标：移动端 AI 设置屏可查看并设置设备四类设置项（音量 / 亮度 / 氛围灯 RGB / 方言）——进屏聚合取值、拖动节流下发、应答确认值回填、离线只读；服务端零存储纯转发（按需拉取 + 工具调用）；设备端零改动（契约已由独立组件交付）。
本需求独立验证：`pytest tests/test_ai_settings.py -q` 全绿（IT-1~IT-3 / IT-7s / IT-8）＋ 移动端 `npm test` + `npx tsc --noEmit` + `npm run lint` 全绿（IT-4~IT-6 / IT-7m）即视为该需求完成；设备端零改动无验证命令。

- [x] T1 [P] 服务端测试先行：`tests/test_ai_settings.py` 全量用例（单测按 AC 派生 + IT 按 IP 组派生）
  - 完工证据（2026-11-07）：passed——红证据（实现前收集失败 `ModuleNotFoundError: core.api.ai_settings_handler`）→ T2/T3 落地后 `pytest tests/test_ai_settings.py -q` **49 passed**；四用例组 TestAiSettingsFetchIT/WriteIT/EndpointGuardIT/ZeroStorageReplayIT 与 integration-test.md IP-1/2/3/7/8 断言逐条对齐，测试名带 AC 号；装配同构（真实 aiohttp app + 真实 call_mcp_tool 回包链 + 真实 list_devices 读测试库，设备桩仅回放已交付回包文本格式）。
  - 输入: `spec.md` AC-1~AC-27 服务端侧判定句、`integration-test.md` IP-1/IP-2/IP-3/IP-7s/IP-8 断言清单、`tests/conftest.py` 既有 fixture（sqlite 临时库 / `patch_token` / `patch_device_service`）、`test_device_volume_fetch.py` 桩装配范式（`_ReplayingWebSocket` + `SimpleNamespace` conn）、已交付设备工具回包文本格式（`device.get_volume`→`"60"`、`device.get_brightness`→`"100"` 或 `"100 (default)"`、`device.get_ambient_light`→`"10,20,30"` 或 `"0,0,0 (default)"`、set 同构、isError→error 文本）
  - 输出: `tests/test_ai_settings.py`——用例组 `TestAiSettingsFetchIT`（IT-2：三工具各 1 次 / data 形状 `{volume,brightness,rgb:{r,g,b}}` / default 后缀解析 / 部分失败整体 SERVER_ERROR 无部分返回 / 非法文本失败 / DB 写 0）、`TestAiSettingsWriteIT`（IT-1：三 set 路径参数与夹紧后 body 对应 / data 确认值形状 / 离线 SERVER_ERROR 下发 0 / DB 写 0 / 末次收敛）、`TestAiSettingsEndpointGuardIT`（IT-3：缺参 INVALID_PARAM 调用 0 / v=-1→0 与 v=101→100 夹紧 / 非枚举 dialect 拒绝 / UNAUTHORIZED / 合法 dialect 回显且设备调用 0 / DB 写 0）、`TestZeroStorageReplayIT`（IT-8：重启重放后重走三工具调用 / 无本地状态读取 / 离线失败态）；测试名带 AC 号
  - 不变量: 测试不连真实设备 / 真实下游；设备桩只回放已交付格式；不放宽断言；落库桩调用计数断言 0
  - 验收点: ↔ AC-3, AC-6, AC-12, AC-15, AC-16, AC-17, AC-18, AC-19, AC-20, AC-22, AC-23；IT-1 / IT-2 / IT-3 / IT-7（服务端侧）/ IT-8；先跑失败（被测模块不存在时收集/断言失败为红证据），T2/T3 实现后转通过
  - 文件范围: 允许 `tests/test_ai_settings.py`（新建）、必要时 `tests/conftest.py` 追加 fixture（不改既有 fixture 语义）；禁止改 `core/` 任何文件
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-server && python -m pytest tests/test_ai_settings.py -q`
  - 依赖: 无
- [x] T2 [P] 服务端设备取值/写入聚合模块 `ai_settings_fetch.py`
  - 完工证据（2026-11-07）：passed——`core/providers/tools/device_mcp/ai_settings_fetch.py`（168 行）沿 volume_fetch.py 范式：fetch_device_settings 三读取依次 await 任一失败上抛、set_* 确认值解析、`_parse_int_text` 剥 `" (default)"`、`_parse_rgb_text` 三段 0–255；IT-2 组转绿（49 passed）；零缓存零落库零文件、范围外零改动（git diff 取证）。
  - 输入: 既有 `volume_fetch.py::fetch_device_volume` 范式（`call_mcp_tool` + 文本解析 + ValueError/RuntimeError/TimeoutError 语义）、已交付回包格式（见 T1 输入）
  - 输出: `core/providers/tools/device_mcp/ai_settings_fetch.py`——`fetch_device_settings(conn, mcp_client, *, timeout=30) -> dict`（依次调 `device_get_volume` / `device_get_brightness` / `device_get_ambient_light`，解析为 `{"volume":int,"brightness":int,"rgb":{"r":int,"g":int,"b":int}}`，任一失败向上抛不造值）；`set_device_volume(conn, mcp_client, v, *, timeout=30) -> int`；`set_device_brightness(conn, mcp_client, v, *, timeout=30) -> int`；`set_device_ambient_light(conn, mcp_client, r, g, b, *, timeout=30) -> tuple[int,int,int]`；内部 `_parse_int_text`（剥 `" (default)"` 后缀、纯整数、0–100 越界抛 ValueError）与 `_parse_rgb_text`（`"<r>,<g>,<b>"` 三段、各 0–255）；工具名 sanitize 键常量（`device_get_volume` 等，经既有 `name_mapping` 映射回原名）
  - 不变量: 零缓存零落库零文件；单次调用内临时量；不捕获改写 `call_mcp_tool` 的异常类型；日志带 loguru 标签（沿用 volume_fetch 注释风格，不打印敏感值）
  - 验收点: ↔ AC-15（读回）, AC-18（三工具各 1 次 + 聚合）；令 T1 的 IT-2 组转绿
  - 文件范围: 允许 `core/providers/tools/device_mcp/ai_settings_fetch.py`（新建）；禁止改 `volume_fetch.py` / `mcp_handler.py` / 其他既有模块
  - 验证命令: `python -m pytest tests/test_ai_settings.py -q`
  - 依赖: T1（测试已立、先红）
- [x] T3 [P] 服务端 5 端点与路由 `ai_settings_handler.py` + `http_server.py` 注册
  - 完工证据（2026-11-07）：passed——`core/api/ai_settings_handler.py`（239 行）5 端点 + `http_server.py` 注册增量（5 路由 + 收口轮主代理补 5 条 OPTIONS 预检对齐工程 41 条惯例，复用 `BaseHandler.handle_options`）；夹紧以实际工具参数断言（IT-3 参数化 10 组转绿）；dialect 骨架注释标注批 3 升级点；失败语义统一 SERVER_ERROR（CHK-8）；IT-1/IT-3/IT-8 组转绿（49 passed）；全量回归 336 passed / 12 failed + 3 挂起 + 1 收集错误均为既有问题（隔离运行 + import 图零交集取证，非本任务引入）。
  - 输入: `server-api.md` API-1 五端点契约（路径 / 入参 / data / 错误语义）、T2 模块签名、既有 handler 范式（`core/api/xiaozhi_handler.py` 的 `_resolve_default_conn_async` 连接解析、`BaseHandler._json` 响应、`request["user_id"]`）、`core/user/device.py::list_devices` 默认设备选取
  - 输出: `core/api/ai_settings_handler.py`（`GET /xiaozhi/ai/settings` 聚合；`POST /xiaozhi/ai/settings/volume|brightness|rgb|dialect`；参数夹紧 v→0–100、rgb 各通道→0–255；dialect 七枚举校验 + 骨架受理回显不调设备；无默认设备/离线/RuntimeError/ValueError/TimeoutError → `{ok:false,code:'SERVER_ERROR',message:'设备离线或不可达'}`；缺参/类型非法/非枚举 → `INVALID_PARAM`）+ `core/http_server.py` 注册 5 条路由（handler 实例挂 `SimpleHttpServer`）
  - 不变量: 零 DB 写、零缓存；错误码只用既有值（不新增 DEVICE_OFFLINE）；响应体形状 `{ok,code?,message?,data?}`；夹紧发生在下发前且 IT 断言以实际工具参数为准；不排队不重试
  - 验收点: ↔ AC-1~AC-7, AC-10, AC-12, AC-18, AC-21, AC-23；令 T1 的 IT-1/IT-3 组转绿
  - 文件范围: 允许 `core/api/ai_settings_handler.py`（新建）、`core/http_server.py`（仅路由注册增量）；禁止改 `core/user/`、`core/websocket_server.py`、`core/api/moecat_home_forward.py`、`sql/`
  - 验证命令: `python -m pytest tests/test_ai_settings.py -q` ＋ `python -m pytest tests/ -q`（全量无回归）
  - 依赖: T1, T2
- [x] T4 [P] 移动端测试先行：`__tests__/ai/` 全量用例（单测按 AC 派生 + IT 按 IP 组派生）
  - 完工证据（2026-11-07）：passed——红证据（实现前 6 套件全 `Cannot find module`）→ 实现后 **6 套件 / 43 用例全绿**（state 4 + events 13 + dialects 3 + static-scan 6 + MoeCatAiScreenIT 13 + MoeCatAiSettingsChainIT 4）；修复 4 轮均不删题不降断言；IT 装配真实渲染 AIScreen + sim 通道（不桩父级、不直喂 props）。
  - 输入: `spec.md` AC-1~AC-27 移动端侧判定句、`integration-test.md` IP-4/IP-5/IP-6/IP-7m 断言清单、既有测试范式（`__tests__/sleep/` 单测 + `__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 的 `resetAllRegistries→assemble→installSimChannel→registerSimResponder→push.inject` 装配、`testID`+`accessibilityState.selected` 断言、测试名 `IP-n① AC-m 描述` 惯例）、`data-model.md` TBL-3/TBL-4 载荷
  - 输出: `__tests__/ai/`——`state.test.ts`（分区注册/初值/唯一写入口/浅合并）、`events.test.ts`（聚合取值请求路径、响应校验：缺字段不写入、坏载荷忽略计数、reachable 翻转）、`dialects.test.ts`（7 枚举值与顺序）、`static-scan.test.ts`（AC-24/AC-25/AC-26 静态扫描：`fetch`/`WebSocket`/帧字面量/文案色值字面量/`write('language'` 命中 0）、`it/MoeCatAiScreenIT.test.tsx`（IT-4：控件→请求路径/body/120ms 合并取末值/夹紧/无乐观更新；IT-5：进屏取值回填逐跳/单项应答/坏载荷/未知态/离线只读与恢复/屏外不取值再进屏重取；IT-6：中文 7 卡顺序/非中文提示卡+导航/语言分区零写）、`it/MoeCatAiSettingsChainIT.test.tsx`（IT-7 移动端侧：sim responder 按契约 fixture 回包，四路径闭环三值一致）
  - 不变量: 测试真实渲染 `AIScreen`（不桩父级、不直喂 props）；统一封装本体真实仅 sim 通道替换；不删题不降断言；测试后释放注册（`resetAllRegistries`）
  - 验收点: ↔ AC-1, AC-2, AC-4~AC-14, AC-18~AC-21, AC-23~AC-27；IT-4 / IT-5 / IT-6 / IT-7（移动端侧）；先跑失败（域模块不存在即红），T5~T7 实现后转通过
  - 文件范围: 允许 `__tests__/ai/`（新建）；禁止改 `src/` 任何文件与既有 `__tests__/` 文件
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-mobile && npx jest __tests__/ai && npx tsc --noEmit`
  - 依赖: 无
- [x] T5 [P] 移动端 ai 域基础模块：`dialects.ts` / `state.ts` / `events.ts` / `i18n-entries.ts` / `index.ts` + i18n 键值
  - 完工证据（2026-11-07）：passed——`src/moecat/ai/` 域础模块 5 文件 + `i18n/schema.ts` 联合 + `locales/zh.ts`/`en.ts` 全量补齐；分区 id `'aiSettings'`、initial 五字段 undefined+reachable:false、persist 'none'、owner `'20261102_moecat-ai'`、`writeAiSettings` 唯一写入口；载荷校验（rgb 三通道齐全、范围、枚举）+ 域内忽略计数；comm/registry.ts 零改动（零事件登记）；state/events/dialects/static-scan 组转绿。
  - 输入: `data-model.md` TBL-3（分区字段含 `reachable`）/ TBL-4（载荷）/ §4（方言 7 值：normal/cantonese/sichuan/hunan/henan/shaanxi/northeast）、`server-api.md` API-1（GET `/xiaozhi/ai/settings`、POST 四端点、data 形状）、sleep 域先例（`sleep/state.ts` 唯一写入口、`sleep/index.ts` 幂等 assemble、`sleep/i18n-entries.ts` 键登记 + `i18n/schema.ts` 联合 + `locales/zh.ts`/`en.ts` 值）
  - 输出: `src/moecat/ai/dialects.ts`（7 项常量数组，值集照 §4）、`state.ts`（`AI_SLICE_ID='aiSettings'`、`registerAiSlice()`、initial `{volume:undefined,brightness:undefined,rgb:undefined,dialect:undefined,reachable:false}`、`writeAiSettings(patch)` 唯一写入口）、`events.ts`（`fetchAiSettings()` 进屏聚合取值 + `applyAiResponse(data)` 响应校验回填 + `applySettingResponse(field,data)` 单项应答回填 + `markAiUnreachable()`）、`i18n-entries.ts`（`ai.title/volume/brightness/rgb/dialect/dialect.normal~northeast/dialect.cnOnly/dialect.goLang/unknown/offline`）、`index.ts`（`assembleAi()` 幂等：分区注册 + i18n 登记）、`i18n/schema.ts` 联合追加 + `locales/zh.ts`/`en.ts` 值
  - 不变量: 分区 `persist:'none'`、owner `'20261102_moecat-ai'`；页面零直写（唯一写入口）；响应载荷缺字段/非法不写入对应项；零事件登记（`comm/registry.ts` 不动）；机制层零修改
  - 验收点: ↔ AC-9, AC-18, AC-19, AC-27, AC-25（键集）；令 T4 的 state/events/dialects/static-scan 组转绿
  - 文件范围: 允许 `src/moecat/ai/{dialects,state,events,i18n-entries,index}.ts`、`src/moecat/i18n/schema.ts`、`src/moecat/i18n/locales/zh.ts`、`src/moecat/i18n/locales/en.ts`；禁止改 `src/moecat/comm/`、`src/moecat/store/`、其他域目录
  - 验证命令: `npx jest __tests__/ai && npx tsc --noEmit`
  - 依赖: T4（测试已立、先红）
- [x] T6 [P] 移动端控件三件：`SettingSlider.tsx` / `RgbSliders.tsx` / `DialectCards.tsx`
  - 完工证据（2026-11-07）：passed——自绘滑块（PanResponder track+thumb + adjustable 无障碍动作 increment/decrement/set、set 夹紧不越界回调）、三通道合成单次 onChange、方言 7 卡选中态仅 props 驱动（`testID="ai-dialect-<value>"` + accessibilityState）；控件零网络调用零 store 写、零字面量（定向扫描 0 命中）；IT 渲染断言用例转绿。
  - 输入: `-ui.md` §3.5/§3.6（取值范围/未知态/离线只读前置）、sleep 域卡片范式（`tokens.radius.lg`+`tokens.line`+`tokens.panel`+`accessibilityState.selected`+`testID`）、TBL-3 字段
  - 输出: `src/moecat/ai/controls/SettingSlider.tsx`（自绘 track+thumb 滑块：props `{label,value,minimum,maximum,step,disabled,unknownText,testID,onChange}`；value undefined 呈未知占位；disabled 呈只读；拖动结束（或步进确认）回调 onChange(newV)）、`RgbSliders.tsx`（R/G/B 三滑块组，任一变动合成 `{r,g,b}` 一次回调；三通道整体呈现）、`DialectCards.tsx`（props `{dialect,disabled,onSelect}`：7 卡、选中态由 props（回显值）驱动、`testID="ai-dialect-<value>"`、`accessibilityState.selected`）
  - 不变量: 控件零网络调用零 store 写（只 props + 回调）；色值/文案经 tokens/t()；点选不本地高亮（选中态只随 props 变化，AC-11）；tokens 零字面量
  - 验收点: ↔ AC-2, AC-8, AC-11 的控件侧；令 T4 的 IT 渲染断言中控件取值/选中态用例转绿
  - 文件范围: 允许 `src/moecat/ai/controls/`（新建 3 文件）；禁止改其他任何文件
  - 验证命令: `npx jest __tests__/ai && npx tsc --noEmit`
  - 依赖: T4（测试已立、先红）
- [x] T7 移动端 AI 设置屏与挂载：`AIScreen.tsx` + `nav/registry.ts` AI 行
  - 完工证据（2026-11-07）：passed——`AIScreen.tsx`（265 行：进屏 useEffect 聚合取值、夹紧→语义请求→ok 回填 / 失败轻提示+markAiUnreachable、reachable false 全控件只读+ai.offline、非中文提示卡+navigateTo('Lang')、容忍读分区、页面零直写）+ `nav/registry.ts` 仅 AI 行 component 换 AIScreen（一行 + import）；门禁全绿：`npx jest __tests__/ai` 43/43、`npx tsc --noEmit` 0 错、`npm test` 全量 333 passed/0 failed（7 skipped 既有条件跳过）、定向 lint 0 problems（主代理独立复跑确认）。
  - 输入: `-ui.md` §3 全部（分组编排/交互四态/离线只读）、T5/T6 模块签名、`nav/registry.ts` AI 占位行（`{ id:'AI', ..., component: PlaceholderMain }`）与既有直引屏文件口径、`navigateTo('Lang')`、`useText()`/`useStore` 容忍读范式（`sleep/SleepScreen.tsx` 先例）
  - 输出: `src/moecat/ai/AIScreen.tsx`（进屏 `useEffect` 触发 `fetchAiSettings()`；标题/音量/亮度/RGB/方言区分组；事件处理器：滑块夹紧→`comm.request` POST→应答校验回填或失败态轻提示+`markAiUnreachable`；方言点选同理；`reachable===false` 时控件 disabled + `ai.offline` 提示；非中文分支渲染提示卡 + `navigateTo('Lang')`；`testID="ai-*"` 语义化）+ `nav/registry.ts` AI 行 `component` 换 `AIScreen`
  - 不变量: 上行只经 `comm.request`；页面零直写分区、零写语言分区；无 `fetch`/`WebSocket`/帧字面量；一次一任务不越范围（registry 仅改 component 一处）；120ms 合并依赖 `comm.request` 内建同键防抖（页面不另写节流器）
  - 验收点: ↔ AC-1~AC-5, AC-7, AC-10, AC-13, AC-18~AC-21, AC-23；令 T4 全部用例转绿
  - 文件范围: 允许 `src/moecat/ai/AIScreen.tsx`（新建）、`src/moecat/nav/registry.ts`（仅 AI 行）；禁止改其他任何文件
  - 验证命令: `npx jest __tests__/ai && npx tsc --noEmit && npm test && npm run lint`
  - 依赖: T4, T5, T6
- [x] T8 跨子工程契约一致性收口：IT-7 / IT-8 实跑 + 回填
  - 完工证据（2026-11-07）：passed——主代理收口：① 契约核对双侧与 data-model.md TBL-4 一致（路径/body/data 形状/工具回包文本格式）；② IT-1~IT-8 全部实跑 PASS 并回填 `integration-test.md` §3 与 `quickstart.md` §3；③ 收口增补：5 条 AI 路由补 OPTIONS 预检（对齐工程惯例，复用 BaseHandler.handle_options，补后 49 passed 复跑确认）；④ IT-8 真实进程重启重放（重启期间设备侧变更 60→25 等仍取到新真值，证明值来自设备非本地缓存）。
  - 输入: T1~T3、T4~T7 产物；`integration-test.md` IP-7/IP-8 断言；`data-model.md` TBL-4（契约 fixture 单点真源）
  - 输出: 服务端侧 IT-7/IT-8 用例在 `tests/test_ai_settings.py` 内实跑通过（真实 handler + 设备桩回放契约值）；移动端侧 IT-7 用例 sim responder 按同一 TBL-4 值集回包实跑通过；`integration-test.md` §3 各 IT 小节回填「测试类 + PASS 状态」；双侧契约值与 TBL-4 逐项一致（路径/body/data/工具回包格式）
  - 不变量: 两侧 fixture 值集以 TBL-4 为单点真源，不一致即缺陷回改实现；不桩掉中间模块；零存储断言双侧都跑
  - 验收点: ↔ SC-1, SC-2；IT-7 / IT-8 全绿并回填
  - 文件范围: 允许 `tests/test_ai_settings.py`、`__tests__/ai/it/MoeCatAiSettingsChainIT.test.tsx`（收口修订）、`specs/specs/moecat-ai/specify/integration-test.md`（仅回填测试类与 PASS）；禁止改生产代码（如需改先回任务重开）
  - 验证命令: `python -m pytest tests/test_ai_settings.py -q` ＋ `npx jest __tests__/ai`
  - 依赖: T3, T7

可并行组：{T1, T4}（测试先行，文件不交叉）→ {T2, T5, T6} → {T3}（依赖 T2）与 {T7}（依赖 T5,T6）→ {T8}
依赖顺序：T1, T4 → T2, T5, T6 → T3, T7 → T8

## 20261102_moecat-ai ⑤ 验收纠偏回流批（2026-11-07，F-CHA-05 / D-CHA-08 / UI-CHA-08 / TC-CHA-08）

> 用户原文与拍板见 `specs/changes/20261102_moecat-ai/requirement.md`。顺序铁律：先 SPEC 文档回流（T9）→ 主题与文案登记（T10）→ 屏与控件（T11）→ 补测与验证（T12）；端点 / 分区契约零变更。

- [x] T9 SPEC 五件套与需求台账回流（先文档后实现）
  - 输入: 用户 2026-11-07 验收纠偏原文 + 拍板「按推荐全量对齐」、原型 `AI.dc.html`、已冻结五件套
  - 输出: `spec.md` AC-3 / AC-23 / 术语 / P-4 / 边界判据改写 + F-CHA-05；`design.md` D-CHA-08 / D-IMP-3；`-ui.md` UI-CHA-08 与 §3.7-A 原型几何口径；`integration-test.md` IP-5 断言⑦ / TC-CHA-08；`checklists.md` 口径修订留痕；`requirement.md` / `changes.md` 留档；`loop-state.json` 刷新
  - 不变量: F / INV / SC / 端点 / 分区契约零变更；集成点矩阵缺口 0；实现改动时间戳晚于 SPEC
  - 验收点: ↔ AC-3, AC-23
  - 文件范围: 允许 `specs/specs/moecat-ai/**`、`specs/changes/20261102_moecat-ai/requirement.md`、`specs/changes/changes.md`；禁止改 `src/`、禁止新建需求 ID / 组件
  - 验证命令: `git -C /home/leiyf/esp/xiaozhi-esp32-event diff --stat -- specs/specs/moecat-ai specs/changes/20261102_moecat-ai specs/changes/changes.md`
  - 依赖: 无
- [x] T10 主题 `ai` 域尺寸 / 只读令牌 + 删 `ai.offline` 文案键
  - 输入: UI-CHA-08 §3.7-A 原型几何表、`theme/schema.ts` / `values.ts` 既有键集、`ai/i18n-entries.ts` 与 locales 键登记
  - 输出: `ai.layout`（卡圆角 / 留白 / 间距 / 轨道 / thumb / 只读透明度等）、`ai.font`（标题 / 副标题 / 数值 / 刻度 / 方言卡字号）、`ai.thumbGradient`；`ai.offline` 从 `AI_TEXT_KEYS` 与 zh/en 删除（键集由 schema 推导，无需改 `i18n/schema.ts`）
  - 不变量: 全局 `radius` / `space` / `fontSize` 零改动；色值只在 `values.ts`（AC-25 静态扫描 0 命中）；文案只在 locales；删键后 locales 全量必填仍成立
  - 验收点: ↔ AC-25
  - 文件范围: 允许 `src/moecat/theme/{schema,values}.ts`、`src/moecat/ai/i18n-entries.ts`、`src/moecat/i18n/locales/{zh,en}.ts`；禁止改其它域目录
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-mobile && npx tsc --noEmit`
  - 依赖: T9
- [x] T11 控件与屏全量对齐原型 + 修进度条 + 只读视觉
  - 输入: UI-CHA-08 §3.7-A、`SettingSlider.tsx` / `AIScreen.tsx` / `DialectCards.tsx` 现状、T10 令牌
  - 输出: `SettingSlider` 手势改取事件 `locationX` ÷ 轨道宽、thumb `left = ratio*100%` + `marginLeft = -thumbSize*ratio`、填充与 thumb 对齐、径向渐变 thumb + 12 光晕、原型尺寸与只读透明度；`AIScreen` 删 `ai-offline` 节点与 body 额外 `paddingTop`、只读视觉透传、头图叠放与提示卡几何；`DialectCards` 纵向渐变 + 原型内边距 / 字号 + 只读透明度
  - 不变量: 上行只经 `comm.request`、页面零直写分区、零网络原语 / 零色值 / 零文案字面量；`reachable` 语义与无乐观更新不变；「切换语言」入口保持可点
  - 验收点: ↔ AC-1~AC-8, AC-10, AC-13, AC-21, AC-23~AC-25
  - 文件范围: 允许 `src/moecat/ai/{AIScreen.tsx,controls/SettingSlider.tsx,controls/DialectCards.tsx}`；禁止改 `events.ts` / `state.ts` / `comm/` / `store/` / 其它域
  - 验证命令: `npx jest __tests__/ai && npx tsc --noEmit`
  - 依赖: T9, T10
- [x] T12 缺陷驱动补测 + IT 只读断言改写 + 定向验证
  - 输入: 移动端 `AGENTS.md` §缺陷驱动补测（旧实现为何错 / 新实现为何对）、TC-CHA-08 IP-5 断言⑦、`MoeCatAiScreenIT.test.tsx` 两处 `ai-offline` 断言
  - 输出: 新增 `__tests__/ai/slider-gesture.test.tsx`（手势局部坐标换算 + thumb 首尾不出界 + 旧屏幕坐标实现会误判的对照）；IT 断言改「无 `ai-offline` 节点 + 只读透明度 + disabled」；跑定向 jest / tsc / lint 并回填证据、勾选回流批任务、刷新 `loop-state.json`
  - 不变量: 不删题不降断言；测试执行真实代码（渲染组件并触发真实手势处理器）；AC 派生单测名带 AC 号
  - 验收点: ↔ AC-3, AC-6, AC-23, AC-25 + IP-5
  - 文件范围: 允许 `__tests__/ai/**`、`specs/specs/moecat-ai/tasks/tasks.md`、`specs/specs/moecat-ai/loop-state.json`；禁止改生产代码（如需改先重开任务）
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-mobile && npx jest __tests__/ai && npx tsc --noEmit && npx eslint src/moecat/ai src/moecat/theme`
  - 依赖: T10, T11

可并行组：{T10, T11} 文件不交叉可按「令牌先落、控件后用」顺序执行；T12 依赖两者。
依赖顺序：T9 → T10 → T11 → T12

### 回流批完工证据（2026-11-07，机器判定）

- 门禁：`npx jest __tests__/ai` **49/49 PASS**（含新增 `__tests__/ai/slider-gesture.test.tsx` 6 条缺陷驱动用例）；关联 `__tests__/ai` + theme/nav/placeholder **66/66 PASS**；`npm test -- --runInBand` 全量 **57 suites passed / 355 passed / 7 skipped / 0 failed**；`npx tsc --noEmit` **0 错**；定向 `npx eslint src/moecat/ai src/moecat/theme src/moecat/i18n/locales __tests__/ai` **0 problems**。
- 顺序留痕：SPEC 五件套与台账先落盘（F-CHA-05 / D-CHA-08 / UI-CHA-08 / TC-CHA-08）→ 主题与文案登记 → 控件与屏实现 → 补测与验证；`loop-state.json` 刷新为回流批 verified。
- 验收结论归 ⑤ 人工终验（只读视觉、进度条跟手、原型几何需在 Web / 真机目视确认）。

## 20261102_moecat-ai ⑤ 验收纠偏回流批（2026-11-07，F-CHA-06 / DM-CHA-06 / UI-CHA-09 / API-CHA-06）

> 用户原文「移动端 ai 界面没按界面原型来」（附 web 截图），拍板「改回原型方言集」。顺序铁律：先 SPEC 文档回流（T13）→ 服务端值集（T14）→ 移动端枚举 / 文案 / 图映射（T15）→ 补测与验证（T16）；端点路径 / 请求体 / 载荷形状契约零变更。

- [x] T13 SPEC 回流（先文档后实现）
  - 输入: 用户验收纠偏原文 + 拍板「改回原型方言集」、原型 `AI.dc.html` 方言 7 值、已交付素材 `dialect-1..7`（按原型绘制）
  - 输出: `data-model.md` §4 表改 `mandarin/cantonese/shanghai/sichuan/changsha/wu/minnan` + DM-CHA-06；`spec.md` F-CHA-06；`-ui.md` UI-CHA-09；`server-api.md` API-CHA-06
  - 不变量: 端点 / 分区 / 载荷形状零变更；AC 判据文字零变更（AC-10「7 张卡且顺序固定」取值集随 §4 更新）
  - 验收点: ↔ AC-10, AC-12
  - 文件范围: 允许 `specs/specs/moecat-ai/**`
  - 依赖: 无
- [x] T14 服务端方言校验值集改回原型 7 值
  - 输入: `data-model.md` §4（DM-CHA-06）
  - 输出: `core/api/ai_settings_handler.py` `DIALECT_VALUES` 改 7 值；`tests/test_ai_settings.py` 枚举断言同步
  - 不变量: 非枚举拒绝路径与 `INVALID_PARAM` 语义零变更；零存储断言零变更
  - 验收点: ↔ AC-12
  - 文件范围: 允许 `core/api/ai_settings_handler.py`、`tests/test_ai_settings.py`
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-server && python -m pytest tests/test_ai_settings.py -q`
  - 依赖: T13
- [x] T15 移动端方言枚举 / i18n 键 / 素材图映射 + web SVG 铺满缺陷修复
  - 输入: DM-CHA-06、UI-CHA-09；web 端实测（svg 不随 `absoluteFill` 拉伸，固有 300×150）
  - 输出: `ai/dialects.ts` 值集；`ai/i18n-entries.ts` + `locales/{zh,en}.ts` 键与显示名；`assets/registry.entries.ts` 图映射 `dialect-1..7` ↔ 排序 1~7；`SettingSlider.tsx` / `DialectCards.tsx` 全铺满 SVG 补显式 `width/height="100%"`（web 缺陷，native 零影响）
  - 不变量: 页面零直写 / 未知态 / 只读视觉口径零变更；色值全令牌、文案全 locales（AC-25 静态扫描口径不变）
  - 验收点: ↔ AC-10, AC-11, AC-12, AC-25
  - 文件范围: 允许 `src/moecat/ai/**`、`src/moecat/i18n/locales/{zh,en}.ts`、`src/moecat/assets/registry.entries.ts`、`__tests__/ai/**`
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-mobile && npx jest __tests__/ai && npx tsc --noEmit && npx eslint src/moecat/ai`
  - 依赖: T14 可并行（文件不交叉）
- [x] T16 全量门禁与 Web 目视验证
  - 输入: T14 / T15 产出
  - 输出: 门禁证据（见下）；Web 目视（未知态 / 已知态 / 方言卡）与原型逐项吻合
  - 依赖: T14, T15

### 回流批完工证据（2026-11-07，机器判定）

- 门禁：移动端 `npx jest __tests__/ai` **49/49 PASS**、定向 `npx eslint src/moecat/ai` **0 problems**、`npx tsc --noEmit` 仅既有 `MoeCatNavIT`/`nav.test` 的 `CommonActions.popToTop` 类型漂移错（stash 掉本批改动同样出现，属既有、与本批无关）；服务端 `python -m pytest tests/test_ai_settings.py -q` 全部 PASS。全量 `npm test` 中 2 个既有失败（`nav.test.tsx` / `MoeCatNavIT`）与本批无关（同上既有依据）。
- Web 目视：临时调试入口 + Edge headless 截图比对——未知态（整卡只读降透明 + `未知` 右对齐）、已知态（渐变填充轨道 + 发光 thumb + 右侧数值）、方言 7 卡图文对应，均与原型 `AI.dc.html` 结构一致；验证用临时入口已删除。
- 验收结论归 ⑤ 人工终验（Web / 真机目视）。

## 20261115_ai-switch-recover 设备切换后 AI 页可达性随设备重算

本需求目标：切换默认设备后 `aiSettings` 立即复位未知态（旧值不冒充），切换后新设备在线沿（含 comm 竞态回放帧）自动重取恢复可编辑；仅移动端，服务端与设备端零改动。
本需求独立验证：`npx jest __tests__/ai/ai-switch-recover.test.ts __tests__/ai/it/MoeCatAiSwitchRecoverIT.test.tsx` 全绿 + 既有 `__tests__/ai` 套件无回归即视为本需求完成。

- [x] T17 [P] 单元测试先行：ai 域切换复位与逐设备在线沿（先写、跑失败）
  - 输入: spec.md F-10 / AC-31~AC-33、design.md 20261115 增量节（三点结论）、data-model.md TBL-3（复位语义 + merge 口径）；输出: `__tests__/ai/ai-switch-recover.test.ts`——AC-31 复位（镜像 currentId A→B → 分区四值 undefined + reachable=false；零上行；A→B→C 链式）、AC-32 逐设备沿（per-device 记忆、A 记忆不抑制 B 首帧、同设备重复 online:true 不重复触发、沿触发恰 1 次 GET）、AC-30 回归（零定时器/零轮询扫描仍 0）；不变量: `writeAiSettings` 仍是唯一写入口、页面零直写、收集器只读消费不写 device 分区；验收点: ↔ AC-31, AC-32, AC-30（回归）；文件范围: 允许 `__tests__/ai/ai-switch-recover.test.ts`（新增），禁止改 `__tests__/ai/` 其它既有用例与 `src/moecat/comm/`；验证命令: `npx jest __tests__/ai/ai-switch-recover.test.ts`（实现前须红）；依赖: 无
- [x] T18 ai 域实现：events.ts 沿记忆逐设备 Map + ai/index.ts 切换复位订阅
  - 输入: T17 用例；输出: `src/moecat/ai/events.ts`——`lastKnownOnline` 单值改为按帧 `d.deviceId` 的模块级 Map（`lastKnownOnlineByDevice`，无淘汰；无 deviceId 帧不记忆不触发；`__resetAiEventsForTest` 同步清 Map；沿判定 prev!==true && next===true 按设备独立）；`src/moecat/ai/index.ts`——装配期登记 `devices` 镜像订阅恰 1 处（模块级防御订阅、装配时对齐基准不复位；currentId 变化即 `writeAiSettings({ ...AI_SETTINGS_INITIAL })` 整分区复位，清除态零造值零上行）；`src/moecat/ai/state.ts`——aiSettings 分区注册换自定义 merge（显式 undefined=移除键，仿 comm `deviceSliceMerge`，支撑复位；对既有无 undefined 写入零影响）；不变量: INV-3 写入口唯一（复位经 writeAiSettings）、AC-24 静态扫描面不变（非帧消费、不解析帧载荷）、零定时器零轮询；验收点: ↔ AC-31, AC-32, AC-30、T17 全绿；文件范围: 允许 `src/moecat/ai/{events,index,state}.ts`；禁止改 `src/moecat/comm/`（回放派发归 moecat-app/T45）、禁止改 AIScreen 与控件；验证命令: `npx jest __tests__/ai/ai-switch-recover.test.ts __tests__/ai/events-online-edge.test.ts` + `npx tsc --noEmit`；依赖: T17
- [x] T19 集成测试 IT-11：MoeCatAiSwitchRecoverIT 落地 + 回填
  - 输入: integration-test.md IP-11 五组断言（切换复位 / B 首帧触发 / A·B 隔离 / 回放可见 / 幂等）；输出: `__tests__/ai/it/MoeCatAiSwitchRecoverIT.test.tsx`——真装配（Store→Comm(sim)→Navigator + 真渲染 AIScreen 常驻）、镜像经 `applyServerList` 真实写入口切换 A→B、帧经真实推送通道注入（含 B 快照先于镜像更新到达的竞态编排，依赖 moecat-app/T46 的回放派发已就绪）；断言 5 组逐条兑现；测试类名回填 integration-test.md IP-11 小节；不变量: 装配同构（不桩 Navigator/Store/Comm、不直写分区喂值）；验收点: ↔ IP-11 / IT-11（AC-31~AC-33）；文件范围: 允许 `__tests__/ai/it/MoeCatAiSwitchRecoverIT.test.tsx`（新增）、`specs/specs/moecat-ai/specify/integration-test.md`（仅回填行）；验证命令: `npx jest __tests__/ai/it/MoeCatAiSwitchRecoverIT.test.tsx`；依赖: T18, moecat-app/T45
  - 可并行组: {T17, T44}（互不重叠）；依赖顺序: {T17, T44} → T18 → {T19, T46}

## 20261121_ai-settings-relocate AI 设置语言化（移动端呈现与设置卡迁入）
本需求目标：AI 页方言卡（7值+骨架端点+非中文提示卡）替换为语言卡（2值+真链路），并迁入角色卡/唤醒词卡（作用于默认设备）；离线统一只读视觉
本需求独立验证：AI 页渲染 2 语言卡 + 1 角色卡 + 1 唤醒词卡、选语言经服务端写设备 NVS 后回填、点角色卡进选择屏 detail 模式、方言/提示卡零残留
- [x] T47 [P] 删除方言卡组/非中文提示卡/zhMode 分支与方言相关 i18n 键（ai.*dialect* 与提示卡键）、asset registry 方言 7 图登记删除
  - 输入: F-4 改写/F-5 废止/UI-CHA-09；输出: 方言零残留；不变量: 音量/亮度/氛围灯卡零改动、页面其余结构不动；验收点: ↔ AC-13/AC-14 废止 + grep dialect 零残留；文件范围: 允许 xiaozhi-esp32-mobile/src/moecat/ai/（AIScreen.tsx/DialectCards.tsx/dialects.ts/i18n-entries.ts）与 assets registry 方言段、__tests__/ 对应用例；验证命令: cd xiaozhi-esp32-mobile && pnpm jest src 路径对应用例 -q + npx tsc --noEmit（本次改动文件零新增错误）
  - 依赖: 无
- [x] T48 [P] aiSettings 分区增 language 字段（写入来源恰两类：响应回填 + 设备切换复位）、删 dialect 字段与方言 7 值集合
  - 输入: DM-CHA-09；输出: 分区 schema 与初始态更新；不变量: 零乐观更新、分区其余字段不动；验收点: ↔ INV-3/INV-1 改写口径；文件范围: 允许 src/moecat/ai/store.ts（分区注册段）；验证命令: 分区既有单测
  - 依赖: 无
- [x] T49 语言卡渲染（2 张：name/icon 来自 GET /xiaozhi/ai/languages 清单，零端上硬编码）+ 当前值经 GET /xiaozhi/ai/settings 的 language 字段回填 + 点选调 POST /xiaozhi/ai/settings/language（选中态只由应答回显切换）
  - 输入: T46/T47/T48 前置清理 + server-api §1.15 契约；输出: 语言卡组组件（DialectCards 同构重做）；不变量: 图标走 asset(id) 缺项占位、设备离线只读视觉零状态文案、非清单值不发请求；验收点: ↔ AC-10、AC-11、AC-12；文件范围: 允许 src/moecat/ai/（新 LanguageCards.tsx + AIScreen 卡片区 + api/events 请求封装段）、__tests__/ai/；验证命令: pnpm jest __tests__/ai -q + npx tsc --noEmit
  - 依赖: T47, T48
- [x] T50 角色卡（1 张：点击进角色选择屏 detail 模式携带默认设备 id → 选中即绑定 + 设备镜像刷新 → 返回 AI 页；离线只读）
  - 输入: F-11 + CHK-7 裁定；输出: 角色卡与导航联动；不变量: 复用 detail 模式零新增模式、角色值不写 aiSettings；验收点: ↔ AC-34、AC-35；文件范围: 允许 src/moecat/ai/AIScreen.tsx 角色卡段、src/moecat/ai/nav.ts 或同等导航入口、__tests__/ai/；验证命令: pnpm jest __tests__/ai -q
  - 依赖: T47
- [x] T51 唤醒词卡（1 张：词表 GET /xiaozhi/wake-words + 复用详情屏选择弹层形态 + 选中调设备更新接口仅携 wake_word + 回显；离线只读）
  - 输入: F-12 + CHK-8 裁定；输出: 唤醒词卡与弹层；不变量: 端上零硬编码词表、离线只读；验收点: ↔ AC-36；文件范围: 允许 src/moecat/ai/（唤醒词卡 + 弹层复用段）、__tests__/ai/；验证命令: pnpm jest __tests__/ai -q
  - 依赖: T47
- [x] T52 AI 页单测与集成测试落地：AC-10~12/34~36 带号用例 + IT-9/10/11 集成测试类 + 测试类名回填 integration-test.md
  - 输入: integration-test.md IP-9/10/11；输出: 测试文件 + 回填；不变量: 断言到选中态/请求体/导航目标值层；验收点: ↔ IT-9/10/11；文件范围: 允许 xiaozhi-esp32-mobile/__tests__/、specs/specs/moecat-ai/specify/integration-test.md 回填段；验证命令: pnpm jest __tests__/ai __tests__/it -q
  - 依赖: T49, T50, T51
- 批次排布：批2 = T47/T48 并行 → T49/T50/T51 并行（文件范围: 卡片区各自分文件不交叉）→ T52；依赖顺序：T47, T48 → T49/T50/T51 → T52

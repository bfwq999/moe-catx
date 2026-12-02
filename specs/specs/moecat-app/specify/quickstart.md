# 可运行验证：moecat-app（命令唯一落点）

> 本份是**执行命令的唯一落点**（`spec.md` 与 tasks 不双写命令）。接口契约见 `xiaozhi-esp32-mobile-api.md`，机制结构（分区/推送帧与统一响应体/登记项/双通道/资源/令牌/守卫/导航）见 `data-model.md`，跨单元集成点见 `integration-test.md`。
> 本组件**机制层条目（F-1~F-8）只验收机制**：不验收具体图片、具体请求/事件、具体令牌取值、**具体语种与译文**、**也不验收服务端真实端点与 app 侧 WS 推送本身**（归本组件 server 份 `xiaozhi-esp32-server-api.md`，〔第 9 轮〕`20261104_moecat-server-channel` 并入本聚合根，CHK-11）。**归属需求条目 F-9（登录界面与本地登录会话，归 `20261103_moecat-auth`）的验证手段在本文 §3 S-9 / §4 P-9 / §2 第 4 行 IT-10 落位**——同组件、同命令入口，不另起验证文件。

## 1. 前置

| 项 | 命令 / 事实 | 备注 |
|---|---|---|
| 工作目录 | `cd xiaozhi-esp32-mobile` | 所有命令都在**子工程目录内**执行，不在仓库根 |
| Node | `node -v`（要求 ≥ 22.11） | `package.json` engines 现状 |
| 依赖安装 | `npm install` | **当前工程无 `node_modules/`**，首次必跑；DEC-1/DEC-2 已定稿——随 ③ IMPLEMENT 安装 `@react-navigation/native`+`bottom-tabs`+`native-stack`+`react-native-screens`+`react-native-gesture-handler`+`react-native-svg` 并更新 lock |
| iOS | 不可在本环境构建（WSL） | 记 `SKIPPED(env)`，不判 FAIL |
| Android | 未验证工具链 | 同上；真机目视归 ⑥ |

## 2. 自动判据（本条"机制层完成"的最小集合，CHK-7）

| # | 目的 | 命令 | 通过标准 |
|---|---|---|---|
| 1 | 单元测试（按 AC 派生） | `npm test` | 全绿；新增用例名含 `AC-n`，既有用例通过数不降（SC-4）；旧入口文件不存在（AC-25，IT-6⑦） |
| 2 | 类型检查（L2） | `npx tsc --noEmit` | 0 error |
| 3 | Lint（L2） | `npm run lint` | 0 error（既有告警不新增） |
| 4 | 集成测试（`integration-test.md` 的 IT-1~IT-14） | `npx jest --testPathPattern='__tests__/it/' --runInBand` | 14 个测试类全绿（`MoeCatRealServerIT` 需真实服务端，环境不具备时 `it.skip` 并在报告写明数量与原因） |
| 5 | Web 起服务（人工看导航与配色） | `npm run web` | 编译成功、页面可打开（浏览器人工目视，归 ⑥ 但不阻塞 L1/L2） |
| 6 | 覆盖率地板（既有门槛不被击穿） | `npm run test:coverage` | statements ≥ 25 / branches ≥ 20 / functions ≥ 20 / lines ≥ 25 |

## 3. 静态扫描（AC-12 / AC-15 / AC-19 / AC-30 / AC-34 / AC-35 / **AC-36** / **AC-37** / **AC-40** / **AC-46** / **AC-49** 的机判手段）

> 下列命令的**命中数必须为 0**（S-4/S-6 为“只允许出现在指定文件”、S-8 第三条为“只允许 1 处写入入口”）；扫描范围固定为下列路径，豁免仅限各机制自身的「唯一登记/取值处」（S-8 第一条豁免 `i18n/locales/`，即**唯一文案出处**）。

| # | 目的 | 命令 | 说明 |
|---|---|---|---|
| S-1 | AC-12 未声明色值 | `grep -rnE "#[0-9A-Fa-f]{3,8}|rgba?\(" src/moecat --include='*.ts' --include='*.tsx' \| grep -v 'theme/values.ts'` | 命中 0；唯一豁免 `src/moecat/theme/values.ts`（唯一取值表，AC-10/AC-12） |
| S-2 | AC-15 资源路径字面量 | `grep -rnE "require\(['\"][^'\"]*\.(jpg\|png)" src/moecat --include='*.ts' --include='*.tsx' \| grep -v 'assets/registry.entries.ts'` | 命中 0；唯一豁免 `src/moecat/assets/registry.entries.ts`（资源登记处，登记方在此写来源） |
| S-3 | AC-19 页面不含通道分支 | `grep -rnE "\b(net\|sim\|createChannel\|push\.state)\b" src/moecat/screens src/moecat/nav --include='*.tsx' --include='*.ts'` | 命中 0（页面只经 `useStore` 读值、经统一请求封装发上行，第 7 轮无动作层；`mode` 与连接状态不得外泄，通道实现也不得被页面取得 → S-7） |
| S-4 | AC-30 机制层不内置请求/事件 | `grep -rnE "registerRequest\(\|registerEvent\(" src/moecat/comm` | 仅 `registry.ts` 有定义、`MoeCatCommProvider.tsx` 无调用；机制交付时登记表为空集 |
| S-5 | **AC-34 零设备直连（第 4 轮新增）** | `grep -rniE "bluetooth\|espnow\|ble_\|gatt\|device_ip\|device_addr" src/moecat --include='*.ts' --include='*.tsx'` 然后跑 `grep -niE "bluetooth\|ble\|espnow\|udp" package.json`；再跑 `grep -rnE "store\.write\(['\"]device\|write\(DEVICE_SLICE_ID" src/moecat` | 前两条命中 **0**（无蓝牙/设备地址类代码与依赖）；第三条**命中只能是 `comm/comm.ts` 一处**（设备事实的唯一写入入口；实现经 `DEVICE_SLICE_ID` 常量，模式含常量写法，〔第 12 轮批 2 修正〕） |
| S-6 | **AC-35 推送帧编解码单点（第 4 轮新增，第 7 轮收窄为仅下行）** | `grep -rlnE "JSON\.(parse\|stringify)" src/moecat/comm` | 命中文件**只允许两类**：`comm/frame.ts`（WS 帧唯一编解码处：下行业务帧 + 上行控制帧）与 `comm/channel/request.ts`（上行 HTTP 请求体序列化/响应体解析——HTTP 语义非帧，第 7 轮；〔第 12 轮批 2 修正〕文件名随实现目录树 `channel/request.ts`，原 `channel/net.ts` 为第 4 轮旧名）；其它位置（含页面与测试工具）出现 JSON 拼接即违规；「帧解码点与响应体解包点各 = 1」由 IP-8 断言④静态计数接住 |
| S-7 | **AC-36 / INV-11 页面对帧与通道零感知（第 5 轮新增，第 7 轮改写）** | ① `grep -rnE "t: *'evt'\|\{t:\|PushFrame\|WireFrame" src/moecat/screens src/moecat/nav --include='*.tsx' --include='*.ts'`；② `grep -rnE "\b(net\|sim)\b\|createChannel\|push\.state\|channel\.mode\|new WebSocket\|fetch\(" src/moecat/screens src/moecat/nav --include='*.tsx' --include='*.ts'` | ①② 命中 **0**（页面不写帧结构字面量、不触碰通道类型与网络原语）；**豁免说明（第 7 轮）**：`useMoeCatComm` / `getComm` / `request(` 经统一请求封装入口命中**不算违规**（页面事件处理器直接调封装），直用 `fetch`/`WebSocket` 才算（已含在 ②）；原「`actions/` 目录无文件」「动作层不越机制层直连网络」两条随第 7 轮作废（无动作层） |
| S-8 | **AC-37 / AC-40 界面零文案字面量 + 语言状态单一真源（第 6 轮新增）** | ① `grep -rnP "['\"][^'\"]*[\p{Han}\p{Hiragana}\p{Katakana}\p{Hangul}][^'\"]*['\"]" src/moecat --include='*.tsx' --include='*.ts' \| grep -v 'i18n/locales/'`；② `grep -rnP "['\"][^'\"]*[\p{Han}\p{Hiragana}\p{Katakana}\p{Hangul}][^'\"]*['\"]" src/moecat/i18n/schema.ts`；③ `grep -rnE "write\(\s*['\"][^'\"]*(lang\|locale)" src/moecat --include='*.ts' --include='*.tsx'` | ① 命中 **0**（界面代码内**无用户可见文案字面量**；**豁免** `src/moecat/i18n/locales/<lang>.ts`，即唯一文案出处）；② 命中 **0**（`i18n/schema.ts` 只声明键名，零文案字面量）；③ 命中**只能 1 处**（语言分区写入入口唯一，界面与各屏不得另写语言状态——AC-40） |
| S-9 | **AC-46 / AC-49 登录态单一真源 + 零真实后端（第 10 轮新增）** | ① `grep -rnE "signedIn|signed_in|isLogin|isLoggedIn" src/moecat --include='*.ts' --include='*.tsx'`；② `grep -rnE "write\(['\"]session" src/moecat --include='*.ts' --include='*.tsx'`；③ `grep -rnE "xiaozhi_token|xiaozhi_user|AsyncStorage|fetch\(|WebSocket" src/moecat/auth` | ① 命中**只允许** `auth/types.ts`（类型声明）、`auth/index.ts`（唯一读写实现）、`auth/LoginScreen.tsx`（只读呈现）与 `launch/` 的守卫只读，**界面内不得出现登录态本地副本**；② 命中**只能 1 处**（会话分区写入入口唯一，INV-13）；③ 命中 **0**（本条零持久化键、零真实后端、零网络原语）——与 §4 P-9 的网络桩断言互证 |
| S-10 | **AC-50 / AC-51 / AC-53 统一头部单点 + 零自绘头部（20261110_moecat-header 新增）** | ① `grep -rnE "goBack\(|返回" src/moecat/me src/moecat/device src/moecat/sleep --include='*.tsx' \| grep -v 'ScreenShell'`；② `grep -rnP "['\"][^'\"]*[\p{Han}][^'\"]*['\"]" src/moecat/nav --include='*.ts' --include='*.tsx'`；③ `grep -c "titleKey" src/moecat/nav/registry.ts`；④ `grep -c "header: 'none'" src/moecat/nav/registry.ts` | ① 命中 **0**（套外壳屏内零自绘返回控件 / 标题栏）；② 命中 **0**（注册表与外壳零中文文案字面量）；③ 命中 **20**（每个套外壳注册项各恰 1 个 `titleKey`、无 `title:` 残留；`20261117_sleep-converge-real` 删 `SleepTheme` 行后 21→20）；④ 命中 **5**（登录页 + 四个页签根屏声明 `none`、不套外壳）——与 AC-50 / AC-51 / AC-53 的渲染断言互证 |

> 豁免不扩大到其它文件；若 S-2 命中结果含其它文件，按违规处理。

## 4. 端到端手验（Web 端，人工 5 分钟）

> 组件现状含登录界面（F-9，归 `20261103_moecat-auth`）：机制层手验仍从「零守卫」与「注册测试守卫」两条路径走；登录链路另按 **P-9** 单走一遍（冷启动 → 登录界面 → 写会话 → 主界面）。**P-1 / P-1′ 需临时撤除登录守卫登记**（本轮只落设计态草稿、尚未实现；撤除属测试装配，验完恢复，不得留在交付代码里）；`MoeCatEntryIT` 的「零守卫冷启动」断言同此装配。

1. `npm run web`，浏览器打开应用。
2. **P-1 零守卫 → 主界面**：冷启动直达 Moe-Cat 首页；底部四入口齐备、首页选中（选中色取 `accent`、指示条渐变取 `gradientNav`，具体取值以 `theme/values.ts` 为准）。旧入口已删除，不存在任何旧主入口项。
3. **P-1′ 注册测试守卫 → 拦截**：在开发期临时 `registerLaunchGuard` 注册一个 `evaluate: () => false`、`fallback` 渲染占位文本的守卫 → 冷启动只出现该占位文本，四个主入口与主页面内容均不出现、导航条不存在；把 `evaluate` 改为 `true` 或移除注册 → 直接进主界面。手验后**撤掉该临时注册**（不得留在交付代码里）。
4. **P-2 切换与保持**：点 AI → 睡眠 → 我的 → 首页；每次内容区更换、选中态迁移、无白屏。从首页进「表情库」再切到 AI、再切回首页，应仍在表情库（CHK-2 已定稿：主入口各自独立栈）。
5. **P-3 逐层返回**：进入子页后按返回，逐层退回；栈空再返回不退出、不空白（Android 物理返回键口径 CHK-1 已定稿：非首页回首页、首页退出应用）。
6. **P-4 状态中心与通信**：占位骨架的设备摘要应显示「未连接」（零分区写入时取初始值）；在 dev 面板用测试分区写入一次值，切屏后目标屏首帧即读到该值（AC-27/AC-21）。**默认装配为 `sim` 本地回环通道，全程无网络请求（浏览器 Network 面板为空，AC-23）**；手工把装配改为 `net` 并注入假 `http.baseUrl`/`ws.url` 后，Network 面板只出现**服务端地址**、无任何设备端地址（AC-34）；dev 面板注入推送帧后界面随之更新（AC-35，注帧按钮）、上行经统一请求封装得到统一响应体（状态/错误码/错误描述，AC-41）。**注：注帧/注值按钮属 dev 面板（测试装配位），不是产品界面的一部分；产品屏内不得出现任何“命令输入 + 发送”控件。**
7. **P-5 资源与令牌机制**：把 `theme/values.ts` 里 `accent` 改一个值 → 刷新后导航选中色随之变化（AC-11）；页面中任意图片位置在**零登记**时显示灰块占位、不报错不白屏（AC-14/AC-31）。
8. **P-6 页面交互形态（第 5 轮新增，AC-36）**：逐屏目验 5 个主页面 + 占位骨架：交互只有**点击入口 / 返回 / 切换**三类常规控件；屏上不存在命令输入框、发送按钮、帧日志、连接状态字样；用户可见文案不出现“指令/帧/通道/超时”等机制术语（机制词汇只在 dev 面板）；跑一次 S-7 两条命令均命中 0（页面直接调统一请求封装为允许形态，第 7 轮）。
9. **P-7 语言切换与回落（第 6 轮新增，AC-37~AC-40）**：在测试语种取值表里给同一文案键填两种语种值 → 触发语言切换 → 界面**所有**引用该键的位置同时变为新语种、**不需刷新**（AC-38）；把某语种的某个键**删掉** → 切到该语种后该处显示**默认语种**的文案；默认语种也删 → 显示**键名**、不白屏（AC-39）；在界面源码里搜不到任何用户可见文案字面量（跑 S-8，命中 0）（AC-37）；切换后只在状态中心的语言分区里看得到当前语言这一处（AC-40）。**注：本条零预置语种与译文，手验用测试语种文件，验完撤掉，不得留在交付代码里。**
10. **P-9 登录链路（第 10 轮新增，AC-42~AC-49）**：`npm run web` 冷启动 → 只见登录界面（无四入口、无导航条）；① 空表单点登录 → 就地提示「缺项」；② 填手机号 + 验证码但不勾协议 → 提示「协议未同意」；③ 填非法手机号 → 提示「手机号非法」；④ 手机号带空格/连字符但去分隔符后为 11 位 → 校验通过；⑤ 点获取验证码 → 倒计时 60→0、期间按钮禁用、重复点不重置、归零后可重发；⑥ 合法提交 → 直接进 Moe-Cat 首页（**无需刷新/重启**）、四入口齐备、首页选中；⑦ 刷新页面（冷启动重放）→ 回到登录界面（本期不持久化）；⑧ 点微信 / 本机号码（iOS 下另点 Apple）→ 只出现「暂未开放」提示、会话不变；⑨ 浏览器 Network 面板**全程为空**（零真实短信/账号请求），跑 S-9 三条命令核对静态口径；⑩ 界面源码搜不到用户可见文案字面量与色值字面量（S-8 / S-1）。
11. **视觉基线**：深底（取 `bg` 键）、无手机外层装饰、无屏间切换列表/通讯日志/Tweaks 面板（INV-1）。

> 真机（Android）目视与 iOS 目视归 ⑥ 用户验收；本条不据此判 FAIL，但须在交付报告注明"未执行，原因"。

## 5. 预期输出与跳过规则

- `npm test`：列出按 AC 派生的用例（含 IT-6⑦ 的旧入口文件不存在断言）；总失败数 0。
- `npx jest --testPathPattern='__tests__/it/'`：列出 14 个 `*IT` 测试类（`MoeCatNavIT` / `MoeCatCommIT` / `MoeCatAssetsIT` / `MoeCatThemeIT` / `MoeCatChannelSwapIT` / `MoeCatEntryIT` / `MoeCatStoreIT` / `MoeCatChannelIT` / **`MoeCatI18nIT`** / **`MoeCatAuthIT`** / **`MoeCatRealServerIT`** / **`MoeCatHeaderIT`** / **`MoeCatHeaderBackIT`**）；其中 `MoeCatEntryIT` 必须从**零守卫冷启动**起手断言主界面（不依赖登录界面），并另用测试注册的守卫断言拦截路径；`MoeCatChannelIT`（IP-8）**不依赖真实服务端、本期必跑**；`MoeCatI18nIT`（IP-9）**不依赖真实服务端与真实语种清单、本期必跑**（测试在自身登记处注册语言分区与两语种取值表）；`MoeCatRealServerIT`（IP-11）需真实 `xiaozhi-esp32-server`（8003 + 可注册测试账号），本环境缺省 `it.skip` 登记 SKIPPED(env)、CONVERGE 闸门前环境具备时必跑。
- 跳过（`it.skip`）必须同时满足：① 该项依赖本环境不可得的能力（Vite 产物、真机）；② 在交付报告写明"跳过 N 条 + 原因 + 升级条件"。**跳过 ≠ 通过**，CONVERGE 闸门前必须实跑过一次。
- 环境不可达（iOS 构建、Android 工具链）：记 `SKIPPED(env)`，不伪装 PASS（`xiaozhi-esp32-mobile/AGENTS.md` 三层测试纪律）。

## 6. 回滚验证（本条可逆）

```bash
cd xiaozhi-esp32-mobile
# 回滚 = 还原根入口 + 删除新增域目录（旧入口已物理删除，不随回滚恢复）
git checkout -- App.tsx
rm -rf src/moecat
```

回滚后 `npm test` 应回到改动前的通过状态（既有用例不受影响；INV-7 / AC-25 擦除口径不变）。

## 7. 变更记录

- 2026-11-14 **旧入口物理删除收口（用户直接拍板，不立需求台账）**：§2 第 1 行改「既有用例通过数不降 + 旧入口文件不存在（AC-25，IT-6⑦）」；§4 P-1 去「旧小智界面文案 / 旧主入口词」目验（旧入口已删除）；§5 预期输出去「既有 6 个旧测试文件先行」段（旧用例已删）；§6 回滚命令去 `src/theme.ts`、口径改「旧入口已物理删除，不随回滚恢复」。（受影响 AC-24, AC-25, AC-26）
- `20261117_sleep-converge-real` **sleep 组件回流：S-10③ 计数回退（CHK-1 定稿）**（2026-11-17）：`SleepTheme` 子屏随睡眠档位收敛删除（注册表 26→25 项、套外壳 21→20 屏），S-10③ `titleKey` 命中 21→20、④ `header: 'none'` 命中仍 5；实跑随该需求实现期回归。（受影响 AC-50, AC-52, AC-53）
- `20261110_moecat-header` 新增统一头部的机判手段：§3 标题补 AC-50 / AC-51 / AC-53，**新增 S-10**（屏内零自绘返回控件 / 注册表与外壳零中文文案字面量 / 26 行 `titleKey` 计数），与 IP-13 的真实装配渲染断言互证；§2 IT 清单随设计份新增 IT-13 / IT-14（受影响 AC-50, AC-51, AC-52, AC-53, AC-54）。定稿轮（2026-11-10，用户 CHK-26/27 答复）按 21 屏套外壳 / 5 屏不套外壳改写 S-10 判据：`titleKey` 命中 21、`header: 'none'` 命中 5，静态扫描只覆盖套外壳屏（受影响 AC-50, AC-52, AC-53）。

- `20261102_moecat-shell` **第 12 轮定稿冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」）：§1 依赖安装行 DEC-1/DEC-2 定稿；§2 第 4 行改 **IT-1~IT-11**（补 `MoeCatRealServerIT` SKIPPED(env) 口径，修正第 11 轮 IP-11 登记后本份漏更的漂移）；§4 P-2（CHK-2 独立栈定稿）/P-3（CHK-1 Android 返回键定稿）口径落定（受影响 AC-3, AC-7, AC-33）。
- `20261102_moecat-shell` 首轮建立 §1~§6（命令与静态扫描手段，受影响 AC-12, AC-15, AC-19, AC-25, AC-30）。
- `20261102_moecat-shell` 按用户 2026-11-03② 纠偏：§2 逐新 IT-1~IT-7；§3 改为 S-1~S-4（删旧命令表相关项）；§4 手验改为守卫链与机制口径（受影响 AC-14, AC-19, AC-23, AC-24, AC-27~AC-32）。
- `20261102_moecat-shell` 按用户 2026-11-04 纠偏（对话对象与拓扑）：header 加“不验收服务端真实通道”口径；§2 第 4 行改 IT-1~IT-8（7→8 类）；**§3 新增 S-5（AC-34 零设备直连 + 设备分区写入入口唯一）与 S-6（AC-35 帧编解码单点）**，S-3 字面量集由 `sim|ws|poll|createTransport` 改为 `net|sim|createChannel|push.state` 并扩大扫描到 `nav/`；§4 P-4 补 `net` 装配下“只看到服务端地址”与两路注帧一致的目验；§5 IT 类名 `MoeCatTransportSwapIT` → `MoeCatChannelSwapIT`、新增 `MoeCatChannelIT`（受影响 AC-19, AC-23, AC-34, AC-35）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 5 轮纠偏（页面交互形态去指令化）：header 加“不验收具体动作函数”；§3 标题加入 AC-36，**新增 S-7（页面零命令字面量 / 零通信端口直用 / `actions/` 目录无文件 / 动作层不越机制层直连网络，4 条命令）**；S-3 说明改“页面只经 `useStore` 读值、经动作函数触发”；**S-4 命令由 `registerCommand\(` 改为 `registerRequest\(`**（口径改“不内置请求/事件”）；S-5/S-6 的“本轮新增”改“第 4 轮新增”、S-6 违规面补动作层；§4 P-4 注明注帧按钮属 dev 面板而非产品界面，**新增 P-6 页面交互形态目验**（原“视觉基线”项序 8→9）（受影响 AC-19, AC-30, AC-31, AC-35, **AC-36**）。
- `20261104_moecat-i18n` 新增多语言机制的机判与手验：header 加“不验收具体语种与译文”；§2 第 4 行改 IT-1~IT-9（8→9 类）；§3 标题加入 **AC-37 / AC-40**，**新增 S-8**（界面零用户可见文案字面量 + `i18n/schema.ts` 零文案字面量 + 语言分区写入入口唯一，3 条命令，豁免 `i18n/locales/`）；§4 **新增 P-7 语言切换与回落目验**（原“视觉基线”项序 9→10，注明零预置语种、测试语种文件验完撤除）；§5 IT 类名列表补 `MoeCatI18nIT`（受影响 AC-37, AC-38, AC-39, AC-40）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 7 轮纠偏（上行不套统一帧、无动作层、统一响应体）：header 删“不验收具体动作函数”；**S-7 改写为两条命令**（①帧结构字面量 ②通道类型与网络原语；删「`actions/` 目录无文件」「动作层不越机制层」两条，封装入口 `useMoeCatComm`/`getComm`/`request(` 命中不算违规）；**S-6 收窄为仅下行推送帧单点**（上行 HTTP 请求体序列化属通道实现的 HTTP 语义，允许 `comm/channel/net.ts` 命中；「各 = 1」静态计数归 IP-8 断言④）；S-3 说明改「经统一请求封装发上行」；§4 P-4 改「注推送帧 + 上行统一响应体（AC-41）」、P-6 改「S-7 两条命令 + 封装允许形态」；引导语删 S-7 第三条（受影响 AC-23, AC-34, AC-35, AC-36, **AC-41**）。
- `20261103_moecat-auth` 新增登录链路的验证手段：header 改「机制层条目只验收机制 / F-9 验证手段在本文落位」；§2 第 4 行 IT-1~IT-9 → **IT-1~IT-10**（9→10 类）；**§3 新增 S-9**（登录态单一真源 + 会话分区写入入口唯一 + `auth/` 零持久化键/零网络原语，3 条命令）并在标题补 AC-46 / AC-49；§4 引导语改为「组件现状含登录界面，另按 P-9 单走一遍」、**新增 P-9 登录链路 10 项手验**（原「视觉基线」项序 10→11）；§5 IT 类名列表补 **`MoeCatAuthIT`**（受影响 AC-42, AC-43, AC-44, AC-45, AC-46, AC-47, AC-48, AC-49）。

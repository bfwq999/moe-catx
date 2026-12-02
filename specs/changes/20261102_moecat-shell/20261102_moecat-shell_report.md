# SPEC 完成报告：20261102_moecat-shell Moe-Cat 移动端应用外壳与导航骨架（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

> 本份只留档「这轮改了什么、能不能进下一阶段」，不承载规格/设计口径；有效现状以 `specs/specs/moecat-app/specify/` 各份为真源。

## 第 1 轮 · 2026-11-03（新建 · 阻塞在设计出口卡点）

- **落盘清单**：
  - 台账三处：`specs/changes/changes.md`（moecat-shell 行 → `draft → 进行中`）；`specs/specs/specs.md`（**新建组件** `moecat-app` 索引行，状态 draft）；`specs/changes/20261102_moecat-shell/requirement.md`（元信息 / 原始需求 / 业务影响面 / 未知项与假设四块齐备）。
  - 需求份：`specs/specs/moecat-app/specify/spec.md`（新建：F-1~F-6、AC-1~AC-26、P-1~P-6、SC-1~SC-4、INV-1~INV-8、术语基线含「已登记命令 / 仅下行命令」）；`specify/checklists.md`（新建：CHK-1~CHK-8、DEC-1~DEC-7，**本需求分节未删除**）。
  - 设计份六份（全部新建）：`specify/design.md`、`specify/data-model.md`、`specify/xiaozhi-esp32-mobile-api.md`、`specify/xiaozhi-esp32-mobile-ui.md`、`specify/integration-test.md`、`specify/quickstart.md`。
  - 影响聚合根 **3**：`moecat-app`（新建）、`sleep`（修改：移端「睡觉」入口现状回写）、`digital-human`（修改：「风格」页入口现状回写）——后两者的 `specify/xiaozhi-esp32-mobile-ui.md` 回写**待 CHK-5 答复后执行**，本轮未落盘。
  - 涉及子工程 **1**：`xiaozhi-esp32-mobile`。目标分支（仅记录）：`feat/20261102_moecat-shell`。
- **执行摘要**：
  - AI 自查自改 4 轮：第 1 轮发现 AC-10 计数口径自相矛盾（10 语义色含 `hint` 派生 → 改为固定 10 键、`hint`/`inputBg` 标为扩展键不参与断言）并回写 data-model；第 2 轮发现存量旧屏数量事实错误（12 → **11** 个 `src/screens/*.tsx`）并回写 design/checklists/integration-test；第 3 轮补术语基线「已登记命令 / 仅下行命令」以消除 AC-19 与骨架级应答范围的冲突，并在 spec 与 design 双份增量日志留痕；第 4 轮做跨份机检发现两处口径分裂——AC-22 忽略计数（需求份写 1 / 集成断言要 2）统一为逐帧计数（双份增量日志留痕），`design.md` §1.4 四条栈成员与 `data-model.md` §5 的 `tab` 列不一致（`Trigger` / `DeviceInfo` / `Consent` / `Login` / `PermPrompt` 错位、`Lang` 双栈重复）按单点真源重排为 12/1/1/8 = 22。
  - CHK **7 条待答复**（CHK-1~7；CHK-8 为已完成核查的留痕项，已勾选）、DEC **7 条待答复**（DEC-1~7）。全部附 AI 推荐，`A:` 均为空。
  - NEEDS CLARIFICATION：设计份内 `⟪待 DEC-n⟫` 标记共 5 处（DEC-1/2/3/4/5），全部有对应 DEC 条目，无悬空项。
  - 基础设施第三方选型：导航（DEC-1，候选 A react-navigation v7 三件套 / B 自研手写栈，推荐 A）、图形与渐变（DEC-2，候选 A react-native-svg / B 分离渐变库 / C 降级，推荐 A）、字体（DEC-3，候选 A 全本地化 / B 仅拉丁体 / C 全系统字体，推荐 B）。可获取性已核：`@react-navigation/native` 7.5.1、`@react-navigation/bottom-tabs` 7.21.0、`react-native-svg` 15.16.0。
  - 基线符合性门禁：产出前已读 `xiaozhi-esp32-mobile/AGENTS.md`，逐条核对结论记 `design.md` §4（其中「新增页面落 `src/screens/` 并在 `HomeScreen.TABS` 登记」判为**不适用（需修订）**，由 DEC-7 承接）；冻结后复检**未执行**（契约未冻结）。
  - 集成点矩阵缺口数 **0**（IP-1~IP-6 各由 1 组 IT 接住；IT-1~IT-6 六类测试，五行必填齐全，本期不做 5 项均带升级条件）。
  - 回写触及清单：`spec.md` 术语基线 +2 行、AC-19 判定范围改用「已登记命令」、AC-22 验证手段改为逐帧计数（断言 2）；`design.md` 目录树事实（11 屏）、§1.2 结论⑤、§1.4 栈成员重排（12/1/1/8 = 22，与 `data-model.md` §5 对齐）+ 「跨栈入口不多建设」口径；`data-model.md` §4.1 计数口径；`checklists.md` DEC-4 事实（11 屏）；`integration-test.md` IP-6 断言④（11 个旧屏 + 既有 6 个测试文件）。
- **AC 覆盖表**（本需求触发 AC 全集 AC-1~AC-26；冻结态一律**未冻结**——CHK-1~7 / DEC-1~7 未答复）：

| AC | 设计条目（单点真源） | 冻结态 |
|---|---|---|
| AC-1 | `xiaozhi-esp32-mobile-ui.md` §1.2 导航视觉规格（4 项固定 + `accessibilityState`）；`xiaozhi-esp32-mobile-api.md` API-4 `MOECAT_SCREENS` | 未冻结（DEC-1） |
| AC-2 | `xiaozhi-esp32-mobile-ui.md` §1.1/§1.2；`design.md` §1.4 控制流（4 Tab Stack） | 未冻结（DEC-1） |
| AC-3 | `design.md` §1.4「每入口独立栈」；`xiaozhi-esp32-mobile-ui.md` §1.1 | 未冻结（DEC-1 / CHK-2） |
| AC-4 | `xiaozhi-esp32-mobile-ui.md` §1.1 主/子二分 + `tabBar` 可见性判定；`data-model.md` §5 22 屏表 | 未冻结（CHK-4） |
| AC-5 | `xiaozhi-esp32-mobile-ui.md` §1.2 五项视觉取值；`data-model.md` §4.1/§4.2 令牌 | 未冻结（DEC-2） |
| AC-6 | `data-model.md` §5 导航拓扑；`xiaozhi-esp32-mobile-ui.md` §1.3 占位骨架 | 未冻结（DEC-1） |
| AC-7 | `xiaozhi-esp32-mobile-ui.md` §1.3 返回控件；`integration-test.md` IP-1 断言⑤ | 未冻结（CHK-1 / DEC-1） |
| AC-8 | `design.md` §1.4 栈语义；`integration-test.md` IP-1 断言⑥ | 未冻结（DEC-1） |
| AC-9 | `xiaozhi-esp32-mobile-api.md` §6 错误语义；`integration-test.md` IP-2 断言⑧ | 未冻结（DEC-1） |
| AC-10 | `data-model.md` §4.1（10 语义色）+ §4.2（2 渐变）+ §4.3（字体/圆角/间距/字号） | 未冻结（DEC-4） |
| AC-11 | `data-model.md` §4.1 旧键映射；`xiaozhi-esp32-mobile-ui.md` §2 根容器与状态栏 | 未冻结（DEC-4） |
| AC-12 | `xiaozhi-esp32-mobile-ui.md` §2 定义唯一处；`quickstart.md` §3 S-1 | 未冻结（DEC-4） |
| AC-13 | `data-model.md` §4.3 字体令牌；`xiaozhi-esp32-mobile-ui.md` §2 `fontDisplay` | 未冻结（DEC-3） |
| AC-14 | `data-model.md` §3 21 项资源表；`xiaozhi-esp32-mobile-api.md` API-5 资源入口 | 未冻结（DEC-5） |
| AC-15 | `xiaozhi-esp32-mobile-ui.md` §3 页面侧口径；`quickstart.md` §3 S-2 | 未冻结（DEC-5） |
| AC-16 | `xiaozhi-esp32-mobile-ui.md` §3 平台差异只在索引层；`integration-test.md` IP-3 断言② | 未冻结（DEC-5） |
| AC-17 | `xiaozhi-esp32-mobile-api.md` API-1 `send` + §4 25 命令表；`data-model.md` §2.1 指令帧 | 未冻结（DEC-1/DEC-6） |
| AC-18 | `design.md` §1.3 数据流（120 ms trailing）；`xiaozhi-esp32-mobile-api.md` §7 偏差 2 | 未冻结（DEC-6） |
| AC-19 | `xiaozhi-esp32-mobile-api.md` §4「应答」列；`data-model.md` §2.5 模拟应答 | 未冻结（CHK-6） |
| AC-20 | `data-model.md` §2.4 合并规则 1~2 + §2.3 字段表 | 未冻结（DEC-6） |
| AC-21 | `xiaozhi-esp32-mobile-api.md` API-2 `useDeviceSnapshot`；`data-model.md` §2.4 规则 4；`integration-test.md` IP-2 断言⑤ | 未冻结（DEC-6） |
| AC-22 | `xiaozhi-esp32-mobile-api.md` §6 错误语义；`data-model.md` §2.4 规则 3 | 未冻结（DEC-6） |
| AC-23 | `integration-test.md` IP-2 断言⑧；`xiaozhi-esp32-mobile-api.md` §1 传输接口（sim） | 未冻结（DEC-6） |
| AC-24 | `design.md` §1.4 根入口替换；`xiaozhi-esp32-mobile-ui.md` §1.3 旧界面口径；`integration-test.md` IP-6 断言①② | 未冻结（DEC-7） |
| AC-25 | `quickstart.md` §6 回滚；`integration-test.md` IP-6 断言④⑤ | 未冻结（已拍板：直接摘除、不删代码与旧单测） |
| AC-26 | `xiaozhi-esp32-mobile-ui.md` §1.3；`integration-test.md` IP-6 断言③ | 未冻结（DEC-7） |

  - 待补：**0 条**。本期不做：**0 条**（AC 层面无降级；`integration-test.md`「本期不做」5 项属测试环境能力，不构成 AC 降级，均带升级条件）。
  - 集成点缺口数：**0**（IP-1~IP-6 → IT-1~IT-6）。
- **下一步就绪**：**不可进 IMPLEMENT**。阻塞点：
  1. CHK-1~CHK-7 未答复（全部在 `moecat-app/specify/checklists.md` 的 `## 20261102_moecat-shell` 分节）。
  2. DEC-1~DEC-7 未答复（同分节）；依赖它们的契约（`xiaozhi-esp32-mobile-api.md` / `data-model.md`）未评审、未冻结。
  3. CHK-5 未答复导致 `sleep` / `digital-human` 两个聚合根的 `-ui.md` 入口现状未回写，本需求受影响聚合根清单尚未闭环。
  4. DEC-7 未答复导致 `xiaozhi-esp32-mobile/AGENTS.md` 工程事实仍有失效表述（后续实现者按旧事实施工会产出错码）。
  5. 上述闭环后还需：删除 `checklists.md` 本需求分节 → 契约冻结 → 冻结后基线复检 → 追加本报告「契约冻结」轮次记录。

## 第 2 轮 · 2026-11-03（用户纠偏：启动顺序 · 仍阻塞在设计出口卡点）

- **触发**：用户指出「启动不应该是先进入登录界面么，登录界面支持登录和注册这些」，要求启动必须先登录、且登录界面承担注册语义。
- **取证**（先取证再改文档，不臆造）：
  - 原型 `design/project/Login.dc.html`：手机号（+86）+ 验证码 + 「我已阅读并同意《用户服务协议》和《隐私政策》，未注册的手机号将自动注册」+ 登录按钮 + 第三方登录（微信 / Apple（仅 iOS）/ 本机号码一键登录）；登录跳 `Main.dc.html`；脚本注释预留 `POST /api/auth/login {phone, code}` 与 `/api/auth/sms`；**无独立注册页**。
  - 旧 App `src/screens/LoginScreen.tsx` / `RegisterScreen.tsx`：用户名 + 密码、登录/注册两个独立页（「登录小智」「注册小智」）——与本条口径不同，不作事实源。
- **改判结论**：启动入口从「直进主界面 + 预留挂载点」（CHK-3 原推荐）改为「**登录门槛 → 主界面**」；`Login` 屏 owner 由 `20261102_moecat-onboarding` **前移到本条**（`Consent` / `PermPrompt` 仍归 onboarding）。
- **落盘清单**（除补建 `.loop-state.json` 外全部就地回写，无其它新建文件）：
  - 需求份：`spec.md`（F-6 重写为「启动门槛与根入口替换」、AC-24 改判、新增 AC-27~AC-29、AC-25/AC-26 可达入口集合加入登录界面、新增 INV-9、术语基线加「启动门槛」、P-1 改写、关键业务实体加「登录会话」、边界穷尽加「登录门槛」、变更记录 + 增量日志各 +1）；`checklists.md`（CHK-3 标 `[x]` 并回写用户答复、新增 CHK-9）。
  - 设计份：`design.md`（§1.1 一句话方案、§1.2 新增结论 9、§1.4 控制流与 launchGate、§3 目录树加 `session/` 与 `screens/LoginScreen.tsx`、§5 复杂度表 + 增量日志）；`data-model.md`（§2.6 登录会话、§5 `Login` owner / 入边、§8）；`xiaozhi-esp32-mobile-api.md`（C-0 会话边界、API-4 `tab` 允许 `null`、新增 API-7、C-2 启动编排、§6 登录错误语义、§7 偏差 7、§8）；`xiaozhi-esp32-mobile-ui.md`（§1.1 门槛屏不入栈、§1.3 初始路由与 launchGate、§4 三个新组件、§4.1 登录界面视觉规格、§5 四态「无权限」改登录门槛口径、§6 逐跳行 6、§7）；`integration-test.md`（IP-6 链路与断言 5 → 8 组、集成点矩阵行、本期不做 + 真实短信登录升级条件）；`quickstart.md`（§4 P-1 手验改为先登录、§5 IT 起手口径）。
  - 台账：`requirement.md` 加〔用户纠偏 · 2026-11-03〕启动顺序注记并回写入口段落与合规行；`specs/specs/specs.md` 组件索引行回写启动门槛与第 2 轮状态；补建 `specs/specs/moecat-app/.loop-state.json`（第 1 轮漏建，只存当前态：`currentStep=SPEC` / `status=draft` / `designReady=false`）。
- **自查（本轮）**：跨份对账——检查登录相关口径在 8 份设计/需求文件中一致（`signedIn` 字段名、`SessionError` 四值、`signIn` 校验顺序 `empty → agreed → phone → code`、冷启动恒未登录、不持久化、无独立注册页、`Login` 的 `tab=null` 不入栈）；发现并修正：① `ui.md` §5 四态「无权限」行（及 `spec.md` F-1 同字段）仍写「不设权限门槛、旧登录态路由不作启动前置」，与 INV-9 冲突 → 改为「启动门槛即登录界面」；② `ui.md` §1.1 子页表中的 `Login` 未标明门槛属性 → 加「（启动门槛屏）」；③ `integration-test.md` 旧文案集合含泛词「登录 / 注册」，会与登录界面自身文案碰撞 → 改为「登录小智 / 注册小智」；④ `Login` 同时存在「tab=home 已入栈」与「LoginGate 容器外渲染」两套注册风险 → 统一为 `tab=null`，并同步修正栈内计数（首页栈 12→11，栈内合计 21 = 5 主 + 16 子）与 IP-1 断言④（22 次→ 21 次）；⑤ `api.md` 偏差 7 仍写「真实鉴权归 onboarding」→ 改为另立需求（onboarding 只持 Consent / PermPrompt）。
- **自查（收尾复核）**：对全量 moecat `specify/` + 两处台账做跨份机检，再修正 8 处：⑥ `specs/specs/specs.md` 组件索引行仍写「直进主界面 / 第 1 轮 / AC-1~AC-26」→ 回写启动门槛、`Login` 的 `tab=null` 与「第 2 轮 · CHK-9」状态；⑦ `checklists.md` CHK-1 推荐「答复后新增 AC-27」与新占用的 AC-27 撞号 → 改为 **AC-30**（01~29 已占用）；⑧ `spec.md` F-6 输入行「协议未勾选时不可提交」与「按钮不置灰」相矛盾 → 统一为「提交被拒（按钮仍可点，点击后就地提示）」，同表协议行同步；⑨ `spec.md` F-6 交互状态「无权限」与 ui.md §5 不一致 → 补「未通过登录门槛时主界面不可达（INV-9/AC-28）」；⑩ `design.md` 结论 2 的「其余 17 屏」与 `tab=null` 口径含混 → 改为「其余 16 子屏 + 门槛屏不在导航容器内」，目录树 `App.tsx` 行补 SessionProvider → LoginGate；⑪ `ui.md` §1.1 子页表 17 与栈内 16 的差异无解释、§5 错误态缺登录校验提示 → 补计数口径与 `empty/agree/phone/code` 提示口径；⑫ `spec.md` F-6 手机号行校验仅写「非空」与 API-7 「去分隔符后 11 位」不一致 → 同步；⑬ `moecat-app/.loop-state.json` 缺失（组件已建但未落当前态快照）→ 补建。
- **AC 覆盖表**（本轮触发 AC：AC-24 / AC-25 / AC-26 / AC-27 / AC-28 / AC-29；冻结态一律**未冻结**——CHK-9 与其余 CHK/DEC 未答复）：

| AC | 设计条目（单点真源） | 冻结态 |
|---|---|---|
| AC-24 | `xiaozhi-esp32-mobile-ui.md` §1.3 启动路由 + §4.1 登录界面视觉规格；`design.md` §1.4 控制流（SessionProvider → LoginGate → Navigator）；`xiaozhi-esp32-mobile-api.md` API-7；`integration-test.md` IP-6 断言①③ | 未冻结（CHK-9 / DEC-1） |
| AC-25 | `quickstart.md` §6 回滚；`integration-test.md` IP-6 断言⑧ | 未冻结（已拍板：直接摘除、不删代码与旧单测） |
| AC-26 | `xiaozhi-esp32-mobile-ui.md` §1.3 旧界面口径；`integration-test.md` IP-6 断言⑥⑦ | 未冻结（DEC-7） |
| AC-27 | `xiaozhi-esp32-mobile-api.md` API-7 校验顺序与 `SessionError`；`data-model.md` §2.6；`xiaozhi-esp32-mobile-ui.md` §4.1（协议勾选 / 第三方占位）；`integration-test.md` IP-6 断言②③⑤ | 未冻结（CHK-9） |
| AC-28 | `design.md` §1.2 结论 9；`data-model.md` §2.6「冷启动恒 false、不持久化」；`integration-test.md` IP-6 断言①④ | 未冻结（CHK-9） |
| AC-29 | `xiaozhi-esp32-mobile-ui.md` §4.1「获取验证码 60 秒倒计时（不发请求）」；无新增依赖（页面本地定时器） | 未冻结（CHK-9） |

  - 待补：**0 条**。本期不做新增 1 项：真实短信/账号登录（归另立需求，已在 `integration-test.md`「本期不做」登记升级条件）。集成点缺口数：**0**（仍为 IP-1~IP-6 → IT-1~IT-6，IP-6 断言由 5 组扩为 8 组）。
- **下一步就绪**：**仍不可进 IMPLEMENT**。阻塞点更新：① CHK-3 已闭环删除待答项；新增 **CHK-9**（启动门槛实现深度与归属）待答；② CHK-1/2/4/5/6/7 与 DEC-1~DEC-7 仍未答复；③ 契约（`xiaozhi-esp32-mobile-api.md` / `data-model.md`）未评审、未冻结；④ CHK-5 未答复导致 `sleep` / `digital-human` 的 `-ui.md` 未回写；⑤ DEC-7 未答复导致 `xiaozhi-esp32-mobile/AGENTS.md` 仍有失效表述。

## 第 3 轮 · 2026-11-03（用户四项纠偏：机制与内容分层 · 仍阻塞在设计出口卡点）

- **触发（用户原文）**：
  1. 「不要定义具体的图片资源，首先要建立图片资源存取结构就行」
  2. 「登录页面另起一个spec，moecat-app只定义用户怎么存取。也就是要定义统一的状态中心。」
  3. 「### 2.5 模拟设备（本条骨架级） 这个不需要，moecat-app要选型实时通信机制，使用websocke、长连接、定时方式。」
  4. 「最核心原则就是moecat-app不定义具体资源、指令，只定义这些能力的机制。」
- **改判结论**：本组件由「外壳 + 内容」收敛为**机制层**——导航拓扑 / 主题令牌机制 / 资源存取结构 / 实时通信机制 / 统一状态中心 / 启动守卫链 / 根入口替换；**具体图片、令牌取值、指令与事件、业务分区、守卫与登录界面一律不在本组件定义**，由归属需求在各登记处登记。登录界面与本地会话整体拆出 **`20261103_moecat-auth`**；「模拟设备骨架应答」删除，改为三档适配器选型（`ws` WebSocket 长连接 / `poll` 定时轮询 / `sim` 本地回环）。
- **AC 编号含义变更（逐个告知下游，不得沿用旧义）**：AC-27（原「登录校验」→ 现「状态中心存取」）、AC-28（原「未登录主界面不可达」→ 现「分区隔离 / 零内置分区」）、AC-29（原「验证码倒计时」→ 现「启动守卫链」）；新增 **AC-30**（指令与事件登记机制）、**AC-31**（零登记可启动）、**AC-32**（通信选型落位）。AC-27/28/29 的旧判据随登录拆出迁至 `20261103_moecat-auth`，该条进 SPEC 时须自行编号（不复用本条 27~29）。
- **落盘清单**：
  - 台账：**新建** `specs/changes/20261103_moecat-auth/requirement.md`（登录界面与本地会话独立需求：元信息 / 原始需求原文 / 业务影响面 / U-1~U-4，状态「进行中（待进入 SPEC）」，分支 `feat/20261103_moecat-auth` 仅记录）；`20261102_moecat-shell/requirement.md` 加三轮纠偏注记、范围改五类机制、REQ-3/4/5 机制化并新增 REQ-8（统一状态中心）/ REQ-9（启动守卫链）、数据源改三档适配器、启动顺序改守卫链、新增「机制与内容分界」段、U-3 改适配器参数。
  - 需求份：`spec.md`（header 加核心原则与登录拆出；INV-2/3/8/9 改写；术语基线 +5 项；F-3/F-4/F-5/F-6 重写 + 新增 F-7；AC 重写与新增；P-1/P-4/P-6 改写 + P-7；关键实体表去具体清单；SC-1/SC-3 改写；边界穷尽改守卫/零登记；增量日志 +1、变更记录 +1）；`checklists.md`（CHK-3 注记被第 3 轮覆盖、CHK-6 结论作废、CHK-9 闭环为「登录迁出」、新增 **CHK-10** 与 **DEC-8**、CHK-1 推荐的后续编号 30→33）。
  - 设计份（五份重写/改写）：`data-model.md` **全量重写**为机制结构（§2 状态中心 / §3 通信（帧·登记项·适配器三档）/ §4 资源注册表 / §5 令牌键集与取值分离 / §6 守卫注册项 / §7 导航拓扑 / §8 迁移回滚；删除原 §2.5 模拟设备、§3 21 图清单、§4 具体色值）；`xiaozhi-esp32-mobile-api.md` **全量重写**（C-0 契约边界 + API-1~API-9；**删除 25 命令表与 12 事件表**，登记表交付时为空集）；`xiaozhi-esp32-mobile-ui.md`（登录视觉规格整段删移、组件映射改 `MoeCatStoreProvider`/`LaunchGate`/`MoeCatCommProvider`/三档适配器、色值改令牌键、§4.1 改拆出说明）；`integration-test.md` **全量重写**（IP-1~IP-7，IP-2 改「通信→状态中心」，新增 IP-7 状态中心 6 组断言，缺口 0）；`quickstart.md`（自动判据 6→7 个 IT、静态扫描豁免改 `theme/values.ts` 与 `assets/registry.entries.ts`、手验改「零守卫→主界面」与「注册测试守卫→拦截」、删除登录与模拟设备步骤）；`design.md` **全量重写**（§1.1、§1.2 结论 3/4/6/7/9 重写 + 新增结论 10、§1.3 数据流、§1.4 控制流、§1.5 落点、§2 通信与存储、§3 目录树、§4 基线条款、§5 复杂度表、增量日志 +1）。
- **自查（本轮）**：跨份对账发现并修正 5 处：① `spec.md` 实体表笔误「守卫守卫界面」→「登录守卫界面」；② `spec.md` 变更记录替换时误删 2026-11-03「登录门槛」历史条目 → 补回，与新条并存；③ `data-model.md` 重编号（§2 状态中心 / §3 通信 / §4 资源 / §5 令牌 / §6 守卫 / §7 导航）后，`api.md` / `ui.md` / `spec.md` 中 §3/§4/§5 引用漂移 → 逐处同步；④ `quickstart.md` S-1 豁免仍指 `src/theme.ts`，与「唯一取值表 = `theme/values.ts`」冲突 → 改豁免 `theme/values.ts`（`src/theme.ts` 改为再导出）；⑤ `design.md` §2 测试行笔误 `setupFilesAfterEach` → `setupFilesAfterEnv: jest.setup.ts`。
- **AC 覆盖表**（本需求 AC 全集 AC-1~AC-32；冻结态一律**未冻结**——CHK-1/2/4/5/7/10 与 DEC-1~DEC-8 未答复）：

| AC | 设计条目（单点真源） | 冻结态 |
|---|---|---|
| AC-1 | `xiaozhi-esp32-mobile-ui.md` §1.2 导航视觉与 `MOECAT_SCREENS` 四入口；`api.md` API-4 | 未冻结（DEC-1） |
| AC-2 | `ui.md` §1.2 / §1.3 占位骨架；`design.md` §1.4 控制流 | 未冻结（DEC-1） |
| AC-3 | `design.md` §1.4「每入口独立栈 + 跨栈入口不多建设」；`ui.md` §1.1 | 未冻结（DEC-1 / CHK-2） |
| AC-4 | `ui.md` §1.1 主/子二分与可见性判定；`data-model.md` §7 22 项拓扑 | 未冻结（CHK-4） |
| AC-5 | `ui.md` §1.2 令牌键清单；`data-model.md` §5.1 键集 | 未冻结（DEC-2） |
| AC-6 | `data-model.md` §7；`ui.md` §1.3 占位骨架 | 未冻结（DEC-1） |
| AC-7 | `ui.md` §1.3 返回控件；`integration-test.md` IP-1 ⑤ | 未冻结（CHK-1 / DEC-1） |
| AC-8 | `design.md` §1.4 栈语义；`integration-test.md` IP-1 ⑥ | 未冻结（DEC-1） |
| AC-9 | `api.md` C-0「不属本契约」；`integration-test.md` IP-1/IP-2 网络断言 | 未冻结（DEC-1/DEC-8） |
| AC-10 | `data-model.md` §5.1 键集 + §5.2 schema/values 分离；`ui.md` §2 | 未冻结（DEC-4） |
| AC-11 | `data-model.md` §5.2 唯一取值表；`integration-test.md` IP-4 ④ | 未冻结（DEC-4） |
| AC-12 | `ui.md` §2；`quickstart.md` §3 S-1（豁免 `theme/values.ts`） | 未冻结（DEC-4） |
| AC-13 | `data-model.md` §5.1 字体族 2 键；`ui.md` §2 `fontDisplay` | 未冻结（DEC-3） |
| AC-14 | `data-model.md` §4 资源注册表；`api.md` API-5；`integration-test.md` IP-3 | 未冻结（DEC-5） |
| AC-15 | `ui.md` §3；`quickstart.md` §3 S-2（豁免 `assets/registry.entries.ts`） | 未冻结（DEC-5） |
| AC-16 | `ui.md` §3 平台差异只在注册表；`integration-test.md` IP-3 | 未冻结（DEC-5） |
| AC-17 | `api.md` API-1 `send(cmd, v)`；`data-model.md` §3.1 帧结构 | 未冻结（DEC-1/DEC-6） |
| AC-18 | `data-model.md` §3.3 合并窗口；`integration-test.md` IP-2 ② | 未冻结（DEC-6） |
| AC-19 | `api.md` API-9 `createTransport`；`data-model.md` §3.4；`integration-test.md` IP-5 | 未冻结（DEC-8） |
| AC-20 | `data-model.md` §2.1 `merge` 缺省浅合并；`integration-test.md` IP-2 ④ | 未冻结（DEC-6） |
| AC-21 | `data-model.md` §2.2 读取入口；`integration-test.md` IP-2 ⑤ | 未冻结（DEC-6） |
| AC-22 | `data-model.md` §3.3 拒绝/忽略口径；`integration-test.md` IP-2 ⑥ | 未冻结（DEC-6） |
| AC-23 | `api.md` API-9 适配器边界；`integration-test.md` IP-2 ⑧ / IP-5 | 未冻结（DEC-8） |
| AC-24 | `design.md` §1.4 零守卫直进；`api.md` API-7；`integration-test.md` IP-6 ① | 未冻结（DEC-1） |
| AC-25 | `quickstart.md` §6 回滚；`integration-test.md` IP-6 ⑦ | 未冻结（已拍板：直接摘除、不删代码与旧单测） |
| AC-26 | `ui.md` §1.3 旧界面不可达；`integration-test.md` IP-6 ⑥ | 未冻结（DEC-7） |
| AC-27 | `data-model.md` §2 状态中心；`api.md` API-2；`integration-test.md` IP-7 | 未冻结（CHK-10） |
| AC-28 | `data-model.md` §2.1「零内置分区」；`integration-test.md` IP-7 ⑤⑥ | 未冻结（CHK-10） |
| AC-29 | `data-model.md` §6 守卫注册项；`api.md` API-7；`integration-test.md` IP-6 ②③④⑤ | 未冻结（原有 CHK-9 已闭环为「登录迁出」，机制口径待 DEC 一并冻结） |
| AC-30 | `data-model.md` §3.2 登记项；`api.md` API-8；`quickstart.md` §3 S-4 | 未冻结（DEC-8） |
| AC-31 | 全部登记表空集口径（`data-model.md` §1）；`integration-test.md` IP-6 ① / IP-7 ⑥ | 未冻结（CHK-10 / DEC-8） |
| AC-32 | `data-model.md` §3.4 三档参数；`api.md` API-9；`integration-test.md` IP-5 ④ | 未冻结（DEC-8） |

  - 待补：**0 条**。本期不做（不构成 AC 降级，均带升级条件）：登录界面与本地登录会话（归 `20261103_moecat-auth`）、真实 WS 地址/端点/凭据与 TLS（归真实传输需求）、Web 端 Vite 图片解析实跑（归 ⑥ 手跑步骤）、字体文件加载形态（归 DEC-3 定稿后增量）。集成点缺口数：**0**（IP-1~IP-7 → IT-1~IT-7）。
- **下一步就绪**：**仍不可进 IMPLEMENT**。阻塞点更新：
  1. CHK-1 / CHK-2 / CHK-4 / CHK-5 / CHK-7 / **CHK-10** 未答复；CHK-3 / CHK-6 / CHK-8 / CHK-9 已闭环（CHK-6 结论作废、CHK-9 结论为登录迁出）。
  2. DEC-1~DEC-7 及新增 **DEC-8**（实时通信实现深度）未答复。
  3. 契约（`xiaozhi-esp32-mobile-api.md` / `data-model.md`）未评审、未冻结；本轮机检已通过、但冻结前后续仍须复检。
  4. CHK-5 未答复导致 `sleep` / `digital-human` 的 `-ui.md` 入口现状未回写。
  5. DEC-7 未答复导致 `xiaozhi-esp32-mobile/AGENTS.md` 仍有失效表述（含「网络请求只在 `src/services/`」与「新增页面在 `HomeScreen.TABS` 登记」两条已判不符的新口径）。
  6. 新需求 `20261103_moecat-auth` 已建台账但**尚未进 SPEC**（登录界面/表单校验/登录态分区/登录守卫均待该条交付）。

## 第 4 轮 · 2026-11-04（用户纠偏：对话对象与通信拓扑 · 仍阻塞在设计出口卡点）

- **触发（用户原文）**：「纠正一个误区，整个移动端不直接跟设备端 embedded2 交互，只跟服务端 server 交互。所以：1- 应用到 server 使用 request 请求。2- server->应用使用 websoket，websocket 格式最后使用统一的 json 格式。」
- **取证（先查后改，两条关键事实）**：
  1. 移动端现状已是「应用→服务端」方向：`xiaozhi-esp32-mobile/src/services/api.ts`（767 行）为 HTTP-only，走 `/api` 代理到 `config.yaml` 的 `server.http_port: 8003`，鉴权 `Authorization: Bearer`，**全工程零 WebSocket 客户端代码**⇒ 上行请求通道有现成基础。
  2. 服务端的 WebSocket 是**设备通道**，不是 app 通道：`core/websocket_server.py:86` 握手要求 `device-id`（缺失则改取 query 参数、仍无则拒绝）、`:252` 以 `device_id` 索引连接；`core/http_server.py:38` `_get_websocket_url()` 向**设备**返回 `ws://{ip}:{port}/xiaozhi/v1/`，各 handler（emoji/theme/clock/sleep/alarm/device）均向设备推送 ⇒ **服务端的 app 侧 WS 推送尚不存在**，不能假装可用。
- **改判结论**：通信模型由「三档对称适配器选型（`ws`/`poll`/`sim`）」改为**非对称双通道 + 统一帧**：上行 `RequestChannel.send(frame)`（请求体为统一帧、默认超时 5s、失败计 `requestFailed`、不重试不抛页面）；下行 `PushChannel.start(onFrame)/stop()/state`（心跳 30s、指数退避 1s→30s ×2，页面无权读 `state`）；两路共用 `WireFrame { t:'cmd'|'ack'|'evt', n, s, d }`（JSON 文本，编解码单点 `comm/frame.ts`）。`sim` **降为开发/测试装配位**（支撑 AC-23 零网络），不再是产品选型。**`poll` 与设备直连均显式登记为被否方案**（不静默删除）。
- **AC 新增与含义变更（逐个告知下游，不得沿用旧义）**：新增 **INV-10**（对话对象唯一为服务端）、**AC-34**（零设备直连：不经蓝牙、不用设备本地地址；设备事实只能来自服务端下发）、**AC-35**（统一帧跨通道一致：上行请求体/应答体/下行推送同结构、同登记校验、同解码点，两路写入结果一致）；**AC-19**（可插拔判据改为「真实双通道 vs 本地回环」两种装配）、**AC-23**（新增「网络**目的只有服务端**」与静态扫描判据）、**AC-32**（由「三档选型落位」改为「上行请求 + 下行 WS 拓扑落位」）；AC-9/17/18/20/21/22/30/31 判据不变、仅描述随双通道重写。`RegistrationEntry` 新增 `responds:'ack'|'evt'|'ack+evt'|'none'`（应答来源），`respondsWith` 仅在含 `evt` 时必填。**AC-33 仍预留**给 CHK-1（Android 返回键），本轮未占用。
- **落盘清单**（本轮 8 份设计/需求文档全部对齐，+ 台账与索引）：
  - 台账：**新建** `specs/changes/20261104_moecat-server-channel/requirement.md`（服务端 app 通道独立需求：元信息 / 用户纠偏原文 + 取证事实 / 业务影响面 / U-1~U-7，状态「进行中（待进入 SPEC）」，分支 `feat/20261104_moecat-server-channel` 仅记录；服务端侧聚合根**待该条 SPEC 步骤 2 判定**）；`20261102_moecat-shell/requirement.md` 加四轮纠偏注记、§背景改「直连拓扑不迁移」、范围/REQ-5 改双通道、数据源改「服务端 app 侧 WS 推送尚不存在」、影响面新增 `xiaozhi-esp32-server` 行、U-3 改写。
  - 索引：`changes.md` 头注新增 2026-11-04 纠偏条目 + shell 行简述与状态改写（AC-1~AC-35、CHK+11、IP-8）+ **新增 `20261104_moecat-server-channel` 行**；`specs/specs.md` 的 `moecat-app` 行职责段与修订记录同步（三档 → 非对称双通道）。
  - 需求份：`spec.md`（F-5 标题与选型段、INV-2/INV-3 改写 + **新增 INV-10**、AC-19/22/23/30/32 改写 + **新增 AC-34/AC-35**、术语基线改「指令帧=上行请求体 / 上报帧=服务端→应用」并新增通信通道/统一帧/本地回环装配位/应答来源四项、增量日志 +1、变更记录 +1）；`checklists.md`（第 3 轮③标注被推翻、新增第 4 轮口径、CHK-6 追加说明、CHK-8 术语留痕、**新增 CHK-11**、**DEC-8 全条改写为「双通道实现深度」**（候选 C 显式登记 poll 为被否）、DEC-6 候选 A 目录改 `comm/channel/`）。
  - 设计份（六份）：`data-model.md` §3 重写为上行 request / 下行 push / 统一帧 + `responds` + 被否清单 + 依赖缺口；`xiaozhi-esp32-mobile-api.md` header/C-0 改「访问服务端的通道契约」并声明零设备直连接口、API-1 `subscribe` 统一收 `ack`/`evt` + `getCounters` 新增 `requestFailed`、API-6 `transport?` → `channel?: CommChannel`、API-8 新增 `responds`、**API-9 `createTransport('sim'|'ws'|'poll')` → `createChannel('net'|'sim')`**、C-2 编排按双通道重写、C-3 新增帧编解码与下行连接管理、§4.2 错误语义新增上行超时/响应体解码失败/下行重连并删 `poll` 行；`design.md` §1.1 一句话方案、§1.2 结论 3/10（含被否清单）、§1.3 数据流按上行/下行/两路汇入重画、§1.4 装配入参、**§1.5 推翻原「零后端、不触碰 server」表述**改为跨子工程协作与依赖缺口表格、§3 目录树 `transport/{sim,ws,poll}` → `comm/channel/{request,push,sim,index}` + 新增 `comm/frame.ts`、§4 冻结复检项（+零设备直连扫描、+帧编解码单点）、§5 复杂度表实时通信 200→150~180 行；`xiaozhi-esp32-mobile-ui.md` §4 组件映射两行、§5 加载态（下行未连接不阻塞 + 上行在途不阻塞）、§6 行 1/行 7；`integration-test.md` IP-2 链路改走 `channel.request`、断言 8→9 组（新增上行超时）、IP-5 三档→两装配并改名 `MoeCatChannelSwapIT`、**新增 IP-8 `MoeCatChannelIT`（6 组断言：静态扫描零命中 / fetch 目的地址 / `device` 分区写入入口唯一 / 两路同帧结果一致 / 未登记帧计数 / 页面零通道字面量）**、「本期不做」真实 WS 行改口径；`quickstart.md` §2 IT-1~IT-8、§3 S-3 字面量集改写 + **新增 S-5（AC-34）/ S-6（AC-35）**、§4 P-4 手验补两路注帧与服务端地址目验、§5 IT 类名清单、新增 §7 变更记录。
- **自查（本轮）**：跨份对账发现并修正 9 处：① `api.md`「app 侧推送通道尚未存建」→「尚待建设」；② `api.md` C-2 步骤 2「统一下行帧」→「`t==='cmd'` 的统一帧作为**请求体**」（上行不得称下行帧）；③ `design.md`「帧跳通道」→「帧跨通道」；④ `design.md`「三者全在通信层与通道层」实列四项 → 改「这四类」；⑤ `checklists.md` 插入 CHK-11 时误把 CHK-10 推荐行当锚点替换导致内容丢失 → 已恢复（恢复文本曾出现错字「骶架」，本轮已改为「骨架」）；⑥ `checklists.md`「同业应用组」→「与本工程同属业务应用组」；⑦ `checklists.md`「觓力」→「约束」、「Energy可继续」→「可继续」、「无对比价证据」→「无对比证据」；⑧ `quickstart.md` S-5「然合」→「然后跑」；⑨ 全库 `grep` 复核 `createTransport` / `transport/` / 三档 / `poll` 残留，确认剩余命中**全部**是历史变更记录或被否方案登记（无存活正文引用）。本轮为纯设计文档改写，**未跑构建/测试**（无代码变更，且 `node_modules/` 不存在）。
- **AC 覆盖表**（本轮触发 AC 与受影响相邻 AC；**第 3 轮表中 AC-19 / AC-23 / AC-32 三行以本表为准**；冻结态一律**未冻结**——CHK-1/2/4/5/7/10/**11** 与 DEC-1~DEC-8 未答复）：

| AC | 本轮状态 | 设计条目（单点真源） | 机判手段 | 冻结态 |
|---|---|---|---|---|
| AC-9 | 判据不变（导航零后端调用） | `integration-test.md` IP-1/IP-2 网络桩断言 | IT-1 / IT-2 ⑨ | 未冻结（DEC-1/DEC-8） |
| AC-17 | 描述改「帧带指令名与序号」（上行请求体） | `data-model.md` §3.1 统一帧；`api.md` API-1 | IT-2 ① | 未冻结（DEC-6/DEC-8） |
| AC-18 | 判据不变（合并窗口） | `spec.md` F-5「并发与幂等」；`api.md` C-2 步骤 2 / C-3（合并窗口表属内部模块） | IT-2 ② | 未冻结（DEC-6） |
| AC-19 | **改判**：两种装配 = 真实双通道 vs 本地回环 | `api.md` API-6/API-9；`data-model.md` §3.5 | IP-5（①~⑤）+ S-3 | 未冻结（DEC-8） |
| AC-20 | 判据不变（增量合并） | `data-model.md` §2.2 / §2.3；`api.md` API-2 | IT-2 ④ | 未冻结（DEC-6） |
| AC-21 | 判据不变（跳屏首帧读到） | `data-model.md` §2.2 | IT-2 ⑤ | 未冻结（DEC-6） |
| AC-22 | 描述改「非法内容含非 JSON 帧与未登记帧」 | `api.md` C-2 解码与登记校验 / §4.2；`data-model.md` §3.6 登记项 | IT-2 ⑥、IT-8 ⑤ | 未冻结（DEC-6/DEC-8） |
| AC-23 | **改判**：新增「网络目的只有服务端」 | `api.md` API-9/C-2；`design.md` §4 | IT-2 ⑨、IT-8 ①②、S-3/S-5 | 未冻结（DEC-8/CHK-11） |
| AC-30 | 判据不变（登记机制可用、零内置） | `data-model.md` §3.6 登记项；`api.md` API-8 | IT-2 ⑦、S-4 | 未冻结（DEC-8） |
| AC-31 | 判据不变（零登记可启动） | `data-model.md` §1 | IP-6 ① / IP-7 ⑥ | 未冻结（CHK-10/DEC-8） |
| AC-32 | **改判**：上行请求超时 + 下行 WS 心跳/退避 | `data-model.md` §3.5；`api.md` API-9/C-2 | IT-2 ⑧、IT-5 ④、IT-8 | 未冻结（DEC-8/CHK-11） |
| **AC-34** | **本轮新增**：零设备直连、只与服务端对话 | `data-model.md` §3.5（被否清单）；`api.md` C-0/API-6/API-9；`design.md` §1.2 结论 10 / §1.5 | **IT-8 ①②③⑥、S-5** | 未冻结（CHK-11/DEC-8） |
| **AC-35** | **本轮新增**：统一帧跨通道一致 + 解码单点 | `data-model.md` §3.1；`api.md` API-1/API-9/C-2；`design.md` §3（`comm/frame.ts`） | **IT-8 ④⑤、S-6** | 未冻结（DEC-8） |
| AC-33 | **未占用**（预留 CHK-1 Android 返回键） | — | — | 待 CHK-1 答复 |

  - 集成点缺口数：**0**（IP-1~IP-8 → IT-1~IT-8；本轮新增 IP-8 接住 AC-34/AC-35 两个跨单元耦合点）。待补：**0 条**。本期不做（均带升级条件）：真实服务端 app 通道联调（归 `20261104_moecat-server-channel`，该条未进 SPEC）、登录界面与本地会话（归 `20261103_moecat-auth`）、Web 端 Vite 图片解析实跑（归 ⑥ 手跑）、字体文件加载形态（归 DEC-3 定稿后增量）。
- **下一步就绪**：**仍不可进 IMPLEMENT**。阻塞点更新：
  1. CHK-1 / CHK-2 / CHK-4 / CHK-5 / CHK-7 / CHK-10 未答复；**新增 CHK-11**（服务端 app 通道缺口的归属/鉴权/设备绑定三问）未答复——CHK-11 不定不阻塞契约与 `sim`，但**真实通道部分不得开工**。
  2. DEC-1~DEC-7 未答复；**DEC-8 已按双通道全量改写**（候选 A 两通道实现 / 候选 B 只做 `sim` / 候选 C 下行轮询已登记为被否）。
  3. 契约（`xiaozhi-esp32-mobile-api.md` / `data-model.md`）未评审、未冻结；本轮 grep 对账已通过，冻结前仍需复检。
  4. 派生需求 `20261104_moecat-server-channel` 台账已建、**尚未进 SPEC**（服务端侧聚合根未判定，app 侧 WS 推送未设计）。
  5. CHK-5（`sleep` / `digital-human` 入口回写）与 DEC-7（mobile `AGENTS.md` 工程事实回写，含「网络只在 `comm/channel/`」与「帧编解码只在 `comm/frame.ts`」）仍待答复。

## 第 5 轮 · 2026-11-04（用户纠偏：页面交互形态去指令化 · 仍阻塞在设计出口卡点）

- **触发（用户原文）**：「不要页面交互控件用cmd指令，页面交付就是正常点击事件触发的，原型那个是为了演示才那样的，不要抄它的，要改成跟普通页面那样的交互。」（附选中 `design.md` §1.3 两行：「页面交互控件 → `comm.send(cmd, v)`」）
- **取证（先查后改，三条关键事实）**：
  1. **设计内部自相矛盾（本轮定性的根因）**：`spec.md` **INV-1** 早已把「命令发送入口 / 通讯日志面板」列为原型**演示装置、不得迁移**，但 §1.3 数据流却把「页面交互控件 → `comm.send(cmd, v)` → 指令帧」写成了产品页面的**对外契约**——一边排除演示装置、一边把它请回主链路。本轮按用户口径消解该矛盾：**原型形态不作任何页面对外契约**。
  2. **存量代码本就是普通页面形态**（本轮设计是向工程既有纪律收敛、不是新发明）：`xiaozhi-esp32-mobile/src` 全工程 `grep` `transport(` 与 `{ cmd` 命中 **0**；`src/screens/*.tsx` 内 `onPress` 共 **55** 处，事件处理器一律调用**具名函数**（`../services/api` 导出的 `listDevices` / `setDefaultDevice` / `login` / `listEmojis` 等，见 `HomeScreen.tsx:21`、`DeviceScreen.tsx:29`、`NekoHomeScreen.tsx:23`）——「页面调语义化函数、通信细节在页面之外」已是工程事实，只是从未被形式化命名。
  3. **耦合点清点**：旧形态下页面必须知道的通信概念共 **4 项**（命令字符串、帧结构、通道类型、失败/超时语义），散落在四处（`design.md` §1.3 起手、`api.md` API-1 `send(cmd,v)`、`data-model.md` §3.1 帧表、`ui.md` §6 行 7）。本轮把 4 项**全部下沉到动作层**，页面侧只留**唯一耦合点＝动作函数签名**。
- **改判结论（三层分界）**：交互链路确立为 **页面（常规事件处理器 `onPress`/`onChange`/`onValueChange`/`onSubmit`）→ 动作层（语义化函数）→ 机制层（上行 `request` + 下行 WebSocket 推送 + 统一帧）**。
  - **动作层**落点 `src/moecat/actions/<需求短名>.ts`，**归属需求实现、本组件零预置**（目录在册、机制交付时**文件数 0**）；约定为：请求名与动作函数**同处登记**（名字只出现一次）、只准用 API-3（状态中心）+ API-8（登记）与 `comm.request`、不准 import 通道实现、不准直用 `fetch`/`WebSocket`、不准读 `push.state`/`channel.mode`、**对页面返回业务结果（布尔/语义值）而非帧**；机制层额外导出**非 hook 入口 `getComm()`**（动作模块在组件树外，取不到 hook）。读值仍走统一状态中心（INV-3），动作层不另立状态。
  - **页面作者需知的通信概念数 = 0**（新增 **SC-5**）；页面对命令字符串 / 帧结构 / 通道类型三类字面量**零感知**（新增 **INV-11**）。
  - **dev 面板的注帧/注值按钮属测试装配位**，不属产品界面，本轮在 `quickstart.md` P-4 显式补注，避免又被读成页面契约。
- **AC 新增与含义变更（逐个告知下游，不得沿用旧义）**：新增 **AC-36**（页面交互形态普通化：交互均由常规事件触发且只调语义化动作函数；页面目录内三类字面量命中数 **0**；动作本体归归属需求、本组件不预置）、**INV-11**（页面对通信零感知，动作函数为页面与机制层唯一分界）、**SC-5**；**AC-17/18/19/22/23/30/32/34** 判据主体由「页面」迁到「动作层」、措辞改「请求 / 动作模块」；AC-18 合并窗口细化为**同 name 窗口内各次调用共享同一次发出与同一个应答结果**；AC-22 未登记/超时/非预期应答一律 `request` **得 null**（不抛到页面）；AC-31 零登记口径由五类扩为**六类**（零资源 / 零请求 / 零事件 / 零分区 / 零守卫 / **零动作**）且仍均为空集。**AC-33 仍预留**给 CHK-1，本轮未占用。
- **命名与协议改造（超出用户明说范围 → 降格待裁定，不假装已定）**：本轮连带把 `t:'cmd'` → `'req'`、`registerCommand` → `registerRequest`、`send(cmd,v): void` → `request(name, d?): Promise<WireFrame|null>`、`droppedCommands` → `droppedRequests`、`CommandArg` → `FrameData`。用户只否了「页面用 cmd」，**没有要求改帧与登记的字面**，故改造范围列为 **DEC-9**（候选 A 全量改名 / B 只改页面 API 保留 `t:'cmd'` / C 兼容别名，**推荐 A**；若 CHK-11 显示服务端必须复用现有 `cmd` 字段则退 B）。文档暂按推荐 A 全量改写，在 `data-model.md` §3.1、`spec.md` 增量日志、`api.md` §5、`design.md` 增量日志、`checklists.md` CHK-8 共**五处标「待 DEC-9」**。本轮新增 **CHK-12**（动作层归属与交付边界三问）。
- **落盘清单**（本轮 8 份设计/需求文档全部对齐 + 台账与索引）：
  - 需求份：`spec.md`（F-5 标题与分层/输入/输出/并发段重写、术语基线 4 项改口径（指令帧→请求帧、上报帧→服务端帧、已登记指令→已登记请求、仅下行指令→仅上行请求）+ 新增 2 项（动作函数 / 事件处理器）、INV-2 改写 + **新增 INV-11**、**新增 AC-36** 与 **SC-5**、AC-17~AC-23/30/31/32/34 措辞改「请求 / 动作层」、P-4/P-6/P-7 与实体表与边界穷尽同步、顶部「页面交互形态（强制）」口径行、增量日志 +1、变更记录 +1）。
  - 确认区：`checklists.md`（状态行改「CHK…12 与 DEC-1~DEC-9」、**新增第 5 轮口径段**、**新增 CHK-12**（三问各附推荐）、**新增 DEC-9**（A/B/C + 推荐 A）、CHK-8 术语基线追加第 5 轮留痕）。
  - 设计份（六份）：`data-model.md` §3.1 帧改 `t:'req'`（标待 DEC-9）、§3.3 合并窗口按请求名（`Map<name>`）、§3.6 登记项改名（`droppedRequests` / `FrameData = Record<string, unknown>`）、**新增 §3.7 动作层**、§1 结构总览新增「动作模块」行（落点 `src/moecat/actions/<需求短名>.ts`）；`xiaozhi-esp32-mobile-api.md` C-0 边界改「调用方只允许动作模块」、**API-1 端口改 `request(name, d?): Promise<WireFrame|null>`（永不 reject）**并新增 `getComm()`、API-3 状态中心边界、API-8 `registerRequest`、**新增 API-10 动作模块约定**、C-2 编排起手改为动作函数、C-3 合并窗口、§4 错误语义（无应答/超时/未登记均 resolve(null)）；`design.md` §1.1 加三层分界、§1.2 **结论 3 重写**（页面不面向通信编程，「页面直接面向指令/命令字符串编程」入被否清单）+ **新增结论 11（动作层）**、**§1.3 数据流整段重画**（用户靶点行已改）、§1.4 加「动作层不在 React 树上」、§3 目录树 `comm/` 四行改名 + **新增 `actions/` 行（标 `=` 不建文件）**、§4 网络条款与**复检项⑥（页面零命令字面量扫描）**、§5 复杂度行、增量日志 +1；`xiaozhi-esp32-mobile-ui.md` header、**新增 §1.4 页面交互形态表（七行）**、§4 新增「动作模块（非组件）」行与 `getComm()`、§6 行 7 重写（仅动作模块取用通信）+ **新增行 8（动作结果，未接通）**、§7 变更记录；`integration-test.md` 矩阵 IP-2/IP-5/IP-8 三行、**IP-2 改名并重写链路**（起手＝叶子测试屏 `onPress` → 测试侧按 API-10 新建的动作模块 → `getComm().request`）、**断言 9→10 组**（新增⑩ 页面对通信零感知；① 改断 `t==='req'`；⑦ 改断 `droppedRequests===1` 且动作函数得 null）、IP-5 断言①改「请求名」/③扩 nav/⑤加动作模块不改动、IP-7 断言⑥补空 `actions/` 目录、**IP-8 改名加「页面对通信零感知」、断言 6→7 组**（新增⑦：页面三类字面量 0 + 通信端口直用 0 + 反向核动作模块不出现通道字面量/`push.state`/`channel.mode` + `src/moecat/actions/` 无任何文件）、「本份测什么」加页面↔动作层分界、缺口句更新、变更记录；`quickstart.md` §3 标题加 AC-36、S-3 说明补「通信入口不得被页面取得」、**S-4 命令改 `registerRequest(`**、S-5/S-6 措辞、**新增 S-7（四条命令，含 `find src/moecat/actions -type f | wc -l` 期望 0）**、§4 P-4 补注「注帧按钮属 dev 面板、产品屏不得出现命令输入+发送」、**新增 P-6 页面交互形态目验（视觉基线项 8→9）**、§7 变更记录。
  - 台账与索引：`requirement.md`（**第 5 轮原话留档行**、变更来源加第 5 轮、§背景处「原型 `transport({cmd:…})` 属演示装置同样不迁移」口径更新行、范围新增「页面交互形态与动作层分界」、**新增 REQ-10**、边界新增「页面交互形态（已拍板·第 5 轮）」）；`changes.md`（头注追加第 5 轮纠偏条目、shell 行简述改「服务端双通道通信·动作层分界」、状态改第 1~5 轮 / AC-36 / CHK-12 / DEC-9）；`specs/specs.md`（`moecat-app` 职责段插入**「动作层与页面分界」**、`不预置指令与事件`→`不预置请求名与事件`、修订记录追加第 5 轮条、status 改 SPEC 第 5 轮）；`.loop-state.json`（`acCount` 34→35、note 改第 5 轮、`architecture` 加三层分界与 `actions/` 零文件、`contracts` 改 API-1 `request` + API-8 `registerRequest` + **新增 API-10**、卡点清单加 CHK-12 / DEC-9，JSON 已校验通过）。
- **自查（本轮）**：跨份对账发现并修正 **9 处**：① `design.md` 错字「绥不指向设备」，第一次误修为「绠」、第二次以 `\u7edd` 正为「**绝不**指向设备」（中文转义需复核）；② `ui.md`「本组件以方所有屏需求」→「本条**之后**所有屏需求」、「`request` 呷 null」→「`request` **返回** null」；③ `design.md` 结论 11「实现在 AC-31/AC-36」→「实现（AC-31/AC-36）」；④ `checklists.md` 插入 CHK-12 时把 `### 明确性与一致性` 标题当锚点覆盖导致标题丢失 → 已补回（与第 4 轮 CHK-11 同类失误**第二次**，教训：追加须用「行尾/整行 + 重复原文」锚点）；⑤ `requirement.md` 插第 5 轮口径行时覆盖了第 4 轮「直连设备拓扑不迁移」行 → 已恢复为**两行并存**；⑥ `changes.md` 头注错字「演示装置、不**拄**」→「不**抄**」；⑦ 前向引用对账：`spec.md`/`data-model.md`/`api.md` 三份先引 CHK-12 与 DEC-9，本轮已在 `checklists.md` 实际建条目，**无悬空引用**；⑧ 借本轮全量复核**修正两处既有事实性错误**：术语基线「启动守卫机制见 API-9」实为 **API-7**；`RegistrationEntry.direction` 的 up/down 含义与 §3.6 描述**相反**，已按「up＝应用→服务端请求」校正；⑨ 全库 `grep` 复核 `send(cmd` / `registerCommand` / `t:'cmd'` / 「指令帧」/「页面交互控件」残留，确认剩余命中**全部**为历史变更记录、被否方案登记或「待 DEC-9」括注（无存活正文引用）；`design.md` 仅剩 `channel.request.send(frame)`（通道层合法内部 API）。本轮为纯设计文档改写，**未跑构建/测试**（无代码变更、`node_modules/` 不存在；S-7 与 IP-2/IP-8 的新增断言在设计期不可执行，目标目录尚未建立）。
- **AC 覆盖表**（本轮触发 AC + 新增 AC；**第 3 / 第 4 轮表中 AC-17 / AC-18 / AC-19 / AC-20 / AC-21 / AC-22 / AC-23 / AC-30 / AC-32 / AC-34 十行以本表为准**；冻结态一律**未冻结**——CHK-1/2/4/5/7/10/11/**12** 与 DEC-1~DEC-9 未答复）：

| AC | 本轮状态 | 设计条目（单点真源） | 机判手段 | 冻结态 |
|---|---|---|---|---|
| AC-17 | 描述改「**动作层**发出的请求帧带请求名与序号」 | `data-model.md` §3.1 统一帧 `{t:'req',n,s,d}`；`api.md` API-1 `request(name,d?)` | IT-2 ①、S-6 | 未冻结（DEC-6/DEC-8/**DEC-9**） |
| AC-18 | 判据不变，窗口细化为**同 name 共享同一次发出与同一应答** | `data-model.md` §3.3（`Map<name>`）；`api.md` C-2 步骤 2 / C-3 | IT-2 ② | 未冻结（DEC-6） |
| AC-19 | 判据不变（两装配），断言主体改动作层发起 | `api.md` API-6/API-9；`data-model.md` §3.5 | IP-5（①~⑤）+ S-3 | 未冻结（DEC-8） |
| AC-20 | 判据不变（逐字段增量合并） | `data-model.md` §2.2 / §2.3；`api.md` API-2 | IT-2 ④ | 未冻结（DEC-6） |
| AC-21 | 判据不变（跳屏首帧读到） | `data-model.md` §2.2 | IT-2 ⑤ | 未冻结（DEC-6） |
| AC-22 | **改判**：未登记/超时/非预期一律 `request` **得 null**，不抛到页面 | `api.md` C-2 + §4.2 错误语义；`data-model.md` §3.6（`droppedRequests`） | IT-2 ⑥⑦、IT-8 ⑤ | 未冻结（DEC-6/DEC-8/DEC-9） |
| AC-23 | 判据不变（默认 `sim` 全程零网络 + 目的只有服务端） | `api.md` API-9/C-2；`design.md` §4 | IT-2 ⑨、IT-8 ①②、S-3/S-5 | 未冻结（DEC-8/CHK-11） |
| AC-30 | 判据不变（登记机制可用、零内置），改名后 `registerRequest` | `data-model.md` §3.6；`api.md` API-8 | IT-2 ⑦、S-4 | 未冻结（DEC-8/DEC-9） |
| AC-31 | 判据不变（零登记可启动），零登记项由五类扩为**六类**（含零动作） | `data-model.md` §1（结构总览新增动作模块行、全表空集合法） | IP-6 ① / IP-7 ⑥ | 未冻结（CHK-10/**CHK-12**/DEC-8） |
| AC-32 | 判据不变（上行超时 5s + 下行 WS 心跳/退避） | `data-model.md` §3.5；`api.md` API-9/C-2 | IT-2 ⑧、IT-5 ④、IT-8 | 未冻结（DEC-8/CHK-11） |
| AC-34 | 判据不变（零设备直连），补「**页面与动作层均不得**指向设备」 | `data-model.md` §3.5 被否清单；`api.md` C-0/API-9；`design.md` §1.2 结论 10 / §1.5 | IT-8 ①②③⑥、S-5 | 未冻结（CHK-11/DEC-8） |
| AC-35 | 判据不变（帧跨通道一致 + 解码单点） | `data-model.md` §3.1；`api.md` API-1/API-9/C-2；`design.md` §3（`comm/frame.ts`） | IT-8 ④⑤、S-6 | 未冻结（DEC-8） |
| **AC-36** | **本轮新增**：页面常规事件驱动 + 三类字面量命中 0 + 动作本体归需求（含 **INV-11**、**SC-5**） | `design.md` §1.2 结论 3/结论 11 + §1.3 数据流；`data-model.md` §3.7；`api.md` API-10；`xiaozhi-esp32-mobile-ui.md` §1.4 | **S-7①②③④、IP-2 断言⑩、IP-8 断言⑦、P-6** | 未冻结（**CHK-12/DEC-9**） |
| AC-33 | **未占用**（预留 CHK-1 Android 返回键） | — | — | 待 CHK-1 答复 |

  - 集成点缺口数：**0**（IP-1~IP-8 → IT-1~IT-8；本轮不新增集成点，AC-36 / INV-11 由 **IP-2 断言⑩ + IP-8 断言⑦** 接住，页面↔动作层分界属 IP-2 链路起手）。待补：**0 条**。本期不做（均带升级条件）：动作函数本体（归各屏需求，本组件 `actions/` 零文件）、真实服务端 app 通道联调（归 `20261104_moecat-server-channel`，未进 SPEC）、登录界面与本地会话（归 `20261103_moecat-auth`，未进 SPEC）、SC-5 的「下游页面作者实测是否需要读通信契约」（归首条下游 UI 需求落地时回收）。
- **下一步就绪**：**仍不可进 IMPLEMENT**。阻塞点更新：
  1. CHK-1 / CHK-2 / CHK-4 / CHK-5 / CHK-7 / CHK-10 / CHK-11 未答复；**新增 CHK-12**（动作层归属与交付边界：① 机制层只交分界约定不交动作、② 请求名与动作函数同处登记、③ 原型演示装置彻底不属任何交付范围）。
  2. DEC-1~DEC-8 未答复；**新增 DEC-9**（`cmd`→`req` 改造范围，推荐 A 全量改名）。若答 B（只改页面 API、帧仍用 `t:'cmd'`），需回改四处：`data-model.md` §3.1、`api.md` API-1/API-8/API-9、`integration-test.md` IP-2 断言①、`quickstart.md` S-7②。
  3. 契约（`xiaozhi-esp32-mobile-api.md` / `data-model.md`）未评审、未冻结；本轮 grep 对账已通过，冻结前仍需复检。
  4. 派生需求 `20261103_moecat-auth` 与 `20261104_moecat-server-channel` 台账已建、均**尚未进 SPEC**。
  5. CHK-5（`sleep` / `digital-human` 入口回写）与 DEC-7（mobile `AGENTS.md` 工程事实回写）仍待答复；DEC-7 答复时需把**「页面不直接调用通信层，交互经 `src/moecat/actions/` 动作模块」**一并写进工程基线。

## 第 6 轮 · 2026-11-04（用户拍板「按推荐口径全部定稿」· 契约冻结 · 进 ③ IMPLEMENT）

> 组件级第 6~11 轮（i18n 新增、上行形态纠偏、服务端配合义务、server-channel 归并与 server 份定稿冻结）的轨迹已按逐轮留档于 `specs/changes/20261104_moecat-i18n/20261104_moecat-i18n_report.md` 第 2~4 轮、`spec.md`/`design.md` 增量日志与 `.loop-state.json`；本报告按「逐轮追加」补记**定稿收尾轮**（组件级第 12 轮）。第 5 轮遗留的「动作模块写进工程基线」一句已随第 7 轮口径作废，不写入基线。

- **落盘清单**：`checklists.md` 三分节（shell/i18n/auth）全部答复回写并**删除**（留痕索引保留）；`spec.md`（新增 **AC-33**；AC-7/AC-13/AC-30/AC-31/AC-41 括注与 F-1~F-9 变更记录定稿；增量日志第 12 轮）；`design.md`（契约状态=已冻结；§1.2 待定列清账；§1.4/§2/§3/§4/§5 定稿注；增量日志第 12 轮）；`data-model.md`（§2.1 `persist` 三取值声明位、§2.2 读写语义、§3 实现深度、§3.6 删请求登记字段、§8.2 默认语种 `zh`、§9 定稿注）；`xiaozhi-esp32-mobile-api.md`（**契约冻结**；C-0/API-7/API-8/API-11/API-12/§4.1/§4.2 清账）；`xiaozhi-esp32-mobile-ui.md`（冻结；DEC-2/3/5/13/17 注清账）；`xiaozhi-esp32-server-api.md`（第 11 轮已冻结，本轮零改动）；`integration-test.md`（IP-4 补字体断言⑥，集成点缺口仍 0）；`quickstart.md`（IT-1~IT-11、P-2/P-3 定稿口径）；`specs/specs/sleep/specify/xiaozhi-esp32-mobile-ui.md` 与 `specs/specs/digital-human/specify/xiaozhi-esp32-mobile-ui.md`（**CHK-5 入口摘除回写**）；`changes.md`/`specs.md`/`.loop-state.json`。影响聚合根 3（moecat-app + sleep + digital-human，后两者仅入口注记）、子工程 1（`xiaozhi-esp32-mobile`；server 侧契约已于第 11 轮冻结）；目标分支 `feat/20261102_moecat-shell`（仅记录）。
- **执行摘要**：用户拍板「按推荐口径全部定稿」——shell 分节 **CHK-1/2/4/5/7/10/17 与 DEC-1~DEC-8** 共 14 条全部按推荐口径采纳（CHK-1：Android 返回键非首页回首页、首页退出应用，新增 AC-33；CHK-2：主入口各自独立栈；CHK-4：四主页 + 首页离线态；CHK-5：回写两份既有组件 ui 份入口；CHK-7：自动判据 + ⑥ 真机人工验收；CHK-10：`persist` 三取值声明位 + 读跨分区只读视图 + 写按 owner 归属；CHK-17：**不设上行请求登记表**；DEC-1 react-navigation v7 / DEC-2 react-native-svg / DEC-3 Fredoka 本地化 + 中文系统字体 / DEC-4 就地改值单一主题源 / DEC-5 ESM import 优先 / DEC-6 `src/moecat/` 域目录 / DEC-7 AGENTS.md 随本需求同批回写〔IMPLEMENT 内执行〕/ DEC-8 两通道全实现）。i18n 分节 CHK-13~16 与 DEC-10~12、auth 分节 CHK-20~25 与 DEC-13~18 同轮闭环（见各自报告第 5 / 第 2 轮）。NEEDS CLARIFICATION 清零；基线门禁产出前已过、冻结后复检通过（mobile `AGENTS.md` 无「跨工程基线」小节，按 constitution I-5 只核工程特有条款、不阻塞）。**回写触及清单**：F-1/F-2（AC-3/AC-7/AC-33）、F-3（AC-13 括注）、F-5（AC-30/AC-31/AC-41 括注）、F-7（persist 语义）、F-8（DEC-11 定稿）、F-9（定稿轮变更记录）、API-4/API-7/API-8/API-11/API-12/§4.1、data-model §2/§3/§3.6/§8.2/§9、IP-4 断言⑥、quickstart IT-11/P-2/P-3、sleep/digital-human 两份 ui 份入口注。
- **AC 覆盖表（本需求触发 AC 全集 AC-1~AC-41；覆盖状态只写本表、严禁回写 spec）**：
  - AC-1~AC-5 → API-4（MOECAT_SCREENS / 导航辅助）+ `xiaozhi-esp32-mobile-ui.md` §1.1~§1.3（已冻结）；AC-5 另回链 `data-model.md` §5 令牌键集（已冻结）
  - AC-6~AC-9、AC-33 → API-4（navigateTo/goBack 与 Android 返回键口径）+ ui.md §1.3（已冻结）
  - AC-10~AC-13 → API-5（令牌与资源取用）+ data-model §4/§5（已冻结）
  - AC-14~AC-16 → API-5（registerAsset/asset）+ data-model §4（已冻结）
  - AC-17~AC-23、AC-30、AC-32、AC-34~AC-36、AC-41 → API-1/API-3/API-6/API-8/API-9/API-10 + data-model §3 + server 份 §2/§3（已冻结；AC-41 服务端侧义务已由 CHK-19 定稿、真实联调由 IP-11 接住）
  - AC-24~AC-26、AC-29 → API-7（LaunchGate / registerLaunchGuard）+ ui.md §1.3（已冻结）
  - AC-27、AC-28、AC-31 → API-2（MoeCatStore）+ data-model §2（已冻结）
  - 无待补项；本期不做项：iOS/Android 真机（⑥ UAT，SKIPPED(env)）、IP-11 真实服务端联调（环境具备时必跑）、真实短信/账号接口（另立需求）。**`integration-test.md` 集成点矩阵缺口数：0**（IP-1~IP-11）。
- **下一步就绪**：**契约已冻结，可进 ③ IMPLEMENT**（tasks 已派生至 `specs/specs/moecat-app/tasks/tasks.md`，按批次执行；DEC-7 的 mobile `AGENTS.md` 工程事实回写随 IMPLEMENT 同批落地）。



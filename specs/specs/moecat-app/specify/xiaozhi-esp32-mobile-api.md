# 接口设计：xiaozhi-esp32-mobile — moecat-app 机制契约

## 20261202_device-info-align 第二轮增量 · OTA/维护状态推送帧（旁路登记，API-CHA 增量）

> batchId `20261202_device-info-align-03`。用户 2026-12-03 裁定（CHK-1）：升级/维护过程反馈走**服务端主动推送 App WS 帧**（不做 App 轮询）。本增量只扩机制层推送帧登记面，零业务语义。

- **新推送事件**：推送帧 `n = "ota"`（沿用 `PushFrame {t:'evt', n, s, d}` 形状，data-model §3.1 不变）；载荷 `d = {device_id: string, kind: 'upgrade' | 'factory_reset', status: 'triggered' | 'downloading' | 'verifying' | 'writing' | 'rebooting' | 'success' | 'failed' | 'no_update' | 'reset_accepted' | 'reset_failed', stage?: string, progress?: number, reason?: string}`——载荷形状登记进 data-model §3.1 帧形状清单（增量行，实现期以登记表为准）。
- **登记与消费**：机制层推送事件登记表新增 `ota` 行（登记校验既有口径，未登记整帧丢弃）；校验通过后合并写入 `device` 分区新增字段组 `upgrade`（`{kind, status, stage?, progress?, reason?, ts}`）——**仅当 `d.device_id` 与分区当前设备一致才接纳**，否则整帧丢弃（沿用归属过滤既有口径，`20261111` 增量同款）；消费方为 `moecat-device` F-11/F-12（只读，页面零帧感知不变——页面经分区订阅感知，AC-36 口径不变）。
- **来源链路**：设备上行 `ota_progress`/`ota_result`/`factory_reset_result` 帧（契约归 `ota` embedded2-api §5 / `device-reset` embedded2-api C-1）→ 服务端转发到绑定用户的 App 连接（转发语义归 `moecat-device` server 份 S-5/S-6 副作用）。
- **对端同步**：`moecat-device`（F-CHA-09 / UI-CHA-08）、`ota`（F-CHA-01）、`device-reset`（F-CHA-01）、`integration-test.md` 增量 IT（机制层帧→分区写入断言）。
- **变更记录**：`20261202_device-info-align/API-CHA-02（本组件）`｜状态 `done`｜7a 全按推荐裁定通过，帧名/字段集已冻结。

## 20261111_device-switch-online 增量 · 模块契约附录：`device` 分区归属判定

- **写入点唯一**：`comm` 的帧处理函数在 `store.write('device', frame.d)` 之前增加归属判定（`state` 事件专用），其余事件名与帧监听器派发顺序不变；分区注册、逐字段增量合并机制零改动。
- **判定口径**：`frame.d.deviceId` 必须等于 `devices` 台账镜像的当前默认设备 id；相等 → 既有逐字段合入；不等 / 缺失 / 分区未装配 → 整帧丢弃、域内忽略计数 +1、不派发给帧监听器（`state` 语义下）。
- **默认设备变化**：当前默认设备 id 变化时清空 `device` 分区中旧设备的事实字段为未知态（口径以 `moecat-home` CHK-2 裁定为准），避免旧值冒充；清理仍走本唯一写入点，不新增第二处写入口。
- **不变量**：`imu` / `touch` 事件帧不按设备归属过滤；页面对帧与通道零感知（INV-11）不变；统一响应体与请求封装零改动。
- **错误语义**：归属不匹配不产生异常、不产生提示、不重试（可观察记录仅计数）。
- **覆盖 AC**：AC-55、AC-56。
- **变更记录**：`20261111_device-switch-online/API-CHA-12`（机制层契约同步）｜状态 `done`｜对端需求份：F-10 / AC-55, AC-56。

> 子工程：`xiaozhi-esp32-mobile`。本组件**不定义任何服务端端点**：对外契约是**工程内模块公共 API**（类型 + 函数签名 + 注册/读写语义），其中通信部分只定义**访问服务端的通道契约**——上行 **HTTP 请求**（应用 → 服务端，**按实际参数构造**、全部经**统一请求封装**发出，应答为**统一响应体**：状态/错误码/错误描述）+ 下行 **WebSocket 推送**（服务端 → 应用，**WS 通道统一一套 JSON 帧**）；「统一 JSON」只属 WebSocket，**不与上行 request 统一**（第 7 轮）。
> **对话对象唯一为服务端**（INV-10）：本契约不提供任何指向设备端 `xiaozhi-esp32-embedded2` 的接口——没有设备地址参数、没有蓝牙/本地端口入参（AC-34）。
> **本份不定义具体请求、事件、资源、令牌取值**——只定义它们**怎么发起、怎么登记、怎么取用、怎么校验**；上行请求由页面事件处理器按实际参数直接发起（无动作层，第 7 轮，API-10），推送事件由归属需求登记（API-8）。
> **页面对帧与通道零感知（强制）**：页面事件处理器**直接调用统一请求封装**（API-1/API-3，第 7 轮，无动作层中转）；页面不解析 WS 帧、不触碰通道实现、不直用 `fetch`/`WebSocket`（AC-36/INV-11）。
> 结构口径定义在 `data-model.md`（WS 推送帧形状 §3.1、统一请求封装与通道 §3.2~§3.4、登记形状 §3.6、统一响应体 §3.7），本份只定义**契约边界与调用语义**，不重复字段表。
> 基线符合性：**通过**（`AGENTS.md` 无「跨工程基线」小节；工程特有条款见 `design.md` §4）。契约状态：**已冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」——shell 分节 CHK-1/2/4/5/7/10/17 与 DEC-1~DEC-8、i18n 分节 CHK-13~16 与 DEC-10~12、auth 分节 CHK-20~25 与 DEC-13~18 全部按推荐口径闭环回写并删除分节；CHK-11/CHK-18/CHK-19/DEC-9 此前已闭环，server 份第 11 轮已冻结）。本份含 API-1~API-12：多语言取值与切换入口（API-11）与登录会话契约（API-12）均已随定稿落定。

## C-0 契约边界

| 边界 | 口径 |
|---|---|
| 对外（页面 ↔ 状态） | `src/moecat/store` 导出的 `MoeCatStoreProvider`、`useStore(id, selector?)`、`useStoreApi()`；页面不得自持跨屏状态副本 |
| 对外（页面 ↔ 通信） | `src/moecat/comm` 导出的**统一请求封装**（API-1 `request` / API-3 `useMoeCatComm()` / `getComm()`）：页面事件处理器**直接调用**，传该请求的实际参数（第 7 轮，无动作层中转）；页面不得出现 WS 帧类型/通道字面量、不得直用 `fetch`/`WebSocket`（AC-36） |
| 对外（通信 ↔ 通道实现） | 通道对象（`CommChannel`）只由装配处（`MoeCatCommProvider` 入参）提供，**页面不得触碰**——页面只见统一请求封装与 `subscribe`，拿不到通道本身（AC-36） |
| 对外（页面 ↔ 导航） | `src/moecat/nav` 导出的 `MOECAT_SCREENS`（26 项）、`navigateTo(id, params?)` / `goBack()`；页面不得自造路由名 |
| 对外（样式 ↔ 令牌） | `src/moecat/theme` 的 `tokens`（键集）+ `themeValues`（唯一取值表）；页面不得出现色值字面量 |
| 对外（图片 ↔ 资源） | `src/moecat/assets` 的 `registerAsset(entry)` / `asset(id)`；页面不得书写资源路径 |
| 对外（启动 ↔ 守卫） | `src/moecat/launch` 的 `registerLaunchGuard(guard)` / `LaunchGate`；需求只能注册守卫，不得绕过 |
| 登记接口（需求 → 机制） | `registerEvent(entry)`（推送事件）/ `registerSlice(def)` / `registerLaunchGuard(g)` / `registerAsset(e)`；**不设上行请求登记接口**（CHK-17 已定稿：无请求名概念，页面按实际参数直接调统一封装）——**本组件不调用它们登记任何具体条目**（AC-30/AC-36） |
| 对外（页面 ↔ 文案） | `src/moecat/i18n` 导出的 `t(key, params?)` 与 `useText()`（API-11）；界面代码内**不得出现用户可见文案字面量**（AC-37） |
| 对外（语言状态） | `src/moecat/i18n` 导出的 `getLanguage()` / `setLanguage(lang)`（API-11）；语言状态的**唯一真源＝状态中心的一个分区**（API-2），不提供第二份语言状态（AC-40/INV-12）；机制层零内置语种与零内置译文（AC-40） |
| 对外（登录界面 ↔ 会话） | `src/moecat/auth` 的 `registerAuth` / `sendCode` / `signIn` / `signOut` / `useAuth`（API-12）；登录界面不自持登录态，主界面是否挂载由登录守卫决定 |
| 对外（登录后凭据协议 · 第 13 轮） | `getAuthToken()`（API-13，从 `session` 分区取 token）+ 统一请求封装给每个 `request` 注入 `Authorization: Bearer <token>`；**本组件只定义协议**：登录/注册/鉴权的实现归 `specs/specs/moecat-auth/`（只引用不复制） |
| 内部模块（C-3，非契约） | 防抖合并窗口表、统一响应体解包、忽略计数、开发日志：可自由重构，页面/测试不得依赖 |
| 不属本契约 | 服务端 app 通道的**真实端点/URL、鉴权凭据与设备绑定方式**（归本组件 server 份 `xiaozhi-esp32-server-api.md`，〔第 9 轮〕`20261104_moecat-server-channel` 并入本聚合根；缺口记 CHK-11）；后端既有 `/xiaozhi/*` HTTP 业务接口本身；**真实短信与账号接口、服务端鉴权**（另立需求，非 API-12 范围）；任何指向设备端的直连能力（**永久不属本契约**，INV-10/AC-34） |

## C-1 对外契约

### API-1 `MoeCatComm`（通信端口 · **调用方是页面事件处理器**，第 7 轮重写）

```ts
/** 统一响应体：所有上行请求一致的应答结构（AC-41；键名 `ok/code/message/data` 已由 DEC-9 定稿） */
export interface MoeCatResponse<R = unknown> {
  ok: boolean;          // 状态：本次请求成功 / 失败（单一判定源）
  code?: string;        // 错误码：失败时的机器可判码（成功可缺省；码表归 server-channel）
  message?: string;     // 错误描述：失败时的人可读描述
  data?: R;             // 业务数据：随请求语义携带
}

/** 下行推送帧：WS 通道统一一套 JSON，仅下行（形状见 data-model.md §3.1） */
export interface PushFrame { t: 'evt'; n: string; s: number; d?: Record<string, unknown> }

export interface MoeCatComm {
  /** **唯一上行入口**：按该请求的**实际参数**发出 HTTP 请求，返回统一响应体。
   *  永不 reject——超时/网络失败/解析失败均以失败态响应体表达（ok=false + code/message）并计数。
   *  真实 base/凭据由装配注入（INV-8）；本组件不定任何具体请求。 */
  request<R = unknown>(req: {
    method: 'GET' | 'POST' | 'PUT' | 'DELETE';
    path: string;                 // 相对服务端 base 的请求路径（取值归调用方语义与 server-channel）
    query?: Record<string, string | number | boolean>;
    body?: unknown;
  }): Promise<MoeCatResponse<R>>;
  /** 订阅下行推送帧（统一 JSON，仅下行）；返回退订函数。 */
  subscribe(listener: (frame: PushFrame) => void): () => void;
  /** 观测指标（测试与排障用）。 */
  getCounters(): { sent: number; ignoredFrames: number; requestFailed: number };
}
```

| 项 | 约定 |
|---|---|
| 调用方 | **页面事件处理器直接调用**（第 7 轮，无动作层中转）；调 `request` 不算违规，直用 `fetch`/`WebSocket` 才算（AC-36） |
| 入参 | 该请求的**实际参数**（method/path/query/body，不套统一帧、不套统一载荷）；机制层不预置任何具体请求 |
| 出参 | 统一响应体 `MoeCatResponse`（AC-41）；失败也是响应体（失败态），**不抛异常到页面** |
| 防抖窗口 | 同一请求在窗口（默认 120 ms）内多次调用只发出一次（AC-18）；窗口内各次调用共享同一次发出与同一个响应结果 |
| 错误语义 | 不 reject：超时（默认 5 s）/网络失败/响应体解析失败 → 失败态响应体 + `requestFailed+1` + 开发日志，**不重试、不抛到页面**（§4.2） |
| 线程/时序 | `subscribe` 同步派发（React 侧由状态中心承接）；`request` 的 resolve 发生在统一响应体解包之后 |
| 覆盖 AC | AC-17（统一封装唯一出口）、AC-18（防抖窗口）、AC-19（可插拔装配）、AC-22（忽略计数）、AC-23（网络只在封装与通道内）、AC-34（目的地址只有服务端）、AC-35（WS 推送帧单点编解码）、AC-36（不经封装不发上行）、**AC-41（统一响应体）** |

### API-2 `MoeCatStore`（统一状态中心）

```ts
export interface MoeCatStore {
  read<T = unknown>(sliceId: string): T;
  write<T = unknown>(sliceId: string, patch: Partial<T>): void;
  subscribe(sliceId: string, listener: () => void): () => void;
}
export function registerSlice(def: StoreSliceDef): void;          // 重复 id → 报错
export function useStore<T>(sliceId: string, selector?: (v: T) => unknown): T;
export function useStoreApi(): MoeCatStore;
export const MoeCatStoreProvider: React.ComponentType<{ children: React.ReactNode }>;
```

| 项 | 约定 |
|---|---|
| 注册 | `registerSlice({ id, initial, merge?, persist?, owner })`；机制层不内置分区（AC-28） |
| 读 | `read` 同步返回当前值；未注册分区 → 领域错误 + 可观察记录（不静默返回 `undefined`） |
| 写 | 按 `merge` 合并；变化才通知；同 tick 多次写合并为一次通知（AC-27） |
| 订阅 | `subscribe` 立即回调一次当前状态 |
| 持久化 | 仅 `persist` 声明者生效；本条不提供具体适配器（默认 `'none'`） |
| 隔离 | 分区之间不互相读写；设备事实只由**服务端下发的推送帧**写入设备分区，不得有第三条写入路径（INV-3/INV-10/AC-34） |
| 覆盖 AC | AC-20、AC-21、AC-27、AC-28 |

### API-3 `useMoeCatComm()`（通信实例 hook · 供页面事件处理器使用，第 7 轮重写）

| 项 | 约定 |
|---|---|
| 出参 | 稳定引用的 `MoeCatComm`（同一 Provider 生命周期内同一实例） |
| 使用位置 | 页面组件事件处理器内**直接调用**（第 7 轮，无动作层中转）；只准用 `request` / `subscribe` / `getCounters` |
| 边界 | **不暴露通道对象本身**（页面拿不到 `request`/`push` 两条通道与 `push.state`，AC-36） |
| 非 hook 入口 | 机制额外导出 `getComm(): MoeCatComm`（单例读取，供非组件上下文与测试使用）；同样不暴露通道对象 |
| 覆盖 AC | AC-17、AC-18、AC-19、AC-23、AC-36 |

### API-4 `MOECAT_SCREENS` 与导航辅助（屏幕注册契约）

```ts
export type MoeCatScreenId = 'Main' | 'Offline' | /* …共 26 项，见 data-model.md §7 */ 'PermPrompt' | 'SleepTheme';
export interface MoeCatScreenDef {
  id: MoeCatScreenId;
  title: string;
  kind: 'main' | 'sub';
  tab: 'home' | 'ai' | 'sleep' | 'me' | null;   // null = 不注册进任何栈（仅守卫界面 Login）
  owner: string;
  component: React.ComponentType<any> | null;  // null → 占位骨架
}
export const MOECAT_SCREENS: readonly MoeCatScreenDef[];   // 长度 = 26
export function navigateTo(id: MoeCatScreenId, params?: Record<string, unknown>): void;
export function goBack(): void;
```

| 项 | 约定 |
|---|---|
| 注册点 | 新增一屏 = ① `registry.ts` 追加一行 ② 页面自身文件（SC-1 的「≤2 个注册点」）；不得改通信层或令牌表 |
| `tab=null` | 不注册进任何导航栈，仅登记在清单（`id`/`owner` 归档）；本条仅守卫界面 `Login` 使用，由 `LaunchGate` 在 `NavigationContainer` 之外渲染（AC-29）。其余 21 屏一律入栈 |
| 未实现屏 | `component: null` → `PlaceholderScreen`（屏名 + `owner` + 状态摘要 + 返回控件），保证 AC-2/AC-6 非白屏 |
| 未登记 id | `navigateTo` 不抛异常、不导航，开发日志 warn |
| 覆盖 AC | AC-1、AC-2、AC-3、AC-4、AC-6、AC-7、AC-8、AC-26 |

### API-5 令牌与资源取用入口

```ts
// src/moecat/theme/schema.ts —— 只声明键名与类型，零字面量
export interface MoeCatTokenSchema { bg: ColorValue; /* …见 data-model §5.1 */ }
// src/moecat/theme/values.ts —— 唯一取值表
export const themeValues: MoeCatTokenSchema;
export const tokens: MoeCatTokenSchema;   // 再导出，供页面引用

// src/moecat/assets/registry.ts
export interface AssetEntry { id: string; source: ImageSourcePropType; owner: string }
export function registerAsset(entry: AssetEntry): void;   // 重复 id 覆盖 + warn
export function asset(id: string): ImageSourcePropType;   // 未登记 → 占位，不抛异常
```

| 项 | 约定 |
|---|---|
| 色值来源 | 唯一字面量处 `theme/values.ts`（AC-12 豁免该文件）；`schema.ts`/`tokens.ts` 出现字面量即违规 |
| 资源形态 | 注册表吸收平台差异（原生资源 id / Web 引用），页面拿到即可渲染（AC-16） |
| 缺项 | `asset()` 返回占位资源（AC-14 失败口径），不抛异常、不白屏 |
| 预置内容 | **本组件不预置任何令牌取值规则外的具体资源**；图片与取值由归属需求登记 |
| 覆盖 AC | AC-10、AC-11、AC-12、AC-13、AC-14、AC-15、AC-16 |

### API-6 `MoeCatCommProvider`（装配契约）

| 项 | 约定 |
|---|---|
| 入参 | `channel?: CommChannel`（缺省 = `sim` 装配位）；`children`。**入参只有一个通道对象**，上行/下行由其内部两条通道提供，页面无权分别传入 |
| 语义 | 挂载时创建单例通信、`push.start(onFrame)` 启动下行投递；收到**推送帧**后经登记校验写入设备分区；卸载时 `channel.close()`（停下行连接 + 清理定时器） |
| 通道契约 | `CommChannel = { mode; request; push; close }`（`data-model.md` §3.4）；**换通道实现只改这一处入参**（SC-3/AC-19） |
| 禁止 | 不得向 `MoeCatCommProvider` 传任何设备端地址/蓝牙/本地端口参数（AC-34） |
| 覆盖 AC | AC-19、AC-20、AC-21、AC-23、AC-32、AC-34、AC-35 |

### API-7 `LaunchGate` / `registerLaunchGuard`（启动守卫链）

```ts
export interface LaunchGuard {
  id: string;
  order: number;
  evaluate(read: (sliceId: string) => unknown): boolean;
  fallback: () => React.ReactNode;   // 未通过时渲染（登录界面由 auth 需求提供）
  owner: string;
}
export function registerLaunchGuard(guard: LaunchGuard): void;
export const LaunchGate: React.ComponentType<{ children: React.ReactNode }>;
```

| 项 | 约定 |
|---|---|
| 求值 | 按 `order` 升序；全部通过才渲染 `children`（导航容器）；首个未通过即渲染其 `fallback`（AC-29） |
| 零守卫 | 直接渲染 `children`（AC-24） |
| 异常 | `evaluate` 抛错按未通过处理 + 开发日志；不得因此渲染主界面 |
| 边界 | 守卫只读状态中心，不得发网络、不得自行挂载导航容器；`fallback` 由归属需求提供 |
| 预置内容 | **机制层不注册任何守卫**；`20261103_moecat-auth` 在自身登记处注册登录守卫（API-12），onboarding 注册隐私同意守卫 |
| 重求值（API-12 补充，DEC-15 已定稿） | `LaunchGate` 订阅其 `evaluate` 读过的分区；这些分区写入后按 `order` 重新求值，不通过 → 留在 `fallback`、全部通过 → 挂 `children`。**不新增对外接口、不改 AC-29 判据**；守卫仍只读状态中心、不发网络、不自行挂载导航容器 |
| 覆盖 AC | AC-24、AC-29（机制）；AC-47（登录守卫消费方） |

### API-8 推送事件登记接口（上行请求登记去留待 CHK-17，第 7 轮收窄）

```ts
export interface RegistrationEntry {
  name: string;                       // 推送事件名（对应推送帧 n）
  params?: unknown;                   // 开发期校验用类型描述
  owner: string;
}
export function registerEvent(entry: RegistrationEntry): void;
// 不设上行请求登记接口（CHK-17 已定稿：页面按实际参数直接调统一封装，无登记名概念）
```

| 项 | 约定 |
|---|---|
| 登记点 | 归属需求在自身登记处调用（`comm/registry.ts` 扩表）；**本组件不调用**（零预置，AC-30） |
| 未登记推送事件 | 整帧丢弃 + 忽略计数（AC-22/AC-30）；校验只有一处（AC-35） |
| 命名约束 | 登记名不进入页面代码（页面不书写事件名，AC-36）；本组件不预置、不建议任何具体名字 |
| 覆盖 AC | AC-22、AC-30、AC-32、AC-35、AC-36 |

### API-9 通道工厂 `createChannel(mode, options?)`

| 项 | 约定 |
|---|---|
| 签名 | `createChannel(mode: 'net' \| 'sim', options?: ChannelOptions): CommChannel` |
| `net` | `{ http: { baseUrl?, timeoutMs? }, ws: { url?, heartbeatMs?, backoff? } }` —— 上行请求 + 下行 WebSocket 推送（心跳保活 + 指数退避重连，AC-32）；**两个地址均指向服务端** |
| `sim` | `{ latencyMs? }` —— 本地回环装配位（开发/测试用，零网络，AC-23）；统一封装的请求由测试/开发侧注册的应答回环成**统一响应体**，`push` 不发网络 |
| 真实参数 | `http.baseUrl` / `ws.url` / 凭据由本组件 server 份 `xiaozhi-esp32-server-api.md` 定稿后注入（〔第 9 轮〕并入本聚合根）；本组件不提供默认值（INV-8），且服务端的 app 侧推送通道尚待建设（CHK-11） |
| 不提供 | **无 `'poll'` 档位**（本轮被否，见 `data-model.md` §3.5）；**无任何设备直连档位**（AC-34） |
| 覆盖 AC | AC-19、AC-23、AC-32、AC-34 |

### API-10 统一请求封装使用约定（**第 7 轮重写，取代第 5 轮动作模块约定**）

```ts
// 页面事件处理器内直接调用统一封装（第 7 轮，无动作层中转）：
const res = await comm.request({ method: 'POST', path: '/…', body: { /* 该请求的实际参数 */ } });
if (res.ok) { /* 业务数据 res.data */ } else { /* 呈现 res.code / res.message */ }
```

| 项 | 约定 |
|---|---|
| 调用方 | 页面事件处理器（`onPress`/`onChange`/`onSubmit` 等**常规事件处理器**）直接调用 API-1 / API-3 |
| 请求参数 | **按该请求的实际参数**构造（method/path/query/body）；机制层不预置任何具体请求，真实 base/凭据归本组件 server 份 `xiaozhi-esp32-server-api.md`（〔第 9 轮〕`20261104_moecat-server-channel` 并入本聚合根，INV-8） |
| 不得做 | 页面不得直用 `fetch`/`WebSocket`、不得触碰通道对象与 `push.state`、不得书写 WS 帧字面量与 `'net'/'sim'` 字面量（AC-23/AC-36） |
| 读值来源 | 读值走统一状态中心（API-2）与下行推送，不在请求封装外另开读链路（INV-3） |
| 覆盖 AC | AC-17、AC-23、AC-34、AC-36、**AC-41** |

### API-11 多语言取值与切换入口（文案键 ↔ 文案取值表 · 本轮新增）

```ts
// src/moecat/i18n/schema.ts —— 文案键集声明，**零文案字面量**
export type MoeCatTextKey = 'nav.home' | /* …各屏归属需求登记 */;

// src/moecat/i18n/locales/<lang>.ts —— 按语种组织的取值表（**唯一出现用户可见文案字面量处**）
export const zh: Record<MoeCatTextKey, string>;   // 语种文件的存在即该语种已登记

// src/moecat/i18n/index.ts —— 统一取用入口
export function t(key: MoeCatTextKey, params?: Record<string, string | number>): string;
export function useText(): (key: MoeCatTextKey, params?: Record<string, string | number>) => string;
export function getLanguage(): string;
export function setLanguage(lang: string): void;
```

| 项 | 约定 |
|---|---|
| 调用方 | 页面与组件可调 `t()` / `useText()`；`setLanguage()` 只由「语言切换入口」（`Lang` 屏，归 `20261102_moecat-me`）调用（AC-38） |
| 键集与取值分离 | 键名只在 `schema.ts` 声明（**零文案字面量**）；文案字面量只在 `locales/<lang>.ts`；两者不得互写（AC-37） |
| 语种集合 | **由 `locales/` 下的语种文件集合决定**；本组件**零预置语种**（AC-40）；语种清单归 `20261102_moecat-me`（CHK-13） |
| 唯一真源 | 「当前语言」只存状态中心的**一个分区**（API-2）：`getLanguage()` 只读该分区、`setLanguage()` 只写该分区，机制层**不另存一份**（AC-40/INV-12） |
| 切换语义 | 写分区 → 订阅方同步重渲染 → 所有引用同键元素一起变；**不需重启、无半新半旧**（AC-38） |
| 回落链 | 当前语言 → 默认语言 → **键名兜底**；每次回落留可观察记录；缺键不白屏、不崩溃（AC-39） |
| 插值 | `params` 缺参时**保留占位原文**并留记录，不抛错（AC-39） |
| 未登记语种 | `setLanguage()` **拒绝**该语种 + 回落到默认语种 + 留记录（AC-39/AC-40） |
| 禁止 | 页面与组件内**不得出现用户可见文案字面量**（AC-37）；**不得自持第二份语言状态**或第二份文案副本（AC-40） |
| 零预置 | 零语种、零文案条目时应用仍可启动（键集空集合法），所有取用落到键名兜底（AC-40/AC-31） |
| 选型 | 已定稿：DEC-10 = `i18next`+`react-i18next`（**其语言探测器/持久化后端禁用**，避免与状态中心双源）；DEC-11 = 固定默认语种 `zh`（机制层常量声明、装配可配置）；DEC-12 = `<域>.<语义>` 点分小写英文键 + 按语种分文件 + `Record<MoeCatTextKey,string>` 全量必填 |
| 覆盖 AC | AC-37、AC-38、AC-39、AC-40 |

### API-12 登录会话契约（`20261103_moecat-auth` 登记处 · 第 10 轮新增）

> 归属需求登记处可在自身条目内定义**该需求的分区形状与界面动作签名**；此例外不改变「机制层零预置内容」口径（API-2/API-7 的机制判据零变更）。

```ts
// src/moecat/auth/types.ts —— 会话分区值（登录态唯一真源，INV-13）
export interface MoeCatSession {
  signedIn: boolean;
  phoneMasked?: string;   // 脱敏手机号，仅用于展示；不存验证码原文
  signedInAt?: number;    // 登录时刻（进程内时间戳）
  registered: boolean;    // 该手机号是否已取得「已注册」事实
}

// src/moecat/auth/index.ts —— 本条对外的全部入口
export function registerAuth(): void;                  // 注册 session 分区 + 登录守卫（重复调用报错）
export function sendCode(phone: string): AuthResult;  // 本地模拟：启动倒计时，零网络
export function signIn(input: { phone: string; code: string; agreed: boolean }): AuthResult;
export function signOut(): void;                      // 写回未登录；界面入口归 20261102_moecat-me
export function useAuth(): MoeCatSession;             // 只读 hook（经 useStore('session')）
export type AuthResult =
  | { ok: true }
  | { ok: false; reason: 'empty' | 'agreed' | 'phone' | 'code' };
```

| 项 | 约定 |
|---|---|
| 分区注册 | `registerSlice({ id: 'session', initial: { signedIn: false, registered: false }, merge: 浅合并, persist: 'none', owner: '20261103_moecat-auth' })`（API-2）；**机制层零内置分区不变**（AC-28） |
| 守卫注册 | `registerLaunchGuard({ id: 'auth', order: 20, evaluate: read => read('session').signedIn, fallback: () => <LoginScreen />, owner: '20261103_moecat-auth' })`（API-7）；**DEC-16 已定稿：`20261102_moecat-onboarding` 隐私同意守卫 `order:10` 排在前** |
| 重求值 | 会话分区写入后由 `LaunchGate` 订阅重求值（API-7 补充约定，**DEC-15 已定稿**）；**不是**页面自行调用导航，也不新增第二条写会话的路径 |
| 校验 | `signIn` 按 `empty → agreed → phone → code` 顺序返回 `AuthResult`；手机号去分隔符后 11 位、验证码 6 位；成功写 `session` 一次（未注册手机号同写 `registered: true`），同一手机号重复登录不新增注册事实（AC-43/AC-45） |
| 零真实后端 | 本条**不发任何上行请求**：`sendCode` / `signIn` 均为本地纯逻辑，不调用 `request()`、**不复用任何旧版持久化键**；真实短信与账号接口另立需求（**DEC-13 已定稿：`src/moecat/auth/` 本地会话模块，不走统一封装——本条与服务端零对话，不违反 INV-2/INV-11**） |
| 表单草稿 | 手机号 / 验证码 / 协议 / 倒计时只存登录界面局部态，**不进状态中心、不落盘**；会话分区是唯一跨单元状态（INV-13） |
| 文案与视觉 | 界面用户可见文案只经 `t()` / `useText()`（API-11），色值只取 `tokens`（API-5）；本条在自身登记处登记登录屏文案键、译文与三个第三方图标资源（**CHK-23/DEC-17 已定稿：键与译文、3 图标均由本条登记处登记**） |
| 错误语义 | 四类失败以 `AuthResult.reason` 返回给界面就地提示，不抛异常、不改会话；第三方入口不调用上述任何函数（仅就地提示） |
| 覆盖 AC | AC-42、AC-43、AC-44、AC-45、AC-46、AC-47、AC-48、AC-49 |

### API-13 登录后凭据协议（第 13 轮新增 · **只定义、不实现**）

> 本组件定义**取 token 入口与 request 注入约定**；登录、注册、服务端鉴权的实现归独立组件 `specs/specs/moecat-auth/`。本轮不新增 AC、不改 API-1 / API-12 既有签名与判据。

```ts
// src/moecat/comm —— 从统一状态中心的 session 分区取登录后凭据（只读）
export function getAuthToken(): string | null;
```

| 项 | 协议约定 |
|---|---|
| 取值 | `getAuthToken()` 只读 `session.token`（`data-model.md` §9.1/§9.5）；未登录 / 已退出登录返回 `null` |
| 注入 | 统一请求封装（API-1 `request`）在发出**每个**上行 `request` 时注入 `Authorization: Bearer <token>`；`null` 时不注入该头 |
| 单一出口 | 注入只在统一请求封装一处；页面、登录屏与 `moecat-auth` 不得自行包装请求或注入凭据 |
| 写入方 | `session.token` 由 `moecat-auth` 登录成功后按本组件写入口写一次（其 AC-6）；本组件不生成、不校验、不决定持久化 |
| 头名与取值来源 | `Authorization: Bearer` 为协议常量，token 值唯一来自服务端签发的 JWT（`moecat-auth` server 份 §2） |
| 覆盖 | 验收由 `moecat-auth` 的 AC-6 / AC-7 承接（IT-2 / IT-3），本组件不新增 AC |
| 待复评 | 本轮属冻结后协议补充，随 `moecat-auth` SPEC 设计出口卡点一并评审（`moecat-auth/checklists.md` CHK-4） |

## C-2 编排（跨模块顺序）

1. **启动**：`App` → `SafeAreaProvider` → `MoeCatStoreProvider` → `LaunchGate`（按序求值守卫，AC-29；零守卫直进，AC-24）→ `MoeCatCommProvider(channel = createChannel('sim'))` → `NavigationContainer`（初始路由 `Main`）。
2. **页面常规交互（上行，两层）**：页面 `onPress`/`onChange` → **直接调用统一请求封装**（API-1/API-3，传该请求的实际参数）→ 防抖合并窗口（默认 120 ms，AC-18）→ HTTP 请求（**按实际参数构造、目的地只有服务端**，AC-34）→ **统一响应体**返回页面（状态/错误码/错误描述/业务数据，AC-41）；页面不知道 WS 帧与通道存在（AC-36）。
3. **收推送帧（仅下行）**：`push` 的投递帧 → 唯一解码处 → 推送事件登记校验 → 合并写入 `device` 分区 → 订阅方重渲染（AC-35）。
4. **切屏**：导航容器切换栈 → 新页面挂载 → `useStore('device')` 同步取当前值（不重放、不重新请求）。
5. **换通道**：只改 `MoeCatCommProvider` 的 `channel`（`sim` ↔ `net`），**页面与注册表零改动**（AC-19/AC-36）；`net` 的就绪与否不阻塞界面挂载（AC-32）。
6. **语言切换与文案取用**：渲染时 → `useText()`（订阅语言分区）→ 按「文案键」读当前语言取值 → 命中即渲染；缺键按回落链（当前语言 → 默认语言 → 键名兜底）并留记录（AC-39）。切换：语言入口屏 → `setLanguage(lang)` → 写状态中心语言分区 → 订阅方统一重渲染 → 所有引用同键元素同步变化、不需重启（AC-38/AC-40）。
7. **登录链路（API-12）**：冷启动 → 守卫链求值 → 登录守卫读 `session` 为未登录 → `LaunchGate` 渲染 `LoginScreen`（容器外、不发上行请求）→ 页面常规事件调 `sendCode`（本地倒计时）/ `signIn`（本地校验）→ 成功写 `session` 一次 → `LaunchGate` 订阅重求值 → 挂 `NavigationContainer`（首页选中）；失败仅就地提示；第三方入口只给占位提示（AC-42~AC-49）。**真实短信/账号接口不在本编排内**。

## C-3 内部模块（非契约，可变）

| 模块 | 职责 | 不许被依赖方 |
|---|---|---|
| 防抖合并窗口表 | 同一请求窗口内只发一次、共享同一响应结果（AC-18） | 页面 / 测试不得直接访问 |
| 统一响应体解包 | HTTP 响应体 → `MoeCatResponse` 的唯一解包处（AC-41） | 页面/测试不得自行解析 HTTP 响应文本 |
| 忽略/失败计数 | `sent / ignoredFrames / requestFailed`（**无 `droppedRequests`——不设请求登记表，CHK-17 已定稿**；AC-22 可观测） | 只经 `getCounters()` 读取 |
| WS 推送帧编解码 | 推送帧 ↔ JSON 文本的唯一编解码处（通道层，AC-35） | 页面/测试不得自行拼 JSON 文本 |
| 下行连接管理 | WebSocket 生命期、心跳、指数退避重连（仅 `net`） | 页面不得读 `push.state`（AC-36） |
| 开发日志 | `console.warn` 一条，含名称/原因；**不落盘、不外发** | — |
| 登录会话 `auth/index.ts` | 本地校验顺序 / 倒计时 / 会话分区唯一写入（API-12）；**不发上行请求、不落盘** | 页面不得绕过 `signIn` / `signOut` 直接写 `session` 分区（AC-46/INV-13） |
| 文案取值表 `locales/<lang>.ts` | 各语种文案字面量的**唯一出处**（AC-37） | 页面/组件不得直接 import 取值表取文案（须经 `t()`/`useText()`） |
| 文案回落链 | 当前语言 → 默认语言 → 键名兜底的逐级判定与记录（AC-39） | 页面/测试不得绕过取用入口直接读某语种文件 |

## 4. 登记表与错误语义

### 4.1 登记表（机制层零预置；归属需求登记项如下）

| 表 | 本条初始内容 | 扩表方 |
|---|---|---|
| 推送事件注册表 | **空** | 各业务屏需求（home / ai / sleep / me / pairing / remind / expr-watch / devmode）在 `comm/registry.ts` 扩表（API-8） |
| 分区注册表 | 机制层**零内置**；`device` 由通信层装配注册（不含业务字段语义）；**`session` 已由 `20261103_moecat-auth` 登记**（形状见 `data-model.md` §9.1） | 其余业务分区归各屏需求 |
| 资源注册表 | 机制层**零内置**；**登录屏 3 个第三方图标由 `20261103_moecat-auth` 登记**（DEC-17 已定稿） | 各屏需求（含引用原型的图片） |
| 守卫注册表 | 机制层**零内置**；**登录守卫由 `20261103_moecat-auth` 登记**（`order: 20`，DEC-16 已定稿：隐私同意 `order:10` 在前） | `20261102_moecat-onboarding`（隐私同意，排在登录之前） |
| 文案取值表 | 机制层**零预置语种/译文**；**登录屏文案键与译文由 `20261103_moecat-auth` 在自身登记处登记**（CHK-23 已定稿） | 其余各屏归属需求在 `src/moecat/i18n/locales/<lang>.ts` 登记（DEC-12 已定稿：按语种分文件 + 全量必填） |
| 语种清单 | **空**（由 `locales/` 下的语种文件集合决定） | `20261102_moecat-me`（`Lang` 屏的 4 语种清单，CHK-13 已定稿：清单归 moecat-me） |

> 登记表只承载**推送事件**；**上行请求登记表不设**（CHK-17 已定稿：整体删除）；本条不预置，测试用测试登记项验证机制。

### 4.2 错误语义与兼容策略

| 情形 | 行为 | 可观测证据 |
|---|---|---|
| 读/写未注册分区 | 抛领域错误（读）；写拒绝 | 开发日志 + 测试断言 |
| 重复注册分区 | 抛错（fail fast） | 测试断言 |
| 守卫求值抛错 | 按未通过处理 | 开发日志 + 仍渲染 `fallback` |
| 取未登记资源 | 返回占位资源 | 开发日志 |
| 上行请求失败（超时/网络/响应体解析） | 返回**失败态统一响应体**（ok=false + 错误码/错误描述），不抛异常、不重试；分区不变 | `requestFailed+1` + 开发日志 |
| 未登记推送事件 / 推送帧解码失败 | 整帧丢弃（唯一判定处），状态与分区不变 | `ignoredFrames+1`（每帧计 1 次，AC-22） |
| 下行连接未建立/断开 | 进入 `connecting` / `reconnecting`（指数退避 1 s→30s，×2），界面不阻塞、不白屏 | `push.state`（仅通道内部与测试可见，AC-32） |
| 下行断开期间的上行请求 | 仍可发出（两条通道相互独立）；失败口径同上 | `requestFailed` |
| 取未登记文案键 | 回落默认语言 → 仍缺则显示**键名**；不白屏、不崩溃 | 开发日志（回落记录） |
| 切换未登记语种 | **拒绝**该语种 + 回落到默认语种；语言分区不写入非法值 | 开发日志（拒绝记录） |
| 登录校验四类失败（缺项 / 协议未同意 / 手机号非法 / 验证码非法） | 返回 `AuthResult{ ok:false, reason }`，界面就地提示；**不抛异常、不写会话、不发请求** | `AuthResult.reason` + 界面提示文案（AC-43） |
| 第三方登录入口点击 | 仅就地提示「暂未开放」，不调用会话动作、不发网络 | 提示文案 + 网络桩调用数 0（AC-48） |
| 倒计时期间重复点发送 | 不重置、不重发、不产生网络调用 | 倒计时值与按钮禁用态（AC-44） |

**兼容策略**：主题取值只有唯一取值表一处（DEC-4）；服务端 app 通道（本组件 server 份 `xiaozhi-esp32-server-api.md`，〔第 9 轮〕`20261104_moecat-server-channel` 并入本聚合根）就绪时只注入真实参数与新增通道实现，**不改页面、不改统一请求封装签名、不改注册表**。

## 5. 变更记录

- `20261103_moecat-auth` **第 13 轮归属改判：登录后凭据协议补充（2026-11-05，用户拍板「按此落盘」）**：C-0 新增「对外（登录后凭据协议）」行；新增 **API-13 `getAuthToken()` 登录后凭据协议**（只读 `session.token` + 统一请求封装给每个 `request` 注入 `Authorization: Bearer <token>`；`null` 不注入；注入点唯一）。边界：本组件**只定义协议、不实现登录/注册/鉴权**，实现归独立组件 `specs/specs/moecat-auth/`；API-1 / API-12 既有签名与判据零改动、零新增 AC、零实现代码。待复评：冻结后协议补充，随 `moecat-auth` SPEC 设计出口卡点一并评审（其 CHK-4）。（受影响 AC：无）
- `20261102_moecat-shell` / `20261104_moecat-i18n` / `20261103_moecat-auth` **第 12 轮定稿冻结**（2026-11-04，用户拍板「按推荐口径全部定稿」）：header 契约状态=**已冻结**；C-0 登记接口行改「**不设上行请求登记接口**」（CHK-17）并删 `registerRequest` 悬空注（API-8）；API-1 注释 DEC-9 定稿清账；API-7 重求值行 DEC-15 定稿；API-11 选型行定稿（DEC-10/11/12）；API-12 守卫注册（DEC-16）/重求值（DEC-15）/零真实后端（DEC-13）/文案与视觉（CHK-23/DEC-17）四处定稿；§4.1 **删「请求注册表」行**并改注（CHK-17），资源/守卫/文案/语种四行 DEC/CHK 注定稿；§4.2 C-3 计数行定稿（无 `droppedRequests`）（受影响 AC-30, AC-37~AC-40, AC-42~AC-49）。
- `20261103_moecat-auth` 新增 **API-12 登录会话契约**（`MoeCatSession` / `registerAuth` / `sendCode` / `signIn` / `signOut` / `useAuth` / `AuthResult`）；C-0 新增「对外（登录界面 ↔ 会话）」行并把「不属本契约」中的登录界面口径改为「真实短信与账号接口另立需求」；**API-7 补充「分区写入后重求值」约定**（机制判据 AC-29 不变，⟪待 DEC-15⟫）；C-2 新增第 7 步登录编排；C-3 新增登录会话内部模块；§4.1 四张登记表按组件现状改为「机制层零内置 + auth 已登记项」；§4.2 新增四类登录失败 / 第三方占位 / 倒计时重复点发送三条错误语义；header 契约状态补第 10 轮待答项（受影响 AC-42~AC-49）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 9 轮拍板（server-channel 归并）：C-0「不属本契约」、API-9「真实参数」、C-2「请求参数」与 §4 兼容策略四处「归 `20261104_moecat-server-channel`」改为「归本组件 server 份 `xiaozhi-esp32-server-api.md`（〔第 9 轮〕`20261104_moecat-server-channel` 并入本聚合根）」；本份不再单列该需求，服务端侧契约将在本组件新增 server 份定稿（受影响 AC-41）。

- `20261102_moecat-shell` 按用户 2026-11-04 第 7 轮纠偏（通信形态）：**API-1 重写为统一请求封装**——`request(name, d)` 改为 `request(实际参数: {method/path/query/body})` 并返回**统一响应体 `MoeCatResponse`**（ok/code/message/data，**AC-41**，永不 reject、失败以失败态响应体表达）；`WireFrame` 收窄为 **`PushFrame`（仅下行）**；计数器去 `droppedRequests`（随 CHK-17）；C-0「页面 ↔ 通信」改为**统一请求封装入口**（删「动作层 ↔ 通信」「页面 ↔ 动作层」两行）；**API-3 改为供页面事件处理器使用**；API-8 收窄为**推送事件登记**（`registerRequest` 去留待 CHK-17）；**API-10 由动作模块约定重写为统一请求封装使用约定**；C-2 步骤 2/3 改为两层上行与仅下行收帧；C-3 增「统一响应体解包」、删序号计数器；§4.1/§4.2/兼容策略同改（受影响 AC-17, AC-18, AC-22, AC-30, AC-35, AC-36, AC-41）。

- `20261102_moecat-shell` 首轮建立 C-0/C-1（API-1~API-7）/C-2/C-3/§4 命令 25 项与事件 12 项登记表（受影响 AC-1~AC-28）。
- `20261102_moecat-shell` 按用户 2026-11-03 纠偏新增 API-7 登录会话契约、`tab=null` 口径（受影响 AC-24, AC-27, AC-28）。
- `20261102_moecat-shell` 按用户 2026-11-03② 纠偏（机制与内容分层）：**删除 §4 的 25 条命令表与 12 条事件表**，改为登记接口 + 空集登记表；新增 API-2 统一状态中心、API-8 指令/事件登记、API-9 适配器工厂；API-1 去掉具体命令联合类型（改 `string` + 登记校验），新增 `getSnapshot` 迁至状态中心读取；API-4 增 `tab=null` 口径；API-6 传输契约三档；API-7 改为启动守卫链（登录会话迁出至 `20261103_moecat-auth`）；§5 资源清单与令牌取值改为登记/取值表分离（受影响 AC-10, AC-11, AC-14, AC-17, AC-19, AC-22, AC-23, AC-24, AC-27, AC-28, AC-29, AC-30, AC-31, AC-32）。
- `20261102_moecat-shell` 按用户 2026-11-04 纠偏（对话对象与拓扑）：header 与 C-0 改为「**访问服务端的通道契约**」（上行 request + 下行 WebSocket 推送 + 统一 JSON 帧），并显式声明不提供任何设备直连接口；API-1 `subscribe` 统一收 `ack`/`evt`、`getCounters` 新增 `requestFailed`；API-3 新增「不暴露通道对象」边界；API-6 `transport?: TransportAdapter` → `channel?: CommChannel`；API-8 `RegistrationEntry` 新增 `responds`；**API-9 由 `createTransport('sim'|'ws'|'poll')` 改为 `createChannel('net'|'sim')`（`poll` 档位删除）**；C-2 编排按双通道重写；C-3 新增帧编解码与下行连接管理两个内部模块；§4.2 错误语义新增上行超时/解码失败/下行重连并删除 `poll` 行（受影响 AC-19, AC-23, AC-32, AC-34, AC-35）。
- `20261102_moecat-shell` 按用户 2026-11-04 第 5 轮纠偏（页面交互形态）：新增「**页面对通信零感知**」口径——C-0 的「页面 ↔ 通信」边界改为**无**、新增「动作层 ↔ 通信」与「页面 ↔ 动作层」两行；**API-1 由 `send(cmd, v): void` 改为 `request(name, d): Promise<WireFrame | null>`**（永不 reject，无应答/超时/失败均 `resolve(null)`；`CommandArg` → `FrameData`；`droppedCommands` → `droppedRequests`；补合并窗口内的共享应答结果口径）；API-3 限定为**只供动作模块使用**；**API-8 `registerCommand` → `registerRequest`**（`direction` 取值含义修正）；**新增 API-10 动作模块约定**（`src/moecat/actions/<需求短名>.ts` + 非 hook 入口 `getComm()`）；C-2 步骤 2 改写为「页面常规交互 → 动作函数 → `request`」；C-3 与§4.1/§4.2 口径同改（受影响 AC-17, AC-18, AC-19, AC-23, AC-30, AC-31, AC-32, AC-36）。
- `20261104_moecat-i18n` 新增多语言机制契约：**API-11 多语言取值与切换入口**（`MoeCatTextKey` / `t()` / `useText()` / `getLanguage()` / `setLanguage()`）；C-0 新增「对外（页面 ↔ 文案）」「对外（语言状态）」两行；C-2 新增「语言切换与文案取用」编排步；C-3 新增「文案取值表」「文案回落链」两个内部模块；§4.1 新增「文案取值表」「语种清单」两行（初始均空集）；§4.2 新增「取未登记文案键」「切换未登记语种」两条错误语义（受影响 AC-37, AC-38, AC-39, AC-40）。

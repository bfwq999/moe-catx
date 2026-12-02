# 移动端 UI 设计：xiaozhi-service（小智角色能力 · 角色选择）

> 组件：`xiaozhi-service`（mobile 份，随需求 `20261115_xiaozhi-role` 新增）。子工程：`xiaozhi-esp32-mobile`。
> 基线符合性：**通过**（`xiaozhi-esp32-mobile/AGENTS.md`：Moe-Cat 外壳、主题零色值字面量、i18n 键集零文案字面量、机制层只引用不复制）。状态：**20261117_device-switch-page 增量落盘（DEC 待裁定）**；20261115 批次契约已冻结交付，本增量改版范围见 §3 变更记录 MOB-CHA-02。
> 本份只写本需求自有的**角色选择屏**视觉与模块契约；设备注册屏 / 详情屏归 `moecat-device`（本组件零修改其冻结契约，详情页「角色」入口以归属需求登记方式旁路新增，见 §4.3.3）；机制层契约单点在 `specs/specs/moecat-app/specify/xiaozhi-esp32-mobile-api.md`，只引用不复制。
> 服务端契约单点在 `xiaozhi-esp32-server-api.md` §1.10 / §1.11（统一响应体 `{ok, code?, message?, data?}` + JWT）。

## 1. 角色选择屏（RoleSelect）视觉规格

| 项 | 取值 / 口径 |
| --- | --- |
| 容器 | 根视图取 `bg`；安全区由 `react-native-safe-area-context` 处理 |
| 顶部栏 | **由框架统一外壳提供**（`moecat-app` `ScreenShell`）：标题按注册项 `titleKey` 取用（键 `role.select.title`）、返回统一走 `goBack()`；本屏不自绘标题栏 |
| 加载态 | 清单拉取未完成：居中 `role.select.loading`（取 `subText`） |
| 空态 | 清单为空（服务端异常 / 全部停用）：居中 `role.select.empty`（取 `subText`），返回走外壳返回键（〔20261117〕原「跳过」路径随底部按钮废止移除） |
| 角色卡列表 | 纵向卡片列表（卡片底色 `card`、描边 `line`、圆角 `radius.lg`）：每卡展示——角色名 `name`（取 `text`）、性别徽标 `role.gender.male` / `role.gender.female`（取 `subText`）、年龄档 `role.age.infant|child|teen|youth|middle|senior`（取 `subText`）、性格标签行（标签胶囊，底色 `panel`、文字 `accent`）、补充描述 `persona_note`（有则展示，取 `hint`，最多 2 行截断） |
| 选中态 | 当前设备已绑定角色卡描边取 `accent` + 角标 `role.select.current`（取 `accent`）；〔20261117〕屏内不再维护「点选单选」态——选择动作即卡片行内按钮（见下行） |
| **逐项选择按钮** | 〔20261117_device-switch-page，用户指令「下面按钮都不要了，直接在每个角色后面加个选择按钮」〕**每张角色卡行尾**一枚「选择」按钮 `role.select.pick`（〔新增〕取 `text`、底色 `accent`、圆角 `radius.md`）；按压即按进入模式落选——暂存模式（注册/编辑）写角色草稿分区并 `goBack()` 返回入口屏（零绑定请求）；**底部满宽「绑定该角色」/「暂不选择」两按钮废止移除**（原 `role.select.confirm` / `role.select.skip` 两键随实现退役） |
| 失败提示 | ~~绑定失败就地提示 `role.select.fail`~~（〔20261117〕废止——屏内零绑定请求，绑定调用收敛在 moecat-device 注册提交链 / 编辑保存链，失败提示分别落 `device.register.role_fail`（AC-21）/ `device.detail.edit.fail`（AC-27）） |

## 2. 控件 → 字段 / AC 追溯

| 控件 | 文案键 | 回链 AC |
| --- | --- | --- |
| 屏标题 | `role.select.title` | AC-109 |
| 加载 / 空态 | `role.select.loading` / `role.select.empty` | AC-109 |
| 角色卡（名称/性别/年龄档/标签/描述） | `role.gender.*` / `role.age.*`（键集定义见本份 §4.2） | AC-105/AC-109 |
| 当前角色角标 | `role.select.current` | AC-109 |
| 逐项选择按钮 | `role.select.pick`（〔20261117 新增〕） | AC-109 |
| ~~绑定按钮 / 跳过按钮~~ | ~~`role.select.confirm` / `role.select.skip`~~ | 20261117 退役（底部按钮废止，键随实现移除） |
| ~~失败提示~~ | ~~`role.select.fail`~~ | 20261117 退役（屏内零绑定请求；失败提示归 moecat-device 提交链） |

> 受主题令牌（零色值字面量）、i18n 键集（零文案字面量）、统一请求封装（零 `fetch` 字面量）约束（AC-110）；性别/年龄档枚举值以服务端返回为准，界面只做键映射，不自造枚举。

## 3. 页面变更记录

- 2026-11-15 新建本份（`20261115_xiaozhi-role`）：登记角色选择屏视觉规格与 §4 模块契约附录，回链 `spec.md` F-19 / AC-105~AC-110；CHK/DEC 待裁定、契约未冻结。
- `MOB-CHA-02`｜状态 `done`｜需求 `20261117_device-switch-page`（2026-11-17）｜变更项：§1 空态去「跳过」、「选中态」改行内选择、新增「逐项选择按钮」行、失败提示行废止；§2 追溯表新增 `role.select.pick` 行、confirm/skip/fail 三键标注退役；§4.2 键集更新；§4.3.3 helper 签名补 mode 参、注册流程入口行移除、设备详情入口行改编辑页进入、编排改暂存落选口径｜原因：用户指令「选择角色页下面按钮都不要了，直接在每个角色后面加个选择按钮」+ 注册页内嵌角色选择（注册成功引导取消，xiaozhi-service spec.md F-CHA-02）｜对端同步：`spec.md`（F-CHA-02）、`integration-test.md`（TC-CHA-06）；跨组件 `specs/specs/moecat-device/`（其 F-CHA-01 / UI-CHA-02）。

## 4. 模块契约附录（mobile 侧）

> 机制层（通信/状态/导航/令牌/文案）契约单点在 `moecat-app` mobile-api 份，本附录只登记本组件自有条目：`role` 分区、`role.*` 文案域、屏接线、`role/api.ts` 封装、入口分发 helper。
> 页面禁止：直写 `comm.request`（统一经 `role/api.ts`）、写色值/文案字面量、触碰机制层 `device` 实时状态分区（只读）。

### 4.1 分区注册（机制层 API-2 增量）

```ts
// src/moecat/screens/role/store.ts
export function registerRoleSlice(): void;
// registerSlice({ id: 'role', initial: { currentByDevice: {} as Record<string, number|null> },
//                 merge: 浅合并, persist: 'none', owner: '20261115_xiaozhi-role' })
```

- `currentByDevice` 为设备 id → 角色 id 的本地镜像（非真相）；真相以服务端绑定结果与设备详情返回为准；`persist:'none'`（角色绑定真相在服务端，离线不展示）。

### 4.2 文案登记（机制层 API-11 增量）

`role.*` 域键集：`role.select.{title,loading,empty,current,pick}`（〔20261117〕`pick` 新增；`confirm`/`skip`/`fail` 退役随实现移除）、`role.gender.{male,female}`、`role.age.{infant,child,teen,youth,middle,senior}`；`i18n/schema.ts` 追加键集声明、`locales/zh.ts` / `locales/en.ts` 追加译文（zh + en）。

### 4.3 屏接线与入口分发

#### 4.3.1 屏接线（机制层 API-4 增量）

| 屏 | 登记变更 | 口径 |
| --- | --- | --- |
| `RoleSelect` | 新增行 | `kind:'sub'` / `tab:'me'` / owner `20261115_xiaozhi-role` / `component: RoleSelectScreen`；入参 `deviceId`（必传，绑定目标设备） |

#### 4.3.2 角色接口封装（`screens/role/api.ts`，API-1 出口）

```ts
export interface RoleApiResult<T = unknown> { ok: boolean; code?: string; data?: T; message?: string }
export interface RoleRecord { id: number; name: string; gender: 'male' | 'female';
  age_tier: 'infant' | 'child' | 'teen' | 'youth' | 'middle' | 'senior';
  personality_tags: string[]; persona_note?: string }
export function listRoles(): Promise<RoleApiResult<{ roles: RoleRecord[] }>>;
export function bindRole(deviceId: string, roleId: number | null): Promise<RoleApiResult<{ device_id: string; role_id: number | null }>>;
```

| 项 | 约定 |
| --- | --- |
| 出口 | 经 `comm.request` 调 `GET /xiaozhi/app/roles` / `POST /xiaozhi/app/roles/bind`（server 份 §1.10/§1.11）；Bearer token 机制层自动注入 |
| 返回语义 | 统一响应体就地透传（`{ok:false,code,message}` → `code` 供页面分支）；网络/解析异常 → `{ok:false,message}`，**永不 reject**（机制层 AC-41 同口径） |
| 覆盖 AC | AC-105、AC-107、AC-109、AC-111 |

#### 4.3.3 入口与编排

| 项 | 约定 |
| --- | --- |
| 入口分发 helper | `screens/role/nav.ts`：`navigateToRoleSelect(deviceId: string, mode: 'bind' \| 'edit' \| 'register'): void`——〔20261117〕mode 增 `'register'`（注册表单角色行，暂存模式）；**导出供注册流程与设备编辑页调用**；本组件不渲染入口 UI |
| ~~注册流程入口（归 `moecat-device` 旁路登记）~~ | ~~注册屏提交成功后追加「选择角色」引导（可跳过）~~——〔20261117_device-switch-page〕**移除**：注册成功后角色引导取消，改由注册表单内「角色」选择行（注册暂存模式）承载（对端 moecat-device spec F-2 / 其 F-CHA-01） |
| 设备编辑入口（归 `moecat-device` 旁路登记） | 编辑设备页角色行（编辑暂存模式，选中仅暂存、保存才落库；20261117 起详情屏「角色」展示行改只读、角色修改统一从编辑设备页进入——对端 moecat-device spec F-8） |
| 编排 | 〔20261117 改写；DEC-1 已裁定移除〕`RoleSelect` 挂载 → `listRoles()` → 渲染清单（已绑定角色卡角标回显）→ 按压某角色卡「选择」按钮 → 按 mode 落选：`edit`/`register` 暂存模式 → 写角色草稿分区 + `goBack()`（零绑定请求）；~~`bind` 模式~~——**已随注册引导取消一并移除**（mode 枚举收敛 `'edit' \| 'register'`，`role.select.confirm`/`skip`/`fail` 三键退役；`bindRole` 封装保留，供 moecat-device 注册提交链/编辑保存链调用） |
| 覆盖 AC | AC-109、AC-110 |

## 5. 机器人称呼表单增量（20261116_role-prompt 条件 2 旁路登记，MOB-CHA-01）

> 设备注册/绑定表单归 `moecat-device` 冻结契约（零触碰语义，仅旁路加字段，先例同「角色」入口行）。

| 项 | 口径 |
| --- | --- |
| 增量点 | `DeviceRegisterScreen` 绑定表单新增**「机器人称呼」输入框**（可选） |
| 取值 | string，trim 后 ≤32 字；**零填不发送**该字段（bind 请求体不含 `bot_name` 键）；占位/缺省提示文案「小智」（经 i18n 登记，零文案字面量） |
| 提交 | 经统一请求封装随 bind 提交 `bot_name`；响应/设备列表回显值在详情屏信息区展示 |
| 覆盖 AC | AC-128 |
| 键集 | `device.register.bot_name`（输入框标签）、`device.register.bot_name.placeholder`（占位提示）——实现期按 moecat-device i18n-entries 先例旁路登记 |
| 变更记录 | MOB-CHA-01（20261116_role-prompt/SPEC 增量日志 · 条件新增）状态 `done` · 方向 需求→设计 · 变更项：§5 新增注册表单称呼输入（旁路登记零触碰 moecat-device 冻结语义） · 原因：用户条件 2 · 关联 AC-128 · batchId `20261116_role-prompt-01` · 对端需求份回写：`spec.md` F-23（F-CHA-03） |
| 契约冻结 | 2026-11-16 ② SPEC 设计出口收口（用户指令「进入 xiaozhi-service 实现阶段」构成 7c 显式确认）：§5 称呼表单增量口径冻结（可选输入 / trim ≤32 字 / 零填不发 / i18n 键集）；后续变更须重走 SPEC 设计出口评审 |

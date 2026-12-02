# 界面设计：xiaozhi-esp32-mobile 子工程（sleep 组件 · Moe-Cat 睡眠页）

> 〔`20261110_moecat-header` 变更记录，2026-11-10 定稿〕`Sleep`（页签根屏）按用户 CHK-26/CHK-27 答复**不套框架外壳**（`header: 'none'`）、头图标题区等原型形态零变更；`SleepTheme` 曾为子页（属 `header !== 'none'` 的 21 屏之一，由框架统一外壳提供标题与返回，口径见 `moecat-app/specify/xiaozhi-esp32-mobile-ui.md` §1.3.1 / §8 MC-2），**该子屏及入口随 `20261117_sleep-converge-real` 删除**（屏数回退），此段作历史留档。（受影响 AC-50, AC-52）

> **并入注记（2026-11-07，用户拍板「moecat-sleep 应该合并到 sleep 中去，重复了」）**：`20261102_moecat-sleep`（Moe-Cat 移动端睡眠页）并入本组件，本份**整份改写**为 Moe-Cat 睡眠页设计；旧 20261022_sleep-mode 版本（旧小智 `SleepScreen`，时长 + 场景列表 + 轮询）随 `20261102_moecat-shell` 根入口替换后**运行时不可达**、本份不再承载（历史版本见 git）。
> 需求语义与 AC 见 `./spec.md` **F-8**（MoeCat-AC-1~AC-19，编号口径见该节）；数据形状与登记项见 `./data-model.md` §7；集成测试见 `./integration-test.md` IP-11；验证命令见 `./quickstart.md` §7。
> **视觉事实源**：原型 `moe-catx-20261019/moecat-app/design/project/Sleep.dc.html`（390×844 内容区，已随工作区交付；下文坐标为该基准实测值，RN 化按比例弹性布局、不逐像素克隆）。
> 视觉取值纪律：全部样式取值来自机制层令牌表（`xiaozhi-esp32-mobile/src/moecat/theme/values.ts` 唯一取值表）；原型实测色值（底色 `#0A0720`、主紫 `#C58BFF`、图标粉 `#FF8BE0` 等）**不进代码**，仅作 ⑥ UAT 对照校准 `values.ts` 的参考。

## §1 页面总览与区块布局（自上而下，对应原型取证）

| # | 区块 | 原型实测（top / 高度） | 内容 | F-8 能力 |
|---|---|---|---|---|
| 1 | 头图标题区 | 0~180 | 头图（object 定位 60% 50%）+ 底部 70px 渐隐过渡 + 左上标题（34px/900）与副标题（17px/500） | ① 头图标题 |
| 2 | 当前播放条 | 688 / 64（原型实测，原位于底部） | 封面 44×44 radius 10 + 名称（14px/700）+ 剩余（11px）+ 进度条（高 4 渐变填充）+ 播放/暂停圆钮（44，描边发光）+ 停止钮（40） | ⑤ 播放控制 |
| 2.5 | 设备离线提示与起播封锁（条件渲染，非原型区块，20261109_sleep-offline-play-guard） | —（位于播放条与定时卡之间，高度一行 caption） | `device` 分区 `online === false` 时显示一行提示（`tokens.warn` + `tokens.fontSize.caption`），未知态不显示；同态下播放/暂停钮与停止钮禁用灰化、播放态自动转停止、白噪音仅切选中不起播（见 UI-C4 / UI-C5 / §6.2） | ⑤ 延伸 / AC-22 |
| 3 | 睡眠定时卡 | 192 | 卡片（radius 22、渐变底、紫描边）+ 标题行（时钟图标 + 「睡眠定时」）+ 六档 grid（6 列 gap 6，按钮高 56 radius 14；数字 + 「分钟」/ ∞ 图形 + 「持续播放」） | ② 睡眠定时六档 |
| 4 | ~~睡眠主题卡~~（已随 `20261202_sleep-ui-merge-scene` 删除，并入场景卡第 5 行） | — | 独立主题卡不存在：`SleepThemeCard` 组件物理删除、「睡眠主题」标题与 `sleep.theme.*` 文案键退役、缩略 SVG 随组件删除 | ③ AC-7、AC-8、AC-9 |
| 5 | 睡眠场景卡（原白噪音卡，`20261202_sleep-ui-merge-scene` 合并主题卡） | 460 | 标题行（声波图标 + 「白噪音」）+ 六项**固定宽度单行** grid（档位 id `rain`/`fireplace`/`cafe`/`forest`/`ocean`/`purr`，每个宽 84px、gap 8、按钮高 72；封面 54×40 radius 8 + 名称；不换行，横向滚动容器承接、各项可达）；点击 → 分区写入（`noise` 与 `theme` 双字段同步同写）+ 恰一次 `/noise` 请求；**主题绑定与下发由服务端既有链路自动完成**（UI 不发 `/theme` 请求） | ④ 场景卡（噪音+主题单维度） / AC-10~12、AC-20、AC-21 |
| 6 | 底部导航 | bottom 10 / 76 | 机制层 `MoeCatTabBar`（睡眠 Tab 选中态），本组件零实现 | 机制层 |

> **顺序偏差注记（2026-11-07，用户拍板）**：当前播放条由原型底部位置上移至睡眠定时卡之上（上表已按当前实现排序）；「原型实测」列保留原型取证坐标、仅描述原型，当前播放条 top 坐标随上移不再适用，其余区块坐标相对原型下移一个播放条高度（64 + 间距）。

- 卡片通用口径（区块 2/3/4/5）：radius 22、渐变底（rgba(46,32,104,0.82) → rgba(22,14,58,0.86)）、1px 紫描边 → 全部映射令牌键（panel / line / 渐变键），零字面量。
- 选中态口径（定时六档 / 场景卡六项共用；`20261202_sleep-ui-merge-scene` 后主题卡并入场景卡）：选中 = 亮底 + 主紫描边 + 外发光；未选中 = 暗底 + 弱描边无发光；同一组内恰一项选中（由状态中心 `sleep` 分区单值驱动）。

## §2 落点树（DEC-1）

```
xiaozhi-esp32-mobile/src/
├─ assets/images/sleep/          + sleep-hero.jpg + noise-1..6.jpg（自原型 design/assets 复制，CHK-6）
└─ moecat/
   ├─ i18n/schema.ts             ~ 追加 SLEEP_TEXT_KEYS 联合成员（DEC-3）
   ├─ i18n/locales/zh.ts / en.ts ~ 全量补齐 sleep.* 键
   ├─ nav/registry.ts            ~ `Sleep` 行 component: PlaceholderMain → SleepScreen（`20261117_sleep-converge-real` 删除 `SleepTheme` 行，屏数回退）
   └─ sleep/                     + 本条域目录（注册点②为装配登记 index.ts）
      └─ （`SleepThemeSettingsScreen.tsx` 随本轮删除，不保留）
      ├─ index.ts                + registerSlice('sleep') + registerPushEvent('sleep') + registerAsset ×7
      ├─ countdown.ts            + 倒计时判定纯函数（MoeCat-INV-4）
      ├─ state.ts                + sleep 分区语义写入 + 帧回填搬运 + 秒级 tick（MoeCat-INV-3 单点）
      ├─ i18n-entries.ts         + SLEEP_TEXT_KEYS 键清单（零文案字面量）
      ├─ SleepScreen.tsx         + 屏装配（六区块布局）
      └─ SleepHeader / SleepTimerCard / SleepThemeCard / SleepNoiseCard / SleepNowPlayingBar（就近同目录）
__tests__/sleep/                 + MoeCat-AC 派生单测（测试名带 AC 号）+ it/IT-11
```

## §3 UI 功能卡（UI-C1~C5 ↔ F-8 能力①~⑤）

| 卡 | 要素与交互 | 回链 |
|---|---|---|
| UI-C1 头图标题 | 头图 `Image`（`resizeMode:'cover'`，`asset('sleep.hero')`）+ 渐变层 + 标题/副标题 `Text`（令牌字号/字重）；零交互零请求 | ① MoeCat-AC-1/2 |
| UI-C2 定时卡 | 六档 `TouchableOpacity`；点击 → 分区写入 + 统一请求封装语义请求；选中态由 `minutes` 单值驱动 | ② MoeCat-AC-3~6 |
| UI-C3 主题卡 | 六档（档位 id `rain`/`fireplace`/`cafe`/`forest`/`ocean`/`purr`，缩略 SVG 各一，时间静态示意 23:41 与原型一致；cafe/forest/ocean/purr 四枚缩略为 `20261202_sleep-six-scenes` 新绘）+ 名称「雨夜/暖光/咖啡馆/森林/海浪/呼噜」（文案键映射 `sleep.theme.rain`~`sleep.theme.purr`，CHK-2 定稿、`20261202_sleep-six-scenes` 扩档）；**无「屏幕主题」入口/子屏**（`20261117_sleep-converge-real`）；**各档固定宽度 84px、同一横向行容器、不换行**，溢出经横向滚动承接不裁项；点击 → 分区写入 + 请求（请求体 `theme` = 档位 id，无映射） | ③ MoeCat-AC-7~9、AC-20、AC-21 |
| UI-C4 白噪音卡 | 六项（档位 id `rain`/`fireplace`/`cafe`/`forest`/`ocean`/`purr`，封面 `asset('sleep.noise.<id>')` + 名称「雨声/壁炉/咖啡馆/森林/海浪/呼噜」（`sleep.noise.rain`~`sleep.noise.purr`，CHK-2 定稿、`20261202_sleep-six-scenes` 扩档；cafe/forest/ocean/purr 封面取 PAOPAO 场景底图 240×240））；点击 → 分区写入 + 请求（请求体 `noise` = 档位 id，无 `toRealSceneId` 映射）+ 播放条联动（明确离线时降级：仅切选中噪音、不置播放态、不发请求，§6.2）；**两项固定宽度 84px、同一横向行容器、不换行**，横向滚动容器承接、两项可达 | ④ MoeCat-AC-10~12、AC-20、AC-21 |
| UI-C5 播放条 | 名称 = 文案键映射；剩余/进度 = `countdown.ts` 单点输出（具体档 `(1-remain/total)×100%`、持续播放恒 100%）；播放/暂停图标二态（`playing` 驱动）；停止 → 重置 + 请求；明确离线（§6.2）时播放/暂停与停止钮禁用灰化（不可点、请求不发出）、播放态自动转停止；其下方条件渲染设备离线提示（§6.2） | ⑤ MoeCat-AC-13~16、AC-22 |

回填与倒计时（能力⑥）不在界面上单列卡片：`sleep` 推送事件回填与秒级 tick 均由 `state.ts` 写分区、页面零帧感知（MoeCat-AC-17~19）。

## §4 文案取用与页面形态

- 全部用户可见文案经统一取用入口按 `sleep.*` 文案键取得（键集 `data-model.md` §7.3）；页面目录文案字面量命中 0。
- **页面形态（强制，机制层第 7 轮口径）**：页面 = 普通页面——常规点击事件处理器直接调用统一请求封装（无动作层、无命令帧）；原型 `transport({cmd:…})` / `send('sleep_timer',…)` 属演示装置、不抄；REQ-1~3 原文「发帧」口径已在 F-8 改写。
- 本期范围（20261108 纠偏）：移动端界面还原 + 真实三端链路验收；`sim` 装配仅作界面装配回归网，语义请求真实端点与设备端执行本轮补齐（F-9）（`design.md` 并入节 / `data-model.md` §7.5）。

## §5 平台配置变更

**N/A**（React Native 屏，无实体/视图/字典/菜单要素）。

## §6 页面变更记录

- 20261022_sleep-mode 增轮：新建本份（旧小智 SleepScreen 现状：时长选择 + 场景列表 + 播放/停止 + 状态轮询 + 四态 + banner）；登记「配置下发」接口缺口。
- 2026-11-04（`20261102_moecat-shell` CHK-5 回写）：应用根入口替换为 Moe-Cat 外壳，本页入口随之摘除；睡眠能力移动端承接改由 Moe-Cat 外壳内交付；本份设备侧/服务端口径不变。
- 2026-11-07（`20261102_moecat-sleep` 并入，用户拍板）：本份整份改写为 Moe-Cat 睡眠页设计（六区块 / UI-C1~C5 / 落点树）；旧版内容退役（历史见 git）；AC 回链改指 `spec.md` F-8（MoeCat-AC-1~19）。
- 2026-11-07（用户拍板）：当前播放条由底部上移至睡眠定时卡之上（§1 表已同步；UI-C5 内容与交互不变，仅区块顺序变更）。
- 2026-11-07（用户拍板「按 A」验收纠偏回流）：UI-C3「表盘设置」纯导航 `Watch` 改为「屏幕主题」进入本组件自有 `SleepTheme` 屏（新增 `SleepThemeSettingsScreen.tsx`）；删 `Watch` 引用，机制层 `registry.ts` 追加重属本组件的 `SleepTheme` 行（SC-1 扩展点）、同步 `moecat-app` 三份屏数文档；文案键 `sleep.theme.watchSettings` → `sleep.theme.screenTheme`，新增 `sleep.theme.screenTitle` / `sleep.theme.screenHint`；AC-9 / IT-11⑤ 同步改写，端点与分区契约零变更。
- 2026-11-09（`20261109_sleep-offline-play-guard` 用户拍板「按 A 执行」并逐项定口径）：§1 表 2.5 行、§3 UI-C4/UI-C5、§6.2 整节改写为「离线提示 + 起播封锁」——明确离线时播放/暂停与停止钮禁用灰化（请求不发出）、播放态自动转停止、白噪音仅切选中不起播；未知态交互照旧；零新增文案键与 token 键、端点与分区契约零变更（UI-CHA-11）。

- 2026-11-08（`20261108_sleep-chip-layout` 用户拍板「按 A 执行」）：§1 表第 4/5 行与 §3 UI-C3/UI-C4 改写为「每个 chip 固定宽度 84px + 不换行 + 单行横滚承接溢出」，新增 AC-20/AC-21；定时卡（UI-C2）与 §7 三端链路零变更。
- 2026-11-17（`20261117_sleep-converge-real` 用户拍板「取向 A + 连入口一起删除子屏」）：§1 表第 4/5 行与 §3 UI-C3/UI-C4 收敛为主题两档 / 白噪音两档（档位 id 直接用真实场景 `rain`/`fireplace`，请求体与回填同名无映射）；删「屏幕主题」胶囊入口、`SleepTheme` 子屏与 `SleepThemeSettingsScreen.tsx`、§2 落点树对应行（`nav/registry.ts` 删 `SleepTheme` 行、屏数回退）；文案键 `sleep.theme.screenTheme`/`screenTitle`/`screenHint` 随子屏删除（主题两档名复用 `sleep.theme.*` 档位键）；封面资源保留 `rain`/`fireplace` 两项其余退役；定时卡（UI-C2）/ 播放条（UI-C5）/ §6.2 离线口径 / §7 三端链路零变更；server / embedded2 零改动（UI-CHA-12）。
- 2026-12-02（`20261202_sleep-ui-merge-scene` 用户拍板推荐方案）：§1 表第 4 行（主题卡）删除、第 5 行白噪音卡改写为「睡眠场景卡」（噪音+主题单维度）；§3 UI-C3 删除、UI-C4 改写；点场景档恰一次 `/noise` 请求、主题绑定与下发走服务端既有链路（`20261112` pack≡scene 收口）；分区 `noise`/`theme` 双字段同步同写；`sleep.theme.*` 文案键退役、`SleepThemeCard` 组件与四枚缩略 SVG 物理删除；宽度 84px 固定与单行横滚口径不变；server / embedded2 零改动（UI-CHA-14）。
- 2026-12-02（`20261202_sleep-six-scenes` 用户拍板方案 A）：§1 表第 4/5 行与 §3 UI-C3/UI-C4 两档→六档（档位 id 直接用真实场景 `rain/fireplace/cafe/forest/ocean/purr`，请求体与回填同名无映射）；主题卡新增四枚缩略 SVG（cafe/forest/ocean/purr）、白噪音封面新增四张（取 PAOPAO 场景底图 240×240，登记 `sleep.noise.*`）；文案键 `sleep.theme.*`/`sleep.noise.*` 各 +4（咖啡馆/森林/海浪/呼噜）；宽度 84px 固定与单行横向滚动口径不变；删「屏幕主题」入口的既有口径不变；server 代码 / embedded2 零改动（UI-CHA-13）。
- 2026-11-17（`20261117_sleep-converge-real` CHK/DEC 裁定闭环，用户「checklist都按推荐做」）：CHK-2 定稿档位显示名——主题「雨夜/暖光」（`sleep.theme.rain`/`sleep.theme.fireplace`）、白噪音「雨声/壁炉」（`sleep.noise.rain`/`sleep.noise.fireplace`，旧 `sleep.noise.fire` 键随档位收敛退役）；§1 表 UI-C3/UI-C4 补显示名。CHK-1 定稿 `moecat-app` 屏数文档同步回退（删 `SleepTheme` 行与相关计数 26→25 项 / 套外壳 21→20 屏，存量违规 `mobile-api.md` 按 moecat-app 20261110 冻结口径零改动；`registry.ts` 删行属实现阶段）；其余口径不变（UI-CHA-12 范围内）。

## §6.1 20261108_sleep-chip-layout 布局口径（用户拍板「按 A」）

- **宽度口径**：主题 chip / 白噪音 chip 每个固定 `width: 84`（不随容器宽度变化）；去掉 `flexGrow` 与百分比 `flexBasis`。（原文「四档/六项」为 20261108 当时档位数；`20261117_sleep-converge-real` 后两卡收敛两档、`20261202_sleep-six-scenes` 开放六档，宽度口径不变。）
- **换行策略**：两组 grid 一律不换行（`flexWrap: 'nowrap'` 或省略），所有项只排一行；容器改用 RN 既有 `ScrollView horizontal`（`showsHorizontalScrollIndicator={false}`）承接溢出，小屏不裁项、全部选项可到达。
- **范围**：定时卡（UI-C2）保持现状；零新增第三方依赖、零令牌表改动、零文案键与资源登记改动、零请求与分区语义改动。
- **回链与验收**：`spec.md` F-8/AC-20（固定宽度）、F-8/AC-21（单行不丢项）；由带 AC 号的单元测试断言渲染树样式与容器，既有 IT-11 承担界面装配回归；本轮无新增跨单元耦合点，`integration-test.md` 集成点矩阵缺口仍 0。

### SPEC 增量日志（20261108_sleep-chip-layout）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| UI-CHA-09 | done | 设计→需求 | §1 表第 4/5 行 / §3 UI-C3、UI-C4 / §6.1 / F-8 AC-20、AC-21 | 用户纠偏：chip 不得自适应宽度且必须只排一行 | spec.md F-8 能力表 ③④、AC-20/AC-21、F-CHA-07；design.md D-CHA-08 |
| UI-CHA-12 | pending-impl-sync | 设计→需求 | §1 表第 4/5 行 / §2 落点树 / §3 UI-C3、UI-C4 / §6 / F-8 AC-7~12、AC-20、AC-21、AC-28 | 用户报主题/白噪音档位与真实场景错配（跳回默认/一个背景）+ 要求去屏幕主题入口 | spec.md F-8 能力表 ③④、AC-7~12、AC-28、F-CHA-10；design.md D-CHA-11；data-model.md DM-CHA-04；integration-test.md TC-CHA-02 |

## §7 真实三端联调接线（20261108_sleep-real-e2e）

- **装配增量**：`App.tsx` 现有 `installChannel(createChannel("net", {http:{baseUrl}}))` 保持，补注入真实 `ws.url`（由同一服务端地址推导），使既有 push 通道真实连接 `/xiaozhi/app/ws`；`src/moecat/comm/` 机制层统一请求封装与帧解码**零改动**。
- **语义请求**：`src/moecat/sleep/state.ts` 五类路径登记值保持同名（`/xiaozhi/app/sleep/*`），由服务端按 `xiaozhi-esp32-server-api.md` §1.7 提供真实实现；响应体按 `../data-model.md` §7.1 归一，页面零感知（INV-11 不破坏）。
- **状态回填**：`sleep` 事件帧仍由 `state.ts` 单点增量写入 `sleep` 分区（F-8/AC-17）；帧来自真实 app WS，不再由 `push.inject()` 注入。
- **主题三态与定时（用户 CHK-1 改判）**：移动端只发 `theme` / `timer` 语义请求，**不本地推送主题、不本地倒计时到点停播**；播放时主题随起播下发、播放中改主题由服务端自动重新下发、未播放改主题不自动下发，定时时长由服务端计时控制。状态变化仍经 `sleep` 推送帧回填（F-9/AC-9、AC-10）。
- **场景范围（用户 CHK-3）**：白噪音宫格只呈现服务端清单中两个各有真实 `manifest.json` 的场景，其余四场景不登记、不展示（F-9/AC-11）。
- **凭据与环境纪律**：登录 JWT 由既有登录流程取得；测试地址 / 账号经环境变量注入，用例零真实凭据与生产地址字面量（mobile AGENTS.md）。
- **测试分层**：既有 `__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 保留为界面装配回归；新增独立真实三端 IT（`integration-test.md` IT-12），两者不混判。

### 模块契约附录（前端子工程）

| 登记处 | 增量 | 约束 |
| --- | --- | --- |
| `src/moecat/nav/registry.ts` | 零改动 | 屏注册已达 26 项，本轮不新增屏 |
| `src/moecat/sleep/index.ts` | 零改动 | `sleep` 分区与 `sleep` 推送事件登记已存在 |
| `src/moecat/comm/` | 零改动 | 唯一网络出口与统一响应体既有 |
| `App.tsx` | 仅 `ws.url` 注入 | 生产 `net` 装配既有，不引入新通道实现 |

### 变更记录

- 2026-11-08（`20261108_sleep-real-e2e`）：§4 本期范围改真实链路；新增 §7 装配增量、状态回填、凭据纪律与模块契约附录；页面布局与 UI-C1~C5 零变更。

### SPEC 增量日志

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| UI-CHA-01 | done | 设计→需求 | §4 / §7 / F-9 AC-1、AC-5 | 移动端需真实 HTTP/WS 接线，否则三端链路第一跳与回填一跳断开 | spec.md F-8 口径、F-9 |

### 变更记录补充（2026-11-08）

- 按 CHK-1 / CHK-3 补主题三态、服务端定时与两真实场景的界面口径；机制层零改动、屏注册数不变。契约冻结。

## §6.2 设备离线提示与起播封锁口径（20261109_sleep-offline-play-guard，用户拍板「按 A 执行」并逐项定口径）

- **判据**：`device` 分区 `online === false`（仅明确离线态；`device` 分区由机制层 comm 装配注册、经 `state` 推送帧写入）；未知态（未上报 / 分区缺失）不提示、不禁用——与 home 屏 `view.online === false` 判定口径一致。
- **呈现**：当前播放条与睡眠定时卡之间条件渲染一行 `Text`（testID `sleep-offline-hint`），文案经 `sleep.now.offlineHint` 键取得（zh「设备不在线，无法播放，请检查设备是否联网」/ en 对应译文），取值 `tokens.warn` + `tokens.fontSize.caption`；零交互零请求。
- **起播封锁（明确离线态）**：
  - 播放/暂停钮与停止钮禁用（`Pressable disabled` + `opacity` 灰化、去外发光），点击不产生任何语义请求；
  - 离线发生时若处于播放中，播放态自动转停止（经登记模块既有 `stopSleep()` 写入口，与手动停止同口径）；
  - 白噪音两项（`rain`/`fireplace`）仍可点击、选中噪音照常切换，但不置播放态、不发噪音语义请求（不起播）。
- **不改项**：未知态全部交互照旧（不禁用、不拦截）；定时卡 / 主题卡交互不变；机制层冻结契约 / server / embedded2 零改动；零新增文案键与 token 键。

### SPEC 增量日志（20261108_sleep-offline-hint）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| UI-CHA-10 | done | 设计→需求 | §1 表新增 2.5 行 / §3 UI-C5 / §6.2 / F-8 能力⑦、AC-22 | 用户新增诉求：设备离线时在播放块下加提示 | spec.md F-CHA-08；design.md D-CHA-09；data-model.md DM-CHA-02 |

### SPEC 增量日志（20261109_sleep-offline-play-guard）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| UI-CHA-11 | done | 设计→需求 | §1 表 2.5 行改写 / §3 UI-C4、UI-C5 / §6.2 整节改写 | 用户纠偏：明确离线时仍可点击播放，预期应为不可播放 | spec.md F-CHA-09；design.md D-CHA-10 |

### 变更记录追加（2026-11-08）

- `20261108_sleep-offline-hint`：§1 表新增 2.5 行、§3 UI-C5 补离线提示、新增 §6.2；布局 / 交互 / 请求 / 既有文案键零变更（仅追加一键）。契约冻结。

## §6.3 20261110_sleep-playback-controls 播放控制与失败提示口径（设计冻结待确认）

- 播放条按钮：播放/暂停为**同一钮的 toggle**（暂停 ≠ 停止），终止为独立钮；明确离线态两个钮仍按 AC-22 禁用不可点（请求不发出）。
- 失败提示：语义请求返回失败态响应体时，在播放条下方显示**一行常驻式错误文本**（非弹窗、非 Toast），文案键 `sleep.error.requestFailed`（zh/en 各补取值）；与 `sleep.now.offlineHint` 同区域，**离线提示优先**，两者不同时出现。提示在下一次成功请求或用户再次点击后清除。
- 状态回滚：点击前对 `sleep` 分区取快照，失败时经登记模块既有唯一写入口写回快照（选中噪音/主题/播放态/剩余全部复原），页面不得自行 `store.write`。
- 视觉：错误文本沿用 `tokens.err` 与既有 `offlineHint` 字号，零新增色值、零新增组件依赖；文案一律走 `t()`，页面零文案字面量。
- 受影响 AC：F-8/AC-23、AC-24、AC-26、AC-27；AC-22 离线守卫不变。

## §6.4 主题/白噪音档位 = 真实场景 id（20261112 暂定映射 → 20261117 收敛定稿）

- **现口径（`20261202_sleep-six-scenes`）**：主题与白噪音档位直接采用真实清单场景 id `rain`/`fireplace`/`cafe`/`forest`/`ocean`/`purr` 六档（`20261117_sleep-converge-real` 曾收敛两档，本轮随 PAOPAO SleepOS 音源入库扩档）——UI id = 请求体值 = 服务端回填值，名实一致、不跳回。取消 `state.ts` 的 `SLEEP_THEME_SCENE_MAP` 暂定映射表与 `toRealSceneId` 归一函数；服务端回填的 `rain`/`fireplace` 即合法 UI 档位、直接改写选中态（同名不跳变）。主题两档缩略 SVG、白噪音两档真实封面（雨声/壁炉）各取对应场景；「屏幕主题」入口与 `SleepThemeSettingsScreen` 子屏删除。
- **历史（被本轮取代）**：`20261112_sleep-switch-effective` DEC-S2 曾以暂定映射表（star/moon/minimal→rain、breath→fireplace）使四档 UI 在真实链路生效；其升级条件「服务端主题包扩容后按真实清单重对齐」由本轮以**收敛 UI 档位**方式兑现（而非扩容服务端）。本节旧映射口径作废、不保留。
- **不变项**：定时卡 / 播放条 / 固定宽度单行横滚（AC-20/21）/ 设备离线口径（§6.2）/ 三端真实链路（§7）零变更；端点契约零变更（server-api.md §1.10）；server / embedded2 零改动。
- 受影响 AC：F-8/AC-28（四档映射 → 两档同名）、F-8/AC-7~12（档位数与 id 集合）、AC-9（去入口/子屏）；F-CHA-10 / UI-CHA-12。
- **变更记录**：2026-11-12 新增本节（暂定映射）；2026-11-17 按用户拍板「取向 A + 删子屏」改写为收敛定稿（UI-CHA-12）。

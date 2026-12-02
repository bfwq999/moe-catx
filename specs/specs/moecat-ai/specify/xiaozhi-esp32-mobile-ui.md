# 界面设计：moecat-ai（移动端 · AI 设置屏）

## 20261111_device-switch-online 增量：上线事件恢复触发点

- `AIScreen` 保留 `offline = !ai.reachable` 与「每次聚焦重取」；新增只读订阅 `device` 分区 `online`（域装配处登记 `state` 事件消费、对该分区写入数 0），在线沿触发一次既有 `fetchAiSettings()`。
- 触发失败（聚合 `SERVER_ERROR`）→ 保持纯视觉只读（整卡降透明度 + `disabled`、零状态文案）、四值不变；下一次在线沿可再触发恰 1 次。
- 零新增控件 / 文案键 / 资源 / 色值；AI 域「零定时器 / 零轮询」静态扫描面扩展为「上线沿恰 1 次请求」计数断言（AC-30）。
- 触点对账：本次无新增交互触点；三滑块与方言卡触点表零变更；无平台配置变更（RN 自建 UI、零 vp-config）。
- 变更记录：`20261111_device-switch-online/UI-CHA-16`｜状态 `done`｜方向：用户纠偏→界面设计｜batchId `20261111_switch-b1`｜对端需求份：F-10 / AC-28~AC-30。

> 〔`20261110_moecat-header` 变更记录，2026-11-10 定稿〕本屏（`AI`，四个页签根屏之一）按用户 CHK-26/CHK-27 答复**不套框架外壳**（注册项 `header: 'none'`；口径见 `moecat-app/specify/xiaozhi-esp32-mobile-ui.md` §1.3.1 / §8 MC-2）；不生成框架头部节点与返回按钮，本份「无可见标题（标题仅作无障碍标签）」等原型形态与既有验收口径零变更。（受影响 AC-50, AC-52）

> 子工程：`xiaozhi-esp32-mobile`。配套设计份：`design.md` / `xiaozhi-esp32-server-api.md` / `data-model.md` / `integration-test.md`。本份覆盖 AC-1、AC-2、AC-4~AC-14、AC-18~AC-27。
> **移动端不设 `-api.md`**（用户 2026-11-05 纠偏）：`xiaozhi-esp32-mobile` 是前端子工程，`-api.md` 按 `specify/SKILL.md` 步骤 5 属后端接口契约；本份只引用不定义契约——上行端点引 `xiaozhi-esp32-server-api.md` API-1（1 GET 聚合 + 4 POST 设置），分区与响应载荷引 `data-model.md` TBL-3 / TBL-4，统一请求封装 / 状态中心机制引 `moecat-app/specify/`（只引用不复制）。
> **工程适配说明**：本子工程是 React Native 0.86 三端同码应用，无低代码平台视图配置；本特性**无平台配置对象变更**，vp-config 前置结论 N/A。
> **状态**：**frozen（契约冻结 2026-11-07，闭环轮 UI-CHA-06：链路改「进屏聚合取值 + 响应回填」，无推送事件登记；离线只读态按 CHK-1/CHK-6。验收轮 UI-CHA-07（2026-11-07）：按原型 `AI.dc.html` 重做屏结构 + 主题紫系校准，契约零变更）**；⑤ 验收纠偏轮 UI-CHA-08（2026-11-07，用户拍板「按推荐全量对齐」）：卡片/进度条/头图叠放逐项对齐原型几何，离线/未绑定态改纯只读视觉、删 `ai.offline` 文案键，端点与分区契约零变更。
> **原型文件路径（事实源）**：本屏迁移自 Moe-Cat 交互原型 `AI.dc.html`（AI 设置页）；验收轮（UI-CHA-07）起原型已取得——`/home/leiyf/esp/moe-catx-20261019/moecat-app/design/project/AI.dc.html`（与 `moecat-source/design/project/` 同文），配套位图素材 `design/assets/`（ai-hero / dialect-1..7）已交付并落位 `src/assets/images/ai/`；未取得实测尺寸处一律取主题令牌档位（`radius`/`space`/`fontSize`），不臆造像素值。

## 1. 页面功能总览

| 页面ID | 页面 | 类别 / 路由 | 动作 | 开发方式 | 注册 | 按钮 / 控件 | 调用接口 | 回链 |
|---|---|---|---|---|---|---|---|---|
| UI-C1 | AI 设置屏 | 主页面 `AI`（tab=ai，kind=main，moecat-app 屏注册表 `src/moecat/nav/registry.ts` 既有占位行替换 component） | 新增 | 域内自绘 RN 组件 | `src/moecat/ai/index.ts` 装配导出 + `nav/registry.ts` AI 行挂 `AIScreen` | 设备头图 1 + 滑块卡 3（音量/亮度/氛围灯各 1，原型卡式横排）+ 方言图卡 7 或提示卡 1 + 跳转链接 1 | `xiaozhi-esp32-server-api.md` API-1 五端点（经 `comm.request`） | F-1~F-5、F-7~F-9 / AC-1~AC-14、AC-18~AC-27 |
| UI-C2 | 语言设置屏 `Lang` | 子页，`20261102_moecat-me` 归属 | 复用不动 | — | 既有路由 | — | — | F-5 / AC-13 |

## 2. 源码目录结构（落点目录树）

```
xiaozhi-esp32-mobile/
├── src/moecat/ai/
│   ├── AIScreen.tsx              # AI 设置屏容器：设备头图 + 进屏取值触发 + 卡式编排 + 事件处理器
│   ├── controls/
│   │   ├── SettingSlider.tsx     # 卡式滑块（图标圆 + 标题/副标题 + 渐变填充轨道 + 刻度行 + 右侧数值；音量 / 亮度 / 氛围灯复用）
│   │   └── DialectCards.tsx      # 方言卡头 + 7 列图卡 / 非中文提示卡素材分支
│   ├── state.ts                  # aiSettings 分区注册 + 唯一写入口（data-model.md TBL-3）
│   ├── events.ts                 # 聚合取值请求与响应校验回填（data-model.md TBL-4 载荷）
│   ├── dialects.ts               # 7 项枚举常量
│   ├── i18n-entries.ts           # ai.* 文案键登记
│   └── index.ts                  # 域装配导出（幂等 assembleAi）
├── src/assets/images/ai/         # 头图 + 方言 7 图（UI-CHA-07 验收轮自设计源落位，登记于 assets/registry.entries.ts）
├── src/moecat/nav/registry.ts    # [修改] AI 占位行 component 换 AIScreen（仅此一处）
├── src/moecat/i18n/locales/{zh,en}.ts  # [修改] ai.* 键值补全
├── src/moecat/theme/{schema,values}.ts # [修改] ai 域组新增 + 核心令牌验收校准（UI-CHA-07）
└── __tests__/ai/                 # AC 派生单测与 *IT
```

> **本域零推送事件**（拉取口径 INV-5）：`comm/registry.ts` 事件登记处**不动**、`store/slices.ts` 分区登记处**不动**（分区注册在域内 `state.ts`，沿 sleep 域先例）；机制层零修改。

## 3. 页面功能卡 `### UI-C1` AI 设置屏

### 3.1 页头

- 页面名：AI 设置屏；类别：主页面（底部主导航常驻）；路由 / 屏标识 `AI`；入口：底部主导航「AI」入口；回链 F-1~F-5、F-7~F-9 / AC-1~AC-14、AC-18~AC-27；动作：新增（`nav/registry.ts` AI 占位行 component 由 `PlaceholderMain` 换为本组件）。
- 原型文件：`AI.dc.html`（AI 设置页），原型未随工作区交付，像素级还原归 ⑥ 用户验收。
- 挂接关系：父级为 moecat-app 主导航容器，`AI` 屏注册项指向 `AIScreen`；无父页面传参。

### 3.2 开发方式（一档模板核查）

- **采用**：域内自绘 RN 组件（无平台一档模板）。与同批组件一致：`moecat-app` / `moecat-home` / `moecat-sleep` 的 `-ui.md` 均采用同一「域内自绘 + 回链 AC」口径。滑块为自绘控件（工程无 slider 依赖，`Pressable`/`PanResponder` + tokens 自绘），卡片样式沿 sleep 域既有范式（`tokens.radius/card/line/panel/accent` + `accessibilityState.selected`）。

### 3.3 寻址与注册（工程适配）

| 项 | 口径 |
|---|---|
| 屏路由 / 注册 | `AI` 主页面（tab=ai，kind=main），注册在 moecat-app 屏注册表；本组件只替换该行 component，不改导航拓扑 |
| 前端注册 key | `src/moecat/ai/index.ts` 导出 `assembleAi` / `AIScreen`；`nav/registry.ts` AI 行直引屏文件（避免桶文件循环，沿注册表现有注释口径） |
| 平台配置要素 | 无：无菜单地址、无 `appFuncCode`、无 `entityId` / `viewCode`；**无平台配置变更**，vp-config 不适用 |
| 文案键登记 | `ai.*` 域（`ai.title` / `ai.volume` / `ai.brightness` / `ai.rgb` / `ai.dialect` / `ai.dialect.<7 值>` / `ai.dialect.cnOnly` / `ai.dialect.goLang` / `ai.unknown`），登记进 `src/moecat/ai/i18n-entries.ts` + `i18n/schema.ts` + `locales/zh.ts` / `en.ts`，owner=moecat-ai；**UI-CHA-08 起 `ai.offline` 键删除**——只读态纯视觉呈现、零状态文案 |

### 3.4 核心组件清单

| 类别 | 组件 | 本页职责 | 绑定入参 / 数据来源 |
|---|---|---|---|
| ① 布局容器 | `AIScreen` | 进屏触发聚合取值、屏骨架、分组标题、四组控件编排 | `useStore('aiSettings')`（容忍读）、语言分区（只读） |
| ② 主数据组件 | `SettingSlider` / `RgbSliders` / `DialectCards` | 呈现设备四值并发出常规事件 | TBL-3.F-1~F-4；未知态取 `undefined` |
| ③ 交互控制器 | 各控件 `onChange` / `onPress` 处理器 | 校验夹紧后直接调 `comm.request` | `xiaozhi-esp32-server-api.md` API-1 五路径与 body |
| ④ 弹窗·浮层承载 | 无（本屏无弹窗 / 抽屉） | — | 非中文提示为**页内卡片**，非浮层 |

### 3.5 界面元素与字段 key 逐项清单

| 元素 | 控件 | 字段 key（TBL-3） | 取值范围 | 默认值 | 未知态 | 事件 → 接口 | 回链 |
|---|---|---|---|---|---|---|---|
| 设备头图 | Image（390×330 等比 + 底部渐隐，`ai.hero` 登记资源） | — | — | — | — | 无（纯展示） | — |
| 屏标题 | 无可见标题（原型以头图开场）；`ai.title` 经容器 `accessibilityLabel` 承载 | — | `ai.title` | — | — | 无 | AC-25 |
| 音量滑块卡 | 卡式滑块（图标圆 + 标题/副标题 + 渐变轨道 + 刻度行 + 右侧 %值） | `volume` | 0–100 步长 1 | `undefined` | 隐藏填充与 thumb、数值槽呈 `ai.unknown` | `onChange` → volume 端点 | AC-1, AC-2 |
| 亮度滑块卡 | 同上 | `brightness` | 0–100 步长 1 | `undefined` | 同上 | `onChange` → brightness 端点 | AC-4, AC-5 |
| 氛围灯滑块卡 | 同上（单滑块，原型口径） | `rgb` | 显示值 0–100；映射 r=g=b=round(v×2.55) | `undefined` | 同上 | `onChange` → rgb 端点（一次三通道）；显示值 = 三通道均值反算 | AC-7, AC-8 |
| 方言卡 ×7 | 图卡（图 34×32 + 显示名，`ai.dialect.img.*`） | `dialect` | `data-model.md` §4 七值 | `undefined` | 无选中卡 | `onPress` → dialect 端点 | AC-10, AC-11 |
| 非中文提示卡 | 虚线卡（地球图标 + 当前语言 + 副文案）+ 链接 | — | `ai.dialect.currentLang` / `ai.dialect.cnOnly` | 隐藏 | 随语言分支 | `onPress` → `navigateTo('Lang')` | AC-13 |
| 只读视觉（无文案） | 设置卡 / 方言卡整卡降透明度 + `disabled` | `reachable` | `ai.readonlyOpacity` 令牌 | 可编辑态不降透明度 | 数值仍按分区取值（未知态呈 `ai.unknown`） | 无（纯呈现，零请求） | AC-3, AC-23 |
| 失败提示 | 页内轻提示 | — | 统一响应体 `message` | 隐藏 | — | 失败态响应体触发 | AC-3 |

- 契约只引用不定义：请求路径 / body / `data` 载荷 / 错误码见 `xiaozhi-esp32-server-api.md` API-1，分区字段见 `data-model.md` TBL-3 / TBL-4，方言枚举见 `data-model.md` §4；本表不复制字段类型与错误码取值。
- 控件当前值**只读分区**，页面零直写（INV-3 / AC-24）；点选方言卡不立即改选中态（AC-11）。

### 3.6 按钮与触点

| 触点 | 类型 | 前置 | 动作 | 目标 | 回链 |
|---|---|---|---|---|---|
| 音量 / 亮度 / 氛围灯滑块卡 | 值变更 | `reachable===true`（离线只读，CHK-1） | 夹紧（氛围灯再映射 r=g=b）后调 `request` | `xiaozhi-esp32-server-api.md` API-1 | AC-1, AC-4, AC-7 |
| 方言图卡 | 点击 | 语言分区＝中文 且 `reachable===true` | 调 `request`（仅枚举值） | `xiaozhi-esp32-server-api.md` API-1 | AC-10, AC-12 |
| 「切换语言」 | 点击 | 语言分区≠中文 | `navigateTo('Lang')` | UI-C2（复用不动） | AC-13 |

### 3.7 交互四态

| 态 | 表现 | 回链 |
|---|---|---|
| 加载 / 未知 | 进屏后聚合响应到达前，三组数值呈 `ai.unknown` 占位，不显示 0 / 出厂默认值；方言无选中卡 | AC-21, AC-23 |
| 空数据 | 同未知态（设备不可达 / 未绑定设备或分区未收到写入，**含设备切换复位**——`currentId` 变化即整分区复位为初始态，UI-CHA-06）；`reachable===false` 时控件**只读不可编辑**——整卡降透明度 + `accessibilityState.disabled` 的纯视觉只读态，**不显示任何离线 / 未绑定状态文案**（CHK-1/CHK-6，UI-CHA-08） | AC-3, AC-23, AC-31 |
| 错误 | 失败态响应体给页内轻提示、转离线只读、保持上一次回填值；非法响应负载不改变任何控件值 | AC-3, AC-9, AC-27 |
| 无权限 | 未登录不进主界面（moecat-app 启动守卫），本屏无独立权限模型 | INV-5 |

#### 3.7-A 原型保真与只读视觉口径（UI-CHA-08）

视觉真源 `AI.dc.html`（390×844 定宽稿）；下列取值一律落 `ai` 域组尺寸令牌（`theme/schema.ts` 键集 + `theme/values.ts` 唯一取值表），**不修改全局 `radius` / `space` / `fontSize`**（避免连带 home / login / sleep）。页面零色值字面量、零用户可见文案字面量的既有纪律不变。

| 元素 | 原型几何 | 落点 |
|---|---|---|
| 头图 / 内容叠放 | 头图 390×330 通栏、底部 90 渐隐；内容自 318 起（叠 12）、左右各 12 | 去掉 body 的 `insets.top + 12` 额外下推，保留头图底部 -12 上叠；提示类文字不再占据卡片前的位置 |
| 设置卡 | 高 82、圆角 22、左右留白 14、卡间距 10、横向 gap 10；图标圆 46 / 标题块 96 / 滑块列 flex / 右侧数值 38 | `SettingSlider` 卡式横排，纵向渐变 + 描边 |
| 进度条 | 触控区 26、轨道 8（top 9）、thumb 22（top 2）、刻度 0/25/50/75/100 字号 9、标题 16 / 副标题 11 / 数值 16 | 自绘 SVG 轨道 + 渐变填充；thumb 白→淡紫径向渐变 + 12 光晕 |
| 进度条换算 | 触点相对轨道的局部 x ÷ 轨道宽 → 0–100 取整；thumb `left = v%−22×v/100 px`（原型 `calc(v% - v*0.22px)`，首尾 thumb 完整不出界） | 手势取事件 `locationX`（**不得**用屏幕绝对坐标 `gestureState.x0`）；`onLayout` 仅提供轨道宽度分母 |
| 方言卡 / 提示卡 | 方言卡上下 14 / 左右 12、卡头与网格间距 12、7 列 gap 5、卡高 70 圆角 12、卡头标题 17；提示卡上下 14 / 左右 16、标题 15 / 副文案 12 / 链接 13 | `DialectCards` 卡背景改纵向渐变；非中文提示卡保留虚线卡与导航入口 |
| 只读态 | 原型无离线文案；设备不可达 / 未绑定时控件灰淡但形状与数值保持 | 三张设置卡 + 方言卡整卡 `opacity = ai.readonlyOpacity`（0.55）+ `disabled` / `accessibilityState.disabled` / `pointerEvents='none'`；`ai.offline` 文案键删除；「切换语言」导航入口不属设备控件，保持可用 |

### 3.8 变更记录

- `20261115_ai-switch-recover/UI-CHA-06`｜状态 `pending-impl-sync`｜方向：用户缺陷报告→界面｜batchId `20261115_ai-switch-b1`｜变更项：§3.7 交互四态「空数据」行补设备切换复位口径（复用既有只读视觉令牌 `ai.readonlyOpacity`，**零新增文案键、零新增令牌、零新增控件**）｜原因：切换设备后旧设备值与只读态残留（AC-31）｜对端同步：`spec.md`（F-CHA-01）、`design.md`（D-CHA-03）、`integration-test.md`（TC-CHA-07）。

- `20261102_moecat-ai` ⑤ 验收纠偏轮（2026-11-07，UI-CHA-08，用户拍板「按推荐全量对齐」）：① §3.7-A 新增原型几何与只读视觉口径表；② 卡片 / 进度条 / 头图叠放 / 方言卡 / 提示卡逐项对齐原型 `AI.dc.html`（圆角 22、留白 14、卡间距 10、标题 16、刻度 9、thumb 22 径向渐变 + 12 光晕、内容自 318 起叠 12），尺寸取值落 `ai` 域组令牌、全局令牌零改动；③ 进度条手势改取事件 `locationX`（原实现误用屏幕绝对坐标 `gestureState.x0`）、thumb 按原型 `calc(v% - v*0.22px)` 等价式定位使首尾完整；④ 离线 / 未绑定态删「离线只读提示」元素与 `ai.offline` 文案键，改纯视觉只读（整卡降透明度 + disabled，零状态文案），§3.3 / §3.5 / §3.7 同步改写；⑤ 集成点矩阵缺口维持 0，仅 IP-5 断言⑦ 改写。端点 / 分区契约零变更（受影响 AC-3, AC-23；AC-25 静态扫描口径不变）。

- `20261102_moecat-ai` 验收轮（2026-11-07，UI-CHA-07）：用户验收纠偏「moecat-ai 没按原型开发」，原型 `AI.dc.html` 取得后逐项对照重做——① 新增设备头图（390×330 等比 + 底部 90 渐隐，`ai.hero` 登记资源）；② 滑块改卡式横排（图标圆 46 + 标题/副标题 + 8px 渐变填充轨道 + 22px 发光 thumb + 0~100% 刻度行 + 右侧 %数值，`SettingSlider` 重写）；③ **氛围灯由 R/G/B 三滑块改单滑块**（原型口径；显示值 0–100 等比映射 r=g=b=round(v×2.55)，仍走 rgb 三通道契约端点，`RgbSliders.tsx` 删除）；④ 方言卡补卡头（对话图标 + 标题 + 副标题 + 装饰说明图标）与 7 列图卡（`ai.dialect.img.*`）；⑤ 非中文提示卡改虚线卡 + 地球图标 + 「当前语言：{{lang}}」+「切换语言」链接；⑥ 屏取消可见标题（`ai.title` 转容器 `accessibilityLabel`）；⑦ 新增 `ai.volume.sub` / `ai.brightness.sub` / `ai.rgb.sub` / `ai.dialect.sub` / `ai.dialect.currentLang` 键；⑧ 主题令牌验收校准：核心语义色/渐变按原型统一紫系就地对值 + `ai` 域组新增（schema.ts 同步，沿 login/home 域组先例；用户拍板全局范围）。受影响 AC-7, AC-8（spec.md F-CHA-04 同步）。
- `20261102_moecat-ai` 闭环轮（2026-11-07，UI-CHA-06）：链路改「进屏聚合取值 + 响应回填」——进屏触发 `GET /xiaozhi/ai/settings`、回填源由推送帧改为响应 `data`、本域零推送事件登记（`comm/registry.ts` 不动）；新增离线只读态与 `ai.offline` 键（CHK-1/CHK-6）、新增 `reachable` 字段消费（TBL-3.F-5）；`deviceId` 帧过滤口径删除（单设备 INV-4）；挂载口径落定（`nav/registry.ts` AI 行替换 component）。受影响 AC-2, AC-3, AC-9, AC-11, AC-18~AC-23, AC-27。
- `20261102_moecat-ai` 纠偏轮重做（2026-11-05，UI-CHA-05）：按 `ui-design.md` 骨架补齐；新增未知态与回填驱动口径。（受影响 AC-1~AC-14, AC-21, AC-23, AC-25）
- `20261102_moecat-ai` 首轮建立（2026-11-05）：仅屏结构简表；该轮产物已按上条整份重做，历史看 git。

## 4. 跨容器参数逐跳清单

| # | 链路 | 逐跳（每跳都写实际承载方） | 断言落点 |
|---|---|---|---|
| 1 | 响应 → 屏 | 进屏 `useEffect` → `events.ts` 取值请求（`comm.request` GET）→ 统一响应体校验（载荷合法性）→ `store.write('aiSettings')` → `AIScreen` 订阅 → `SettingSlider` / `RgbSliders` / `DialectCards` 实际取值 | 消费方控件实际收到的值（AC-2, AC-5, AC-8, AC-11, AC-19） |
| 2 | 屏 → 请求 | 控件 `onChange` / `onPress` → `AIScreen` 事件处理器（校验夹紧）→ `comm.request` → 上行通道 | 请求桩实际收到的方法 / 路径 / body（AC-1, AC-4, AC-7, AC-10） |
| 3 | 语言 → 方言分支 | 语言分区（只读）→ `AIScreen` 判定 → `DialectCards` 中文卡组 / 非中文提示卡 | 渲染树实际分支（AC-13, AC-14, AC-26） |

> 跨容器 IT 须真实渲染 `AIScreen` 中间容器并让值逐跳下传，不得桩掉父级或由测试直喂 props 给叶子控件（防假绿，见 `integration-test.md` IP-5 装配同构声明）。

## 5. 平台配置对象变更清单

无平台配置变更（本工程为 RN，无实体 / 视图 / 字典 / 菜单配置对象；方言 7 项为前端枚举常量，非平台数据字典）。

## 6. 新增 / 修改文件目录结构

```
[新增] src/moecat/ai/AIScreen.tsx
[新增] src/moecat/ai/controls/SettingSlider.tsx
[删除] src/moecat/ai/controls/RgbSliders.tsx   # UI-CHA-07：氛围灯改单滑块，RgbSliders 并入 SettingSlider 复用
[新增] src/moecat/ai/controls/DialectCards.tsx
[新增] src/moecat/ai/state.ts
[新增] src/moecat/ai/events.ts
[新增] src/moecat/ai/dialects.ts
[新增] src/moecat/ai/i18n-entries.ts
[新增] src/moecat/ai/index.ts
[新增] src/assets/images/ai/                  # UI-CHA-07：ai-hero.jpg + dialect-1..7.jpg（设计源落位）
[修改] src/moecat/assets/registry.entries.ts  # ai.hero + ai.dialect.img.* 登记
[修改] src/moecat/nav/registry.ts            # AI 占位行 component 换 AIScreen（仅此一处）
[修改] src/moecat/i18n/schema.ts             # ai 键集联合追加
[修改] src/moecat/i18n/locales/zh.ts / en.ts # ai.* 键值
[修改] src/moecat/theme/schema.ts            # UI-CHA-07：ai 域组键类型（沿 login 域组先例）
[修改] src/moecat/theme/values.ts            # UI-CHA-07：核心令牌紫系校准 + ai 域组取值
[新增] __tests__/ai/                         # AC 派生单测与 *IT
```

## 7. 变更记录

- `20261102_moecat-ai` ⑤ 用户验收纠偏回流（2026-11-07，UI-CHA-09，用户拍板「改回原型方言集」）：① §3.5 方言卡取值集随 `data-model.md` §4（DM-CHA-06）改回原型 7 值 `mandarin/cantonese/shanghai/sichuan/changsha/wu/minnan`，`ai.dialect.img.*` 映射改为 `dialect-1..7` 与排序 1~7 一一对应（素材本按原型绘制，改回后图与值对齐）；② web 端渲染缺陷修复：滑块卡 / 方言卡全铺满 SVG 补显式 `width/height="100%"`——web 上 svg 是替换元素，不随 `absoluteFill` 对立 inset 拉伸、回落固有 300×150（实测卡底渐变 svg 在 453×82 卡内渲染 300×150、轨道 svg 在 213×26 轨道区内渲染 300×150 溢出轨道区），与屏内头图渐隐层显式传参的既有口径对齐，native 零影响；③ 方言 i18n 键随值集更新（`ai.dialect.mandarin..minnan`）。端点与分区契约零变更。（受影响 AC-10, AC-12）

- `20261102_moecat-ai` ⑤ 验收纠偏轮（2026-11-07，UI-CHA-08）：按原型全量对齐几何（§3.7-A）+ 进度条手势/thumb 缺陷修复 + 离线态改纯只读视觉并删 `ai.offline` 键；契约零变更（API-1 五端点、TBL-3/TBL-4 载荷、方言 7 值全不动）。几何口径详见 §3.7-A，逐项留痕详见 §3.8。

- `20261102_moecat-ai` 验收轮（2026-11-07，UI-CHA-07）：按原型 `AI.dc.html` 重做屏结构（头图 / 卡式滑块 / 氛围灯单滑块映射 / 方言图卡 / 虚线提示卡 / 无可见标题）+ 素材落位 + 主题紫系校准（核心令牌 + `ai` 域组）；契约零变更（API-1 五端点、TBL-3/TBL-4 载荷、§4 方言 7 值全不动）。详见 §3.8。
- `20261102_moecat-ai` 闭环轮（2026-11-07，UI-CHA-06）：进屏取值 + 响应回填 + 离线只读；零推送事件；挂载与 i18n 登记落点按工程实际（域内 `i18n-entries.ts` + 域内分区注册，沿 sleep 域先例）。
- `20261102_moecat-ai` 纠偏轮重做（2026-11-05，UI-CHA-05）：补页面功能总览 / 落点树 / 功能卡 / 逐跳清单 / 平台配置结论；按工程实际适配 RN。（UI-CHA-05）
- `20261102_moecat-ai` 首轮建立（2026-11-05）：仅屏结构简表；该轮产物已按上条整份重做，历史看 git。

## 20261121_ai-settings-relocate UI 增量（SPEC 步骤 4 · CHK 待裁定）

- **UI-CHA-09**：AI 设置屏卡片区改造——方言卡组（7 张）删除、非中文提示卡删除、2 张语言卡（中文/英文，图标由服务端清单 `{name,icon}` 驱动）加入；新增角色卡、唤醒词卡各 1 张（入口行为见 F-11/F-12）；卡片几何/间距沿用既有 AI 页令牌，离线态统一降透明度 + disabled、零状态文案。
- **UI-CHA-10**：i18n 键变更——删方言相关键与 `ai.*dialect*`、新增 `ai.language` 与语言卡名称键（文案值走 locales，schema 零字面量）；角色/唤醒词卡文案复用 device 域既有键，不新增重复键。关联 AC-10/AC-34~36。

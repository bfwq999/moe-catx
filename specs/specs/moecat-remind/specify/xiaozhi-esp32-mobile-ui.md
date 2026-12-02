# 移动端界面设计：moecat-remind

> 子工程：`xiaozhi-esp32-mobile`。配套设计份：`design.md`（总纲）、`data-model.md`（DM-4 文案键集 / DM-5 令牌域组 / DM-6 字典）、`xiaozhi-esp32-server-api.md`（接口契约，本份只引用）、`integration-test.md`（跨单元断言）、`spec.md`（AC-1~AC-31，业务口径唯一定义处）。
> 事实源：原型 `Remind.dc.html`（工作空间外，仅作取证；全部可见文案与几何已抽进本份与 DM-4/DM-5）。
> **状态**：设计冻结（2026-11-11；单表 / 双写 / 语音 MCP）。CHK-1~17、DEC-1~11 全部裁定、契约冻结。2026-11-12 用户纠偏回流：编辑器由弹层改导航注册子屏（UI-CHA-02）＋双返回缺陷修复回流 UI-C1 头部承载（UI-CHA-03），均待实现同步。
> **工程形态声明**：本工程是 React Native 自建页面（`StyleSheet` + 函数式组件），**不是 VP 低代码平台**；按 workspace 规则禁用 `vp-config`。故 `ui-design.md` 中「一档模板 / appFuncCode / entityId / viewCode / 视图配置驱动渲染 / 菜单地址 / 平台配置落库」等块在本工程不适用，按「适用才写、不适用整块省略」处理，并在 §3.2 给出反证与 DEC 编号；「平台配置对象变更清单」写 `无平台配置变更`。

## 页面功能总览

| 页面ID | 页面 | 类别 / 注册 key | 动作 | 开发方式 | 平台寻址 | 按钮（工具栏/行） | 调用接口 | 回链 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| UI-C1 | 提醒设置主屏 | 子屏 / `Remind`（`nav/registry.ts`） | 修改（占位换真实屏） | 自研 RN 复合页（DEC-1 / DEC-10，反证见 §3.2） | 不适用（无平台菜单/视图） | 返回 1 + 切换 3 + 添加 2 + 开关 N + 控制 2 + 档位 5 | `GET /xiaozhi/app/remind/list`、`POST .../alarm/save`、`.../reminder/save`、`.../pomodoro` | F-1~F-4 / AC-1~AC-27 |
| UI-C2 | 闹钟编辑页 | 子屏 / `RemindEditor`（`nav/registry.ts`，params `{kind:'alarm', id?}`） | 新增 | 自研 RN 子屏（DEC-10） | 不适用 | 返回 1 + 保存 / 取消 / 删除 | `POST .../alarm/save`、`.../alarm/delete` | F-2 / AC-10, AC-11, AC-12 |
| UI-C3 | 自定义提醒编辑页 | 子屏 / `RemindEditor`（同一注册 key，params `{kind:'reminder', id?}` 区分） | 新增 | 自研 RN 子屏（DEC-10） | 不适用 | 返回 1 + 保存 / 取消 / 删除 | `POST .../reminder/save`、`.../reminder/delete` | F-4 / AC-24, AC-25 |

> 「复用不动」页：`Me` 屏（`moecat-me` 交付）已含「提醒设置」入口行 `navigateTo('Remind')`，本需求零改动，不入卡片；`App.tsx` 与 `moecat/index.ts` 同样零改动。

## 源码目录结构（落点目录树）

```
src/moecat/
├── nav/registry.ts                 # 修改：Remind 行 component → RemindScreen + 新增 RemindEditor 行（UI-CHA-02；唯一屏注册点）
├── i18n/schema.ts                  # 修改：追加 REMIND_TEXT_KEYS
├── i18n/locales/{zh,en}.ts         # 修改：remind.* 全量必填
├── theme/{schema,values}.ts        # 修改：remind 域组键集与取值（唯一取值表 values.ts）
└── remind/
    ├── RemindScreen.tsx            # UI-C1 主屏：SafeArea 容器 + 切换条 + 三内容区互斥；页头由框架外壳承接（UI-CHA-03）；首行 import './index'
    ├── AlarmTab.tsx                # UI-C1 闹钟区：卡片列表 + 开关 + 虚线添加 + 说明
    ├── PomodoroTab.tsx             # UI-C1 番茄钟区：Svg 圆环 + 档位胶囊 + 控制按钮 + 说明
    ├── CustomReminderTab.tsx       # UI-C1 自定义区：图标列表 + 开关 + 虚线新建 + 说明
    ├── EditorScreen.tsx            # UI-C2/UI-C3 共用编辑子屏（注册 key RemindEditor）：按类型切字段、校验、保存/取消/删除二次确认
    ├── icons.tsx                   # 内联 SVG（返回箭头 / 加号 / 水滴 / 久坐），描边取 remind 令牌
    ├── api.ts                      # 六请求路径常量唯一落点、统一请求封装调用、响应体归一
    ├── state.ts                    # remind 分区 def、纯函数（映射 / 回滚 / 番茄钟状态机 / 掩码转换）
    ├── types.ts                    # 业务类型（与 DM-1~DM-3 对外键一致）
    ├── i18n-entries.ts             # REMIND_TEXT_KEYS 键集声明（零文案字面量）
    └── index.ts                    # 幂等装配：registerSlice + 常量初始化；尾部 assembleRemind()
__tests__/remind/                   # 测试镜像（不计入业务目录）：AC 派生单测 + IT-1/IT-2/IT-3/IT-6
```

### UI-C1 提醒设置主屏（复合页 · 三 Tab）

- **页头**：页面名「提醒设置」；类别＝子屏（`kind:'sub'`, `tab:'me'`）；注册 key `Remind`；入口＝`Me` 屏「提醒设置」行；动作为占位换真实屏；回链 F-1 / AC-1~AC-6。**头部承载（2026-11-12 双返回缺陷修复，UI-CHA-03）**：返回按钮与页标题由框架统一头部外壳承接（注册项 `header:'title-back'` → `ScreenShell` 渲染，20261110_moecat-header AC-50），屏内**不自绘**页头/返回（此前屏内自绘 + 外壳叠加导致双返回）。
- **开发方式（一档模板核查）**：本工程 `AGENTS.md`「技术栈与工具链 / 目录结构 / 应用入口与路由逻辑」规定页面为 RN 函数式组件 + `StyleSheet.create`，导航经 `nav/registry.ts` 注册，**工程内不存在低代码视图模板或 `appFuncCode` 驱动机制**；`docs/` 亦无对应模板条目。因此「一档模板」在本工程不成立，采用自研 RN 组件（DEC-1 上行形态、DEC-10 表单控件），无二档组件降级。模板扩展点不适用。
- **寻址与注册**：菜单 / `appFuncCode` / `viewCode` / 平台视图配置均不适用；唯一注册点 `nav/registry.ts` 的 `MoeCatScreenDef { id:'Remind', kind:'sub', tab:'me', owner:'20261102_moecat-remind', component: RemindScreen }`，注册 key 逐字为 `Remind`。屏文件首行 `import './index'` 触发本域装配（沿用 `sleep` / `ai` 先例，避免循环未初始化绑定）。
- **核心组件**：

| 类别 | 组件 | 本页职责 | 绑定入参 / 数据来源 |
| --- | --- | --- | --- |
| ① 布局容器 | `View` + `ScrollView` + `useSafeAreaInsets` | 390×844 内容区、页头与内容区定位 | `tokens.remind.layout.*`（DM-5） |
| ② 主数据组件 | `RemindScreen` + 三个 Tab 组件 | 三能力内容互斥呈现、读 `remind` 分区 | `useStore('remind')`；`GET .../list` 回填 |
| ③ 交互控制器 | `remind/state.ts` 纯函数 + `remind/api.ts` | 乐观翻转/回滚、掩码转换、番茄钟状态机、六请求 | 统一响应体（`server-api.md` API-0） |
| ④ 编辑子屏承载 | `EditorScreen`（注册 key `RemindEditor`） | UI-C2 / UI-C3 的编辑与删除确认 | 导航 params `{kind, id?}` 由 `navigateTo` 传入；保存/删除/取消后 `goBack()` |

- **列表行结构**（本工程无平台表格模板，以自绘列表行替代「表格配置/表格列」块）：

| 区域 | 行类型 | 字段 key（对外形状） | 控件 | 默认 | 联动 |
| --- | --- | --- | --- | --- | --- |
| 闹钟区 | 闹钟行（高 80） | `hour`/`minute`/`repeat`/`sound`/`label`/`enabled` | 时间文本 + 副文 + 开关 | 服务端列表 | 开关→`alarm/save`；点击行→UI-C2 |
| 自定义区 | 提醒行（高 76） | `title`/`intervalMinutes`/`startTime`/`endTime`/`days`/`enabled` | 图标 + 名称 + 副文 + 开关 | 服务端列表 | 开关→`reminder/save`；点击行→UI-C3 |
| 番茄钟区 | 非列表 | `focusMinutes`/`restMinutes`/`rounds` + 运行态 | 圆环 + 档位胶囊 + 控制按钮 | `{25,5,4}` | 动作→`pomodoro` |

- **表单区**：本屏无内嵌表单，表单在 UI-C2 / UI-C3（见其卡片）。
- **按钮（触点清单）**：

| 按钮 | key | 归属 | 显示 / 禁用 / 权限 | 行为 | 目标 | 二次确认 | 成功后 | 失败 | 回链 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 返回 | `back` | 页头（框架外壳承载） | 常显 / — / 本人 | 跳转 | `goBack()` → `Me` | 否 | 回上一屏 | — | AC-1 |
| 能力切换 ×3 | `tab.*` | 切换条 | 常显 / — / 本人 | 前端本地 | 切换内容区（UI-C1 内） | 否 | 仅对应内容区挂载 | — | AC-2, AC-3 |
| 添加闹钟 | `alarm.add` | 闹钟区 | 达 10 条禁用 / 只读态禁用 | 跳转 | UI-C2（新增态） | 否 | 进入编辑页 | — | AC-10, AC-12 |
| 闹钟开关 ×N | `alarm.toggle` | 闹钟行 | 只读态禁用 | 调接口 | `POST .../alarm/save`（API-2） | 否 | 回填响应 | 回滚 + 错误态 | AC-8, AC-9 |
| 闹钟行点击 ×N | `alarm.edit` | 闹钟行 | 只读态禁用 | 跳转 | UI-C2（编辑态） | 否 | 编辑页回填原值 | — | AC-11 |
| 专注档位 ×3 | `pomo.focus.*` | 番茄钟区 | 只读态禁用 | 前端本地 + 调接口 | `POST .../pomodoro`（API-6） | 否 | 重置计时 + 回填 | 保持原值 | AC-16, AC-20 |
| 休息档位 ×2 | `pomo.rest.*` | 番茄钟区 | 只读态禁用 | 前端本地 + 调接口 | `POST .../pomodoro`（API-6） | 否 | 回填 | 保持原值 | AC-16, AC-20 |
| 开始专注 / 暂停 | `pomo.toggle` | 番茄钟区 | 只读态禁用 / 请求在途禁用 | 调接口 | `POST .../pomodoro`（API-6） | 否 | 启停本地计时 | 不启动 + 错误态 | AC-17, AC-20 |
| 重置 | `pomo.reset` | 番茄钟区 | 只读态禁用 | 调接口 | `POST .../pomodoro`（API-6） | 否 | 回初值 | 保持原值 | AC-19, AC-20 |
| 新建自定义提醒 | `reminder.add` | 自定义区 | 只读态禁用 | 跳转 | UI-C3（新增态） | 否 | 进入编辑页 | — | AC-24 |
| 提醒开关 ×N | `reminder.toggle` | 提醒行 | 只读态禁用 | 调接口 | `POST .../reminder/save`（API-4） | 否 | 回填响应 | 回滚 + 错误态 | AC-23 |
| 提醒行点击 ×N | `reminder.edit` | 提醒行 | 只读态禁用 | 跳转 | UI-C3（编辑态） | 否 | 编辑页回填原值 | — | AC-25 |
| 返回（编辑页） | `editor.back` | UI-C2/C3 页头 | 常显 | 跳转 | `goBack()` → UI-C1 | 否 | 回上一屏不残留编辑 | — | AC-28 |
| 保存（编辑页） | `form.save` | UI-C2/C3 | 校验未过禁用 | 调接口 | `alarm/save` 或 `reminder/save` | 否 | 返回列表页 + 刷新列表 | 编辑页保留 + 错误态 | AC-10, AC-24 |
| 取消（编辑页） | `form.cancel` | UI-C2/C3 | 常显 | 前端本地 | `goBack()` 返回列表页 | 否 | 不残留编辑 | — | AC-28 |
| 删除（编辑页） | `form.delete` | UI-C2/C3 | 新增态隐藏 | 调接口 | `alarm/delete` 或 `reminder/delete` | 是 | 返回列表页 + 刷新列表 | 编辑页保留 + 错误态 | AC-11, AC-25 |

> 存量代码反向对账：`MeScreen.tsx:178` 的「提醒设置」入口行、`nav/registry.ts:67` 的 `Remind` 占位行已存在且被 AC-1 声明；原型里无编辑/删除按钮，本份新增的两个入口已由 CHK-10 待裁定并挂 AC-11/AC-25；无「代码有而 AC 无」的静默触点。

- **交互四态**：加载＝内容区占位骨架（无文案）；空数据＝各区添加引导（`remind.empty.*`）；错误＝`remind.error.*` + `remind.retry`；离线＝`remind.offline` + 降透明度 + 禁用、零上行（CHK-8 裁定）；无权限＝纯只读视觉（降透明度 + 禁用，零提示文案）。
- **变更记录**：`20261102_moecat-remind` 占位换真实屏并新建三 Tab 复合页（UI-CHA-01）；添加/行点击入口由「打开弹层」改「跳转编辑页」，注册表新增 `RemindEditor` 行（UI-CHA-02）；屏内自绘页头/返回删除、改由框架外壳承接（UI-CHA-03）。

### UI-C2 闹钟编辑页

- **页头**：页面名「闹钟编辑」；类别＝子屏（`kind:'sub'`, `tab:'me'`）；注册 key `RemindEditor`；父页面＝UI-C1 闹钟区；挂接方式＝导航栈跳转 `navigateTo('RemindEditor', {kind:'alarm', id?})` ← 点击行或添加按钮；回传＝保存/删除成功后 `goBack()` 并由 UI-C1 焦点刷新闹钟区（AC-28）；回链 F-2 / AC-10~AC-12；动作＝新增。**头部承载（UI-CHA-03）**：注册项声明 `header:'none'`（标题按 params `kind` 动态，框架外壳静态 `titleKey` 无法表达），屏内自绘返回 + 动态标题（同批唯一自绘头部屏，避免与外壳叠加双返回）。
- **开发方式**：自研 RN 子屏（DEC-10），反证同 UI-C1 §3.2；时间控件为自建双列滚轮（DEC-10 候选 A）。
- **寻址与注册**：无平台寻址；注册点同 UI-C1 唯一屏注册点 `nav/registry.ts`，注册 key 逐字为 `RemindEditor`，`header:'none'`。
- **核心组件**：① 布局容器 `View` + `useSafeAreaInsets`（全屏页，非 `Modal`）；② 主数据组件 `EditorScreen` 字段区；③ 交互控制器 `remind/state.ts` 校验纯函数；④ 删除二次确认仍用页内小型确认 `Modal`（仅确认对话框，非整页弹层）。
- **表单区**：

| 字段 | 字段 key | 控件类型 | 必填 | 取值来源（DM-6） | 布局分区 | 联动（→AC） |
| --- | --- | --- | --- | --- | --- | --- |
| 时间（时/分） | `hour` / `minute` | 自建双列滚轮 | 是 | 0–23 / 0–59 | 时间区 | 越界拒提交 → AC-10 |
| 重复周期 | `repeat` | 胶囊多选/枚举 | 是 | 0/31/96/127/自定义 | 重复区 | 选「自定义」展开周几 → AC-10, AC-12 |
| 铃声 | `sound` | 两选一 | 是 | `meow` / `bird` | 铃声区 | → AC-12 |
| 标签 | `label` | 文本输入 | 否 | ≤128 字 | 备注区 | — |
| 启用 | `enabled` | 开关 | 否 | 默认 true | 状态区 | → AC-8 |

- **按钮**：返回 / 保存 / 取消 / 删除（见 UI-C1 按钮表编辑页各行；删除只在编辑态显示且二次确认）。
- **交互四态**：加载＝页面进入即就绪（无异步拉取）；空数据＝新增态默认值；错误＝字段校验提示 + 请求失败态；无权限＝只读禁用。
- **变更记录**：`20261102_moecat-remind` 新增（UI-CHA-01）；编辑弹层改导航注册子屏（UI-CHA-02）。

### UI-C3 自定义提醒编辑页

- **页头**：页面名「自定义提醒编辑」；类别＝子屏；注册 key `RemindEditor`（与 UI-C2 同 key，params `kind` 区分字段集与动态标题）；父页面＝UI-C1 自定义区；挂接方式＝`navigateTo('RemindEditor', {kind:'reminder', id?})`；回传＝保存/删除成功后 `goBack()` 并由 UI-C1 焦点刷新自定义区；回链 F-4 / AC-24~AC-25；动作＝新增。头部承载同 UI-C2（`header:'none'` + 屏内自绘返回与动态标题，UI-CHA-03）。
- **开发方式**：自研 RN 子屏（DEC-10），与 UI-C2 共用 `EditorScreen.tsx` 并按 `kind` 切字段；反证同 UI-C1 §3.2。
- **寻址与注册**：无平台寻址；注册 key 同 UI-C2（`RemindEditor`）。
- **核心组件**：同 UI-C2（① `View` 全屏容器；② 字段区；③ 校验纯函数；④ 二次确认小型 `Modal`）。
- **表单区**：

| 字段 | 字段 key | 控件类型 | 必填 | 取值来源（DM-6） | 布局分区 | 联动（→AC） |
| --- | --- | --- | --- | --- | --- | --- |
| 名称 | `title` | 文本输入 | 是 | 1–64 字 | 基本信息区 | → AC-24 |
| 播报内容 | `content` | 文本输入 | 是 | 1–256 字 | 基本信息区 | 本期不播报（AC-27） |
| 间隔分钟 | `intervalMinutes` | 数字输入 | 是 | 1–1440 | 重复区 | 越界拒提交 → AC-24 |
| 起 / 止时间 | `startTime` / `endTime` | 双时间控件 | 是 | `HH:MM`，起 < 止 | 时间段区 | 越界拒提交 → AC-24 |
| 重复日 | `days` | 胶囊多选 | 是 | 0=每天 / 31 / 96 / 自定义 | 重复区 | `days=0` 语义与 `repeat=0` 不同（DM-6） |
| 启用 | `enabled` | 开关 | 否 | 默认 true | 状态区 | → AC-23 |

- **按钮**：返回 / 保存 / 取消 / 删除（同 UI-C1 按钮表编辑页各行）。
- **交互四态**：同 UI-C2。
- **变更记录**：`20261102_moecat-remind` 新增（UI-CHA-01）；编辑弹层改导航注册子屏（UI-CHA-02）。

## 跨容器参数逐跳清单

| # | 发送方 → 接收方 | 传递方式 | 缺这一跳的后果 | 守护 IT |
| --- | --- | --- | --- | --- |
| 1 | `nav/registry.ts` → `MoeCatApp` 导航栈 → `RemindScreen` | 注册表 `component` 字段 | 屏仍为占位骨架，AC-1 失败 | IT-1 |
| 2 | `RemindScreen.tsx` 首行 `import './index'` → `remind/index.ts` → `registerSlice('remind')` | 模块加载副作用 | 分区未注册，读状态抛错、三 Tab 白屏 | IT-1 |
| 3 | `GET .../list` 响应 → `remind/api.ts` → `remind/state.ts` 映射 → 分区 `remind` → 三个 Tab 组件 | 显式 `store.write` + `useStore` 读 | 列表为空或字段错位（如 `repeat` 与 `repeat_mask` 混用） | IT-6 / IT-7 |
| 4 | 主屏行点击 → `navigateTo('RemindEditor', {kind, id?})` → `EditorScreen` 读导航 params → 表单初值 | 导航 params | 编辑页不回填原值、保存变新增 | IT-1 |
| 5 | `EditorScreen` 保存/删除成功 → `goBack()` → UI-C1 焦点刷新 → `remind/api.ts` → 统一请求封装 → 服务端 | 显式函数调用 + 焦点刷新 | 保存不发请求或返回后列表未刷新 | IT-6 / IT-7 |
| 6 | 分区 `remind` 的番茄钟运行态 → `PomodoroTab` → Svg 圆环 `strokeDashoffset` | `useStore` 订阅 + 纯函数换算 | 进度不动 / 数值不更新 | IT-3 |
| 7 | `REMIND_TEXT_KEYS` → `i18n/schema.ts` → `locales/{zh,en}.ts` → `useText()` → 各控件 | 键集类型 + 取值表登记 | 缺键回落键名、文案字面量扫描失败 | IT-2 |
| 8 | `theme/schema.ts` 的 `remind` 键集 → `theme/values.ts` → `tokens` → 各控件样式 | 类型键 + 唯一取值表 | 色值字面量或取到 undefined，AC-4/AC-5 失败 | IT-2 |

> 「已接通」判定：每跳须有测试实际断言该值到达消费方；IT-1 / IT-6 至少一条缝渲染真实中间容器（`MoeCatApp` 根装配 + `RemindScreen`），不得桩掉父级或直喂 props。

## 平台配置对象变更清单

**无平台配置变更**：本工程为 RN 自建页面，按 workspace 规则不调用 `vp-config`、不建 VP 实体/字段/视图/数据字典/菜单/功能节点；字典与文案键均为工程内代码常量（DM-4/DM-6）。

## 新增/修改文件目录结构

```
src/moecat/remind/                       （全部新增，不动存量实现文件）
├── RemindScreen.tsx      (新增) UI-C1 主屏三 Tab
├── AlarmTab.tsx          (新增) UI-C1 闹钟区
├── PomodoroTab.tsx       (新增) UI-C1 番茄钟区
├── CustomReminderTab.tsx (新增) UI-C1 自定义区
├── EditorScreen.tsx      (新增) UI-C2/UI-C3 共用编辑子屏（RemindEditor）
├── icons.tsx             (新增) 内联 SVG 图标
├── api.ts                (新增) 六请求路径常量 + 统一请求封装调用
├── state.ts              (新增) 分区 def + 纯函数状态机
├── types.ts              (新增) 业务类型
├── i18n-entries.ts       (新增) REMIND_TEXT_KEYS 键集
└── index.ts              (新增) 幂等装配
src/moecat/nav/registry.ts          (修改) Remind 行 component 换真实屏
src/moecat/i18n/schema.ts           (修改) 追加 REMIND_TEXT_KEYS
src/moecat/i18n/locales/zh.ts       (修改) remind.* 中文全量
src/moecat/i18n/locales/en.ts       (修改) remind.* 英文全量
src/moecat/theme/schema.ts          (修改) 声明 remind 域组键集
src/moecat/theme/values.ts          (修改) remind 域组唯一取值
__tests__/remind/                   (新增) AC 派生单测 + IT-1/2/3/6（测试镜像，不计入业务目录）
```

> `src/moecat/index.ts`、`App.tsx`、`assets/registry.entries.ts`、`MeScreen.tsx`、机制层实现文件**零改动**。

## 模块契约附录

### A. 契约边界

- 机制层（通信 / 状态 / 导航 / 主题 / i18n / 资源 / 启动守卫）只引用 `moecat-app/specify/` 对应份，不在本附录重定义；后端契约只引用 `xiaozhi-esp32-server-api.md` API-0~API-6；表/键集/字典引用 `data-model.md` DM-1~DM-6。

### B. 登记处契约

| 登记处 | 条目 | 回链 AC |
| --- | --- | --- |
| `nav/registry.ts` | `Remind` 行 `component: RemindScreen`（owner 不变） | AC-1 |
| `store/store.ts::registerSlice` | 单一分区 `remind`，`persist:'none'`，`owner:'20261102_moecat-remind'`，初值＝空三类列表 + 番茄钟默认值（移动端只持渲染快照；配置真相在服务端库、离线副本在设备端） | AC-2, AC-15, AC-28, AC-29 |
| `i18n/schema.ts` + `i18n-entries.ts` | `REMIND_TEXT_KEYS` 全量键集（零文案字面量） | AC-4 |
| `i18n/locales/{zh,en}.ts` | 两语种 `Record<MoeCatTextKey,string>` 全量必填 | AC-4, AC-12, AC-22 |
| `theme/{schema,values}.ts` | `remind` 域组键集与唯一取值（DM-5） | AC-4, AC-5 |
| `assets/registry.entries.ts` | 本期零登记（DEC-6，内联 SVG） | AC-4 |

### C. 模块契约（导出签名）

| 模块 | 导出 | 说明 |
| --- | --- | --- |
| `remind/types.ts` | `AlarmItem` / `ReminderItem` / `PomodoroConfig` / `RemindSliceState` / `EditorTarget` | 字段与 API 对外键逐字一致（DM-1~DM-3） |
| `remind/state.ts` | `REMIND_SLICE_ID` / `REMIND_INITIAL` / `registerRemindSlice()` / `applyBootstrap()` / `rollbackToggle()` / `formatAlarmSub()` / `formatReminderSub()` / `repeatMaskToDays()` / `daysToRepeatMask()` / `nextPomodoroTick()` / `resetPomodoro()` | 全部纯函数，可直接单测；`days`/`repeat` 语义分两处转换 |
| `remind/api.ts` | `fetchRemindList()` / `saveAlarm()` / `deleteAlarm()` / `saveReminder()` / `deleteReminder()` / `sendPomodoro()` | 各返回 `MoeCatResponse<T>`，永不 reject；路径常量只在本文件 |
| `remind/index.ts` | `assembleRemind()`（幂等） | 注册分区；模块尾部自调用 |
| `remind/RemindScreen.tsx` | `RemindScreen(): React.ReactElement` | 首行 `import './index'` |

### D. 编排顺序

1. 屏模块加载 → `assembleRemind()` 注册分区 → 2. 屏挂载发 `GET .../list` → 3. `applyBootstrap()` 写分区 → 4. 三 Tab 读分区渲染 → 5. 用户操作先乐观更新（仅开关）→ 6. 调对应端点 → 7. 成功以响应回填 / 失败 `rollbackToggle()` → 8. 番茄钟动作成功后启停本地计时器 → 9. 卸载清计时器。

### E. 错误语义

- 统一响应体 `ok=false` 时不写业务数据、回滚乐观值、呈现 `message`；`code` 原样透传供分支（本期仅 `UNAUTHORIZED` 触发只读态）。不新增错误码、不在页面自造错误文案（错误描述取响应体 `message`，键只承载兜底/重试）。

### F. 变更记录

- `20261102_moecat-remind` 模块契约建立（UI-CHA-01，`batchId=20261110_moecat_remind_spec_01`）：登记处 6 项、模块导出 5 组、编排 9 步、错误语义；状态 `done`。（受影响 AC-1~AC-6, AC-8~AC-10, AC-20, AC-23, AC-28, AC-30）

## 文案/资源键集对账表

> 事实源：`Remind.dc.html` 逐元素扫描。动态数据（`07:30` / `09:00` / `MM:SS` / 轮次数值 / 用户自定义名称如「喝水提醒」）属数据而非文案片段，不计入 G1；含数值的文案以插值模板登记（如「第 {{round}} / 4 轮」）。资源：原型全为内联 SVG、零位图，`resource id` 列统一写 `—（内联 SVG）`。

| 片段类型 | 所属屏 / 控件 | 原型可见文案 | 键 | 键集登记处条目 | 控件→键追溯表行 |
| --- | --- | --- | --- | --- | --- |
| 无障碍标签 | UI-C1 返回按钮 | 返回我的 | `remind.back.a11y` | `REMIND_TEXT_KEYS` + zh/en | R-1 |
| 屏标题 | UI-C1 页头 | 提醒设置 | `remind.title` | 同上 | R-2 |
| 无障碍标签 | UI-C1 切换条 | 提醒类型 | `remind.tab.a11y` | 同上 | R-3 |
| 导航标题 | UI-C1 切换项 1 | 闹钟定时 | `remind.tab.alarm` | 同上 | R-4 |
| 导航标题 | UI-C1 切换项 2 | 番茄钟 | `remind.tab.pomo` | 同上 | R-5 |
| 导航标题 | UI-C1 切换项 3 | 自定义 | `remind.tab.custom` | 同上 | R-6 |
| 行副文（模板） | UI-C1 闹钟行 | 工作日 · 铃声：喵喵起床 / 周六、周日 · 铃声：轻柔鸟鸣 | `remind.alarm.sub` + `remind.repeat.*` + `remind.sound.*` | 同上 | R-7 |
| 无障碍标签（插值） | UI-C1 闹钟开关 | 07:30 闹钟 / 09:00 闹钟 | `remind.alarm.switch.a11y` | 同上 | R-8 |
| 按钮 | UI-C1 闹钟区 | 添加闹钟 | `remind.alarm.add` | 同上 | R-9 |
| 注记 | UI-C1 闹钟区 | 到点后小泡泡亮灯、播放铃声并显示「开心笑」表情，摸一下即可关闭，不摸则 5 分钟后再响一次。 | `remind.alarm.hint` | 同上 | R-10 |
| 状态文案 | UI-C1 番茄钟 | 专注中 | `remind.pomo.phase.focus` | 同上 | R-11 |
| 状态文案 | UI-C1 番茄钟 | 休息一下 | `remind.pomo.phase.rest` | 同上 | R-12 |
| 含插值动态文案 | UI-C1 番茄钟 | 第 {{round}} / 4 轮 | `remind.pomo.round` | 同上 | R-13 |
| 分组标题 | UI-C1 番茄钟 | 专注时长 | `remind.pomo.focus` | 同上 | R-14 |
| 分组标题 | UI-C1 番茄钟 | 休息时长 | `remind.pomo.rest` | 同上 | R-15 |
| 选项文案（插值） | UI-C1 档位胶囊 | 15 分 / 25 分 / 45 分 / 5 分 / 10 分 | `remind.pomo.minutes` | 同上 | R-16 |
| 按钮 | UI-C1 番茄钟 | 重置 | `remind.pomo.reset` | 同上 | R-17 |
| 按钮 | UI-C1 番茄钟 | 开始专注 / 暂停 | `remind.pomo.start` / `remind.pomo.pause` | 同上 | R-18 |
| 注记 | UI-C1 番茄钟 | 计时同步显示在小泡泡屏幕上，结束时提醒你休息 | `remind.pomo.hint` | 同上 | R-19 |
| 行副文（模板） | UI-C1 自定义区 | 每 {{interval}} 分钟 · {{from}}–{{to}} | `remind.reminder.sub` | 同上 | R-20 |
| 行副文（模板） | UI-C1 自定义区 | 每 {{interval}} 分钟 · 工作日 | `remind.reminder.subDays` + `remind.repeat.*` | 同上 | R-21 |
| 无障碍标签（插值） | UI-C1 提醒开关 | 喝水提醒 / 久坐提醒 | `remind.reminder.switch.a11y` | 同上 | R-22 |
| 按钮 | UI-C1 自定义区 | 新建自定义提醒 | `remind.reminder.add` | 同上 | R-23 |
| 注记 | UI-C1 自定义区 | 可以设置提醒内容、时间段和重复间隔，到点后小泡泡会用语音说出提醒内容。 | `remind.reminder.hint` | 同上 | R-24 |
| 枚举文案 | UI-C1 副文 / UI-C2 表单 | 单次 / 工作日 / 周六、周日 / 每天 / 自定义 | `remind.repeat.single/weekday/weekend/daily/custom` | 同上 | R-25 |
| 枚举文案 | UI-C1 副文 / UI-C2 表单 | 喵喵起床 / 轻柔鸟鸣 | `remind.sound.meow/bird` | 同上 | R-26 |
| 表单标签 | UI-C2 / UI-C3 | 时间 / 重复 / 铃声 / 标签 / 名称 / 内容 / 间隔 / 起始 / 结束 / 重复日 / 启用 | `remind.form.*`（11 键） | 同上 | R-27 |
| 按钮 / 校验 | UI-C2 / UI-C3 | 保存 / 取消 / 删除 / 确认删除 / 字段校验提示 | `remind.form.save/cancel/delete/confirm/invalid` | 同上 | R-28 |
| 空态文案 | UI-C1 两列表区 | 暂无闹钟，点下方添加 / 暂无提醒，点下方新建 | `remind.empty.alarm` / `remind.empty.reminder` | 同上 | R-29 |
| 错误 / 无权限 / 重试 / 离线 | UI-C1 四态 | 加载失败 / 登录已失效 / 重试 / 设备离线提示 | `remind.error.generic` / `remind.error.unauthorized` / `remind.retry` / `remind.offline` | 同上 | R-30 |
| 边界提示 | UI-C1 闹钟区 | 最多只能添加 10 个闹钟 | `remind.alarm.limit` | 同上 | R-31 |

**控件→键追溯表**

| 行 | 控件 | 文案键 | 资源 id | 回链 AC |
| --- | --- | --- | --- | --- |
| R-1 | 返回按钮 | `remind.back.a11y` | —（内联 SVG） | AC-1 |
| R-2 | 页头标题 | `remind.title` | — | AC-1 |
| R-3 | 切换条 | `remind.tab.a11y` | — | AC-2 |
| R-4~R-6 | 三个切换项 | `remind.tab.alarm/pomo/custom` | — | AC-2, AC-3 |
| R-7 | 闹钟行副文 | `remind.alarm.sub`, `remind.repeat.*`, `remind.sound.*` | — | AC-7, AC-12 |
| R-8 | 闹钟开关 | `remind.alarm.switch.a11y` | — | AC-7, AC-8 |
| R-9 | 添加闹钟按钮 | `remind.alarm.add` | —（内联 SVG 加号） | AC-10, AC-12 |
| R-10 | 闹钟说明 | `remind.alarm.hint` | — | AC-14 |
| R-11~R-13 | 阶段 / 轮次文本 | `remind.pomo.phase.*`, `remind.pomo.round` | — | AC-15, AC-18 |
| R-14~R-16 | 档位标签与胶囊 | `remind.pomo.focus/rest/minutes` | — | AC-16 |
| R-17~R-18 | 控制按钮 | `remind.pomo.reset/start/pause` | — | AC-19, AC-20 |
| R-19 | 番茄钟说明 | `remind.pomo.hint` | — | AC-21 |
| R-20~R-22 | 提醒行副文 / 开关 | `remind.reminder.sub/subDays/switch.a11y`, `remind.repeat.*` | —（内联 SVG 水滴/久坐） | AC-22, AC-23 |
| R-23 | 新建提醒按钮 | `remind.reminder.add` | —（内联 SVG 加号） | AC-24, AC-26 |
| R-24 | 自定义说明 | `remind.reminder.hint` | — | AC-27 |
| R-25~R-26 | 枚举文案 | `remind.repeat.*`, `remind.sound.*` | — | AC-12, AC-22 |
| R-27~R-28 | 编辑页字段与按钮 | `remind.form.*` | — | AC-10, AC-24, AC-25 |
| R-29 | 两空态 | `remind.empty.*` | — | AC-6, AC-13, AC-26 |
| R-30 | 错误/无权限/重试 | `remind.error.*`, `remind.retry` | — | AC-6, AC-9, AC-30 |
| R-31 | 上限提示 | `remind.alarm.limit` | — | AC-12 |

**三类缺口计数（出口硬门禁）**

| 编号 | 判据 | 计算方式 | 计数 |
| --- | --- | --- | --- |
| G1 | 片段无键 | 对账表「键」为空的行数（动态数据行不计入，已在上文声明） | 0 |
| G2 | 键未登记 | 对账表「键」在 `REMIND_TEXT_KEYS` 与 zh/en 取值表 `grep` 不到的行数（冻结前以键集登记条目为准，实现期由 `Record<MoeCatTextKey,string>` 编译期兜底） | 0 |
| G3 | 追溯表未覆盖 | 对账表中有键、但控件→键追溯表无对应 R 行的行数 | 0 |

> 键集合做差：对账表「键」列、`REMIND_TEXT_KEYS`、追溯表「文案键」列分别 `sort -u` 后 `comm -3` 差集须为 0 行；缺键按 I-4.1 先回 SPEC 补登记，不得留到实现期补键。冻结前由 CHK-11 / CHK-13 / CHK-12 裁定后复核一次。

## 变更记录

- `20261102_moecat-remind` 移动端界面设计建立（UI-CHA-01，`batchId=20261110_moecat_remind_spec_01`）：新建 UI-C1~UI-C3 三卡、逐跳清单 8 行、模块契约附录、文案对账表 31 行与追溯表 R-1~R-31、G1~G3 全 0；平台配置对象零变更；状态 `done`。（受影响 AC-1~AC-6, AC-8~AC-13, AC-15~AC-26, AC-28, AC-30）

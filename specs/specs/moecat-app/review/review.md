# moecat-app 评审留档（一份、按需求 ID 分节；过程审计、非现状五件套）

## 20261110_moecat-header 任务 → AC → 证据快照（③ IMPLEMENT 阶段 C）

### 任务与 AC 对应

| 任务 | 回链 AC / 集成点 | 证据 | 结论 |
| --- | --- | --- | --- |
| T34 nav 域文案键集 | F-2/AC-51 | `nav/i18n-entries.ts` 22 键 + `schema.ts` 联合 + zh/en 取值；`header-shell.test.tsx` AC-51 三用例（键取值 / 缺键键名兜底 + 回落记录 / 字面量零命中） | 键集单源、locales 全量必填 |
| T35 注册表契约改写 | AC-50、AC-53 | `registry.ts` 26 行 `titleKey(21)+header(21×title-back/5×none)`；S-10③④ 静态断言 | 判定只按显式声明（DEC-20） |
| T36 ScreenShell | AC-50、AC-51、AC-52 | `nav/ScreenShell.tsx`（外壳+withScreenShell）；`IT-13①②③⑤` 真装配断言 | none 屏零外壳节点；title-only 注入负例无返回钮 |
| T37 装配接线与占位 | AC-50、AC-52、AC-53 | `MoeCatApp` 仅 21 屏包装 + 屏清单渲染期现取；占位去自绘返回/屏名；`IT-13⑦` 注入注册行按 header 定套壳；`IT-14③` 栈根不弹空 | 注册点 ≤2；占位同样走外壳（MC-1） |
| T38 删 7 处自绘头部 | AC-50 | me×4/device×2/sleep-theme 顶部栏+样式+goBack 导入删除；S-10① 扫描 0（`IT-13⑥`） | 屏内容与交互零变更 |
| T39 测试落地回填 | AC-50~54 / IP-13/IP-14 | `MoeCatHeaderIT` 7 组 + `MoeCatHeaderBackIT` 5 组实跑 PASS；`header-shell.test.tsx` 6 用例；`integration-test.md` 回填 | 先红后绿（红：模块缺失/断言失败，绿：实现后 18/18） |

### 机器证据（2026-11-11，均在需求 worktree 内跑）

- 定向：`jest header-shell + MoeCatHeaderIT + MoeCatHeaderBackIT` → 18/18 PASS。
- 全量：`jest` → **474 passed / 5 failed**，失败集合与分支基线逐条同名（`moecat/nav.test` AC-2、`MoeCatNavIT` IP-1③ `popToTop`、`DeviceApiIT` ×3——均早于本需求，stash 对照确认），零新增。
- `tsc --noEmit` → 34 errors 与分支基线持平（device 域 `status` 缺字段类既有错）；本轮新增文件零类型错误。
- `eslint`（nav/me/device/state + 新测试文件）→ 0 error / 5 warning（全部为 device 域既有 `no-void`/eslint-comment，非本轮引入）。
- 顺带修复（本轮触及面的鲁棒性缺口）：`sleep/state.ts` `startSleepTicker` 对未注册分区容错（AC-31 精神；`MoeCatNavIT` IP-1④ 拓扑穷举挂载 Sleep 屏时暴露，修复后该用例由基线偶发转为稳定通过）。

### 疑点登记（规格分歧，按最小合理实现继续，待统一确认）

1. **titleKey 键名口径**：DEC-20 定稿「`nav.title.<screenId>`」与 6 份归属屏 ui 联动回写括注（「键 `device.register.title`」「原「语言设置」文案键归本组件 i18n 取值表」）冲突——实现取 **DEC-20 统一命名**（21 键全部落 `nav.title.*`，单一命名空间、新屏一行登记即得标题，AC-53 语义最简）；如需改为复用既有域键属机械替换，待拍板。
2. **S-10② 扫描范围**：quickstart S-10② 对 `src/moecat/nav` 全目录扫中文命中 0——`registry.ts` 的 `MAIN_TABS` 页签标签（首页/AI/睡眠/我的）为既有口径、非本需求头部范围，本机判收窄为「屏注册行 + ScreenShell 零文案字面量」；页签文案迁 i18n 属扩围，待拍板。
3. **ME 区外屏 title-only 形态**：26 屏中无 `title-only` 生产行（21 屏全 `title-back`——用户核心诉求「统一返回」）；枚举保留该形态，行为由 IT-13③ 注入负例验证。
4. **IT-14② 系统返回的驱动口径**：react-test-renderer 无原生层，子页系统返回的「原生弹栈」不可驱动——断言②以「监听委托契约（返回 false 不消费）+ 同栈 `goBack()` 驱动」落地，真实按键行为归 ⑤ UAT/真机。
5. **占位骨架正文屏名**：外壳头部已呈标题，占位正文不再重复屏名（§1.3 旧行「屏标题 + 统一返回控件」由 §1.3.1/MC-1 统一外壳口径取代）。

### 待 ④ 人工复核

C1 AC-50~54 是否被测试真实覆盖（装配同构：真渲染 MoeCatApp 全链、未桩 NavigationContainer/ScreenShell）；C2 基线 5 失败 / 34 tsc 错是否确认为既有且不在本需求范围；C3 上述 5 条疑点的口径裁定；C4 `changes.md` 已交付态、tasks 分节清除与闸门同步。

## 20261111_device-switch-online 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-12）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T34 单测先行 | AC-55 / AC-56 / AC-42（moecat-home） | `__tests__/moecat/comm-device-ownership.test.ts` 4 用例（先红后绿；含镜像未装配 fail-closed 负例） |
| T35 实现 | AC-55 / AC-56 | `src/moecat/comm/comm.ts` 唯一写入点归属过滤 + `lastOwnedDeviceId` 归属变更清空（device 分区自定义 merge：undefined 键=移除，唯一写入者安全性论证见任务回报）；`imu`/`touch` 零过滤 |
| T36 server 排序 | AC-43 / AC-55 | `core/api/moecat_home_forward.py` `_sync_user_device_ids` 按 `is_default` 升序主键稳定序（默认帧末位）+ `tests/test_user_snapshot_order_it.py` 2 passed |
| T37 IT-15 | AC-55 / AC-56 / AC-43 / AC-30 | `__tests__/it/MoeCatDeviceSliceOwnershipIT.test.tsx` 4/4（真渲染全链不桩中间容器、帧经真实通道注入、跨屏可读断言、静态扫描写入点仅 comm.ts） |
| 涟漪适配 | 既有用例装配更新 | 17 个 `__tests__/**` 文件补 devices 镜像装配与帧 `deviceId`（`assembleDevicesMirror` 助手）；零断言删除/弱化；`pnpm test` 606 passed / 9 既有基线失败零新增；tsc/lint 零新增 |

集成点矩阵：15 个 IP 缺口 0（IP-15 由 IT-15 承接，测试类已回填 `MoeCatDeviceSliceOwnershipIT`）。

## 20261112_device-switch-reset 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-13）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。任务号勘误：本需求任务原拟 T37~T39，与 `20261111_device-switch-online` 已清除分节占用的 T34~T37 撞号，重编为 T41~T43（提交说明中旧号即本表新号）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T41 单测先行 | AC-104 / AC-105 | `__tests__/moecat/comm-switch-reset.test.ts` 5 用例（先红 `4 failed, 1 passed`：复位无独立触发点/回放缺失；转绿后 5/5；含同设备刷新不复位、缺 deviceId 不暂存、暂存回放后清除不重复合入负例） |
| T42 IT-16 先红复现 | AC-104 / AC-105 / IP-16 | `__tests__/it/MoeCatDeviceSwitchResetIT.test.tsx` 先红 `4 failed`（红点=复位/回放预期一跳：分区残留 A 事实、B 快照回填缺失）；竞态时序真实编排（B 帧先于镜像更新注入，禁止 IT-15 安全顺序） |
| T43 实现 | AC-104 / AC-105 | `src/moecat/comm/comm.ts`：模块级 `store.subscribe('devices', …)` 订阅（模块级首试 + 通道装配/帧处理防御性重试，分区未注册容错）；currentId 变化即写复位 patch（事实字段全集显式 undefined 经 deviceSliceMerge 删键；deviceId 归属键保留——既有 AC-42 口径）并同步 `lastOwnedDeviceId`；丢弃带 deviceId 的 state 帧按设备暂存最近 1 帧（模块级 `Map`）；变化回调匹配回放（先复位清空、再合入暂存载荷）后清除暂存项；忽略计数口径不变（丢弃 +1、回放不补偿）；复位/回放不派发帧监听器；零定时器/轮询（订阅驱动） |

集成点矩阵：16 个 IP 缺口 0（IP-16 由 IT-16 承接，测试类已回填 `MoeCatDeviceSwitchResetIT`）。

机器证据（2026-11-13，均在需求 worktree 内跑）：

- 定向：`jest comm-switch-reset + MoeCatDeviceSwitchResetIT` → 9/9 PASS。
- comm 侧既有回归 55/55 不降（comm-device-ownership / IT-15 / comm / MoeCatCommIT / ChannelIT / ChannelSwapIT / DeviceSwitchOnlineIT / HomeDeviceStateIT / HomeFrameIT）。
- 全量：`jest --runInBand` → 625 passed / 9 failed，失败集合与 master 基线逐条同名（nav.test AC-2、MoeCatNavIT IP-1③ 的 `popToTop` 既有缺陷、DeviceApiIT ×3、theme AC-10/AC-12 ×4——均早于本需求），零新增。
- `tsc --noEmit` → 35 errors 与 master 基线逐条一致（新增 0）；定向 eslint 0 错。
- 涟漪适配（既有用例固化修复前口径，随冻结契约更新断言、消费方页面代码零改动）：`MoeCatAiOnlineRecoverIT` IP-10③ device 写入计数更新为「3 帧 + 1 次复位对账」（复位 patch 结构化识别：恰 5 事实字段全 undefined）；其 `queryByTestId` 未用变量 lint 错为 master 既有基线。

疑点登记（最小合理实现留痕，待 ④ 统一确认）：

1. **复位触发依赖 store 订阅通知时序（AC-27）**：镜像切换 → 复位 patch 经 store 同 tick 批量通知（微任务 flush）落分区——单测在切换后等一拍再断言；真实链路无影响（订阅回调在通知 flush 内同步执行）。
2. **订阅建立时序防御**：comm 模块级首试订阅时 devices 分区可能未注册（装配时序）——容错待通道装配/帧处理重试；订阅建立前的镜像变化由「帧到达时 `lastOwnedDeviceId` 比对」与回放路径收敛（AC-104 判据不受影响：生产装配期订阅必已建立）。
3. **历史批次留痕**：spec.md/design.md/integration-test.md 中仍有 `20261105-spec-01`/`20261106-spec-01`/`20261110-spec-01` 等历史批次的 `pending-impl-sync` 记录（属已交付需求 20261102_moecat-shell 第 13/15 轮与 20261110_moecat-header 的档案态），非本需求批次、不越权清理，待 ④ 裁定是否统一清账。

### 待 ④ 人工复核

C1 AC-104/AC-105 覆盖判定属实（机制单测 5 用例 + IT-16 四组断言、装配同构：真渲染全链、镜像经 applyServerList 真实写入口、帧经真实通道注入）；C2 IT-16① 竞态编排确按真实时序（帧先到）且先红复现落在预期一跳；C3 疑点 1~3 口径裁定；C4 闸门四项（AC 全覆盖 + 集成点全覆盖 + IT 实跑通过 + 交付物齐备）复核。

## 20261112_cross-tab-back 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-13）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。任务号勘误：本需求任务原拟 T34~T36，与 `20261111_device-switch-online` 已清除分节占用的 T34~T37 撞号，重编为 T38~T40（提交说明中旧号即本表新号）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T38 单测先行 | AC-106（机制侧） | `__tests__/moecat/nav-cross-tab.test.tsx` 先红 `1 failed, 3 passed`（一步嵌套 `{screen:…}` 形态被拒）；转绿后 6/6（两步定向 dispatch 序 / 未登记 id 零 dispatch / 已访问乙栈保持一步嵌套 / 装配同步窗口初始栈同 tick 口径 / 同栈 push·replace 不回归） |
| T39 IT-17 先红复现 | AC-106 / IP-17 | `__tests__/it/MoeCatCrossTabPushIT.test.tsx` 先红 `2 failed, 2 passed`——①④ 红点=「返回无效」预期一跳（冷启动 lazy 乙栈栈根化），②③ 绿与取证一致（已访问乙 tab 则正常）；编排路径同构（① 组禁止先切乙 tab 根做铺垫、首页设备快捷入口 `home-device-entry` 真实 onPress 驱动） |
| T40 实现 | AC-106 / AC-4 / AC-6 / AC-9 | `src/moecat/nav/index.ts` 的 `navigateTo` 单函数：乙栈已初始化（嵌套 state 存在，含装配同步窗口的初始主入口栈）保持既有一步嵌套语法（同 tick 生效，历史口径）；lazy 未初始化乙栈改两步定向（先 `navigate(tab)` 聚焦初始化、第二步分帧定向压栈）；分帧定时器绑定排程时装配引用、`__setNavRef` 切换/卸载即取消（防陈旧 dispatch 跨装配误投）；`goBack`/AC-33 返回键/`registry`/`ScreenShell`/`MoeCatApp` 零改动 |

集成点矩阵：17 个 IP 缺口 0（IP-17 由 IT-17 承接，测试类已回填 `MoeCatCrossTabPushIT`）。

机器证据（2026-11-13，均在需求 worktree 内跑）：

- 定向：`jest nav-cross-tab + MoeCatCrossTabPushIT` → 10/10 PASS。
- 导航侧回归：nav.test / MoeCatNavIT / HeaderIT / HeaderBackIT / EntryIT / placeholder 全绿（唯一失败 nav.test AC-2 = master 既有 popToTop 基线）。
- 全量 `jest --runInBand` → 失败集合与 master 基线逐条同名、零新增（同上）；`tsc --noEmit` 新增 0 错；定向 eslint 0 错。
- 涟漪适配（既有用例固化修复前缺陷呈现，随 AC-106 更新断言、消费方页面代码零改动）：`MoeCatHomeScreenIT` IP-1④ 旧断言「子页上 tab 栏选中态可见」固化栈根化呈现——改为返回弹回乙根屏 Me 断言聚焦栈（AC-4 子页隐藏导航口径）。

设计口径落地细化（D-CHA-13「时序以 IT 装配实测为准」条款内的实测定夺结果，记此供 ④ 复核）：

1. **同 tick 连发实测**：容器级 dispatch 经 React 导航状态机，装配同步窗口内 `getState()` 为 undefined（既有行为）且同 tick 第二步读到旧聚焦态（既往最小复现）——两步定向的第二步**退避分帧**（`setTimeout 0`，单定时器、新导航/装配切换即取消，非常驻机制）。
2. **已初始化乙栈保留一步嵌套**：乙栈嵌套 state 已存在时一步嵌套语法同 tick 压栈正确（历史口径「已访问过目标 tab 则一切正常」+ AC-4 同步用例依赖），故按「目标栈是否已初始化」分派：已初始化走一步嵌套、lazy 未初始化走两步定向分帧——AC-106 的「子页恒为压栈层、返回逐层生效」判据在两前提一致成立（IT-17①②）。
3. **nav ↔ registry 循环**：`MAIN_TABS` 在 nav/index.ts 运行期惰性求值（模块求值期取值会拿到未初始化绑定，registry.ts 头注同款已知问题）。

疑点登记（待 ④ 统一确认）：

1. **MoeCatTabBar `popToTop` 既有缺陷**（非本轮范围，未修）：`CommonActions.popToTop` 在 @react-navigation/routers 7.6.5 不存在，`nav.test` AC-2 与 `MoeCatNavIT` IP-1③ 为 master 既有失败（tsc 基线同点位 TS2339）——已聚焦 tab 再次点击会抛 TypeError；修复归新一轮需求。
2. **分帧退避期间用户快速连点**：新一次跨主入口导航覆盖未决定时器（最新意图胜出）；分帧回调绑定排程装配，卸载后无操作——未做排队语义，属 U-1 假设范围（快速连续跨入口切换由最后一次收敛）。

### 待 ④ 人工复核

C1 AC-106 覆盖判定属实（机制 dispatch 契约 6 用例 + IT-17 四组断言、编排路径同构）；C2 先红复现证据（T39 红点=返回无效预期一跳）属实；C3 设计口径落地细化 1~3 与疑点 1~2 口径裁定；C4 闸门四项复核。

## 20261113 基线修复轮（master 既有 jest 基线失败 9 项，纯 Bug 修复豁免 I-8.1）

> 分支 xiaozhi-esp32-moecat-app（基点 7e02de5，worktree xiaozhi-esp32-moecat-app），目标：清零 master 既有 jest 基线失败，不更新 spec、不立需求。基线：`jest --runInBand` 645 passed / 9 failed / 15 skipped（nav.test AC-2、MoeCatNavIT IP-1③、DeviceApiIT ×3、theme.test AC-10/AC-12、MoeCatThemeIT IP-4①/IP-4⑤）；`tsc --noEmit` 35 错（device 域 status 夹具缺字段类 + MoeCatTabBar popToTop TS2339 + request.ts 转换断言 + DeviceDetailScreen 样式键 4 处）。

| # | 失败项 | 定性 | 处置 | 证据 |
| --- | --- | --- | --- | --- |
| 1 | nav.test AC-2 / MoeCatNavIT IP-1③（popToTop TypeError） | 真缺陷：实现偏离既有设计预期行为（「彻底隔离②：已聚焦 Tab 再点复位该 Tab 栈」） | `MoeCatTabBar.tsx` 改 `dispatch(StackActions.popToTop())`（栈级动作，POP_TO_TOP 由聚焦栈 StackRouter 兜底消费），registry/ScreenShell 冻结契约零改动 | routers 7.6.5 `CommonActions.js` 仅导出 goBack/navigate/navigateDeprecated/reset/setParams/replaceParams/preload（popToTop 仅属 StackActions，StackRouter.d.ts:116）；旧写法运行时抛 TypeError + tsc 同点位 TS2339 |
| 2 | DeviceApiIT AC4/AC5/AC9 ×3（镜像 list 断言少 status 字段） | 测试固化过期口径（夹具/断言漂移）：DeviceRecord 自 d98fcb8（2026-11-08 用户修复「接回设备在线态 status 字段」）起恒为 4 字段，机制单测已同步、仅本 IT 未随更 | PRESET 补 `status:'offline' as const`（sim 夹具 ServerDevice 不带 status → api.ts:53 归一化 offline）+ readMirror 返回型补 status + AC4/AC9 期望数组补 status:'offline'；断言 3→4 字段更严、未弱化 | commit d98fcb8；api.ts:53；DeviceApi.test.ts 既有断言 |
| 3 | theme.test AC-10 / MoeCatThemeIT IP-4①（fontSize 5→6 档） | 测试固化过期口径（断言冻结旧键集）：fontSize.header=19px 档由 ui.md §1.3 变更记录 20261111「二级页返回按钮视觉对齐原型」定稿新增；AC-10 冻结文本仅枚举语义色/渐变/字体族/圆角/间距，未含字号档数 | theme.test AC-10 期望键集补 'header'、用例名同步；MoeCatThemeIT IP-4① toHaveLength(5)→(6) + 补 toContain('header')（更严） | ui.md §1.3 变更记录（冻结契约）；values.ts:34 实际 6 键 |
| 4 | theme.test AC-12 / MoeCatThemeIT IP-4⑤（schema.ts/tokens.ts 色值字面量命中） | 轻度实现缺陷（文档注释漂移，随 a329929 20261111 返回按钮轮引入）：schema.ts backBtn.bg/border 两行 JSDoc 写死 rgba 字面量，机扫命中 | 注释改「取值唯一出处 values.ts backBtn.bg/border」指向取值表，删 rgba 字面量；不改类型与行为 | 契约：AC-10「机制文件不出现任何色值字面量」+ AC-12 机扫命中 0 + 2026-11-03 用户纠偏「schema 只定义键集不定义色值」；values.ts:42-43 已有取值 |

机器证据（2026-11-13，均在需求 worktree 内跑）：

- 逐项定向：nav.test + MoeCatNavIT 12/12（先红为基线 2 failed）；DeviceApiIT 6/6（基线 3 failed）；theme.test + MoeCatThemeIT 14/14（基线 4 failed）；nav 侧回归 6 套件 31/31（HeaderIT/HeaderBackIT/EntryIT/CrossTabPushIT/DeviceNavIT/DeviceNav）。
- 全量：`jest --runInBand` → **654 passed / 0 failed / 15 skipped**（110 套件 passed、3 skipped）——基线 9 failed 清零，零新增失败、零删用例、零断言弱化。
- `tsc --noEmit` → **28 错**（基线 35）：消除 7 处（MoeCatTabBar popToTop TS2339 ×1 + DeviceApiIT PRESET 入参 TS2345 ×6），其余 21 处为 master 既有基线（device 域 status 夹具缺字段类、request.ts TS2352、DeviceDetailScreen 样式键 TS2339 ×4），零新增。
- `eslint`（本轮全部 5 个改动文件定向）→ 0 错。
- 行尾纪律：本轮 5 个改动文件均以 LF 落盘/入库（仓库 blob 约定 LF；首版 popToTop 提交曾整文件 CRLF 入库，已 amend 归一为最小 diff）。

疑点登记（待 ④ 统一确认）：

1. **data-model.md §185 未随 20261111 变更同步**：字号行仍写「fontSize.caption/body/label/title/hero 5 档」，与 ui.md §1.3 变更记录「补 fontSize.header=19px 档」漂移——本轮按豁免口径不回改 spec（I-8.1 只恢复既有预期行为），归 ② SPEC 轮补台账同步。
2. **popToTop 修复的栈级动作口径**：`dispatch(StackActions.popToTop())` 自 tab 根派发、依赖「未被聚焦栈处理前由 tab 路由透传至聚焦子栈」的导航库行为（实测 nav.test/MoeCatNavIT/EntryIT/CrossTabPushIT 全绿佐证）；如需显式 target 语义（指定栈复位）留待 ④ 复核定夺，行为面与原「彻底隔离②」设计预期一致。
3. **tsc 基线余量 21 错**：device 域测试夹具缺 status 字段类（12 处、涉及 DeviceNavIT/MeScreen 等 9 文件）与 DeviceDetailScreen 样式键/request.ts 转换断言，均为 master 既有、不在本轮 9 项范围，未越权外扩修复；后续可另立小轮清账。

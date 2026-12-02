# 代码审核留档：moecat-me

> ④ 代码审核在本文件按需求 ID 分节评审；本节为 ③ IMPLEMENT 阶段 C 交付归档时的**证据快照**（任务→AC→证据，删 tasks 分节与 loop-state 前落盘），供 ④ 在合并后的主干上复核。

## 20261102_moecat-me 我的主页与设置支持子页

### 交付物清单

- 代码：`xiaozhi-esp32-mobile/src/moecat/me/{MeScreen,LangScreen,PrivacyScreen,HelpScreen,AboutScreen,i18n-entries}.tsx/ts`；`src/moecat/nav/registry.ts`（Privacy/Help/About 三行接线）；`src/moecat/assets/registry.entries.ts`（me.avatar/about.appIcon）；`src/assets/images/me/avatar.png`；`src/moecat/i18n/locales/{zh,en}.ts`（五域取值）
- 测试：`__tests__/me/{MeScreen,LangScreen,PrivacyScreen,HelpScreen,AboutScreen,static-scan}.test.tsx`（25 用例）；IT-1~IT-4 已回填 `integration-test.md`
- SPEC 增量：`data-model.md` DM-CHA-01（键集补登记）、`integration-test.md` 回填、tasks 已清（历史查 git）
- 分支：`xiaozhi-esp32-moecat-me`（worktree 交付后合并主干）

### AC 全量做差（12/12 覆盖，缺失/矛盾 0）

| AC | 兑现 | 证据（带号测试/扫描） |
|---|---|---|
| AC-1 | 头像卡 + 绑定态副标题（未绑定/插值两分支） | `__tests__/me/MeScreen.test.tsx` AC-1 ×2（sim push state 帧驱动设备分区） |
| AC-2 | 两分组卡 6 行 + 逐行 navigateTo + goBack 往返；未交付屏占位 | 同上 AC-2（Remind/DeviceInfo 占位骨架兑现） |
| AC-3 | 退出登录复用 signOut → 守卫回 LoginScreen、零上行 | 同上 AC-3（fetch spy 0、session.signedIn=false） |
| AC-4 | 语种单选 + setLanguage 切换 + 全应用同键同步 | `__tests__/me/LangScreen.test.tsx` AC-4 ×2（同树探针无半新半旧） |
| AC-5 | 同步开关 UI-only + 方言注记 | 同上 AC-5（语言分区不变、fetch 0） |
| AC-6 | 权限 5 行纯 UI + 数据与隐私 4 行 | `__tests__/me/PrivacyScreen.test.tsx` AC-6 ×4 |
| AC-7 | 手风琴 ≥5 + 反馈表单 UI-only | `__tests__/me/HelpScreen.test.tsx` AC-7 ×4 |
| AC-8 | 品牌区 + 信息 4 行 + 备案版权 | `__tests__/me/AboutScreen.test.tsx` AC-8 ×2 |
| AC-9 | 文案字面量 0 + 键集 zh/en 登记 | `__tests__/me/static-scan.test.ts`（COPY_LITERAL=0）+ ME_TEXT_KEYS 单点登记 |
| AC-10 | 色值字面量 0 + 资源缺项占位 | 同上（COLOR_LITERAL=0）+ `__tests__/moecat/assets.test.ts` |
| AC-11 | 设备入口行 → navigateToDeviceManagement ×1 → 分发 | `__tests__/me/MeScreen.test.tsx` AC-11 ×2（jest.spyOn 透传：调用数+真实路由双兑现） |
| AC-12 | 点击过程零上行零分区写 | 同上（writeSpy/fetchSpy 0） |
| SC-1 | 五屏可自动判定 | 单测 25 用例 + 静态扫描 + 网络桩断言，全绿 |

覆盖面统计：核对 AC 12 条、集成点 7 个（矩阵缺口 0、IT-1~IT-4 全部落地实跑通过）、设计要求（design.md §1~§5 + ui.md §1.1~§1.6）全覆盖、基线 MUST（工程 AGENTS.md，无跨工程 CB 条目——按 I-5 核对工程特有条款）0 违反。缺口四分类：missing 0 / partial 0 / contradicts 0 / **unrequested 2**（见下）。

### unrequested 登记（交 ④ 人工判定保留或删除）

1. **en.ts `privacy.permBle` 展示值 'BT'**（zh 冻结值「蓝牙」不变）：AC-34 静态扫描按 token 近似（`bluetooth` 字样）禁全 src/moecat，en 文案被迫缩写。若认为应改扫描粒度（剥离 locales/注释）则回 moecat-app 走需求。
2. **`__tests__/moecat/nav.test.tsx` / `placeholder.test.tsx` beforeEach 增 `__resetGuardsForTest()`**：MeScreen 引 `signOut` 契约（DEC-5）使 auth 守卫合法进入装配图，两套件的「无守卫壳」前提需显式隔离。机制测试文件改动超出本组件文件范围，属装配图变更的必要对账。

### 遗留疑点（实现裁决记录，供 ④ 复核）

- AC-1 副标题位置按冻结 AC-1/F-1 表放**头像卡**（原型 Me.dc.html 在「我的设备」行上，原型行位已被 F-6 增量改接分发 helper）——spec 为准，原型偏差已在设计份记录。
- `me.subtitleBound` 插值记法按 i18next 双花括号（`{{model}}`），data-model.md 已加 DM-CHA-01 澄清注。
- Help 提交按钮/注记文案按冻结键 `help.fbSubmit`=提交、`fbNote`=提交后我们会尽快处理（原型为「提交反馈」/「提交时会自动附带…」）。
- About 底部备案/版权按冻结短值（`about.icp`=备案号、`about.copyright`=版权）呈现。

### 继承自 master 的既有缺陷（非本需求引入，已留证）

- `src/moecat/nav/MoeCatTabBar.tsx:83` `CommonActions.popToTop` 运行时不存在 → `__tests__/moecat/nav.test.tsx` AC-2 与 `__tests__/it/MoeCatNavIT.test.tsx` IP-1③ 失败 + tsc 一条 TS2339。**主工作区（master）同验失败**，建议 ④ 单独立缺陷回流 moecat-shell/moecat-app。

### 反馈候选（I-4.6，已登记 specs/feedback/，待用户挑选）

- `FB-20261107-loop-state-naming`（loop-state.json 无点命名，规范文本滞后）
- 实现期新增候选见 `specs/feedback/20261108-*`（键集穷尽判据、AC-34 扫描与内容文案对账——若已落盘）

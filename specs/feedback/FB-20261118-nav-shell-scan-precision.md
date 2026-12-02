---
feedbackId: FB-20261118-nav-shell-scan-precision
deviationType: platform-concept
status: 待挑选
created: 2026-11-18
source: 20261117_device-switch-page ③ IMPLEMENT（阶段 B 全量验证）
---

# FB-20261118-nav-shell-scan-precision：外壳静态扫描助手的两类误判（注释块续行 / 程序化 goBack）

## 期望 vs 实际

- **期望**（扫描器自述契约，`__tests__/helpers/nav-shell-scan.ts` 头注 + AC-50）：判定对象是套外壳屏内容区的**自绘返回控件代码**；「注释不是控件」；机制层 `ScreenShell` 统一外壳屏不得自绘标题栏/返回控件。
- **实际**（修前）：
  1. 多行 JSX/JS 块注释（`/* … */`）的**续行**不被行首注释判定覆盖——注释正文里的「返回」字样被误记命中（master 上 `DeviceDetailScreen.tsx` 的注释续行即误报，MoeCatHeaderIT IT-13⑥ 在 master 常红）；
  2. **程序化导航**语句（保存/取消成功后的 `goBack();`）被当作「返回控件」命中——本需求注册成功流（AC-20/AC-21）与编辑页保存/取消（AC-27/AC-28）按设计必须编程式返回，新增 3 处误报。

## 根因归因

行级扫描器的两类精度缺陷，均与扫描器**自述契约**不符（非机制层 AC-50 契约本身缺陷；AC-50 约束的是「自绘返回控件」UI 触点，未变）：
- 注释剥离只做了行首定界判定，未做块剥离；
- goBack 代理把「编程式导航语句」与「返回控件触点（onPress 直绑 goBack / 自绘返回箭头）」混为一谈。

## 已采取的处置（本次需求内、待 ④ 复核）

`__tests__/helpers/nav-shell-scan.ts` 按**其自述契约**修正（AC-50 语义零放宽）：
① 先整块剥离注释再匹配（行号保留）；② goBack 命中收窄为「返回控件触点」形态（`onPress={goBack}` 直绑 / 自绘返回箭头路径字面量）；③「返回」文案命中保留。修正后 MoeCatHeaderIT 7/7 全绿（master 上该套件本有 1 例误报失败）。

## 回流落点建议（按 I-4.4 三层路由）

- **项目无关流程纪律 → 规范**：实现期改机制层**测试助手**（非生产契约）时，若属「让测试与既有冻结契约语义对齐」的精度修正，是否可凭「扫描器自述契约 + 修正说明入提交」直接落地、无需跨组件 SPEC 增量——建议在 implement skill「隔离验证门禁」或 moecat-app 相关条款补一条判据（现状规范未区分「机制契约放宽」与「测试助手精度修正」，本次按保守口径登记留证）。
- **单工程事实 → xiaozhi-esp32-mobile AGENTS.md/docs**：如采纳，可在 mobile 工程约定「`__tests__/helpers/` 下机制扫描助手变更须在提交说明注明『契约语义零放宽』判据」。

## 处置状态

- [x] 本次已按最小修正落地（MoeCatHeaderIT 修复至全绿，证据见交付提交）
- [ ] 待用户挑选：是否将上述判据沉淀进规范（挑选前本候选不自动回补、不自动删除）

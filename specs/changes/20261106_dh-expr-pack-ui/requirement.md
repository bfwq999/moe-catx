# 需求：表情主题包（数字人主题包预览与选择）

## 来源

Moe-Cat 设计稿 `moe-catx-20261019/moecat-app/design/project` 的「表情主题包」一组：

- `ExprPacks.dc.html`：主题包列表页
- `Expr.dc.html` / `ExprMint.dc.html` / `ExprSunset.dc.html` / `ExprNebula.dc.html`：各主题包的表情明细页

## 用户纠偏（2026-11-06）

> moecat 主题就是数字人，不是指移动端主题。每个数字人主题包，由多个表情组成的。移动端只是主题包预览和选择用的。

据此本需求**并入 `digital-human` 组件**（不另立组件）。设计稿的「表情主题包」即 digital-human 的**数字人主题包**在移动端的预览与选择界面；设备侧由数字人引擎（rig/v3）渲染多表情主题包，与既有 F-1/F-2/F-8 同源。

## 需求要点

- 主题包列表页（`ExprPacks`）：主题包集合由服务端 `index.json` 动态提供（数量以服务端实际登记为准，不硬编码、不预设；原型稿中的样例主题与样例数字仅为示意、不构成规格事实），展示封面、名称、状态角标、会员标记。
- 主题包明细页（`Expr`）：每套展示其 `expressions[]` 声明的表情（数量与 ID 以主题包实际为准；见 `digital-human/specify/data-model.md` §5），支持单表情**试看**、整套**应用**、选默认表情。
- 设备侧命令映射：
  - `preview_expression`（试看单表情）→ `human <expr>`（PlayByName，F-3）
  - `set_expression_pack`（应用整套）→ `human update <url>`（UpdateDigitalHumanTheme，F-8）
  - `set_expression`（应用/默认表情）→ `human <expr>`（播放 + 可选持久化默认）
- 服务端 `GET /xiaozhi/xiaozhi/list` 增补 `expressions` / `status` / `member_only` 字段。

## 验收（AC-86~94）

见 `digital-human/specify/spec.md` F-16：列表按服务端清单动态渲染且状态语义正确、进入明细渲染该包实际表情网格（含显示名与缩略图）、试看下发单表情播放指令、应用下发整包切换、`factory` 包不可卸载/`coming_soon` 包不可切换、移动端零硬编码主题与表情 ID、应用落库并回显 `is_default`（AC-92）、下载进度真实跟踪（AC-93）、打包工具链生成表情预览图（AC-94）。

## 澄清裁决（2026-11-06，`checklists.md` CHK-1~4 用户逐条拍板）

- CHK-1：做下载中进度——当前应用主题落库（`t_user_theme`）+ 设备 WS 上行进度上报（AC-92/93）。
- CHK-2：表情缩略图由 scripts 打包工具链生成 bin 时同步生成预览图；预览图不进设备 bin，仅供移动端预览（AC-94）。
- CHK-3：表情显示名由服务端返回（`expressions` 每项 `{id, name, icon}`）。
- CHK-4：不需要主题色——界面配色统一机制层令牌，不随包。

## 归属待裁决

与 `moecat-expr-watch` 组件登记的 `Expr` 屏为同一屏（Moe-Cat 外壳内「表情库」入口所达）。本增量归属 `digital-human` 承载其预览/选择语义；与 `moecat-expr-watch` 的重叠边界待用户在 SPEC 设计出口卡点裁决。

# 需求规格：配网四屏按原型对齐（Pair1~4）

## 0. 需求元信息
- 变更来源：用户 2026-12-03「按原型有 4 步的 Pair1.dc.html~Pair4.dc.html」+ 裁定「配网屏对齐，device 这只是一个入口」；方案预览（逐屏差距清单）后用户回「1」选全量对齐。
- 类型：修改已有（对 `20261202_ble-provisioning` 已交付未合并特性的验收对齐）
- 关联需求：20261202_ble-provisioning（主体）、20261202_device-info-align（device 屏入口，本需求不做、留待后续）
- 影响的聚合根 specs 清单：`specs/specs/moecat-pairing`（修改）+ `moecat-home` 旁路登记（入口接线）
- 状态：进行中
- 分支/变更：需求分支 `xiaozhi-esp32-pair-align`（worktree `/home/leiyf/esp/xiaozhi-esp32-pair-align`，从 master 14c514a5）

## 1. 原始需求
- 用户原话：「home\leiyf\esp\moe-catx-20261019\moecat-app\design\project 按原型有4步的Pair1.dc.html-Pair4.dc.html」；澄清「配网屏对齐，device这只是一个入口呀？」；方案预览后回「1」（全量对齐一批做完）。
- 原型定位：`design/project/Pair1~4.dc.html`（搜索设备 / 连接 Wi-Fi / 正在连接 / 绑定成功）。
- 范围裁定：已裁定豁免项**不回改**——「记住网络」复选取消（F-CHA-02）、Pair4 目的地为注册屏（AC-14）、固件/电量「—」占位（CHK-3）、内部广播名过滤显示友好名（CHK-4）、Pair3 收到事实自动进 Pair4（AC-6 语义）。device 屏「+」入口接线不在本需求范围。

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| moecat-pairing | Pair1~4 四屏界面与配网会话类型 | 界面对齐 | 中 | 步骤条/动画/控件形态/文案/会话 ssid 字段；协议链路（BluFi 帧/握手/阶段事件）零改动 |
| moecat-home | 首页添加设备入口 + OfflineForm 重新配网去向 | 旁路登记 | 低 | 两入口 → Pair1；修复 OfflineForm 直跳 Pair2 绕过会话建立的反向偏差 |
| xiaozhi-esp32-server / embedded2 | 无 | 零改动 | 无 | 协议按标准 BluFi 已实现，固件零改动（INV-4） |

## 3. 未知项与假设
- U-1 2.4GHz 校验采用 SSID 名称含 5G 关键词的启发式判定（真实频段需连接后由设备上报）；验证方式：AC-18 断言。
- U-2 脉冲动画用 RN Animated 双环实现替代原型 CSS 动画；中央设备图以 SVG 复刻（配网域无登记位图资源）；验证方式：AC-17 渲染断言。
- U-3 Pair2 SSID「选择按钮」展开后同时提供手填输入与设备扫描 Wi-Fi 列表（api.scanWifi 新签名）；无扫描结果时仅手填；验证方式：AC-18 断言。

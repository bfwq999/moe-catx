# 20261102_moecat-pairing — 配网绑定流程与设备信息

> 原始需求留档：一次性落盘，不随 loop 改写。实现与偏差见同目录报告 `20261102_moecat-pairing_report.md`；
> 组件现状见 `specs/specs/moecat-app/specify/`。**依赖 `20261102_moecat-shell`；入口来自 `moecat-home`（添加设备）与 `moecat-me`（我的设备）。**

## 范围（对应预览屏）

迁移预览配网向导 `Pair1.dc.html`（搜索设备）→ `Pair2.dc.html`（连接 Wi-Fi）→ `Pair3.dc.html`（连接中）→ `Pair4.dc.html`（绑定成功），
及设备信息页 `DeviceInfo.dc.html`（我的设备 · 固件升级）。

## REQ

- **REQ-1**：4 步配网向导 UI，带顶部步骤进度条（第 n 步 / 共 3~4 步），步骤间可前进 / 返回。
- **REQ-2**：Pair1 搜索设备：脉冲动画 + 步骤说明（通电 / 开机 / 进入配对模式）+ 设备发现列表（模拟）+ 重新搜索。
- **REQ-3**：Pair2 连接 Wi-Fi：SSID / 密码输入（仅 2.4GHz 提示）、发 `{"cmd":"wifi_config","v":{ssid,pwd}}`（模拟）。
- **REQ-4**：Pair3 连接中 / Pair4 绑定成功：状态动画与成功页，绑定发 `{"cmd":"bind","v":{uid,token}}`（模拟）。
- **REQ-5**：DeviceInfo 设备信息页：型号 / MCU / 固件版本 / MAC 展示（`{"cmd":"get_info"}` → `{"evt":"info",...}`，模拟）与 OTA 升级入口（`{"cmd":"ota","v":{url,ver}}`，模拟）。

## 边界

- **本期纯模拟**：不做真实 BLE 扫描 / 连接 / GATT 读写、不做真实 Wi-Fi 配网与下载；真实 BLE/Wi-Fi 传输层是独立大项（需 `react-native-ble-plx` 等原生依赖），**另立需求**，不在本 change。
- 蓝牙名称过滤 `Moe-Cat X`、GATT 服务/特征 UUID 等待固件确认项，在本 change 仅作为 UI 占位 / 常量预留。

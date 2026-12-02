# 原始需求：设备时区设置（20261114_device-timezone）

## 原始诉求（用户原话）

> 钟表时间不对了，在移动端 的"我的"页签增加一个时区设置。

## 现场与根因（2026-11-14 探查结论）

- 现场：QEMU 表盘显示 `12:47 周五 11/13`，实际应为北京时间 `20:47`——差 **8 小时（UTC）**。
- 根因链路（固件 `main/clock/clock_app.cc` + 闹钟 `main/alarm/alarm_app.cc`）：
  1. 固件 SNTP 校时写入的是 **UTC 墙钟**（新工程 `clock_app.cc:309-312` 直写 UTC）；
  2. 服务端闹钟下发的 `server_now_epoch_ms` 也是 UTC epoch（`alarm_app.cc:425`）；
  3. 表盘用 `localtime_r()` 渲染（`clock_app.cc:449-451`），但**全工程零时区机制**——未设 `TZ` 环境变量，`localtime_r` 按 UTC 分解，故差 8 小时。
- 既有 OTA 配置已带 `timezone_offset`（默认 8），但固件未消费、未落设备端时区设置通道。

## 需求范围（经方案 A 拍板 + 推荐口径裁定）

1. **移动端（moecat-me）**：「我的」页签「设备与个性化」分组新增「时区设置」入口行，点进新增 `Timezone` 子页；选预设时区后经统一请求封装**真实上送**服务端（首次打破 moecat-me `INV-1` 零上行边界）。
2. **服务端（clock-theme server 份）**：`t_devices` 新增 `timezone_offset` 列（分钟，东为正，默认 480＝+8）；新增移动端 HTTP 端点保存；保存后立即经 MCP 工具下发在线设备，设备每次上线由服务端补发（仿闹钟 sync）。
3. **设备端（clock-theme embedded2 份）**：新增 `self.device.set_timezone` MCP 工具（user_only），回调内 `setenv("TZ", …)` + `tzset()` + NVS 持久化（重启保持）；SNTP 校时与闹钟校正后均按该时区渲染；出厂默认 `UTC-8`（对齐 OTA 默认值）。

## 时区取值口径（推荐，用户采）

- **UTC 偏移 + 常见预设**：移动端给出常见偏移预设（含城市示例），值为"东为正分钟数"；固件用 newlib `TZ` 字符串（`UTC<inverted-sign><hh>[:<mm>]`）零 tzdata 依赖，不支持夏令时。

## 归属维度（推荐，用户采）

- **按设备**：时区存 `t_devices.timezone_offset`（设备级，仿音量/亮度/氛围灯口径），随默认设备设置。

## 出厂默认（推荐，用户采）

- 服务端默认 `timezone_offset=480`、固件 `TZ=UTC-8` 兜底。

## 下发时机（推荐，用户采）

- 保存后立即经 MCP 下发在线设备 + 设备每次上线由服务端补发。

## 不在本需求范围

- 夏令时自动切换、IANA 名称与 tzdata 内嵌、按用户（全局）时区、设备端 12 小时制（已登记升级条件）。

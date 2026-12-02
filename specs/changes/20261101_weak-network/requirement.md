# 20261101_weak-network — 弱网（WiFi 已连上但信号差）下取址可用性修复

> 原始需求留档：一次性落盘，不随 loop 改写。实现与偏差见同目录报告
> `20261101_weak-network_report.md`；组件现状见 `specs/specs/ota/specify/`、`specs/specs/framework/specify/`。

## 背景（真机现场）

MOE 板真机日志（已连上 WiFi、已拿到 IP，但所在位置信号不好）：

```
I ota: 调用 ota 接口：POST http://192.168.1.3:8003/xiaozhi/ota/?version=...&mac=...
I HttpClient: Established new connection to 192.168.1.3:8003 protocol=http cost=30
D HttpClient: HTTP request headers: ... Connection: keep-alive
E HttpClient: Wait for HTTP content receive timeout
E HttpClient: Cannot read all data: Connection timed out (timeout)
I ota: ota 响应长度 0 字节
W ota: ota 响应未含 websocket 地址
W ota: 第 2 次取址失败，2000 ms 后重试（退避上限 30000 ms）
```

现象：TCP 已连上、请求已发出，**响应体迟迟不到**；固定 10s 超时被击穿后按退避重试，
每轮仍以同样节奏失败 —— 设备长期取不到 WebSocket 地址，进不了可用态。

## 老工程（xiaozhi-esp32-embedded）的处置经验（对照结论）

| 处置 | 老工程 | 本工程（改动前） |
| --- | --- | --- |
| 请求超时 | HTTP 客户端默认 30s，OTA 未覆盖（宽松） | OTA 固定 10s（偏紧，弱网必被击穿） |
| 弱信号感知 | 无 RSSI 阈值判定（RSSI 仅用于显示与上报） | 同老工程，且 OTA 层连 RSSI 都取不到 |
| WiFi 省电 | 联网 / OTA / 建链期间 `SetPowerSaveLevel(PERFORMANCE)` → `WIFI_PS_NONE` | **完全没有**（沿用 IDF 默认 Modem-sleep） |
| 退避重试 | 应用层 10 次、10s 起翻倍 | OTA 层 1s 起翻倍、30s 封顶（已有） |

结论：老工程并非靠「感知弱信号」取胜，而是靠 **连接层容错 + 取址层退避重试 + 长连接自愈 +
关闭 WiFi 省电** 四层叠加硬扛。本工程已有退避重试与长连接重连，但**缺「关闭 WiFi 省电」、
缺「按信号强度分档的超时」**——正是弱网下失败率最高的两项。

## REQ

- **REQ-1**：框架须提供**板级无关**的弱网判定口径（纯逻辑、可 host 单测）：RSSI 分档
  （阈值 -75dBm，未知 0 不判弱）+ 按信号强度分档选择请求超时的函数。
- **REQ-2**：网络设备抽象须能取到当前无线链路信号强度（`NetworkDevice::GetRssi()`，
  默认返回未知），由 WiFi 板级覆写；直连设备（以太网 / 4G / QEMU）零改动。
- **REQ-3**：WiFi 板级在联网 / 配网期间须**关闭 WiFi 省电**（`WIFI_PS_NONE`，性能模式），
  对齐老工程 `PowerSaveLevel::PERFORMANCE` 处置。
- **REQ-4**：OTA 取址的请求超时须**按当前信号强度分档**：弱信号放宽（给 TCP 重传留时间），
  信号转好后自动收回基础档；每轮重试须现取信号强度。
- **REQ-5**：分档口径须有**自动化回归锁**（host 用例），防止阈值被改坏。
- **REQ-6**：弱网相关行为须**可观测**：日志输出 RSSI 与实际生效的超时档位。

## 边界

- 不改 OTA 取址的协议语义、请求头、WS 装配流程与退避重试节奏（REQ-11 口径不变）。
- 不改服务端（`xiaozhi-esp32-server`）与网络协议。
- 不引入「RSSI 过低即断链重连 / 换 AP」策略：老工程亦无此能力，且主动断链会被框架配网服务
  判为链路断开（可能误入配网态），风险大于收益；本轮只做「省电关闭 + 超时分档 + 观测」。
- 不改 WiFi 板级已有的连接失败判定与重连策略（仍归框架配网服务）。

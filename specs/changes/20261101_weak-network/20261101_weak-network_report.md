# 完成报告：20261101_weak-network 弱网（WiFi 已连上但信号差）下取址可用性修复

> 逐轮追加不覆盖。需求原文见同目录 `requirement.md`；组件现状见
> `specs/specs/ota/specify/`、`specs/specs/framework/specify/`。

## 第 1 轮 · 2026-11-01（implement + 验证）

- **落盘清单**：
  - `specs/changes/20261101_weak-network/requirement.md`（REQ-1~6）
  - `specs/changes/20261101_weak-network/20261101_weak-network_report.md`（本文件）
  - `specs/changes/changes.md`（索引行）
  - `xiaozhi-esp32-embedded2/docs/device.md`（§7 弱网口径：框架口径 / 设备取数 / 板级义务 / 应用用法）

- **代码落点**（子工程 `xiaozhi-esp32-embedded2`）：
  - `components/framework/device/network_quality.h`（**新增**）：板级无关弱网口径纯逻辑——
    `kWeakSignalRssiDbm`（-75）、`kRssiUnknown`（0）、`IsWeakSignal()`、
    `ResolveRequestTimeoutMs()`（零 ESP 依赖，可 host 单测）。
  - `components/framework/device/network.h`：`NetworkDevice` 新增 `GetRssi()`（默认
    `framework::kRssiUnknown`），并 include 弱网口径头（REQ-1/REQ-2）。
  - `components/board_moe/moe_network.cc` + `include/moe_devices.h`：新增
    `DisableWifiPowerSave()`（`esp_wifi_set_ps(WIFI_PS_NONE)`，STA 起链与配网热点起链后各调一次）
    与 `GetRssi()`（`esp_wifi_sta_get_ap_info`，未连接返回未知）（REQ-2/REQ-3）。
  - `components/board_waveshare_amoled_175c/waveshare_network.cc` + `include/waveshare_devices.h`：
    同款改动（两板同构，REQ-2/REQ-3）。
  - `main/ota/ota_service.cc` + `include/ota_service.h`：取址超时由固定 10s 改为**按信号强度分档**
    （弱信号 ≤ -75dBm → 20s，其余 → 10s）；`OtaService::GetRssi()` 现取板级 RSSI，
    每轮重试现取（网络转好自动收回基础档）；日志输出 RSSI 与生效超时档位（REQ-4/REQ-6）。
  - 测试：`test/network/test_network_quality.cc` + `test/network/CMakeLists.txt`
    （弱信号判定边界、未知值不误放宽、超时分档，REQ-5）。

- **验证证据**：
  - host 单测：`test/network` 独立工程 configure + build + ctest **1/1 PASS**
    （`ctest --test-dir build/host_tests/network --output-on-failure`）。
  - 构建：`idf.py build`（默认板 moe）**PASS**，`embedded2.bin` 0x1feed0，app 分区余量 49%；
    `XIAOZHI_BOARD=waveshare_amoled_175c idf.py -B /tmp/build_175c build` **PASS**
    （0x1fe550，余量 49%）—— 两块 WiFi 板均编译通过。
  - 目标端复核：**未执行**（本环境无真机，烧录后需用户侧复核取址成功率）——不伪造 PASS。

- **偏差与遗留**：
  - 本轮**未**引入「RSSI 过低即断链重连 / 换更强 AP」：老工程亦无此能力，且主动断链会被框架
    配网服务判为链路断开（可能误入配网态），风险大于收益。如真机复跑后仍失败，再单独立项
    （候选：同 SSID 多 AP 择优切换）。
  - 老工程「每次失败多等 10s 收尾」的 `EspTcp: Failed to wait for receive task exit` 现象在
    本工程同样存在（esp-ml307 组件内），会拖慢弱网下的重试节奏（每轮多约 10s）；
    本轮未动第三方传输组件，如需提速另立项。
  - 弱信号档超时取 20s（老工程默认 30s 的一半量级），留有重传余量又不至于过慢；若真机仍超时，
    可上调该常量（单一收敛点）。

- **VERIFY 判定**：host 与构建侧 **PASS**；真机运行级 **SKIPPED（环境不可达）**——
  目标端「弱网下取址成功率」需用户烧录后复核。

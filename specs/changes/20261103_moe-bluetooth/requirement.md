# MOE 蓝牙配网能力（board-moe · BLE BluFi）需求台账

> 需求 ID：`20261103_moe-bluetooth`
> 创建时间：2026-11-03
> 状态：implementing（设计已定，进入实现）
> 涉及子工程：xiaozhi-esp32-embedded2
> 组件设计份：`specs/specs/board-moe/specify/xiaozhi-esp32-embedded2-api.md` §7（F-9 设计节）

## 背景 / 目标

MOE-CAT XD（board_moe）当前已具备 **Wi-Fi SoftAP 配网**（配置热点 + 配置页，见组件 F-7/D6）。但在无屏幕/无键盘的桌宠形态下，手机经蓝牙下发 WiFi 凭据是更顺手的配网方式，且是 xiaoZhi 标准固件（原 `xiaozhi-esp32` 的 `blufi.cpp`）的既有能力。

本批为 board_moe **新增 BLE 配网能力**，采用 **Espressif BluFi 协议**（标准、与小智 App 互通），作为 SoftAP 配网的**并列可选传输方式**：进入配网态时 SoftAP 热点与 BLE 广播同时开启，用户任选其一下发凭据，两条路径共用同一凭据保存与 STA 连接出口。

### 关键事实（调研结论）

- 本地 IDF 为 **v6.0.2**（`/home/leiyf/.espressif/v6.0.2/esp-idf`），**完整含 `esp_blufi` 组件**：NimBLE 路径实现位于 `components/bt/common/btc/profile/esp/blufi/nimble_host/esp_blufi.c`，API 头 `components/bt/common/api/include/api/esp_blufi_api.h`，Kconfig 开关为 `BT_NIMBLE_BLUFI_ENABLE`。
- 参考工程 `/home/leiyf/esp/moe-catx-20261019/xiaozhi-esp32/`（IDF v6.x）已提供标准 BluFi 实现 `main/boards/common/blufi.cpp` + `blufi.h`，蓝牙设备名 `Xiaozhi-Blufi`，安全握手为 ffdhe3072 + SHA-256 + AES-CTR（PSA Crypto）。**本批移植该实现到 board_moe**，凭据落地适配到 embedded2 的 `framework::Provision`。
- 本工程 framework 已上提配网服务（`framework::ProvisionService`），凭据保存接口 `framework::Provision::SaveWifiCredential(ssid, password)`、STA 连接经 `NetworkDevice::ConnectWifi()`（见 `framework/provision/provision_service.cc` 与 `framework/state/include/provision.h`）。

## 范围

- **在范围内**：
  - `components/framework/device/network.h`：新增 BLE 配网能力虚函数（基类默认「不支持」）。
  - `components/framework/provision/provision_service.cc`：`Enter()/Exit()` 在 SoftAP 之外并列启动/停止 BLE 配网。
  - `components/board_moe/`：新增 `moe_bluetooth.cc` + `moe_bluetooth.h`（移植标准 BluFi，NimBLE 路径），`WifiNetworkDevice` 覆写 BLE 虚函数并接管 BluFi 启停；凭据落地改为 `framework::Provision::SaveWifiCredential` + `net->ConnectWifi()`。
  - `components/board_moe/CMakeLists.txt` + `sdkconfig.defaults`：蓝牙组件依赖与编译开关。
- **不在范围内**：
  - framework 机制与其它板型（board_qemu / board_waveshare）不改动其配网行为（仅新增「可选能力」接口，默认 false）。
  - 蓝牙音频（A2DP）/ 蓝牙串口等非配网用途。
  - 与小智 App 的互操作实机验证（归运行级，本批仅结构/构建级保证）。

## 需求条目（REQ-BT-n）

- **REQ-BT-1（能力抽象，framework 板级无关）**：`NetworkDevice` 新增 `SupportsBleProvisioning()`（默认 false）、`StartBleProvisioning()` / `StopBleProvisioning()`（默认 `ESP_ERR_NOT_SUPPORTED`）。基类不引入任何蓝牙依赖，保持板级无关（承 REQ-8 / 分层契约）。
- **REQ-BT-2（并列启动，framework 配网服务）**：`ProvisionService::Enter()` 在 `net->StartConfigAp()` 成功后，若 `net->SupportsBleProvisioning()` 为真则调 `net->StartBleProvisioning()`；`Exit()` 在 `StopConfigAp()` 旁调 `net->StopBleProvisioning()`。SoftAP 与 BLE 并行开启、共用同一出口（kNetworkUp → kProvisionOk），对现有自愈逻辑（REQ-22）零侵入。
- **REQ-BT-3（板级 BluFi 实现，board_moe）**：在 `components/board_moe/` 内新增 `moe_bluetooth.cc/.h`，移植参考工程标准 BluFi（NimBLE 路径）：BT 控制器(BLE) 初始化、NimBLE host 任务、`esp_blufi_profile_init`、广播 `Xiaozhi-Blufi`、安全握手（ffdhe3072+SHA256+AES-CTR）、GATT（esp_blufi 组件标准服务）。蓝牙细节全封装在板级组件内，对上仅经 `NetworkDevice` 接口。
- **REQ-BT-4（凭据落地适配，board_moe）**：BLE 收到 `ESP_BLUFI_EVENT_RECV_STA_SSID/PASSWD` 存入本地 `wifi_config_t`；`ESP_BLUFI_EVENT_REQ_CONNECT_TO_AP` 处理中，将 `SsidManager::AddSsid` 替换为 `framework::Provision::SaveWifiCredential(ssid, password)`，将 `WifiManager::StartStation()` 替换为 `net->ConnectWifi()`（net 指向自身 `WifiNetworkDevice`）；WiFi 扫描回传（`esp_blufi_send_wifi_list`）复用 `esp_wifi_scan_*` API（board_moe 已 init esp_wifi）。移除对参考工程 `wifi_manager.h` / `ssid_manager.h` 的依赖。
- **REQ-BT-5（构建开关，board_moe）**：`CMakeLists.txt` 的 `REQUIRES` 加入 `bt`、`nimble`、`esp_timer`（及 esp-wifi 已由现工程引入）；`sdkconfig.defaults` 追加 `CONFIG_BT_ENABLED=y`、`CONFIG_BT_NIMBLE_ENABLED=y`、`CONFIG_BTDM_CTRL_MODE_BLE_ONLY=y`、`CONFIG_BT_NIMBLE_BLUFI_ENABLE=y`。已存在的 `sdkconfig_moe` 需手工同步上述项（IDF「已有值优先于 defaults」规则）。
- **REQ-BT-6（框架无关性与回归）**：本批对 `components/framework/**` 的改动仅限 `network.h` 接口扩展与 `provision_service.cc` 的并列调用，不引入蓝牙头；未选中 moe 板时（qemu / waveshare）因基类默认 false，配网行为完全不变。

## 验收标准（AC-BT-n）

- **AC-BT-1（绑 REQ-BT-1/5）**：以 `BOARD=moe` 构建，链接进 `bt`/`nimble` 组件，`sdkconfig` 含 `CONFIG_BT_ENABLED=y` 与 `CONFIG_BT_NIMBLE_BLUFI_ENABLE=y`。〔构建日志 + sdkconfig 审查〕
- **AC-BT-2（绑 REQ-BT-2）**：无凭据启动进入配网态（kProvisioning）时，除 SoftAP 热点外，BLE 以 `Xiaozhi-Blufi` 名广播开启；离开配网态时 BLE 停止并回收资源。〔代码审查：`ProvisionService::Enter/Exit` 新增并列调用 + `moe_bluetooth` 广播逻辑〕
- **AC-BT-3（绑 REQ-BT-3）**：BLE 连接后完整安全握手（ffdhe3072）成功，App 可经标准 BluFi 服务下发 SSID/密码/BSSID。〔代码审查：移植的 `_dh_negotiate_data_handler` / AES 加解密未被裁剪〕
- **AC-BT-4（绑 REQ-BT-4）**：收到 `ESP_BLUFI_EVENT_REQ_CONNECT_TO_AP` 后，`framework::Provision` 持久化凭据（`wifi_cred=1` + ssid + pass）且触发 STA 连接（`net->ConnectWifi()`），与 SoftAP 配置页保存凭据走同一出口。〔代码审查：凭据落地替换为 `Provision::SaveWifiCredential`〕
- **AC-BT-5（绑 REQ-BT-2/4）**：STA 连接成功（kNetworkUp）→ 配网成功出口（kProvisionOk）→ 状态机退出配网 → `ProvisionService::Exit` 调 `StopBleProvisioning` 回收 BLE。〔代码审查：出口事件链不变〕
- **AC-BT-6（绑 REQ-BT-1/6）**：`framework/**` 不 `#include` 任何蓝牙头；`network.h` 仅新增虚函数声明；未选中 moe（qemu 回归）时构建与配网行为不变。〔include 面扫描 + git diff 范围〕
- **AC-BT-7（绑 REQ-BT-5）**：板级组件 `REQUIRES` 含 `bt`/`nimble`；`sdkconfig.defaults` 四项蓝牙开关齐备。〔文件审查〕

> 技术实现设计（framework 接口扩展 / BluFi 移植 / 构建开关 / 集成点）见组件设计份 `specify/xiaozhi-esp32-embedded2-api.md` 的 **§7 F-9 设计节**；需求份仅承载行为描述与验收，实现符号单点真源在代码与设计份。



## 变更记录

- 2026-11-03：初版（设计 + 实现）。调研确认本地 IDF v6.0.2 含 esp_blufi 组件，确定复用标准 BluFi 而非自建 NimBLE GATT；凭据落地对齐 embedded2 的 `framework::Provision` 接口。

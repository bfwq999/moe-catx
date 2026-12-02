# 20261109_device-http-auth · 设备端 HTTP 统一授权（方案 A）

## 需求元信息

- **需求 ID**：20261109_device-http-auth
- **提出时间**：2026-11-09
- **提出人**：用户（ray）
- **类型**：新需求（设备端 HTTP 授权能力 + 服务端设备凭证分支）
- **影响的聚合根**：`framework`（主，用户指定 spec 落点）、`moecat-auth`（服务端鉴权中间件设备凭证分支）、`clock-theme`（today/download 路由凭证语义 + 401 修复收益）、`ota`（setToken 消费点）
- **需求分支**：`xiaozhi-esp32-framework`（git worktree：`/home/leiyf/esp/xiaozhi-esp32.tag/xiaozhi-esp32-framework`）
- **执行口径**：用户指令「写好 spec 后直接进入实现阶段」——CHK/DEC 按条目内 AI 推荐答案裁定留痕（见 framework `specify/checklists.md` 本需求分节），契约冻结后直进 ③ IMPLEMENT 连续自主执行段。

## 原始需求（对话原文摘录）

> 将接口分成两类，一类是从移动端过来的，一类是从设备端过来的。从移动端过来的有 authorization，那么从设备端过来的要怎么管理授权？

> 使用方案A。将 spec 落地到 framework 中，提供封装 http 请求工具，http 请求中自动增加 token 头，http 提供 setToken 和 getToken 方法，将 token 存到 nvs 中，在 ota 请求后，调用 setToken，setToken 将 token 存到 nvs 中，websocket 也从这读取 token。

### 背景事实（排查结论，2026-11-09）

- QEMU 设备钟面日更拉取 `GET /xiaozhi/clock/today` 返回 **401**（`clock_updater: 服务端未给出今日主题`）：该路由不在服务端鉴权豁免清单，而固件 `clock_updater` 发请求**不带任何凭证**（HTTP 门面无 token 通道，`Device-Id` 头仅 WS 握手会带）。
- 系统已有四条授权通道：① 移动端→HTTP：用户 JWT Bearer；② 设备端→WS：OTA 下发 HMAC 设备 token（`AuthManager` HMAC-SHA256，`websocket.token`）；③ 设备端→HTTP：**口径从未统一定义**（`allow_device_id_only` 只查头非空；sleep 先例带 user_token）；④ 豁免白名单。
- 方案对比（A 设备 token 统一 Bearer / B 沿用 user_token / C Device-Id 硬化 / D HMAC 请求签名）：用户拍板 **方案 A**——复用既有 WS 设备 token，扩展到 HTTP 通道；D 因威胁模型不匹配（保护低价值公开资源 + 明文 HTTP 下边际收益低 + 无每设备密钥基础设施）被否，TLS 列后续候选。

## 业务影响面

- **固件（embedded2）**：框架新增设备凭证单点与 HTTP 自动鉴权封装；OTA 解析后落 token；WS 改同源取 token；clock/dh/sleep/ota 等 HTTP 消费方自动获得凭证注入（业务侧零改动即修复 clock today 401）。
- **服务端（xiaozhi-esp32-server）**：鉴权中间件新增设备 token 校验分支（复用 `AuthManager`，Device-Id 一致性）；`clock/today` 等设备路由在设备身份下按绑定关系解析归属用户。
- **零影响**：移动端 JWT 链路、豁免清单、sleep 既有 user_token 链路、MQTT 网关下发路径、数字人 SP-CHA-29 豁免三路由。

## 未知项与假设（U-n）

- **U-1**：`AuthManager.verify_token` 需要 client_id 与 device_id 双参；HTTP 请求侧 client_id 取值假设与 WS 握手同源（设备 MAC）。实现期对齐代码核实。
- **U-2**：QEMU 端到端验证需把设备 OTA 指向本地 stub 服务（5590 段端口），sdkconfig 覆盖方式实现期确定；不可行则 AC-96 如实登记缺口与升级条件，不伪造 PASS。

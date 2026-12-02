# data-model.md — transport 数据模型（线上契约与内存态 · 无数据库）

> 单点真源：本文件承载 transport 组件的**数据结构与线上契约**（字节/字段级）。需求判据见 `./spec.md`（F/AC），接口与调用契约见 `embedded2-api.md` / `xiaozhi-esp32-server-api.md`，命令见 `quickstart.md`。
>
> **持久化声明**：本组件**无数据库、无 NVS、无构建期配置项**（REQ-6 明确不读 NVS）——全部状态为进程内内存态（§5）；连接参数（url/token）由装配方取得后经真实层注入，不在本组件承载（websocket2/ota 契约）。

## 1. 上行文本信封（F-3，REQ-8）

固定三字段、顺序固定：

```json
{"session_id":"<sid>","type":"<type>","payload":<payload_json>}
```

| 字段 | 规则 |
| --- | --- |
| `session_id` | 通道统一持有（服务端协商响应落值，见 §4）；**未协商时为空串** `""`（服务端按新会话处理，沿用既有口径）；写入信封时做最小 JSON 转义（`"` `\` 控制字符） |
| `type` | 调用方给出；同样最小转义（`a"b` → `"a\"b"`） |
| `payload` | 调用方给出的**合法 JSON 文本**（对象/数组/标量），原样嵌入、**不二次转义**（嵌套对象/中文逐字节保留）；合法性由调用方保证 |

实现真源：`framework/message` 的 `BuildEnvelope(session_id, type, payload_json)`（纯逻辑、零 ESP 依赖）。

## 2. 下行文本双模解析（F-3，REQ-9）

| 输入形态 | 解析产物（`IncomingMessage{type, payload}`） |
| --- | --- |
| 新格式 `{"type":"x","payload":{...}}` | `type=="x"`；payload 为载荷原始 JSON 文本——键定位后跳空白，首字符 `{`/`[` 做**括号配对**完整提取（字符串内括号正确处理）；`"` 读到闭引号；其余（数字/true/false/null）读到值终止符（`,` `}` `]` 空白 EOF） |
| 旧平铺 `{"type":"x","state":"y",...}`（无 payload 键） | `type=="x"`；payload = **整条消息文本**（字段不丢，兼容既有服务端） |
| 空格变体 `{"type": "x"}` | 容忍冒号/值两侧空格与制表符，正常提取 |
| 非对象 / type 缺失且无 payload | 解析失败（返回 false），安全忽略不崩溃 |

## 3. 下行语音帧格式（F-5，REQ-14/REQ-16；跨子工程契约）

### 3.1 v3 帧头（启用带类型头的当前格式，4 字节头 + 净荷）

| 偏移 | 长度 | 字段 | 语义 |
| --- | --- | --- | --- |
| 0 | 1B | `type` | 既有语义不变：0=OPUS，1=JSON |
| 1 | 1B | `route_id` | **原 reserved 改承载**；0=默认路由（等价既有单一消费者），1..255 由监听方注册声明 |
| 2 | 2B | `payload_size` | 网络序（big-endian，`ntohs` 口径） |
| 4 | N | `payload` | Opus 帧 |

### 3.2 v2 帧头（16 字节头，既有结构）

`route_id` 承载于其 4 字节 `reserved` 的**低位字节**（偏移 7），与 v3 语义对齐；其余字段既有语义不变。

### 3.3 裸流（kRaw）

无帧头，整包即 Opus 净荷，等效 `route_id=0` 交付默认路由。

### 3.4 版本协商与启用门控（唯一判定依据）

- 设备端帧格式枚举：`AudioFrameVersion { kRaw, kV2, kV3 }`，**默认 kRaw**；仅当协商响应中路由能力声明为 **布尔字面量 true** 时置 kV3（修复轮口径，AC-28；数值/字符串形态、缺失、显式 false 一律不启用——曾有缺陷把数值意图误判为启用，帧头被当音频解码产生噪声）。
- 服务端侧对称门控：连接上下文 `audio_route_enabled` 仅在 hello 受理时置真，之后发送才带 v3 帧头；否则恒裸流（单侧升级不断联）。
- **禁止**凭长度/首字节猜测格式（spec 组件契约不变量）。

### 3.5 交付形态（偏差 D4 留档）

通道分发给监听者的是**整帧字节 + `route_id`**（非剥头净荷）——协议层按协商版本自行解封 v2/v3/裸流；通道 `ParseAudioFrame` 仅用于提取 route 与校验完整性（长度不足/非音频类型直接丢弃）。`AudioFrameView.payload` 暂不用于交付。

## 4. 协商（hello）报文契约（F-6，REQ-19/REQ-21）

### 4.1 上行协商 payload（经 §1 信封封装；样例基线 `../artifacts/hello-envelope-example.json`）

| 键 | 类型 | 来源 | 备注 |
| --- | --- | --- | --- |
| `version` | int | 通道自持协商配置（注入） | 协议版本，默认 1 |
| `features` | object | 能力声明 provider 注入 | 如 `{"mcp":true,"aec":false}`；缺席即不带 |
| `transport` | string | **通道组包固定写入** | 现状恒为 `"websocket"`（硬编码观察项，见 embedded2-api 偏差记录观察段） |
| `audio_params` | object | 通道自持协商配置 | `{format:"opus", sample_rate, channels, frame_duration}`——hello 契约字段，AC-12 白名单豁免 |
| `mcp_tools` | array | 工具清单 provider 注入（mcp 组件产出） | **新增可选键**，内容契约归 `specs/specs/mcp/`；对端忽略即退化既有行为 |

合并规则：基础字段 JSON + 各 provider **非空完整 JSON 对象片段**逐字段合并（非字符串裸拼）；空串/非法片段按缺席处理（值防御，provider 契约不得抛异常，D6-A）。

### 4.2 协商配置结构体（协议层注入，通道不读 NVS）

`HelloConfig { protocol_version=1; sample_rate=16000; channels=1; frame_duration=60; }`（默认值真源此处；重复注入以最后一次为准）。

### 4.3 下行协商响应（服务端，旧平铺格式）

服务端 `welcome_msg`＝小智配置节 + `session_id`（平铺），例见 artifacts 样例 `downlink_server_hello_flat`。通道双模解析（§2）**顶层优先、`audio_params` 子对象回退**提取：`session_id` → 通道持有并自动携带上行；`audio_params.sample_rate/frame_duration` → 服务端采样率/帧时长供应用层消费（ack 回调入参为整条报文文本）。新增声明键：`audio_route: true`（**布尔字面量**，§3.4 启用门控唯一依据）。

## 5. 内存态（全部进程内，无持久化）

| 结构 | 归属 | 口径 |
| --- | --- | --- |
| `transport_`（unique_ptr） | MessageChannel | 装配持有；替换时先停旧（幂等，AC-29）；`Stop()` 释放 |
| `session_id_`（string） | MessageChannel | 协商响应落值；空串=未协商 |
| `subs_`（vector<{id,type,handler}>）+ `next_sub_id_`（自 1） | MessageChannel | type→多订阅者；mutex 保护；锁内快照锁外回调 |
| 音频路由表（route_id→多监听者） | MessageChannel | route 0 为默认（收敛原单一 `SetOnBinary` 语义）；无上限、无注册校验（业务名由监听方自持） |
| `on_state_` / `on_binary_`（兼容入口） | MessageChannel | 状态转发与旧二进制消费者兼容路径（route 0 回落链） |
| `hello_config_` / provider 表（token→fn，token 自 1）/ `on_hello_ack_` | MessageChannel | 协商注入面 |
| `hello_sent_`（bool） | MessageChannel | 「本连接已协商」标志：kConnected 发出后置真；**非连接态事件与 Stop() 复位**（重连/重装配可再协商，D6-C） |
| `frame_version_`（AudioFrameVersion） | MessageChannel（应用层经 `SetAudioFrameVersion` 设置） | 默认 kRaw；ack 提取 `audio_route` 布尔后置 kV3；应用停止时复位 kRaw |
| 连接上下文 `audio_route_enabled`（bool） | 服务端（进程内） | hello 受理时置真；发送门控（§3.4） |

## 6. 变更记录

- 20260922_transport-backfill 抽象与适配器语义（无独立数据结构条目）
- 20261016_envelope §1/§2/§5 信封通道契约首立（原 design §4）
- 20261018_audio-multicast §3 帧格式契约首立（原 design §5.3，route_id 承载 reserved；偏差 D4 交付形态）
- 20261018_hello-handover §4 协商契约首立 + §5 hello_sent_/provider 表（原 design §6.3/§6.4；D6-A/D6-C 口径）
- 20261020_transport 结构迁入本文件并按现码补全：§3.4 **布尔字面量启用门控**（修复轮在码口径，AC-28 补录）、`frame_version_` 默认与复位点、`transport` 固定值观察项登记、Stop 复位路径（AC-29）

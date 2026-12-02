# 接口设计：xiaozhi-esp32-server 子工程 · transport 组件对端契约（现状）

> 本文件承载 transport 组件在**服务端侧**的成对演进契约（帧头构造、协商声明、报文入口行为）。服务端整体架构与消息处理语义归 `specs/specs/xiaozhi-service/`（其 REQ-48 拍平为本文件的联动口径）；工具清单内容语义归 `specs/specs/mcp/`。跨子工程字节契约的设备端对端见 `embedded2-api.md` 与 `data-model.md` §3/§4。

## 1. 对外契约（服务端行为，F-5 / F-6 对端）

### `build_audio_frame(opus_packet, route_id)` —— v3 帧头构造纯函数  [覆盖 AC-20①, AC-26 联动]  [稳定性：与设备端解析同布局、成对演进]
- 位置：`core/handle/sendAudioHandle.py`
- 入参：`opus_packet`（bytes）、`route_id`（int）
- 出参：bytes —— `type(1B, 0=OPUS) | route_id(1B) | payload_size(2B, 网络序) | opus` 布局（**唯一字节口径真源见 `data-model.md` §3.1**，双侧用例同锚）
- 失败语义：`route_id` 越界（0~255 之外）或负值 ⇒ `ValueError`（构造侧防御）
- 兼容策略：纯函数无连接上下文依赖，pytest 可直测；布局变更须与设备端同源增量成对提交
- 变更记录：
  - `20261018_audio-multicast` 随 REQ-16 落地（新增纯函数 + `tests/test_audio_frame.py` 布局断言/裸流回退/双向同契约）

### `_do_send_audio(...)` —— 发送门控  [覆盖 AC-20①③, AC-21 等价性, AC-28 对端]  [稳定性：门控语义不变]
- 行为：仅当连接上下文 `audio_route_enabled` 为真时以 `build_audio_frame` 带头发送；否则**恒裸 Opus 发送**（与 2026-10-18 前一致）
- 失败语义：无（门控关闭即既有路径）；单侧升级不断联（设备未升级 ⇒ 声明不生效 ⇒ 裸流）
- 变更记录：
  - `20261018_audio-multicast` 门控落地（`conn.audio_route_enabled` 初值假）

### hello 受理与 `audio_route` 布尔声明  [覆盖 AC-20, AC-26②, AC-28（对端声明方）]  [稳定性：声明键为契约]
- 位置：`core/handle/helloHandle.py`（响应组装沿用 `connection.py` 的 `welcome_msg`＝配置节 + `session_id`，**旧平铺格式不变**）
- 行为：
  - 响应中携带 **`audio_route: True`（Python 布尔 ⇒ JSON 布尔字面量）**作为路由能力宣告——设备侧启用带类型头格式的**唯一**依据（设备侧类型精确提取，数值形态不启用，AC-28；声明键名与布尔类型自此为跨子工程契约）
  - 置 `conn.audio_route_enabled = True`（发送门控，上一条目）
  - 采纳上行 `audio_params`（采样率/帧时长等，顶层优先、对象回退的服务端侧对端）
  - 受理可选 `mcp_tools` 键：**内容校验与缓存归 `specs/specs/mcp/`**（其 REQ-12~20），本组件仅承载「该键随协商报文到达」的传输面事实
- 变更记录：
  - `20261018_audio-multicast` 声明与门控落地
  - `20261018_hello-handover` 协商受理面扩展（mcp_tools 到达，边界归 mcp 组件）
  - `20261020_transport` 迁移登记（声明键布尔类型为跨端契约首次成文——设备侧误判数值即噪声的历史教训锚定）

### `process_message` payload 拍平  [覆盖 AC-26② 联动]  [稳定性：既有 handler 取值路径不变]
- 位置：`core/handle/textMessageProcessor.py`：新格式信封（含 `payload` 对象）在入口拍平（`{**msg_json, **payload}`）后再分发；旧平铺路径不变
- **归属口径**：该行为的需求主册在 `specs/specs/xiaozhi-service/`（REQ-48/AC-48，2026-10-16 同源轮）；本组件与其双记需**口径一致**——transport 侧仅主张「上行信封被服务端正确拍平 = 横向兼容成立」（AC-26② 复用其 pytest 既有口径），不重复定义拍平语义
- 变更记录：
  - `20261016_envelope` 拍平落地（配套 T9/V5，`tests/test_text_message_processor.py`）
  - `20261020_transport` 迁移登记双记归属声明

## 2. 服务端流程（transport 相关段）

```
收到设备 hello（信封拍平后 / 或旧平铺）→ helloHandle 处理：
  session_id 生成 → welcome_msg 组装（配置节 + session_id + audio_route: True）
  → conn.audio_route_enabled = True → 采纳 audio_params →（mcp_tools 到达则交 mcp 处理链）
→ 文本回发设备（旧平铺，设备通道双模解析）
后续音频下行：
  sendAudioHandle._do_send_audio → 门控判断
    enabled ⇒ build_audio_frame(opus, route_id) 带头发送
    未 enabled ⇒ websocket.send(opus)（裸流，既有行为）
```

## 3. 门禁（真源命令在设备侧 `quickstart.md`，此处仅登记归属）

- `tests/test_audio_frame.py`：帧头字节布局 / 越界 ValueError / 裸流回退 / 与设备端解析同契约（AC-20①）
- `tests/test_text_message_processor.py`：拍平新旧双路 / 异常路径（AC-26② 联动、xiaozhi-service AC-48 主册）
- 全量 `python -m pytest -q` 为回归主闸（2026-10-18 轮实录 141 passed，归档原样）

## 4. 变更记录

- `20261016_envelope` 拍平入口联动登记
- `20261018_audio-multicast` 帧构造纯函数 + 发送门控 + 布尔声明契约首立
- `20261018_hello-handover` 协商受理面（mcp_tools 到达边界）
- `20261020_transport` 迁入聚合根并按现码核对全部条目成立

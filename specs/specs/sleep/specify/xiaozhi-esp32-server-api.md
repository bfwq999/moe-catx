# 接口设计：xiaozhi-esp32-server 子工程（sleep · 现状）

- 契约来源：本文件即 **sleep 组件的服务端子工程**（xiaozhi-esp32-server）接口契约定义处；设备侧契约见 `embedded2-api.md` §1.16（`update_sleep_theme` 消息分支）。
- **资源模型**（托管目录 / `index.json` 字段 / `.sltp` 容器产出方 / 场景定义）见 `../data-model.md` §6；设备侧资源口径与容器字节布局见 `../data-model.md` §5（`SLTP` v1 唯一定义处）。
- 可运行验证见 `../quickstart.md` §服务端子工程。
- 代码落点：本功能在 `xiaozhi-esp32-server/` 的文件结构见 §2（as-built，`★` = 本需求新增/修改，其余复用不改动）。
- 宪法符合性：通过（复用既有 download 路由、`textUtils.send_xiaozhi`、`sendAudioHandle.build_audio_frame` 与工具注册机制，不引入新基础设施）。

## 1. 对外契约接口

### 1.1 `GET /xiaozhi/sleep/list` 扩展 `pack` / `theme_pack_url`  [覆盖 AC-2（F-1）、AC-12]  [稳定性：字段语义变更（旧设备不兼容，属预期升级）]

- 用途：设备发现睡眠主题包；在既有响应 `data[]` 每项新增 `theme_pack_url`。
- 入参：无（鉴权同既有 `handle_list`）。
- 出参：`data[].pack` = 容器文件名（缺省 `sleep_{scene_id}.sltp`）；`data[].theme_pack_url` = `{sleep_base_url}/download/{scene_id}/sleep_{scene_id}.sltp`（**容器直链**，设备据此单次下载整包）。
- 失败语义：沿用既有；新增字段缺省不影响既有 `id/name/path/cover`，旧设备忽略即可。
- 兼容策略：`pack` 为纯新增字段；**`theme_pack_url` 语义变更**——由「场景目录基址」改为「容器文件直链」。旧设备（按目录拼文件名逐个下载）不兼容，属**预期升级**（旧落地形态已作废，见 `../data-model.md` §5 变更记录）；既有移动端不消费该字段，不受影响。
- 处理逻辑：`handle_list`（`core/api/sleep_handler.py`）在构造 `items` 时补 `pack`（容器文件名）与 `theme_pack_url = f"{self._get_sleep_base_url()}/{scene_id}/{pack}"`；基址由 `_get_sleep_base_url()` 组装——scheme+host 取自 `get_vision_url(config)`（服务端对外可达地址；输入可能缺 scheme，补 `//` 后 `urlsplit` 解析，host 缺省回落 `get_local_ip()` → `127.0.0.1`），端口取 `server.http_port`（缺省回落 vision_url 端口，再缺省 `8003`），路径固定 `/xiaozhi/sleep/download`。**不做 vision_url 路径字符串替换**（2026-10-23 实测修复：`vision_explain` 配置为空/不同时替换不命中，会拼出 `//host:port/rain/` 类错误 URL；端口分属不同配置项，沿用 vision_url 端口设备会连错；口径已由 `tests/test_sleep.py` 固化）。
- 变更记录：
  - 20261022_sleep-mode 增轮新增；2026-10-23 实现（`_get_sleep_base_url` + `handle_list` 字段输出）
  - 20261103_sleep-theme-package：`theme_pack_url` 由「目录基址」改为「**容器直链 `.sltp`**」并新增 `pack` 字段（配合 `../data-model.md` §5 的 `SLTP` v1 单主题单文件容器重设计；旧「两文件分别下载」形态作废）
  - 20261023_sleep-mode 处理逻辑按代码 as-built 回写：基址组装由「仿 clock 路径替换」改为「scheme+host 取 vision_url + 端口取 `server.http_port` + 路径固定」（代码 2026-10-23 实测修复两点、测试已固化；本条原描述与被替代的旧实现一致，未随之更新）

### 1.2 工具 `update_sleep_theme`（主动推送）  [覆盖 AC-1/AC-3（F-1）、AC-13（F-5）]  [稳定性：新增]

- 用途：管理员/系统经 MCP/HTTP 触发设备热替换睡眠主题包（仿 `update_xiaozhi`）。
- 入参：`url`（主题包下载地址，必填，须 http(s) 开头）。
- 出参：受理即返回 `{"accepted":...}` 语义应答（工具层 `ActionResponse`）；设备离线 → `DEVICE_OFFLINE`。
- 失败语义：url 空/非 http(s) 开头 → 拒绝下发（纯函数 `is_valid_theme_url` 判定）；事件循环未运行 → "系统繁忙"。
- 兼容策略：新增工具（`ToolType.SYSTEM_CTL`，同 `update_xiaozhi` 注册方式）。
- 处理逻辑：`plugins_func/functions/update_sleep_theme.py` 内部 `conn.loop.create_task(textUtils.send_xiaozhi(conn, url.strip(), action="update_sleep_theme"))`，报文 `{"type":"xiaozhi","action":"update_sleep_theme","url":...,"session_id":...}`；设备侧由 `OnXiaozhiThemeMessage` 按 action 分发（sleep `embedded2-api.md` §1.16）。
- 变更记录：
  - 20261022_sleep-mode 增轮新增；2026-10-23 实现（`update_sleep_theme.py` + `is_valid_theme_url`）

### 1.3 睡眠音乐帧路由标记  [覆盖 AC-1/AC-2/AC-3（F-2）]  [稳定性：向后兼容]

- 用途：把 `SleepMusicPump` 下行音乐帧打成与 Xiaozhi 语音同源的 v3 路由帧，指定睡眠路由值，使设备 transport 按 route 分流（"跟小智一样，从 transport 按 type 分"）。替换裸 `websocket.send(pkt)`。
- 入参：`SleepMusicPump` 的 Opus 帧 `pkt`；路由常量 `SLEEP_MUSIC_ROUTE_ID = 2`。
- 出参：`build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID)` 经 `conn.websocket.send(...)`（帧布局 `type(1)=0 | route(1) | payload_size(2,BE) | payload`）。
- 失败语义：沿用既有发送异常捕获；路由值错配仅导致设备侧该 route 无订阅者 → 帧被丢弃，故须与设备常量严格一致。
- 兼容策略：voice/route 0 帧路径不变；旧设备（非睡眠）忽略未知 route 帧（通道自动丢弃，无副作用）。
- 处理逻辑：`core/handle/sleepMusicPump.py` 起播突发与实时 paced 两处发送均改 `build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID)`；常量定义在 `sleepMusicPump.py`，与设备 `components/framework/message/include/audio_route.h` 的 `kAudioRouteSleepMusic` 同值。
- **附带修复**：服务端 hello 已无条件声明 `audio_route=True`（设备按 v3 解析下行二进制），此前裸发 Opus 会被 `ParseAudioFrame` 判为非音频帧丢弃——即睡眠音乐在默认协商下实际播不出来；打路由后修复。
- 变更记录：
  - 20261022_sleep-mode 二次回流新增（用户要求 transport 按 type 分）；2026-10-23 实现

### 1.4 主题包下载路由（既有复用）  [覆盖 AC-2（F-1）]  [稳定性：契约不变]

- 用途：设备按 `theme_pack_url` 拉取主题包资源文件。
- 入参/出参：`GET /xiaozhi/sleep/download/{scene_id}/{filename}` → 场景目录内文件字节流。
- 失败语义：路径穿越 → 拒绝（既有 `handle_download` 校验）；文件不存在 → 404。
- 兼容策略：路由与防穿越逻辑既有，不改动。
- **设备端调用形态（20261103 重设计；20261105 纠正下载基址来源）**：设备端**单次下载容器文件**——地址**一律由睡眠下发 URL 权威给出**（`self.sleep.start` 随调下发的 `theme_pack_url` 绝对直链，或服务端主动推送的完整直链），设备端**不再按 `CONFIG_OTA_URL` 推导固定 origin**、不再有 OTA 基址拼装；服务端 `theme_pack_url` 的 host/port 由 `_get_sleep_base_url()` 决定。服务端无需新增下载接口：既有路由按「场景 + 文件名」直出容器文件（`handle_download` 原样返回文件字节，防穿越校验既有）。
- **服务端调用 `self.sleep.start` 随调下发（20261105 增量）**：`sleep_handler.py` 在 `call_mcp_tool(MCP_SLEEP_START_TOOL, {...})` 入参中，在既存 `url`（manifest 地址）与 `duration` 之外，新增可选 `theme_pack_url`（= `_get_sleep_base_url()/{scene_id}/sleep_{scene_id}.sltp`，绝对直链，作为设备下载地址权威）与可选 `list_url`（= 由 `_get_sleep_base_url()`（形如 `.../xiaozhi/sleep/download`）同级拼出的 `/xiaozhi/sleep/list`，即把路径段 `xiaozhi/sleep/download` 替换为 `xiaozhi/sleep/list`）；设备端 `url` 仍用于场景 id 推导，下载地址以 `theme_pack_url` 直链为权威。旧设备忽略新增字段无副作用（协议增量，不破坏既有必填 `url` 与应答）。
- 变更记录：
  - 既有（本需求仅复用，不新增路由）
  - 20261101 增轮（实现缺口回流，关联 20261021_sleep-mode）：补记设备端逐文件下载调用形态（`.jpg` + `.fxz` 各一次 GET）
  - 20261103_sleep-theme-package：调用形态改为**单次下载 `.sltp` 容器**（旧「两文件分别下载」形态作废）；路由本身零改动（按「场景 + 文件名」直出）

### 1.6 `GET /xiaozhi/sleep/theme/update/{scene_id}`（移动端下发主题包 → 设备热替换） [覆盖 AC-10（F-1）、AC-13（F-5）] [稳定性：新增]

- **用途**：移动端「下发主题」按钮 → 服务端向用户默认设备推送该场景的主题包容器直链（移动端不直连设备）。
- **入参**：路径段 `scene_id`（须在 `data/sleep/index.json` 登记且容器文件存在）；鉴权同既有（`Authorization: Bearer <JWT>`，缺登录态 → 401）。
- **出参**：成功 `{"success":true,"code":"OK","scene_id":...,"url":"<容器直链>","message":...}`；失败 `code` ∈ `UNAUTHORIZED` / `SCENE_NOT_FOUND` / `THEME_PACK_MISSING` / `NO_DEVICE` / `NO_DEFAULT_DEVICE` / `DEVICE_OFFLINE` / `PUSH_FAILED`。
- **处理逻辑**（`core/api/sleep_handler.py::handle_theme_update`）：校验登录态 → 解析场景目录与容器文件名（清单 `pack` 字段，缺省 `sleep_<id>.sltp`）→ 校验容器文件存在 → 组装容器直链 `{sleep_base_url}/{scene_id}/{pack}` → 解析默认设备 → 经 `textUtils.send_xiaozhi(conn, url, action="update_sleep_theme")` 下发 → 设备下载-校验-解包-翻槽后热替换生效（设备侧契约见 `xiaozhi-esp32-embedded2-api.md` §1.18）。
- **失败语义**：设备离线 → `DEVICE_OFFLINE`（不下发，设备保持当前主题）；容器缺失 → `THEME_PACK_MISSING`（明确报错，不下发半包）。
- **兼容策略**：纯新增路由，既有接口行为零变更。
- **变更记录**：20261103_sleep-theme-package 新增。

## 2. 功能代码文件结构

> 本节列本功能在 `xiaozhi-esp32-server/` 的**代码落点**（as-built，2026-10-23 逐文件核对）；标注约定：`★` = 本需求新增/修改，其余为复用不改动。接口契约见 §1；资源托管口径见 §4 与 `../data-model.md` §6。本节非对外契约，变更不触发跨子工程评审。

```text
xiaozhi-esp32-server/
├── core/
│   ├── api/
│   │   ├── sleep_handler.py       # ★ SleepHandler：_get_sleep_base_url() + handle_list 输出 theme_pack_url（§1.1）；
│   │   │                          #   既有 handle_download / handle_play / handle_stop / handle_status（§1.4 与 MCP 直调面，不改动）
│   │   └── base_handler.py        #   复用：BaseHandler（_json / _add_cors_headers / logger.bind(tag)）
│   ├── handle/
│   │   ├── sleepMusicPump.py      # ★ SleepMusicPump：SLEEP_MUSIC_ROUTE_ID 常量 + 起播突发 / 实时 paced 两处
│   │   │                          #   发送改 build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID)（§1.3）
│   │   └── sendAudioHandle.py     #   复用：build_audio_frame(opus_packet, route_id=0) v3 帧封装（纯函数，不改动）
│   ├── utils/
│   │   ├── textUtils.py           #   复用：send_xiaozhi(conn, url, action) 支持任意 action 字符串（§1.2，不改动）
│   │   └── opus_encoder_utils.py  #   复用：OpusEncoderUtils（PCM→Opus，泵内转码，不改动）
│   ├── http_server.py             #   既有：sleep 路由注册块（list / download / asset / play / stop / status + options，§1.1/§1.4）
│   └── providers/tools/device_mcp/
│       └── mcp_handler.py         #   既有：_handle_sleep_state_changed_notification（设备状态上报 → conn.sleep_state + 泵联动）
├── plugins_func/
│   ├── functions/
│   │   ├── update_sleep_theme.py  # ★ 新增：MCP 工具 update_sleep_theme（ToolType.SYSTEM_CTL）+ 纯函数 is_valid_theme_url（§1.2）
│   │   └── update_xiaozhi.py      #   参考范式（数字人同类工具；sleep 版唯一差异是 action 取值）
│   ├── register.py                #   复用：register_function / ToolType / ActionResponse（不改动）
│   └── loadplugins.py             #   复用：functions 目录自动扫描加载（新增工具零注册表改动）
├── data/sleep/                    # 场景资源托管目录（既有，口径见 ../data-model.md §6）
│   ├── index.json                 #   场景清单 assets[]：id / name / path / cover / pack（容器文件名）
│   ├── <scene>/                   #   manifest.json（bg / music 字段）+ sleep_<scene>.jpg / .fxz（权威散件）
│   │                              #   + scene.json（可选，场景定义）+ sleep_<scene>.sltp（★ 容器产物，设备唯一下载单元）
│   └── tools/
│       └── pack_sleep_theme.py    #   ★ 主题包打包工具（散件 → .sltp，含产出前自校验，见 §1.5）
└── tests/
    ├── test_sleep_theme_push.py   # ★ 扩展：theme_pack_url（容器直链）/ pack 字段 / 推送报文结构 / SLEEP_MUSIC_ROUTE_ID 取值（F-1/F-2/F-5，server pytest）
    ├── test_sleep_theme_pack.py    # ★ 新增：.sltp 容器打包与自校验（格式字节、必需条目、CRC、清单 pack 字段，server pytest）
    └── test_sleep.py              #   既有扩展：SleepHandler 各接口 + _get_sleep_base_url 修复口径断言（2026-10-23 固化）
```

- **落点纪律**：
  1. 新增能力全部落在既有文件与既有目录惯例内——HTTP 接口不新建 handler 文件（`SleepHandler` 子类化 `BaseHandler`，路由注册进 `core/http_server.py` 既有 sleep 块）；音乐泵改造不新建文件（增量落 `core/handle/sleepMusicPump.py`）；设备状态上报受理走 `mcp_handler.py` 既有通知分支。
  2. MCP 工具按 `plugins_func/functions/` 目录约定新增（`register.py` 装饰器注册 + `loadplugins.py` 自动加载），与 `update_xiaozhi` 同范式；url 校验为**纯函数** `is_valid_theme_url`（无外部依赖，pytest 可直测）。
  3. 帧封装、消息下发、工具注册等横切能力一律复用既有实现（`build_audio_frame` / `send_xiaozhi` / `register_function`），本功能不改其代码（见 §3）。
  4. 服务端验证走 pytest（`tests/test_sleep*.py`），不引入 host/设备侧测试框架。
- **观察项（代码现状瑕疵，非本规格引入）**：`core/api/sleep_handler.py` 中 `_get_sleep_base_url` 存在新旧两份定义（旧版为 2026-10-23 修复前的「路径替换」实现，已被后定义覆盖、成死代码），建议后续清理旧定义，不影响行为。
- 变更记录：
  - 20261022_sleep-mode 首轮落点：`core/api/sleep_handler.py` 增量（theme_pack_url）、`plugins_func/functions/update_sleep_theme.py` 新增
  - 20261022_sleep-mode 二次回流落点：`core/handle/sleepMusicPump.py` 增量（SLEEP_MUSIC_ROUTE_ID + 两处路由帧发送）
  - 20261023_sleep-mode 增轮（按规范补代码文件结构）：新增本节——as-built 核对全部落点（`★` = 3 处增量/新增 + 1 个新增测试，其余复用不改动）；顺带发现并记录 `_get_sleep_base_url` 死代码观察项
  - 20261103_sleep-theme-package 增轮：新增 `data/sleep/tools/pack_sleep_theme.py`（容器打包）+ `data/sleep/<scene>/sleep_<scene>.sltp`（容器产物）+ `tests/test_sleep_theme_pack.py`；`index.json` 增 `pack` 字段、`handle_list` 输出容器直链

## 3. 复用与不变

- `textUtils.send_xiaozhi(conn, url, action)` 已支持任意 action 字符串（数字人用 `"update"`），睡眠用 `"update_sleep_theme"`，**无需改动**。
- `sendAudioHandle.build_audio_frame(pkt, route_id)` 已支持任意 `route_id`，**无需改动**。
- 既有 `self.sleep.start/stop`、`handle_play`/`handle_stop`、场景资源托管、`handle_download` 防穿越逻辑全部复用，不改动。

## 4. 服务端资源托管（指向数据模型）

资源落点与打包职责见 `../data-model.md` §6（`data/sleep/` 目录、`index.json` 字段、`.sltp` 容器产出方与打包工具 `pack_sleep_theme.py`、场景定义、容量约束）。对应任务见 `../tasks/tasks.md` 服务端子工程分节。

## 5. 容器打包工具契约 `pack_sleep_theme.py`  [覆盖 AC-12]  [稳定性：新增]

- 用途：把服务端托管的主题散件（权威副本）打成设备唯一下载单元 `.sltp`（容器格式见 `../data-model.md` §5.1 `SLTP` v1）。
- 入参：`--scene-dir <data/sleep/<scene_id>>`（含 `sleep_<id>.jpg` 必需、`sleep_<id>.fxz` / `scene.json` / `meta.json` 可选）；`--out`（默认写回同目录 `sleep_<id>.sltp`）。
- 出参：容器文件（字节布局与校验判据**逐条对齐 §5.1**，服务端与设备端共用同一口径）。
- 失败语义：必需条目缺失 / 底图不是 360×360 或非 4:4:4 / 体积超 1 MB → **显式报错并退出非零**（不静默产出残包）。
- 自校验：产出前在工具内重算条目 CRC 与整包 CRC 并比对（与设备端同判据）。
- 零三方依赖：`struct` + `zlib.crc32`（仅 CRC，无压缩）。
- 变更记录：20261103_sleep-theme-package 新增（随 `SLTP` v1 容器重设计落地）。

## 1.7 移动端睡眠语义端点（20261108_sleep-real-e2e）  [覆盖 F-9/AC-1、AC-4、AC-6、AC-7、AC-9~12]  [稳定性：新增]

- **用途**：让移动端睡眠页五类语义请求真实可达，服务端转调既有真实能力并下发到默认设备；不再是本地回环应答。
- **鉴权**：五个端点均为 `POST` + `Authorization: Bearer <JWT>`，由既有统一鉴权中间件 fail-closed 校验；无登录态真实返回 401 统一响应体（F-9/AC-7）。
- **出参**：统一响应体 `{ok,code,message,data}`（唯一定义处 `../data-model.md` §7.1）；既有 `/xiaozhi/sleep/*` 的 `{success,...}` 保持不变（DEC-1 按推荐定稿）。

| 路径 | 入参 | 成功出参要点 | 失败码 | 真实处理逻辑 |
| --- | --- | --- | --- | --- |
| `/xiaozhi/app/sleep/timer` | `{minutes}` | `ok=true, data.minutes` | `INVALID_PARAM` / `UNAUTHORIZED` | **服务端计时并控制睡眠时间**，到点由服务端下发 `self.sleep.stop`；设备与移动端不自行计时（F-9/AC-10） |
| `/xiaozhi/app/sleep/noise` | `{noise}` | `ok=true, data.scene_id` | `INVALID_PARAM` / `SCENE_NOT_FOUND` | 映射到清单中两个真实 `manifest.json` 场景之一，转调既有起播链路（F-9/AC-11） |
| `/xiaozhi/app/sleep/theme` | `{theme}` | `ok=true, data.url` | `SCENE_NOT_FOUND` / `THEME_PACK_MISSING` | **三态**：起播随 `self.sleep.start` 下发主题包直链、播放中改主题自动重新下发、未播放改主题不自动下发（F-9/AC-9） |
| `/xiaozhi/app/sleep/play` | `{playing}` | `ok=true, data.state` | `NO_DEVICE` / `NO_DEFAULT_DEVICE` / `DEVICE_OFFLINE` / `DEVICE_NOT_READY` / `PUSH_FAILED` | 复用 `handle_play` 同链路：`_resolve_default_device` → MCP `self.sleep.start`（随调 `theme_pack_url` / `list_url` 直链）→ 状态维护 |
| `/xiaozhi/app/sleep/stop` | `{}` | `ok=true, data.state` | 同上 | 复用 `handle_stop` 同链路：MCP `self.sleep.stop` → 状态维护 |

- **处理逻辑五段**：① 中间件校验 JWT → ② 参数校验（档位 / 场景与主题标识 / 布尔）→ ③ 解析默认设备（复用 `_resolve_default_device`，离线与未绑定如实返回失败码，**禁止假 conn**）→ ④ 转调既有真实能力（MCP 下发、音乐泵、主题包下发，零新协议）→ ⑤ 设备状态变化经既有 app WS `push_to_user(user_id, "sleep", d)` 产出 `sleep` 帧回填移动端（`../data-model.md` §7.3）。
- **失败语义**：所有失败均 `ok=false` + 明确 `code` + `message`，不伪造成功；设备不可达时不下发、不改设备状态。
- **兼容策略**：纯新增路由；既有 `/xiaozhi/sleep/*` 设备/工具侧接口与 `self.sleep.*` 协议逐字不变。
- **真实性约束**：不得为通过集成测试而下发预置应答、假设备或契约对拍；设备侧证据由真实 WS 帧与串口日志承载（IP-12 / IT-12）。
- consumer: 移动端 `src/moecat/sleep/state.ts` 五类语义请求；readChain: business；entityResolve: 默认设备由用户绑定记录经 `_resolve_default_device` 解析，非硬编码常量。
- **变更记录**：2026-11-08（`20261108_sleep-real-e2e`）新增。

## 1.8 设备侧清单鉴权与 app 侧推送接缝（20261108 增量）

- `/xiaozhi/sleep/list`：**打通登录，不加入鉴权白名单**（用户 CHK-5 改判）。设备侧清单与资源下载必须携带真实登录态（JWT 或服务端签发的真实直链凭证），由服务端在下发 `self.sleep.start` 时随调提供；未登录真实返回未授权且不触发设备下发（F-9/AC-12）。设备侧凭证取得方式属实现细节，落在 ③ IMPLEMENT 的 tasks，不改本节契约。
- **OTA 真实登录态下发**：`core/api/ota_handler.py` 的 `websocket` 响应对象新增 `user_token` 字段，供设备固件 `ota_service.cc` 解析后用于清单 / 下载请求。**来源口径（2026-11-08 实现取证回改）**：OTA 是设备侧请求，只带 `Device-Id` / `Client-Id` / `Device-Version`，**不携带用户 Bearer 登录态**，「取当前请求真实登录态」在真实链路上不可执行；改为按 `t_devices` 绑定关系取真实用户，复用 `core/user/login.py::UserLogin`（同一 config / 同一密钥 / 同一 payload 形态）为该用户签发真实 JWT。未绑定设备不下发该字段（设备保持纯时钟兜底）。不新增鉴权豁免、不写死凭据，WS 的 HMAC `token` 原逻辑不变。`user_token` 为服务端与固件的实现内字段约定，两端必须一致。
- app 侧 `sleep` 帧产出：复用 `core/api/moecat_home_forward.py` 既有 `push_to_user` / `push_to_bound_users`，在 sleep 下发成功与设备 `sleep-state-changed` 受理处各产一帧；通道本体 `/xiaozhi/app/ws` 零改动（DEC-2 按推荐定稿）。
- **变更记录**：2026-11-08 新增。

## 6. SPEC 增量日志（20261108_sleep-real-e2e）

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| API-CHA-01 | done | 设计→需求 | §1.7 / §1.8 / F-9 AC-1、AC-4~7 | 用户纠偏要求真实调到服务端接口；移动端五类语义端点此前零实现 | spec.md F-9、F-8 口径、data-model.md §7.5 |

## 7. 变更记录补充（2026-11-08 答复回写）

- §1.7 按 CHK-1 / CHK-3 回写定时、主题三态、两真实场景与 `UNAUTHORIZED` 失败码；§1.8 按 CHK-5 改为「打通登录、不加白名单」；DEC-1 / DEC-2 按推荐定稿。「待裁定」字样清除，契约冻结。

## 1.9 20261110_sleep-playback-controls 播放态控制端点语义变更（设计冻结待确认）

| 端点 | 旧语义 | 新语义 | 回链 |
| --- | --- | --- | --- |
| `POST /xiaozhi/app/sleep/play {playing:false}` | 转 `handle_app_stop` → 停泵 + MCP stop + 推 `playing=false,remain=0` | 真暂停：泵 `pause()`、取消计时、`state=paused`、推 `playing=false`（不带 `remain`） | F-8/AC-23 |
| `POST /xiaozhi/app/sleep/play {playing:true}` | 总是重新起播 | 存在 paused 泵 → `resume()` + 按 `remain` 重建计时 + 推 `playing=true`；无泵 → 既有起播链路 | F-8/AC-24 |
| `POST /xiaozhi/app/sleep/noise` | 只做 `noise→真实场景 id` 映射并返回 | 播放态复用起播链路重发 `self.sleep.start` + 换泵；非播放态维持只映射 | F-8/AC-25 |
| `POST /xiaozhi/app/sleep/stop` | 推 `remain=0` | 同左停止链路，推帧改为 `remain=minutes*60`（AC-6 档位总秒数） | F-8/AC-26 |
| `POST /xiaozhi/app/sleep/theme` | 播放态推 `update_sleep_theme` 包 URL | 保留推包，补真实下发结果校验；未播放只记录 | F-8/AC-25 |

- 统一响应体不变（`{ok, code, message, data}`）；失败码沿用 `DEVICE_OFFLINE` / `NO_DEFAULT_DEVICE` / `DEVICE_NOT_READY` 等，移动端按 F-8/AC-27 回滚 + 提示。
- 端口与鉴权：端点路径、JWT 鉴权、默认设备解析零变更；设备侧 `self.sleep.start/stop` 协议零变更。

## 1.10 20261112_sleep-switch-effective 起播场景来源与 pack≡scene（DEC-S1）

- **起播场景来源优先级**（`play` 起播分支，即非暂停恢复、非幂等播放中）：显式 `body.noise`（如携带，兼容既有显式调用）→ 该 (user, device) **最近一次映射/选定的真实场景**（`/noise` 映射与 `/theme` 记录同写一个单维度选择态）→ 默认场景 `rain`。
- **pack≡scene**：起播随 `self.sleep.start` 下发的 `theme_pack_url` **恒取起播场景同一场景 id** 的容器直链（不再独立取主题维度）——「主题=场景单维度」（设备端主题包按场景 id 命名落盘，见 embedded2-api §1.17）；播放中改主题仍按三态推 `update_sleep_theme`（视觉热替换、音频不动），其后停止再起播跟随最近选择场景。
- **请求形状对齐（测试口径）**：移动端真实形状为 `{playing}`（无 noise）；IT-12 / IT-13 起播调用一律改用该形状，`body.noise` 显式分支仅作兼容保留并单列用例（勿以端点能力替代真实调用形状，见 `specs/feedback/FB-20261112-sleep-it-request-shape`）。
- 回链：F-9/AC-13、F-8/AC-28；`/noise` 映射时同步覆盖选择态（20261112 在途修复，随本节一并定稿）。
- **变更记录**：2026-11-12（`20261112_sleep-switch-effective`）新增 §1.10；§1.7 `play` 行「随调 theme_pack_url / list_url 直链」语义由本节细化（pack≡scene），主题行「`{theme}`」补「仅收真实清单场景 id，移动端四档经映射上送（暂定表，见 mobile-ui.md §4 / F-8/AC-28）」。

## 1.11 主动暂停/恢复下发联动（20261127_sync-sleep-pause · 待 7a 裁定）  [覆盖 F-10/AC-1、AC-3、AC-4、AC-5、AC-6]  [稳定性：新增，旧设备兼容降级]
- **暂停链路**（`/xiaozhi/app/sleep/play {playing:false}`）：① 经 MCP 向设备下发 `self.sleep.pause` 并等待应答；② `pump.pause()`；③ 取消计时并记录 `remain_seconds`；④ `conn.sleep_state = {state:"paused", reason:"pause"}`；⑤ 推 `playing=false` 帧（不带 `remain`）。设备无 pause 工具时跳过 ①、仅执行 ②~⑤（退化为既有行为）。
- **恢复链路**（`{playing:true}` 且处于 paused）：① 经 MCP 下发 `self.sleep.resume` 并等待应答；② `pump.resume()`；③ 按 `remain_seconds` 重建计时；④ `conn.sleep_state = {state:"playing", reason:"resume"}`；⑤ 推 `playing=true` 帧。无泵时仍走既有起播链路。
- **上报优先级**：用户暂停态期间（`conn.sleep_state.reason == "pause"`），设备迟到的自动恢复上报（`playing/resume`）不得触发 `pump.resume()`、不得覆盖用户暂停态；设备主动上报的 `paused/wake`（唤醒避让）仍按既有泵 pause 口径处理。
- **幂等**：重复暂停/重复恢复请求返回当前态、不重复下发不重复起播；MCP 下发失败按既有错误处理（推失败提示、状态不翻转）。
- **端点与鉴权**：路径、JWT、默认设备解析、推送帧形状零变更；移动端零改动。
- 变更记录：`20261127_sync-sleep-pause` 新增 §1.11（API-CHA-12；对端 `embedded2-api.md` §1.20、`spec.md` F-10、`integration-test.md` IP-14）。

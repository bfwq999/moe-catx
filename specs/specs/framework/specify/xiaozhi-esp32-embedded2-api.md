# embedded2-api.md — framework 设备侧接口契约（现状）与迁移对齐台账
> **宪法符合性**：通过（以子工程 AGENTS.md 为基准核对；20261101_task-launcher 轮复检——TaskLauncher 为框架机制层能力、零业务语义，栈总账分层自持保住依赖方向红线）。

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本文承载 framework 组件**接口形态、跨接口流程、内部边界**的符号级真源（spec 判据句不出现这些符号），并收录本轮（20261020_framework）全部**偏差与对齐记录 / 校正记录 / 口径迁移台账**。数据取值面（枚举/base/键值/分区）见 `data-model.md`；命令见 `quickstart.md`。
>
> **基线符合性：通过（20261105_add-touch-events）**——按 constitution I-5，目标子工程 `AGENTS.md` 无「跨工程基线（CB）」小节，故只核对工程特有条款与 `docs/`：`docs/event.md` §3/§9（base 统一发牌且全局唯一、载荷可平凡拷贝）、`docs/device.md` §2（子设备只报硬件事实、板内归一、状态相关方向判定归主工程）、`docs/board-dev.md` §3（板内归一）、`AGENTS.md` §编码规范（裸名引用、声明入 `include/`）与 §单元测试规范（能 host 就不 QEMU）。本契约零新增 base、零事件构造工厂、零主工程头引用，逐条不违；冻结前已核、冻结后复检一次。

## C-0 契约分层

```
主工程 main/            ── 派生并持有：app::App : framework::App、AppStateMachine、app::DeviceCtx、BusinessStates、AppEventId
   │ (依赖方向恒 main → board_<x> → framework)
板级 components/board_* ── 供给侧：CreateBoard() 强定义 + Board 派生 + 设备适配器 + 输入归一 + 显示/网络真实驱动
   │
框架 components/framework/ ─ 机制层：EventBus / Device / StateMachine / App / Storage / Provision(Service) + 六个归属外移子层
```

- 框架对外契约 = **头文件裸名 API**（INCLUDE_DIRS 见 data-model §7）；板级对框架仅经 `Device/Board/EventBus/MainState` 契约；主工程对框架经 `App` 扩展点 + 事件域订阅。
- 依赖红线：框架不 include 主工程头；板级不 include `state/`（不感知状态）；被零残留断言的字面不入注释（假红防线）。

## C-1 逐接口契约（现码锚点）

### 1. `EspEventBus` / `EventBus`（`event/include/event_bus.h`、`esp_event_bus.h`、`event/event_bus.cc`）
- 抽象：`Subscribe(base, id, subscriber)` / `Post(...)` 模板携载荷、编译期可拷贝护栏；`kAnyEventBase/kAnyEventId` 通配（`event_types.h`）。
- 单例：`EventBus& EventBus::Instance()`（`event_bus.cc` 内 `static EspEventBus bus;` Meyers 单例）——**全工程唯一取用点面**：设备 `Emit`、状态机 `Init/PostEvent`、`App::Listen`；`AttachBus` 注入机制零残留（AC-50）。
- 底座：`esp_event_post_to` / `esp_event_handler_instance_register_with`（含 ISR safe 路径）；`ImmediateBus` 保留为测试直实例化实现、无运行时使用者。

### 2. `Device` 家族（`device/device_base.h` + 16 头）
- `Device`：`Base()` 纯虚 + protected 投递出口 + `EmitXxx` 内聚于各产事件设备（AC-18，无公开事件工厂）。
- `Board : Device`：`Init()/Poll()/GetBoardType()/GetXxx()` 设备聚合；`enum EventId`（data-model §5）；**protected `EmitInput(EventId)`**——板级归一后的唯一输入投递口（AC-51）。
- `NetworkDevice : Device`：`IsUp()/GetIP()/RequiresProvisioning()（虚方法，默认 `!Provision::HasWifiCredential()`）/接口取用`；`EmitNetworkUp/Down/Connecting/ConnectFailed`（AC-64/65）。
- `WakeDevice : Device`（wake.h，D11）：`Base()=kWakeEventBase`——发牌在框架、唤醒语义归 `specs/specs/wake/`。
- 工厂：`framework::CreateBoard()` 弱兜底（`device/board.cc` `__attribute__((weak))`，返回 nullptr/告警）+ 板级强定义经 `board_declare.h` 声明宏（AC-17/39）。

### 3. `StateMachine`（`state/include/state_machine.h`、`state/state_machine.cc`）
- 类化：`class StateMachine : public Subscriber`；`Init()` 内经 `EventBus::Instance().Subscribe(kAnyEventBase, kAnyEventId, this)` 自订阅全总线；`OnEvent` 对 `kStateEventBase` **早返回**（机制性防回灌）；`virtual MainState NextState(const EventView&)` 子类覆写扩展、基类默认仅做设备事实→设备信息投影 + 未匹配保持兜底。
- 查询：`GetMain()/GetCharger()/ResolveView()` 空参列表（上下文引用注入构造 `StateMachine(DeviceCtx&)`，`Ctx()` 可达扩展字段；框架无单例无全局上下文）（AC-47/48）。
- 广播：`ctx->main != before` 守卫 + 唯一写回点 + `MainStateChange{from,to,primary_from,primary_to}` 投 `kStateEventBase/kMainStateChanged`（AC-45）。
- 启动投影：`NeedsProvisioning()`（127/140 行域）→ `kBooting` 迁移分叉 `kProvisioning`/`kRunning`（AC-60；绑定判定已移出，AC-62）。

### 4. `framework::App`（`app/include/app.h`、`app/app.cc`）
- 生命周期：`Init()` 装配序（C-2 图）；访问器 `Ctx()/Sm()/GetBoard()/Bus()/Listen()/Provision()`（REQ-43/47 便捷面）。
- **五扩展点**（虚方法，覆写与默认二选一）：`CreateContext` / `CreateMainStateMachine` / `SetupEventListeners` / `CreateBoardInstance` / **`OnBoardReady`**（REQ-48 增补；`app.cc:39` 默认空实现）。
- 归属与释放：默认 `new` 的 ctx/状态机基类持有并 `ReleaseOwned` 释放；板级实例工厂归属不释放。
- `OnEvent`：入口类自身的事件回调过滤（应用侧 `app::App::OnEvent` 承接状态 base 过滤消费——原独立监听器溶解，AC-45 偏差⑧）。

### 5. `Storage` 门面（`storage/include/storage.h`、`storage.cc`、`nvs/`、`littlefs/`）
- `Storage::Init()`：幂等；`nvs_flash_init` 失败 ⇒ `abort()`（硬依赖）；littlefs 挂载（标签 `assets`、基路径 `/assets`，`storage.cc:13-14`）失败 ⇒ 仅日志降级。全工程 `nvs_flash_init` 唯一出现点。
- `NvsBackend`：`nvs_open("nvs")` 固定 namespace 直载（无对外 Open）；`SetInt<T>/GetInt<T>`（八整型专化）/ `SetStr/GetStr` / `SetBlob/GetBlob` / `Erase/EraseAll`；写路径自动 commit；无 purge/find/stats/迭代器（能力与底层 KV 表面对齐，AC-58/59）。
- `FileBackend`：`Open/Read/Write/Seek/Close/Remove/Exists`，`esp_vfs_littlefs_register` 落实现层。

### 6. `Provision` / `ProvisionService`（`state/include/provision.h` + `provision/`）
- `Provision`（静态）：`kWifiCredKey="wifi_cred"`（+`wifi_ssid/wifi_pass` 明细键）；`HasWifiCredential()/SaveWifiCredential()/ClearWifiCredential()`——凭据事实唯一真源（AC-60）。
- `ProvisionService`（REQ-47 上提，`provision_service.{h,cc}`）：普通总线订阅者，消费状态变化——进 `kProvisioning` 开热点/配置页/呈现入口信息、离开回收；完成投 `kProvisionEventBase/kProvisionOk|Fail`（AC-68；服务端端点细则归 `specs/specs/wifi-provisioning/`，AC-69）。

### 7. 配网/绑定消费面（主工程侧登记，主权在各应用台账）
- `app::AppStateMachine::NextState`：`kProvisionEventBase::kProvisionOk ⇒ 运行入口`（app_state_machine.cc:74）、`kCloudUp && !Binding::IsBound() && 运行中 ⇒ kDeviceBindingMode`（89–103 行域）、`kBindOk ⇒ 入口`（107）、`kEnterProvision ⇒ 配网`（154）、`kNetworkConnectFailed ⇒ 回退配网`（173）、兜底 `!framework::Provision::HasWifiCredential()`（191，T-144 合法消费）。
- `app::Binding`：`kBoundKey="bound_flag"`（沿用框架时期键名防存量失效）经 `Storage::nvs().GetInt<uint8_t>`（AC-62）。

### 8. `TaskSpec` / `TaskLauncher`（`task/include/task_spec.h`、`task/include/task_launcher.h`、`task/task_launcher.cc` · 20261101_task-launcher 新增 · **契约已冻结 2026-11-01**）

- **用途**：全工程任务统一创建门面（F-9/AC-74）；替代直接调用系统任务创建接口（白名单：门面实现 + 第三方 78__esp-ml307 + 宿主系统任务）。
- **入参（`TaskSpec` 常量描述符，六要素）**：
  - `name : const char*`——任务标识名（唯一，监控与总账按名索引）；
  - `stack_bytes : size_t`——栈字节数；
  - `priority : UBaseType_t`——FreeRTOS 优先级；
  - `core : BaseType_t`——绑核（-1 不绑核）；
  - `domain : TaskDomain`——`kInternalFirst`（片内优先→PSRAM 回退）/ `kPsram`（仅 PSRAM）；
  - `critical : TaskCriticality`——`kStartupCritical`（启动关键，失败由调用方中止）/ `kOptional`（失败降级）。
- **出参/失败语义**：`Launch(const TaskSpec&, handler_t entry, void* arg) -> bool`——成功返回 true 并注册句柄入运行时注册表；失败输出 ERROR 日志（任务名 + 片内/PSRAM 余量）并返回 false；**不中止、不重启**——中止/降级由调用方按 `critical` 决定（CHK-2）。栈创建走 `xTaskCreateWithCaps`（kInternalFirst：先 `MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT`、失败重试 `MALLOC_CAP_SPIRAM`；kPsram：仅 SPIRAM）。
- **兼容策略**：迁移原值平移（design §5.2 基线表）；既有静态栈任务（ota）保留静态创建形态、经门面登记（创建方式特殊化为白名单内特例，栈值入总账）。
- **监控取用**：`TaskMon`（同层）——`Launch` 成功即自动注册；监控任务周期采样 HWM 与片内/PSRAM 双堆水位，低于 Kconfig 阈值（`CONFIG_XZ_TASK_MON_*`，data-model §10）告警并节流；无对外写接口、无查询面（观测走日志与既有 REPL tasks/heap 命令）。
- **注册表生命周期（20261105_task-registry-lifecycle 新增 · AC-80）**：`bool UnregisterTask(TaskHandle_t handle)`——任务退出前（自删或跨任务删除前、句柄仍有效时）注销运行时注册表条目；与 `ForEachRegisteredTask` 共用递归互斥锁，重复注销幂等、返回是否命中。**不注销则条目句柄悬垂，TaskMon 的 `SampleTask` 解引用已释放 TCB 会触发 `LoadProhibited`**；同名重建任务亦须先注销旧条目。静态判据见 `test/boot/check_task_caps.sh` 规则 6。
- **覆盖 AC**：AC-74/75/76/77/78/79/80。
- **处理逻辑**：创建失败三路径（片内成功/回退 PSRAM 成功/双域失败）与放置决策纯函数（host 可测）见 design §5.1；外部登记条目 `kExternalTasks` 仅供总账聚合，不产生创建行为。

### 9. `TouchGesture` 判定纯逻辑与触摸输入归一契约（`device/touch_gesture.h` / `device/board.h` · 20261105_add-touch-events 新增）

- **用途**：把一次接触序列判定为**唯一**手势语义，供板级归一后经既有输入出口投递；不含板型分支、不感知状态、不读配置符号、不分配堆内存。取值面（事件 id / 载荷字段 / 阈值键 / 哨兵）见 `data-model.md` §11，本份只定接口行为。
- **入参**：① `TouchSample` 序列（接触起止坐标、`coords_valid`、`simulated`、接触与释放时刻）；② `TouchThresholds`（位移比例阈值、主轴占比阈值、点击时长上限、滑动时长上限，推荐默认见 `data-model.md` §11.3）。序列长度上界由调用方按采样周期保证。
- **出参**：`TouchVerdict { TouchGestureType type; TouchDirection direction; uint32_t duration_ms; }`。`type=kNone` 表示「无手势」——**调用方不得投递**；`direction=kNone` 表示非滑动或方向不成立。
- **错误·失败语义**：`coords_valid=false` 时只可能返回接触/点击类或 `kNone`，**绝不返回四向**；序列为空、时序倒置、超过滑动时长上限均返回 `kNone`；不抛异常、不打日志、不改入参。触摸控制器初始化失败时板级进入降级态（无事件、不阻断启动）。
- **兼容策略**：既有 `Board::EventId` 0~10 取值与 `EmitInput(EventId)` 无载荷重载零改判；新增事件一律走既有带载荷模板重载 `EmitInput(EventId, const T&)`；既有三击唤起窗口常量零改判，点击计数改由同一判定结果驱动以达成互斥（AC-88、CHK-8）。11 号保留位不占用。
- **处理逻辑**（五段）：① 板级采样成序列并填 `coords_valid` / `simulated` → ② 调判定纯函数得 `TouchVerdict` → ③ `kNone` 直接丢弃、不投递 → ④ 按 `type` / `direction` 映射到 `Board::EventId` 12~18 → ⑤ 在**板内**经 `EmitInput(id, TouchEventInfo{...})` 投递到既有 `kBoardEventBase`；状态相关方向判定不在本接口内，仍由主工程状态机完成。
- **覆盖 AC**：AC-80 / AC-81 / AC-82 / AC-83 / AC-84 / AC-85 / AC-86 / AC-87 / AC-88。
- **变更记录**：
  - 20261105_add-touch-events 新增判定纯逻辑与归一投递契约（结构化增量见文末 `API-CHA-04`）；契约未冻结，CHK/DEC 答复后定稿。

### 10. `DeviceToken` / `AuthHttp` / `AuthNetworkInterface`（`auth/device_token.h`、`auth/auth_http.h`、`auth/auth_network_interface.h` · 20261109_device-http-auth 新增 · **契约已冻结 2026-11-09**）

- **用途**：设备端 HTTP/WS 的统一设备身份来源与自动鉴权——OTA 下发的设备 HMAC 令牌为唯一设备凭证；HTTP 连接自动携带鉴权与设备标识头，消费方零改造；WS 同源取凭证。方案与取舍见 `design.md` §7；NVS 键面见 `data-model.md` §12（单点真源）。
- **`DeviceToken`（凭证单点，进程内唯一实例）**：`SetToken(const std::string&)`（空串不覆盖既有值；写穿透 NVS namespace `dvc_auth`/键 `ws_token`）、`GetToken() -> std::string`（内存缓存，启动经存储门面直载）、`Clear()`（仅供测试/诊断，生产链路零调用）。生产唯一写入方为 OTA 解析成功路径（AC-91）。
- **`AuthHttp`（装饰 `Http`）**：包装任意 `Http` 实例；`Open(method,url)` 前自动注入 `Authorization: Bearer <DeviceToken::GetToken()>`、`Device-Id`、`Client-Id`（设备 MAC，与 WS 握手同源）。让位规则（AC-92）：调用方显式 `SetHeader("Authorization", …)` ⇒ 自动注入不覆盖不拼接；按请求关闭开关 `SetAuthEnabled(false)` ⇒ 本连接不注入；令牌为空 ⇒ 不携带任何 `Authorization` 头。其余 `Http` 方法全部透传。令牌取值经注入式 getter（构造入参），host 可测。
- **`AuthNetworkInterface`（包装 `NetworkInterface`，header-only）**：`CreateHttp()` 返回 `AuthHttp` 装饰实例；`CreateTcp/CreateSsl/CreateUdp/CreateMqtt/CreateWebSocket` 全部透传（WS 令牌同源由 ws 子层经 `DeviceToken` 读取，不经此包装）。装配点：主工程应用装配处包装板级 `GetNetworkInterface()` 返回值，一次装配全消费方生效（AC-94：业务侧直连 `NetworkInterface::CreateHttp` 调用点归零，白名单＝本包装实现内部与第三方组件）。
- **错误·失败语义**：装饰器不改变底层 `Http` 的任何网络错误语义与状态码语义；注入失败（令牌空）按「无凭证」处理，不重试、不阻塞、不打 ERROR（Debug 级可观测）；凭证链路自身零重启、零黑屏路径。
- **兼容策略**：`78__esp-ml307` vendored 组件零改动；`Http`/`NetworkInterface` 既有接口签名零改判；sleep 既有 user_token 显式头经让位规则自动保留（显式优先）；服务端校验语义见 `design.md` §7.2（跨组件契约归 `moecat-auth` / `clock-theme` 台账）。
- **处理逻辑**（五段）：① 应用装配包装板级网络接口 → ② OTA 解析成功 setToken 持久化 → ③ 消费方 `CreateHttp()` 得 `AuthHttp` → ④ `Open` 前按让位规则注入鉴权与设备标识头 → ⑤ 服务端按用户 JWT 优先、设备 token 回落校验后进 handler。
- **覆盖 AC**：AC-91 / AC-92 / AC-93 / AC-94 / AC-97。
- **变更记录**：
  - 20261109_device-http-auth `API-CHA-04` · **frozen（20261109_device-http-auth-B1）** · 新增本节契约；原因：方案 A 需接口行为级真源承接 AC-91~94；关联 AC：AC-91~94、AC-97；batchId：`20261109_device-http-auth-B1`；对端同步：`spec.md` F-11、`design.md` §7、`data-model.md` §12、`integration-test.md` IP-10。

## C-2 跨接口流程（装配序与链路事实）

```
App::Init()                                   app.cc 行序（UT-52 实证）
 1 Storage::Init()                            （55；失败即 abort）
 2 ctx  = CreateContext() 或默认 new DeviceCtx  （二选一守卫）
 3 main_sm_ = CreateMainStateMachine() 或默认；main_sm_->Init()（通配自订阅）
 4 provision_ = ProvisionService 启动          （先于 5，保证订阅早于 12 广播）
 5 SetupEventListeners()（应用侧订阅）
 6 board_   = CreateBoardInstance()→framework::CreateBoard()；board_->Init()
 7 main_sm_->SetBoard(board_)                 （106）
 8 OnBoardReady()                             （112；app::App 覆写绘制 "Booting..." + Refresh，161–168）
 9 Bus().Post(kSystemEventBase, kBootComplete) （120）
```

- 启动分支：状态机收 `kBootComplete` → `kBooting` 出迁：`NeedsProvisioning()（查 board 网络设备的 RequiresProvisioning() 虚方法）? kProvisioning : kRunning`（AC-60/65；以太网覆写 false ⇒ QEMU 不卡配网）。
- 配网出口：`ProvisionService` 成功 ⇒ `kProvisionOk` ⇒ 主轴迁运行入口（REQ-42 后不判绑定）；失败停留 A2；`skip/ok/prov` REPL 或板级 `kSkip/kConfirm/kEnterProvision` 输入参与（AC-61/65）。
- 绑定判定：仅 `kRunning` 下、`kCloudUp`（C 轴就绪，应用域事件）之后、`!IsBound()` ⇒ `kDeviceBindingMode`；`kBindOk` ⇒ 入口（AC-62）。
- 链路事实自产：QEMU `ETHERNET_EVENT_CONNECTED 前 ⇒ EmitNetworkConnecting`、`DISCONNECTED（qemu_network.cc:167）⇒ 置低链路 + EmitNetworkDown(:171)`、失败 ⇒ `EmitNetworkConnectFailed`（AC-64/66）；1.75C 无 STA 主链路 ⇒ 中文注释占位**不虚拟**。
- 状态变化不回灌：广播经同一总线，状态机 `OnEvent` 对 `kStateEventBase` 早返回（AC-45/47/50）。
- 触摸输入链（F-10）：板级采样 → 判定纯函数得 `TouchVerdict` → 板内归一映射 `Board::EventId` 12~18 → `EmitInput(id, TouchEventInfo)` → `kBoardEventBase` → 上层订阅；虚拟板命令注入走**同一链**并置 `simulated=true`，无坐标真机板置 `coords_valid=false` 且不产方向事件，判定为 `kNone` 不投递（AC-82/84/87，接口见 C-1 §9）。 [← 20261105_add-touch-events]

## C-3 内部边界与归属表

| 框架子目录 | 本组件在册？ | 规格主权 |
| --- | --- | --- |
| app / device / event / state / storage / provision | ✅ F-1~F-7 | 本组件 |
| ws | 边界事实（板级无关、不违依赖） | `specs/specs/websocket2/`（已迁移） |
| transport / mqtt / message | 同上 | `specs/specs/transport/`（已迁移） |
| mcp（含 host 双态 `ESP_PLATFORM`） | 扫描域豁免（偏差⑦） | `specs/specs/mcp/`（已迁移） |
| display_font | 仅供给侧依赖传递（REQUIRES lvgl 注记） | `specs/specs/font-render/`（已迁移，其 AC-11 含 qemu 点阵回落） |
| device/wake.h + kWakeEventBase | 发牌在册、语义不在册 | `specs/specs/wake/`（已迁移） |
| provision 服务端语义（配置页/凭据写入细则） | 接口面在册（AC-69） | `specs/specs/wifi-provisioning/`（已迁移） |
| board_qemu / board_waveshare_amoled_175c / board_moe | 契约面在册（F-3） | `specs/specs/qemu|board-waveshare-amoled-175c|board-moe/` |
| main/state 派生面、C 轴、业务态、AppEventId | 消费登记（C-1.7） | xiaozhi-service / clock-theme / digital-human / ota 等台账 |
| `device/touch_gesture.h`（新增）+ `device/board.h`（既有改写） | ✅ F-10（C-1 §9） | 本组件；板级三处接线落点归各板组件规格（DEC-12） |

## § 偏差与对齐记录（20261020_framework，全量 ①~⑪）

> 逐条 = 旧文口径 vs 现码事实 vs 改判动作；spec.md F 正文已按现码重写，本节为裁定过程真源。

- **① littlefs 挂载标签/基路径**：旧 tasks T110 记 label=`storage`、base=`/storage`；现码 `storage.cc:13-14` 为 `"assets"`/`"/assets"`，两板 partitions.csv 与板注释三方一致。判：规划期口径漂移、非缺陷；AC-58/UT-56 按 assets 读。
- **② 显示内容退役**：旧 AC-57② 断言 qemu_display.cc 含 `hello world` 字面、旧 AC-67④ 断言 `rendered_once_` 幂等标志 + 演示渲染分支——现码三处实证 0 命中；显示设备只留绘制原语（REQ-37⑦「内容归调用方」被彻底执行），运行画面归时钟主题/数字人。判：漂移改判（DEC-3）。
- **③ 板级 Kconfig 复活**：旧 AC-33「板组件无 Kconfig」、AC-34/35/37「零 CONFIG_BOARD_*」——现 `board_qemu/Kconfig` 存在（PROVISIONING/CONSOLE_REPL/MIC_INPUT_GAIN_PCT 三行为项）、config.h:38 `#ifdef CONFIG_BOARD_QEMU_PROVISIONING`。判：硬件常量/行为开关二分裁定，断言收窄（DEC-4）。
- **④ 注释污染假红**：AC-13 原 `grep -c CONFIG_=0` 因板 CMake 注释内 IDF 开关说明文字假红 ⇒ 改「注册语句不在 if 块内」结构判据；AC-49 原 `\bnet_state` 裸串误中主工程 `app_net_state` 文件名与框架 ws 层注释 ⇒ 词边界精确口径；AC-60 `kBootComplete` main 侧命中仅注释；AC-56 整串匹配失效。判：口径精确化，历史执行结论不受影响。
- **⑤ 板级配置头路径**：旧断言路径在板组件根；现为 `components/board_<x>/include/config.h`。判：路径口径更新（符号真源 data-model §8）。
- **⑥ 目录/计数演进**：设备头 15→**16**（wake.h）、事件声明/实现 6/2→**9/4**、状态声明/实现 **8/6**、业务态 6→**7**（kClock）、main INCLUDE_DIRS →8 项、framework INCLUDE_DIRS →14 项、Board::EventId 追加 kUserText/kHumanAction/kUserAbort(8–10，REPL 供给增量)。判：REQ-25/30/35/47 与时钟主题/数字人台账的合法增量，AC-20/30/40/46/56/9 计数口径按现状更新。
- **⑥′ 真机字形供给换代**：旧 AC-67③ 要求 1.75C `kGlyphs` 内嵌点阵含文案字形——现该板显示适配器走 `font_has_glyph/blit_glyph` 字体渲染路径（waveshare_display.cc:270–271），点阵表不存在。判：漂移改判归 font-render 域（DEC-3 附注）。
- **⑦ 扫描域 scoped**：AC-5 原扫 `framework/src/`（目录已不存在）、AC-31 原全树零 `ESP_PLATFORM`（mcp 子层双态在册）。判：扫描域按能力层与跨组件归属重切（REQ-47/⑥ 同族）。
- **⑧ 监听器溶解**：旧 AC-45 应用侧子项断言独立 `StateChangeListener` 文件/符号——现不存在（main 侧 grep 0）；消费并入 `app::App::OnEvent` 过滤。判：口径改读结果（AC-45）。
- **⑧′ AC-60 残留判据修正**：原断言「main 零 `HasWifiCredential`/零 `kBootComplete`」被现码推翻（app_state_machine.cc:191 合法消费、:301 注释）。判：改读「main 零 NVS 键名字面 + 不自行实现启动分支」（checklist 摘要）。
- **⑨ sdkconfig 隔离**：旧 AC-46「三连取证」/AC-36「rm sdkconfig」类断言被根 CMakeLists `set(SDKCONFIG sdkconfig_${BOARD})` 机制根治。判：主路径改隔离口径、历史取证存档双轨（DEC-6，AC-71 补录）。
- **⑩ 第三板 moe**：旧文双板（qemu/1.75C）口径；现板集含 `board_moe`（自带 CMake/Kconfig/partitions/sdkconfig.defaults）。判：AC-13/71 扫描域扩三板；moe 规格主权归 `specs/specs/board-moe/`。
- **⑪ 历史取代链存续**：AC-2/3/6/7/10/11/16/19/24/26/28/29 的撤销/取代口径（dev_sm_* 函数式 → 类化；注入 → 单例；InputRouter → 板内归一；AC-29 台账）原号存续不删除，集中索引 UT-70。

## § 校正记录（旧文件自相矛盾留痕）

- **(a)** 旧 `requirements.md` front `status: implementing` vs changelog 多数轮次记「闭环/PASS」——非矛盾扩大化：个别运行项确未归档，迁移后以 spec 状态行 + 验证状态汇总表消歧（implementing，理由逐条见状态行括注）。
- **(b)** REQ-19：旧 tasks T56/T57/C7 未勾选 vs V20 记「REQ-19 闭环」——同轮任务勾稽断裂；现结构侧全部实证补判（TP-14~21），构建勾稽归 UT-72 存档，不再追补勾选。
- **(c)** AC-40 在旧 spec 两处（REQ-13 节与 REQ-22 节）重复定义、判据不同——合并为单条全树唯一定义（REQ-22 现势口径），REQ-13 时代语义归 AC-24 取代链。
- **(d)** AC-64 旧文验证结论句被截断、且 REQ-44 的明细错位出现在 AC-65 反例段——迁移按旧 changelog 原始记录**修复归位**（本文件与 spec F-7 已按修复后口径书写），不改历史事实。
- **(e)** AC-60/65/66/67 代码全部落地但 V-53/V-57/V-58/V-60 及对应 C 无运行/构建结论归档——「有实现、有结构、缺结论」三态如实分列：结构本轮补判 PASS，结论级保持未闭环（不冒认）。
- **(f)** REQ-47 有 tasks 预留位（T-148~T-152/V-59/C-35）与 changelog 落地记录，但旧 spec 无专属 AC（仅 AC-27/AC-61 内联）——补录 AC-68/AC-69；预留任务位未逐条勾满的事实归档于 tasks。
- **(g)** AC-32 空号（REQ-19 轮 AC-33~37 跳号并行史实）与 REQ-18 空号（并行写入方避让）——保留占位、不回填、不重排。

## § 口径迁移台账（摘要 + 指针）

- **AC-29 链**（函数式→单例→入口基类→文件化）：AC-11/45/50/52/53/54/56 的 AttachBus/监听器/就地装配子项逐级迁移读法总表——旧 design 的台账现由 spec 各 AC「口径」句 + 本文件 C-1/C-2 承接；执行命令一律 quickstart。
- **AC-44/46/49/50/51/52/53/54/55/56 路径/作用域迁移清单**：net_state→wifi_state（TP-45/41）、main/state 裸目录→include（UT-8）、app_entry→application（UT-12）、`src/` 与壳 include 撤销（TP-6/7）、device_ctx_t→DeviceCtx（UT-10）、Include 整串匹配→判读式（UT-11）、AC-51 部分取代 AC-26 + scoped 更正——各条已在 spec 对应 AC 内就地标注，此处仅作索引不重复正文。
- **REQ-42/45/47 三段链**：绑定判定出启动分支（AC-60/62）→ 配网出口事件化（AC-61）→ 配网服务与事件域上提框架（AC-68）——运行结论档案（2026-09-16 三段迁移观测，端口 5597）记录于 **REQ-47 前事件形态**，REQ-47 后未重跑，UT-74 复验目标在册。

**变更记录**
- 20261020_framework 建档：接口契约按现码逐接口锚定（装配序/SetBoard:106、OnBoardReady:112、kBootComplete:120、qemu_network:167/171、app_state_machine:74/89/93/107/154/173/191 等行号为本轮只读实证快照，行号仅作定位辅助、以符号判据为准）；偏差①~⑪、校正 (a)~(g)、口径迁移台账全量登记。
## § 变更记录（追加式）

- 20261101_task-launcher 新增 C-1 §8 `TaskSpec`/`TaskLauncher` 统一任务创建门面契约（F-9/AC-74~79）：六要素描述符、Launch 失败语义（仅上报不中止）、放置回退、监控自动注册；迁移原值平移基线见 design §5.2，Kconfig 键面见 data-model §10。
- 20261105_task-registry-lifecycle（真机崩溃 Bug 修复回流）§8 新增 `UnregisterTask(TaskHandle_t)` 契约与注册表生命周期红线（AC-80）：任务退出前须注销句柄、与遍历共用递归互斥锁、重复注销幂等；`Launch`/`RegisterTask`/`ForEachRegisteredTask` 原契约不变。
- 20261105_add-touch-events `API-CHA-04` · **pending-impl-sync** · 新增 C-1 §9 判定纯逻辑与归一投递契约、C-2 触摸输入链、C-3 落点行、头部基线符合性结论；原因：方案 A 需接口行为级真源承接 AC-80~88；关联 AC：AC-80~88；batchId：`20261105_add-touch-events-B1`；对端同步：`spec.md` F-10、`design.md` §6、`data-model.md` §11、`integration-test.md` IP-8/IP-9。契约未冻结，CHK/DEC 答复后定稿。
- 20261109_device-http-auth `API-CHA-04` · **frozen（20261109_device-http-auth-B1）** · 新增 C-1 §10 `DeviceToken`/`AuthHttp`/`AuthNetworkInterface` 契约、`design.md` §2 落位补充（auth/ 子层）；原因：方案 A 需接口行为级真源承接 AC-91~94；关联 AC：AC-91~94、AC-97；batchId：`20261109_device-http-auth-B1`；对端同步：`spec.md` F-11、`design.md` §7、`data-model.md` §12、`integration-test.md` IP-10、`quickstart.md` §13。契约已冻结（用户授权直进实现，裁定留痕 `checklists.md`）。

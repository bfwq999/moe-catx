# 数据模型：wake 组件（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 本组件**无数据库表、无 NVS 键、无构建期配置项、无资源文件**（提示音为日志占位兑现、表情资源属 digital-human 组件、语音检测模型属二期未落地）。本文承载：事件与载荷、枚举与常量、状态判定表、表情/提示名集、日志锚点表——即 `./spec.md` 与 `./integration-test.md` 所引用**全部数据口径的真源**。符号所在文件见 `xiaozhi-esp32-embedded2-api.md`。

## 1. 事件与载荷（跨层唯一耦合面）

| 事件 | 基 / id | 载荷 | 生产者 | 消费者 | 语义 |
| --- | --- | --- | --- | --- | --- |
| 检测到唤醒词（硬件事实） | `kWakeEventBase` / `framework::WakeDevice::EventId::kWakeWordDetected = 0` | `framework::WakeWordInfo{ char word[16]; }`（`\0` 结尾、可平凡拷贝、超长截断） | **无**（`EmitWakeWord()` 全仓 0 调用点；二期真检测接入，AC-18） | 应用主类入口 + 状态机方向判定 | REQ-1/2/4 |
| 唤起聆听（等效输入源） | `kBoardEventBase` / `framework::Board::EventId::kVoiceListening` | 无 | 板级：控制台命令 `"wake"` 经 `ConsoleCommandToEvent` → `EmitInput`（按键同理） | 同上（与上一行走同一方向判定与同一收敛入口） | REQ-4/7 |
| 主状态变化 | `kStateEventBase` / `kMainStateChanged` | `framework::MainStateChange{from,to,primary_from,primary_to}` | 框架状态机（唯一写回点） | 应用主类（检测开关 + 生命周期编排 + 数字人同步） | REQ-5/7 |
| 唤醒失败出口（**死路径**） | `kAppEventBase` / `app::AppEventId::kWakeFailed`（序号 **4**） | 无 | **无生产者**（`PostWakeFailed()` 零调用者） | 状态机分支保留（运行态 ⇒ 待机态） | 见 AC-26 / 偏差② |
| 会话空闲超时 | `kAppEventBase` / `app::AppEventId::kXiaozhiIdleTimeout` | 无 | 会话应用内部超时回调 | 状态机（会话态 ⇒ 待机态） | AC-15/AC-26 |
| 云端态（C 轴） | `kAppEventBase` / `kCloudUp` / `kCloudDown` / `kCloudConnecting` | 无 | 传输/协议侧 | 会话应用（兑现挂起监听 + 基线表情）、状态机 | AC-11/AC-19/AC-20 |
| 绑定相关 | `kAppEventBase` / `kBindOk` / `kBindStateSynced` | 无 | 绑定桩 / OTA 下发 | 状态机重判 | AC-25（判据真源 xiaozhi-service） |

- 事件名字面（可观测性，`framework::EventName(base,id)`）：`kWakeEventBase::kWakeWordDetected`（`components/framework/event/event_names.cc:66-69`）。
- 事件基声明/定义：`components/framework/event/include/event_bases.h:28` / `event/event_bases.cc:13`。
- **呈现指令不经总线**（REQ-22 / AC-22）：原 `(kAppEventBase, kEmoteChanged)` + `EmoteChange` 已删除，全仓 0 命中；冗余归一事件 `kWakeRequested` + `WakeRequest` 已删除，全仓 0 命中。

## 2. 关键常量与定时器

| 名称 | 值/类型 | 含义 | 口径 |
| --- | --- | --- | --- |
| `kRevertDelayUs` | `30ULL*1000*1000`（30s） | 离线暂态表情自动回退（释放画面）时长 | REQ-10 / AC-10；esp_timer 名 `"wake_revert"`，一次性、`skip_unhandled_events=true` |
| 静默超时时长 | `GetVoiceTimeoutMs()`，缺省 `30000` ms | 会话空闲即退出：停会话 + 投超时事件回待机 | AC-15/AC-26；**时长真源在 ota 组件**（云端下发字段，`specs/specs/ota/` F-6/AC-16），本组件只消费 |
| `kWakeTag` | `"wake"` | 唤醒语义与表现端口日志 tag（应用主类与会话模块同名常量） | AC-8/10/11/13/16/19/21 锚点前缀 |
| `kDefaultWakeWord` | `"hi"` | 唤醒词缺失/空串时的默认标识；等效输入源直接使用它 | AC-23 / UT-18 |
| `WakeWordInfo::word` | `char[16]` | 载荷定长容量（含 `\0`，实际可用 15 字节） | 载荷护栏（工程约束） |
| `emote_return` 定时器 | 3s（属 digital_human 呈现侧接管交还，非本组件契约） | 临时表情交还 | 会话全程接管下由归属门控决定是否起定时器（真源 digital-human F-4） |

## 3. 状态判定表（唤醒方向 + 检测开关，两张表）

### 3.1 唤醒目标态判定（`WakeTargetState(cur)`，两来源共用唯一实现）

| 当前主态（类别） | 目标态 | 依据 |
| --- | --- | --- |
| `kScreenOff` / `kSleepMode` | `kClock`（先恢复可交互，本次不开会话） | REQ-14 / AC-14 |
| 运行态一级（`kClock` / `kIdle` / `kAiChatting` …）且**未绑定** | `kDeviceBindingMode`（不开会话、不上报、提示"请先绑定"） | AC-25（判据真源 xiaozhi-service AC-32/33） |
| 运行态一级且已绑定 | `kAiChatting`（会话态；再唤醒为重入） | REQ-7 / AC-6 / AC-13 |
| 启动 / 配网 / 绑定 / OTA 等非运行态 | **返回当前态**（不迁移；入口日志仍可见 = 不静默丢弃） | REQ-11 / AC-12 |

- 会话态进入后的启动只发生在生命周期入口（`XiaozhiApp::Start()/Resume()` ⇒ `StartChat(pending_wake_word_)`）；开机入口态由常量 `app::kBootEntryAiChat = false` 决定 ⇒ 默认 `kClock`（会话不作开机入口）。

### 3.2 检测开关随状态（`DetectionEnabledFor(to)`）

| 目标态 | 开/关 | 备注 |
| --- | --- | --- |
| `kClock`（钟表待机）/ `kIdle` / `kSleepMode` / `kScreenOff` | **开** | REQ-5 / AC-16 |
| `kMusicPlaying`（音乐播放二级态，常量真源 `specs/specs/music-playback/specify/xiaozhi-esp32-embedded2-api.md` §1） | **开** | 20261111_music-wakeup / AC-29（对端 music-playback AC-6）：播放全程可唤醒 |
| `kAiChatting` / 配网 / 绑定 / 启动 / OTA / 关机 / 故障 | **关** | 同上 |
| 任一态但设备取用为空（不提供该能力的板） | 静默跳过、不报错 | AC-3 / AC-27 |
| 任一态但能力不可用（降级实现） | 空操作返回成功、不投事件 | AC-3 |

## 4. 提示与表情名集（表现端口的取值口径）

### 4.1 提示音（`PromptId` → 日志字面）——本轮为日志占位兑现，非音频资源

| 枚举 | 字面 | 触发点 | 需求 |
| --- | --- | --- | --- |
| `kAckIAmHere` | `i_am_here` | 唤醒本地即时反馈 | REQ-9 / AC-8 |
| `kNetworkConnecting` | `network_connecting` | 窗口期（协商中 / 重协商已发起） | REQ-12 / AC-11 |
| `kNetworkUnavailable` | `network_unavailable` | 失效期（重协商无法发起） | REQ-10/12 / AC-10/11 |
| `kNeedBinding` | `need_binding` | 绑定前置拦截（唤醒入口与会话入口两处） | AC-25 |
| （default） | `unknown` | 未覆盖枚举 | — |

### 4.2 表情（按字符串表情名，无枚举；旧 `EmoteId` 已删）

| 名字 | 语义 | 呈现点 | 需求 |
| --- | --- | --- | --- |
| `neutral` | 会话态基线 / 释放后的回归基准 | 就绪分支、`kCloudUp` 兑现挂起监听、`ReleaseEmote` | REQ-19 / AC-19；REQ-21 / AC-21 |
| `crying` | 离线暂态表情（配 30s 回退定时器） | 失效期反馈 | REQ-10 / AC-10 |
| `smile` 等 | 真实表情名（由呈现载体的主题决定） | 下行情绪驱动（属 xiaozhi-service / digital-human 口径） | REQ-21 |
| ~~`clock`~~ | **伪表情名，已废止**：`clock` 不再是表情名 | "回退"语义 = `ReleaseEmote`（释放共用视图，数字人回归 `neutral`，钟面由待机应用下个刷新周期恢复） | REQ-21 修订 / AC-10 锚点 |

- 表情名的解析与主题存在性判定属 digital-human 组件（其 F-3 名称映射、未知名忽略）；本组件只负责在唤醒链路把表情名交给共用视图门面。

## 5. 日志锚点表（AC 验证手段引用的**唯一真源**）

| 锚点（tag: 字面模板） | 产生处 | 被哪条 AC 引用 |
| --- | --- | --- |
| `wake: wake request: <词>` | 应用层唤醒入口 | AC-5, AC-12, AC-23 |
| `wake: detection=on\|off` | 检测开关 | AC-16 |
| `wake: detection 切换失败 (err=%d)`（警告级） | 开关返回非成功 | AC-3（不应出现） |
| `wake: ack` / `wake: prompt=<字面>` | 本地反馈 / 离线反馈 | AC-8, AC-9, AC-10, AC-11 |
| `wake: send wake word detected: <词>` | 唤醒词上报 | AC-7, AC-23 |
| `wake: abort (reason=wake_word)` | 再唤醒打断 | AC-13 |
| `wake: emote=<名>` | 表情动作 | AC-10, AC-19, AC-21 |
| `emote: emote=<名> (转发数字人)` | 共用视图转发回执 | AC-21 |
| `emote: emote released (小猫回归 neutral)` | 表情释放 | AC-10, AC-21, AC-26 |
| `emote: show <名> 被拒：时钟帧绘制中，放弃该帧`（警告级） | 互斥拒绝 | AC-22 |
| `state: 主轴状态变化 <前> -> <后>（一级 <…> -> <…>）` | 框架状态机 | AC-6, AC-12, AC-14, AC-15 |
| `xiaozhi: start chat (running)` / `stop chat (stopped)` | 会话生命周期 | AC-8, AC-15, AC-26 |
| `QemuWake: 本板不具备本地语音唤醒能力，唤醒检测降级（IsAvailable=false）` | 虚拟板降级实现 | AC-2, AC-3 |
| `Ws175cWake: 本板本地语音唤醒能力尚未接入，唤醒检测降级（IsAvailable=false）` | 真机板降级实现 | AC-2, AC-3 |
| `唤醒词模型切换: <name>` / `唤醒词模型下载完成: <name> (<n> 文件)` | WakeModelUpdate worker（下载/切换成功） | AC-31, AC-32 |
| `唤醒词模型下载失败, 保持当前词` / `唤醒词模型校验失败, 清理半成品` / `唤醒词模型不可用, 回退默认词` / `唤醒词模型名非法: <name>` | WakeModelUpdate 降级分支 | AC-32 |
| `Wake word(<name>), freq: <f>, chunksize: <c>` | EspWakeWord 装载（SetModel 后含新模型名） | AC-30, AC-31 |
| **不在现码**：`[wake] detected`、`[emote] draw <名>`、`EXPRESSION ENTER E%02u`、`qemu.display: frame pushed`（后者已被注释停用）；`称呼命令词已装载`（20261118_wakenet-switch 起 MultiNet 链废止） | — | AC-2（应为空）、AC-21 旧锚点废止（偏差③/⑤）、AC-33 残留清零 |

## 6. 迁移与回滚

- N/A：本组件无持久化结构、无配置项、无资源；行为随固件重编译生效，回滚即回退代码。二期真检测引入的依赖/模型参数按既有约束全部落**板级组件**（`idf_component.yml` / 板级 `sdkconfig.defaults` / 板级配置头），框架与应用层零改动——该"目录即代码"落位口径自旧 `design.md` §四/§五 迁入，其中"一期不新增 Kconfig / 不新增任何资源"两条现状仍然成立。

## 变更记录

- `20261020_wake` 自旧 `design.md` §1/§三（字段产出契约）/§五（注册项与配置）拆分迁入并按现码对齐：事件表新增"无生产者"两列事实（唤醒词事件、失败出口）、`AppEventId` 序号修正（偏差⑦）、常量表新增静默超时与默认唤醒词、表情表废止 `clock`（偏差③）、日志锚点表整表按现码重建（偏差⑤/⑥）。旧 `design.md` §四 中已废止的落位行（`clock_view` 订阅应用事件、`xiaozhi_service.*`、`SetEmote` 投事件）只作历史留在台账，不进本表。
- `20261111_music-wakeup` 增轮——§3.2 检测开关随状态表新增一行：音乐播放二级态 `kMusicPlaying`（常量真源在 music-playback 组件设计份）按**开**处理（AC-29；对端 music-playback AC-6）。检测策略其余行零变更。- `20261118_wakenet-switch` 增轮——锚点表新增 WakeModelUpdate 四行（装载/下载/降级/非法名）与默认词常量口径（默认模型 `wn9l_nihaoxiaozhi_tts3`、模型根 `/assets/wake_word`、下载半成 `.part` 后缀、sha256 64hex；常量真源 `xiaozhi-esp32-embedded2-api.md` §6）；MultiNet 旧锚点标注废止（AC-33）。零 NVS/零迁移不变（目标词不落 NVS，DEC-5）。

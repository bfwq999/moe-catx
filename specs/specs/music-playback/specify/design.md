# design.md — music-playback 设计主纲（聊天态音乐播放与播放期语音唤醒）

> 本份是音乐播放组件的技术主纲（"怎么做"），只引 spec 的 F/AC 编号、不重写需求。分文件：`xiaozhi-esp32-server-api.md`（服务端泵与信令契约）、`xiaozhi-esp32-embedded2-api.md`（设备侧状态与播放契约）、`data-model.md`（内存态与配置口径）、`integration-test.md`（跨单元集成测试设计）。
>
> 基线符合性：通过（`xiaozhi-esp32-server/AGENTS.md`：新代码落 `core/handle/` 既有目录、插件落 `plugins_func/functions/`、**零 DDL 不触 `sql/`**、禁用 vp-config——本需求零表零字典合规；`xiaozhi-esp32-embedded2/AGENTS.md`：依赖方向 `main → board_<x> → framework`——本组件全部落 `main/music_playback/`，框架与板级**零改动**、板级无关（QEMU 与 moe 板共用）；两工程均无「跨工程基线」小节，按 constitution I-5 只核工程特有条款，不阻塞）。

## 1. 技术方案总览与设计思想

**总体取向：音乐与对话播报通道解耦（已裁定）。** 服务端不再把整首歌塞进 TTS 句子队列，改为独立音乐泵：`play_music` 工具受理后先走既有 TTS 通道播引导语，等音频队列清空（服务端定序，已裁定）再起播独立泵——下发独立音乐信令 + 按独立路由封装的音频帧。设备端新增"音乐播放"运行二级态（对齐 sleep 组件先例形态）：态内经独立订阅收音乐帧播放、检测保持开启；唤醒命中走既有收敛入口迁移回会话态，服务端按停泵触发器集合终止音乐流。三态互斥（待机/会话聆听/音乐播放）使"播放期上行静默"（AC-8）与"检测开限定音乐态"（AC-6 主缓解）均为结构性达成，无需新增上行门控代码。

**关键取舍与理由：**

1. **独立信令类型，不复用睡眠音乐的 `music` 类型**：消息通道按类型多播给全部订阅者，复用会使睡眠应用误收聊天音乐信令；新类型 + 独立路由值让两套音乐流零耦合，sleep 组件零改动（路由/类型值由消费方自持，传输机制层零业务名——transport 组件经核实**零增量**）。[← 20261111_music-wakeup]
2. **独立路由值 = 3**（睡眠音乐为 2）：帧头路由字节由发送方封装、设备端按路由订阅，取值不冲突即隔离；服务端 hello 已无条件声明 audio_route，v3 帧全程可用，无协商增量。[← 20261111_music-wakeup]
3. **设备端新增二级态而非会话态内叠加标志**：会话态内加标志会破坏 wake 组件"检测开关随状态"的状态级判定纯度（AC-16 状态表），且把音乐播放职责散进会话应用；二级态让生命周期、画面归属、音频管线归属全部单点（对齐 sleep 组件 `kSleepMode` 先例：二级态常量 + 进入/退出事件 + 应用注册）。[← 20261111_music-wakeup]
4. **起播时序服务端定序（已裁定）**：服务端在引导语 TTS 音频队列清空后回调起泵；等待期收到打断/替换点歌即取消/替换泵任务。设备端不做"等播报结束"门控。[← 20261111_music-wakeup]
5. **停泵触发器唯一集合**：曲目播完 / 打断信令受理 / 唤醒受理信令（listen detect）受理 / 连接关闭 / 替换点歌。打断信令受理复用既有打断处理链路（清 TTS 队列 + 回播报结束信令）并追加停泵联动；唤醒受理链路（`core/handle/textHandler/listenMessageHandler.py`，符号真源）追加停泵联动（xiaozhi-service server 份增量登记该受理处行为扩展）。[← 20261111_music-wakeup]
6. **打断不依赖设备显式 abort**：唤醒命中于音乐态时，设备走既有唤醒响应（本地反馈 + listen detect 上报）即可触发服务端停泵；打断信令受理仍是触发器之一（覆盖按键打断等既有路径）。[← 20261111_music-wakeup]
7. **抗自唤醒 = 结构性隔离（已裁定细化）**：检测开仅限音乐态（TTS 播报态仍关）+ 音乐期上行静默；播放音量 duck 档、麦克风能量门控、`esp-sr` AFE/AEC 登记升级条件（无 AEC 现状下持续 duck 不能真正消除误唤醒）。[← 20261111_music-wakeup]
8. **音乐自然播完回钟表待机（已裁定）**：不回会话态，避免陈旧会话续期与空聆听窗口；唤醒打断路径由唤醒方向判定迁入会话态（既有 `WakeTargetState` 运行态分支天然覆盖新二级态，无需修改）。[← 20261111_music-wakeup]
9. **复用清单**：服务端——`build_audio_frame`（v3 帧封装）、Opus 编码工具、ffmpeg 解码、hello 协商、打断处理链路、音乐目录扫描（`play_music` 既有曲库缓存）；设备端——消息通道类型订阅与音频路由订阅机制、编解码器门面、应用生命周期管理器、二级态状态机机制、单一视图呈现机制。**不改动**：sleep 组件全链路（route-2 / `music` 类型 / 睡眠泵）、transport 机制层、框架层。[← 20261111_music-wakeup]

**数据流/控制流主干（server 侧）**：点歌受理 → 引导语入 TTS 队列（既有路径不变）→ 队列清空事件 → 音乐泵启动（读曲库文件 → ffmpeg 解码 → Opus 编码 → 按路由 3 封装下发；起播前置独立音乐信令、终态下发停止信令）→ 触发器集合命中 → 泵终止 + 停止信令。

**控制流主干（device 侧）**：音乐信令订阅（独立类型）→ 进入二级态事件 → 状态机迁移（保存退出语义）→ 应用管理器前台切换（会话应用 Pause=停会话；音乐应用 Start 开启音频管线）→ 按路由 3 订阅收帧播放 → 停止信令/断连 → 退出事件 → 回钟表待机；唤醒事件在音乐态下由既有收敛入口与方向判定迁入会话态。

## 2. 技术上下文

| 项 | 取值 |
| --- | --- |
| 设备端 | ESP-IDF v6.0.2 / esp32s3 / C++；消息通道 + 音频路由机制已在框架层；编解码器经板级编解码器门面 |
| 服务端 | Python 3.10 / websockets 14.2 / aiohttp；音频转码依赖 ffmpeg；帧封装工具与流控既有 |
| 音频参数 | 音乐流与对话下行同参：Opus、60ms 帧（对齐睡眠泵取值与既有帧节拍） |
| 测试 | 设备端 host 纯逻辑测试（PC gcc/cmake + Unity）+ QEMU 集成；服务端 pytest；端口纪律——QEMU 用 5590–5599 段，服务端测试实例不占 8000/8003/8013/8081，集成测试指向独立配置与端口 |
| 配置 | 服务端音乐目录沿用 `plugins.play_music` 既有配置键（目录/扩展名/刷新周期，真源 `data-model.md` §2）；**无新增配置键、无 DDL、无平台配置** |
| 性能 | 起播时延目标：引导语结束到首帧音乐 ≤ 1s（本地文件解码无网络等待）；泵内存占用与睡眠泵同量级 |

## 3. Project Structure（源码目录结构）

```
xiaozhi-esp32-embedded2/                  # 设备端（新增 main/music_playback/，其余零改动）
├── components/framework/                 # 零改动（message_channel 路由分发、状态机机制、应用基类均既有）
├── components/board_qemu/ board_moe/     # 零改动（音乐播放板级无关，编解码经既有门面）
└── main/
    ├── music_playback/                   # ★ 新增：音乐播放应用（与 main/sleep/ 同构布局）
    │   ├── include/
    │   │   ├── music_playback_app.h      #   音乐播放应用入口（生命周期扩展点实现）
    │   │   ├── music_audio_sink.h        #   音乐音频汇（订阅/入队/门控输出，镜像睡眠音频汇）
    │   │   └── music_routes.h            #   音乐路由值常量（本组件自持，与睡眠路由值并存不冲突）
    │   ├── music_playback_app.cc         #   信令订阅、二级态进入/退出事件、生命周期编排
    │   └── music_audio_sink.cc           #   route-3 帧入队、输出门控（起播等待期静默/停止过渡期排空）
    ├── state/                            # 增量：二级态常量 + 进入/退出事件 + 迁移方向 case（对齐 sleep 先例落位）
    ├── application.cc                    # 增量：注册音乐播放应用（一行注册，机制既有）
    └── xiaozhi/                          # 零改动（会话应用无音乐职责）

xiaozhi-esp32-server/                     # 服务端（新增泵 + 工具改造 + 两处受理联动）
├── core/
│   ├── handle/
│   │   ├── chatMusicPump.py              # ★ 新增：聊天态音乐泵（独立信令 + route-3 帧下发 + 停止触发器）
│   │   ├── abortHandle.py                # 增量：打断受理追加停泵联动（触发器之一）
│   │   └── textHandler/
│   │       └── listenMessageHandler.py   # 增量：唤醒受理（listen detect）追加停泵联动（触发器之一）
│   └── connection.py                     # 增量：连接关闭时兜底停泵（对齐睡眠泵既有兜底形态）
└── plugins_func/functions/
    └── play_music.py                     # 改造：音乐文件不再入 TTS 队列；引导语后经队列清空定序起泵；替换语义
```

> 三处子工程 ID 一致：文件前缀 `xiaozhi-esp32-embedded2-*` / `xiaozhi-esp32-server-*` ↔ 上表目录 ↔ 各工程实际目录。

## 4. 基线符合性门禁（逐条）

- 依赖方向（embedded2 MUST）：`main → board_<x> → framework`，框架/板级零改动——合规（本组件全部落 `main/`，经既有门面取板级编解码）。
- 目录规范（embedded2 MUST）：新应用目录 `main/music_playback/` 与 `main/sleep/` 同构（声明 `include/` 与实现就近聚合）——合规。
- 服务端 DDL 规则（workspace 规则 MUST）：禁 vp-config、DDL 只落 `sql/`——本需求零表零字典零配置键，天然合规。
- 服务端目录规范（AGENTS.md）：消息处理链路落 `core/handle/`、插件落 `plugins_func/functions/`——合规。
- 端口纪律（workspace MUST）：测试用 QEMU 5590–5599 段、服务端测试实例不占用户常驻端口——已写入 integration-test 执行策略。

## 5. 复杂度 / 自研举证表

| 触发点 | 判定 | 举证 |
| --- | --- | --- |
| 基础设施能力是否自研 | 否（N/A 外的说明项） | 帧封装/编码/解码/流控/协商全复用既有；音乐泵为**业务逻辑**（信令语义 + 停止触发器 + 替换语义），非可第三方化的基础设施；第三方音乐播放方案（流媒体 SDK）与本地文件点播场景不匹配，不引入 |
| 超出简洁基线 | 否 | 设备端两文件一应用 + 服务端一泵，对齐 sleep 先例体量 |

## SPEC 增量日志（20261111_music-wakeup）

- D-CHA-01 状态 `pending-impl-sync` · 方向 设计→需求 · 变更项：§1 取舍 1~9、§3 目录结构 · 原因：解耦取向落定为独立信令 + 独立路由 + 二级态；经代码核实推翻原判两处（transport 零增量：路由值消费方自持；上行静默结构性达成：会话应用 Pause 即停会话）· 关联 AC-1~AC-14 · batchId `20261111_music-wakeup-01` · 对端需求份回写：`spec.md` F-1~F-3 正文与 AC-2/AC-6/AC-8/AC-12（F-CHA-01）。
- 归因：本条属设计决策与现状核实修正，非规范漏洞；不登记 feedback 候选，按 I-4.4.1 在此留归因。

## SPEC 增量日志（20261112_music-wakeup 修复轮）

- D-CHA-02 状态 `pending-impl-sync` · 方向 设计→需求 · 变更项：§1 取舍 3 补编排顺序动态化（对端 wake F-CHA-02）、AppManager Resume 分支补前台 Pause 修复 · 原因：同 wake F-CHA-02（检测采集被压掉）+ AppManager Resume 分支跳过前台 Pause 导致音乐→会话迁移时音乐应用不被拆收（双前台/管线叠加隐患） · 关联 AC-6、AC-7、AC-11 · batchId `20261112_music-wakeup-fix-01` · 对端需求份回写：wake spec F-CHA-02。

## SPEC 增量日志（20261125_afe-wake-bargein）

- D-CHA-03 状态 `pending-impl-sync` · 方向 需求→设计 · 变更项：取舍 6/7 补「音乐态 AFE 打断通路只留 `WakeCallback`、删除 `SetVadCallback`→`OnBargeInDetected` 调用」；AC-6~AC-10 判据零改动 · 原因：用户「修改afe，将打断能力改成通过唤醒才打断」方案 A 含音乐态一并移除 VAD 打断，回归 F-2 原规格（唤醒词唯一触发源） · 关联 AC-6、AC-7 · batchId `20261125_afe-wake-bargein-01` · 对端需求份回写：`spec.md` F-2（F-CHA-06）。实现落点：`main/music_playback/music_playback_app.cc` `StartBargeInMonitor` 删 VAD 回调注册、日志文案修正为 wakenet。服务端/移动端/协议零改动。

## 变更记录（本文件）

- 20261111_music-wakeup 新建本主纲：解耦取向、独立信令/路由、二级态、停泵触发器、起播时序、抗自唤醒细化、复用清单（AC-1~AC-14）

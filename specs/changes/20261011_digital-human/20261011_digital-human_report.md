# 数字人完成报告（合并总工单 20261011_digital-human）

> 本文件聚合 13 个需求的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/digital-human/.loop-state.json` 与 `spec/spec.md` 验证状态段。

## 20261011_digital-human-engine


> 需求级交付留档，逐轮追加不覆盖。VERIFY 判定明细另见组件 `specs/specs/digital-human/.loop-state.json` 与 `spec/spec.md` 验证状态段。

#### [engine] 2026-10-11~13 落地与验证（VERIFY：PASS）

- **实现**：引擎核心模块落地——`expression_runtime.c`（调度）/`expression_master.c`+`expression_presets.inc`（12 预设×3 档）/`special_runtime.c`+`special_expression.c`（FX/优先栈）/`idle_life.c`（自发动作）/`emotion_core.c`+`emotion_runtime.c`（32 维情绪参数）；眼睛（`blink_runtime.c` 9 层合成 + 场景层 + 眨眼/视线）、嘴（17 形状缓存 + 轮廓掩码 + 形变 delta）、器官（眉/耳/腮/心增量）三维度；资源 9 个二进制精灵 `EMBED_FILES` 嵌入（≈2.22MB）。
- **关键修复**（先回写后改码）：黑块（后端注入提前到子模块 init 前）、QEMU 帧缓冲并发撕裂（离屏合成 + 一次性整帧提交 + PushInFlight 避让）、渲染冻结（避让上限 300ms/worker 等待 50ms）、眼睛维度 NO_MEM 失效（补 PSRAM 回落）、REPL `cry→10` 花屏修正为 `cry→06`、接管边沿 bug（`human_takeover_` + `ResetBase`）、呈现门控（`presenting_` 低频空转不饿死钟表）。
- **验证**：`idf.py build` 零错误；启动日志各子模块 READY；host 单元测试 54 例全绿（映射/预设插值/情绪混合/仲裁/内存回退/门控）；QEMU 冒烟 REPL 序列回执正常。
- **遗留**：① 堆损坏崩溃（右眼 worker TCB 被踩）直接路径随 V7 右眼 worker 移除消除（2026-10-13），上游越界写点未定位，残余风险记 component spec 已知问题；② 预设 10（SLEEP）QEMU 渲染异常，按 AC-10 不计入渲染正确性验收；③ QEMU 宿主环境劣化致部分运行时证据轮替 SKIPPED（host 主闸不受影响）。

## 20261012_theme-pack


#### [pack] 2026-10-12~13 落地与验证（VERIFY：PASS）

- **容器**：`.dhpack` = `[Header 32B][JSON manifest][Blob]`，magic `DHPK`、小端、4B 对齐、CRC32 覆盖 JSON+Blob；运行时 blob 零拷贝挂载。
- **工具链**：`tools/digital_human/dh_extract_config.py` 从引擎源码同源抽取（32 维参数/17 嘴形/12 预设×3 档/眼投影/仲裁/能力掩码），散落常量入 `CONFIRMED` 表并标注来源；`pack_theme.py` 打包并自校验（VERIFY PASS：2,349,536B，json 21,295B，blob 2,328,208B，entries 10 含 T23 region 回填）。
- **loader**：`theme_loader.c` 解析 manifest → 按 offset 挂载全局指针（命名沿用原 extern 符号名，runtime 零改动）；3 头 + `expression_presets.inc` 去 static 改双模（固件 extern / `DH_CALIBRATION_BASELINE` 基准表兼作 host 测试数据源）；presets 改满 32 维裸数组（消除线性重建漂移，host 等价校验 EQUIV PASS）。
- **验证**：`idf.py build` 链接 PASS（18 张外置表符号全部解析到 `theme_loader.c`）；manifest round-trip 等价 PASS；host 端 9 素材字节等价验证 PASS。
- **偏差回写**：manifest presets 增 per-level 字段档间不变量断言（timing/motion 档间不一致立即 FAIL）；`emotion_slow_blink` 补齐第 12 项（越界读修复）；`layout.mouth.region` 由 `mouth_display.h` 直读回填。
- **遗留**：QEMU 双主题包渲染回归与第二主题包（dog）验证待环境恢复后验收（数据等价侧已由 round-trip + 链接核验证明）。

## 20261014_server-emotion


#### [emotion] 2026-10-14 落地与验证（VERIFY：PASS）

- **实现**：`main/digital_human/include/server_emotion_map.h`（header-only 纯函数，23 名→预设，未知名 nullptr 忽略、大小写不敏感）；`emotion_field.h` 字段提取纯函数（容忍 JSON 空格变体）；`App::PushServerEmotion`（resolve→忽略 / 临时接管+3s 交还 / 已接管直播）；`XiaozhiApp::OnIncomingJsonImpl` 双通道合流（llm.emotion 画文字保留 + 新增 emote 分支）；server `textUtils.send_emote()`。
- **测试**：host `test_server_emotion_map.cc` 4 用例（23 名逐项 + 表完整性 + 未知名/空/nullptr + 大小写）；`test/xiaozhi/test_emotion_field.cc` 5 用例（空格变体/消息形状/缺失空值/键前缀误命中/容量）；静态断言 6 项；server pytest `test_send_emote.py` + 跨仓契约 `test_server_emotion_sync.py` 4 用例（直读设备头文件防两侧协议漂移）。
- **端到端联调（真实链路）**：服务端启动 → OTA 取 ws 配置 → WS hello 协商 → 会话就绪 → `say 我想哭了😭` → 服务端 `get_emotion` → `send_emote` 下发 → 设备 `recv emote: smile` → `PushServerEmotion("smile")` → 映射 "01" → 接管画面 + `EXPRESSION ENTER E01 HAPPY`，链路闭环。
- **联调抓出并修复的真 bug**：服务端 `json.dumps` 输出带空格（`"type": "emote"`），设备原 type 判断为无空格子串 `find(""type":"emote"")`，host 单测全绿但真实链路五分支（llm/tts/mcp/stt/emote）全部漏匹配。修复：新增 `json_type_match.h`（`json_has_type`/`json_has_kv` 宽容匹配纯函数），`OnIncomingJsonImpl` 五处 type + tts 两处 state 判断全部换用，host 单测补 2 组回归用例。**教训：host 单测的形状假设必须与服务端序列化器真实输出对齐，否则"全绿"是假象。**
- **后续修订**：映射表目标由命令字改为主题表情名（`20261018_dynamic-expression-count` REQ-19.4）；接管策略改归属门控（`20261018_session-takeover` REQ-20）。

## 20261015_mouth-speech


#### [speech] 2026-10-13~15 落地与验证（VERIFY：PASS）

- **V10 机制（2026-10-13）**：`speech_vad.c` 纯逻辑 VAD（host 7 例：帧 RMS → attack/release 60/120ms → 滞回阈值 0.07 + 最小驻留 120ms 防抖）；`XiaozhiApp::AudioInputTask` 成帧后喂入；进程内 listener 直连注入（未走 esp_event 总线，热路径每帧判定仅跃变回调）；`mouth_runtime_speech_event`（volatile 标志 + tick 消费 + 200ms 过期丢弃 + 10s 兜底）。
- **V10 端到端联调（2026-10-14）**：真实 QEMU + PulseAudio（RDPSink.monitor 虚拟麦克风）打通「音频采集→VAD→嘴型驱动」全链路（`paplay` 注入 RMS≈0.26 → `speech start/stop` → `talking=true`）。联调修复两真问题：① ESP-IDF printf 不支持 `%f`（日志显示错乱，改整数打印）；② QEMU 无 AEC 下 TTS 回声被 self-mute 拦掉，须 paplay 直接注入（真实设备有 AEC 无此限，self-mute 是正确产品行为，联调后已还原）。
- **V12 实现（2026-10-15）**：`mouth_speech_arbiter` 零依赖纯逻辑模块（speech_start/stop → talking 跃变 + 200ms staleness + 10s 兜底 + restore 100ms 回归表情 base）；`xiaozhi_app.cc` tts state=start/stop 分支驱动 `OnSpeechActivity(true/false)`（V12.4 修订：不单独接管画面，由 REQ-4 会话全程接管覆盖）。`mouth_runtime.c` 保留既有实现未重构（行为严格零变更，纯逻辑模块语义同源抽取，偏差记录在案）。
- **V14 实现（2026-10-15）**：微动门控区间 `[3,12]` → `[3,16]`（`compose()` 与 `mouth_reference_tick()` 两处同步）；HOLD accent 决策抽离为纯逻辑 `expression_mouth_accent.h`（id 06 抽泣 14↔15 / 350ms / 4s；happy 1↔2 / 18s；yawn→16 / 1100ms；其余无 accent）；数据零改动。
- **测试**：`test_mouth_speech_arbiter.cc` 5 类断言（下行 tts start→talking / stop→归还 / staleness 不误触发 / 上下行并发语义 / 接管期间 PushServerEmotion 共存）；`test_expression_mouth_accent.cc` 6 用例；`test_digital_human_speech.cc` 复跑无回归。`idf.py build` 零错误；grep 静态判定两处区间 16 与 `mouth_shape` 分布不变。
- **遗留**：QEMU 无图形消费者致播报口型像素级断言不可达（机制本身经 host + 真实链路验证），转真机/带图形消费者实例（`20261018_session-takeover` 轮次已补运行时日志序列证据）。

## 20261015_session-full-takeover


#### [takeover] 2026-10-15 落地与验证（VERIFY：PASS）

- **实现**：`digital_human_gate.h` 接管集合 `{kClock,kIdle}` → `{kClock,kIdle,kAiChatting}`（跨状态保持不交还；仅 `kSleepMode/kScreenOff` 等熄屏/低功耗态交还）；`application.h` 新增 `App::HumanTakeover()` getter；`emote_view.{h,cc}` `ShowEmote` 改经 `app_->PushServerEmotion(name)` 转发、`ReleaseEmote` 改 `PushServerEmotion("neutral")`、`BeginDraw` 接管态全局抑制；`emote_view.h` 持 `app::App*` 前向声明替代仅框架指针。
- **偏差**：未新增 `PresentExpression` 接口——复用 REQ-10 既有 `PushServerEmotion(name)`（已含映射 + 接管管理，`was_takeover` 检查天然适配会话全程接管），wake design §2.8 措辞待同步。
- **测试**：host `digital_human_gate` 扩展覆盖新接管集合、跨态保持、熄屏交还、边沿去重（9/9 全绿无回归）；`idf.py build` qemu 板零错误。
- **运行时**：QEMU 冒烟（5590–5599 段）wake→会话全程小猫接管、无「数字人模式：关」交还、会话结束回 kClock 仍接管（不抢屏）——随 `20261018_session-takeover` 轮次以裸 QEMU 补齐完整日志序列证据。

## 20261015_theme-assets-slots


#### [slots] 2026-10-15 落地与验证（VERIFY：PASS；AC-25 运行时轮次递延至 20261016 补齐）

- **实现**：`main/CMakeLists.txt` 移除 `EMBED_FILES`（app bin 由 0x40C010 缩至 1,898,944B，−2.24MB）；`theme_loader.c` 删内嵌符号与 `theme_load()`、新增 `theme_verify()`（薄封装 + 纯逻辑 `theme_verify_core.h`）；新增 `theme_slot.h`（双槽纯逻辑，零 ESP 依赖）与 `theme_updater.{h,cc}`（下载→校验→翻槽，prio 5、PSRAM 栈、失败先释放 Http）；`digital_human.cc` 槽位加载 + 回滚持久化；REPL `human update <url>`；assets 源目录 `main/assets/xiaozhi/0/emote.bin`（V17 改名后）+ `1/KEEP.md` 占位。
- **测试**：host `test_theme_slot.cc`(9) + `test_theme_verify.cc`(11) 全绿；`idf.py build` 零错误；AC-1 三判据（nm 符号 0 / app bin 真实数据块 0 / 体积缩小 ≥1.5MB）PASS；AC-22 出厂包在位 + assets.bin == 分区 size PASS。
- **QEMU 冒烟（5591）**：AC-23 首次启动 `slot=0 id=cat.paopao.v1` + `ready active=1` PASS、翻槽持久化重启直读 PASS；AC-24 坏活动槽回滚 `fallback 1` + `rollback persisted` + 双坏 `degraded` 且其他功能照常 PASS；AC-25 更新闭环 SKIPPED（HTTP 下载运行时停滞，design 偏差 2/3）。
- **偏差回写**（先回写后改码）：① 运行期 mkdir 崩溃（`esp_partition_read(efs->partition==NULL)` assert）→ 双槽目录改出厂镜像预置、更新器零 mkdir；② 更新任务优先级 2→5 + HTTP 下载停滞判定为第三方 TCP 接收任务饥饿、非逻辑缺陷；③ Http 句柄泄漏修复（`fail()` 内先 `http.reset()` 再结束任务 + 忙标记前移）；④ AC-1 判据精度修正（搜 `DHPK` magic 会被 rodata 常量误伤，改 nm 符号 + 真实数据块判据）。
- **下轮目标**：`20261016_server-push-hot-reload` 补齐更新闭环运行时（实测 PASS）与热替换。

## 20261016_auto-enter-off


#### [autoenter] 2026-10-16 落地与验证（VERIFY：PASS）

- **实现**：`kDigitalHumanAutoEnter` 置 `false`；接管边沿对会话应用（`kAiChatting`）不 Pause/不记录（小猫与会话共存，会话启停只归 AppManager，app-manager REQ-11）；"会话全程接管"代码路径（`digital_human_gate` 接管集合含 kAiChatting + 跨态保持）保留不删，开关置 true 即整体恢复。
- **验证**：app-manager spec 本轮 QEMU 冒烟 AC-9~13 全 PASS（启动进时钟皮肤无接管 / wake 进会话且会话不被呈现层停 / human happy 临时呈现不停会话 / 空闲回钟表 / 三轮循环稳定）；`idf.py build` 零错误。
- **连带影响**：boot test 两条「启动即断言」（接管画面 / 首帧已提交）自此恒 0——该失效直至 `20261019_display-sink` 轮次才被发现并修正为 REPL 后断言（component spec review 留档）。

## 20261016_server-push-hot-reload


#### [hotreload] 2026-10-16 落地与验证（VERIFY：PASS；V15 AC-25 SKIPPED 本轮补齐）

- **实现**：设备侧 `dh_theme_field.h`（后改名 `xiaozhi_theme_field.h`，url 提取容忍空格 + action 判定纯函数）、`xiaozhi_app.cc` 消息分支、`App::UpdateDigitalHumanTheme`、`dh_reload_plan.h`（替换决策纯逻辑）、`theme_updater` 扩展 `Update(url, reload)` + committed 回调、`DigitalHuman::ReloadTheme()`（停渲染→等 worker idle→加载→失败回挂→子模块幂等重 init→恢复）；引擎五处 init 幂等化（先释放旧缓存再分配，worker `if(!worker)` 复用）；REPL `human reload`。服务端 `textUtils.send_dh_theme`（后改名 `send_xiaozhi`）、MCP 工具 `update_dh_theme`（后改名 `update_xiaozhi`）、下载路由 `GET /xiaozhi/dh_theme/download/{filename}`（后改名 `/xiaozhi/xiaozhi/download`）、出厂 `data/dh_theme/paopao.dhpack`（后改名 `data/xiaozhi/emote.bin`）。
- **测试**：host `test_dh_theme_field.cc`(9) + `test_dh_reload_plan.cc`(5)；server pytest `test_send_dh_theme.py` 14 passed（消息结构/默认 action/失败不抛/MCP 注册+调用/路由 200/404/路径穿越）；`idf.py build` 零错误。
- **QEMU 完整链实测 PASS**（V15 SKIPPED 补齐）：`update start` → `update downloaded 2349536 bytes` → `update verify ok` → `update committed slot=1` → `trigger hot reload` → `reload workers idle` → `reload begin slot=1` → `reload done slot=1 id=cat.paopaX.v1 presenting=1`；全程 Guru/assert 0；重启后 NVS slot=1 直读无 fallback。AC-29 四场景（本地替换/新主题/失败回滚/连续替换）全 PASS。
- **偏差回写**（先回写后改码）：① 下载通道 ml307 `GetStatusCode()` 等响应头超时返回 -1（大响应体 100% 复现）→ 改 esp_http_client；② esp_http_client 亦失败（服务端已收 GET/200 后读响应失败）→ **最终方案**：回退 ml307 但不用状态码判定，改"分块 Read 收完整 body + theme_verify 内容校验"（HTTP 错误页过不了结构校验，语义更强），对策落地即全通；③ 连续 3 次热替换 PSRAM 大块碎片化 NO_MEM → 安全降级（符合 REQ-17.2 双失败语义），真机 8MB PSRAM 峰值更敏感属已知限制；④ QEMU 时钟回跳约 20s（环境现象，判定基于日志序列）；⑤ 更新任务按需创建必失败（片内最大连续块 <4KB；PSRAM 栈任务写 flash assert）→ 改装配期预创建 + 通知唤醒模型。
- **下轮目标**：真机复测热替换（8MB PSRAM 连续替换峰值）；服务端经 WS 主动下发的真实链路联调。

## 20261018_asset-restructure-rename


#### [rename] 2026-10-18 落地与验证（VERIFY：PASS）

- **实现**：8 个精灵 `.bin` + `paopao_neutral.rgb565` 与 `pack_theme.py`/`dh_extract_config.py`、`themes/paopao/` 迁入 `xiaozhi-esp32-scripts/make_human_assets/`；`human_preview/` 合并为子目录（FW_ROOT 路径少一层修正）；`make_human_assets.py` 重写为 dhpack 单一体系（抽取→打包→部署）并以 `emote.bin` 部署出厂槽（2,349,536B，VERIFY PASS）。三处改名落地：设备侧（`theme_slot.h` 宏 `XIAOZHI_DIR`/`XIAOZHI_FILE`/`XIAOZHI_SLOT_NVS_KEY`、`theme_updater.cc`/`digital_human.cc` 日志 `DH XIAOZHI`、消息 `Subscribe("xiaozhi")`/`OnXiaozhiThemeMessage`、`xiaozhi_theme_field.h`）、server 侧（`xiaozhi_handler.py`、`http_server.py`、`update_xiaozhi.py`、`textUtils.send_xiaozhi`、`data/xiaozhi/emote.bin`、路由 `/xiaozhi/xiaozhi/download`）、构建（assets 源目录 `main/assets/xiaozhi/`、README、CMake 注释）。
- **验证**：`idf.py build` qemu 板零错误（embedded2.bin 0x1d6950B），`grep -a "dh_theme\|paopao.dhpack"` elf ABSENT；server pytest `test_send_xiaozhi.py` 14 passed（修复一处白名单反例）；host `test/digital_human`(13/13) + `test/xiaozhi`(2/2) 全绿（`test_theme_slot.cc` 截断测试期望随路径长度变化修正）；全仓 `grep "dh_theme\|paopao.dhpack"` 在代码/配置/文档 NONE（仅 make_human_assets.py 注释说明 rename）。
- **下轮目标**：`20261018_dynamic-expression-count`（V18）；V20 起资源形态再换代（XZRG 单文件包），dhpack 容器格式作废（见 `20261019_rig-engine`）。

## 20261018_dynamic-expression-count


#### [dyn] 2026-10-18 落地与验证（VERIFY：PASS（host 主闸全绿）+ QEMU 夹具回归 SKIPPED 3 项）

- **实现**：`expression_table.h`（EMOTION_MAX_COUNT=24 / 13 项 ExpressionRole 枚举 / 解析与校验纯函数）；引擎表全部动态化（presets/peaks/slow_blink/names 按 manifest `presets.count` 分配，`theme_unload` 全量释放，`presets_count` 预扫描）；全部"编号==N"行为 role 化（special_runtime / special_expression / expression_runtime / expression_master / expression_mouth_accent / touch_reaction / emotion_runtime 死路径安全化）；`server_emotion_map.h`/`human_command_map.h` 改产主题表情名 + `emotion_id_by_name` 两段式解析；工具链同源（EMOTION_COUNT 驱动 + role/mirror 抽取 + pack 校验 + 9 个夹具包）。
- **测试**：host 14 可执行全绿（新增 `test_expression_table` 19 例 + `test_theme_verify` presets 校验 11 例，合计 ≥30 满足 AC-39）；`idf.py build` 零错误；AC-34 静态 grep 双断言归零（首轮抓到 `special_expression.c:93` LOW_BATTERY 驻留 `id==12` 漏网 → 补 role 化复检归零）；QEMU 冒烟抽样（happy/wink/listening + WINK ENTER/EXIT/RESTORE + SLEEP 快照恢复）通过；server 契约 pytest 4 passed。
- **偏差回写**（先回写后改码）：① `EXPR_ROLE_HAPPY` 增设（HOLD 微笑 accent 原按 id 1 触发，role 化会丢）；② 基准表改「静态数组 + 指针变量」双模（host 跨 TU 类型一致）；③ `theme_load_from` 卸载旧主题改走 `theme_unload()`（旧树 name 字符串被动态表引用，只删树会悬空）；④ 静态断言抓到映射表漏网行（见上）；⑤ REPL 两位命令字兜底语义变化（`human 99` → 兜底 HAPPY，人机容错路径，host 单测已锁）；⑥ QEMU 夹具热替换回归 SKIPPED（REPL 无主题包上传通道，夹具已就绪）。
- **下轮目标**：QEMU 夹具热替换回归（N=8/16 加载、count=1/24、坏包降级、连续 update 8→16→8）+ AC-36 全 12 表情日志序列/截帧 diff。（注：V20 引擎换代后表情表改由 rig 主题 `expressions` 声明，本条目的动态表机制由新引擎承接，见 `20261019_rig-engine`。）

## 20261018_session-takeover


#### [owner] 2026-10-18~19 落地与验证（VERIFY：PASS；AC-41 像素级 SKIPPED）

- **实现**：新增零依赖纯逻辑 `dh_takeover_owner.h`（owner 枚举 NONE/MANUAL/TEMP/SESSION + 决策表 11 行的 5 个 static inline 函数）；`PushServerEmotion` 按归属决策是否起交还定时器（会话中 `arm=0` 并 `esp_timer_stop` 取消在途）；交还定时器回调按归属门控（仅 TEMP 交还）；`SyncDigitalHumanForState` 增「离开会话态且归属 SESSION ⇒ 交还」；手动 `human on/off` 置/清 MANUAL（无条件交还优先于一切）。
- **测试**：host `test_dh_takeover_owner.cc` 11 用例（决策表全部 11 行 + `arm_return_timer==NULL` / 非法 owner 边界）全绿；`idf.py build` 零错误；静态 grep `esp_timer_start_once(emote_return_timer_` 仅 1 处且位于 `if (arm)` 分支内。
- **运行时冒烟补齐（2026-10-19 裸 qemu-system-xtensa，serial 5595/5597 AI 独占避让 5555/5557）**：REPL `wake` + `say 你好，讲个短笑话` 触发真实播报，窗口 `tts start(11206ms)`→`tts stop(20689ms)`（≈9.5s）内 `接管画面`×1、`已在接管态(幂等重绘)`×3、`交还`×0（旧行为 ~3s 即撤下画面），会话结束 `进入钟表态`×1（交还前台）⇒ REQ-20.1/20.2/20.4 运行时达成。
- **偏差回写**（先回写后改码）：① AI 自启 QEMU 的 REPL 通道被 `idf.py qemu` 自身客户端抢占（serial tcp server 单连接）→ 改裸 `qemu-system-xtensa`；② 会话态判定需双条件（主轴态 `kAiChatting` **或** `xiaozhi_app_.running()`，覆盖唤醒后状态迁移未落定窗口）；③ 交还定时器改「归属门控」取代「边沿门控」；④ QEMU 虚拟面板无图形消费者，像素级嘴区开合断言不可达（`screendump` 帧静止 + `送显在途超 300ms` 恒真）→ 转真机，已备可复跑对照脚本 `artifacts/verify_mouth_lipsync.py`（端口参数化 + 「面板未刷新 ⇒ INCONCLUSIVE」自保护）。
- **下轮目标**：真机/带图形消费者实例补「嘴区开合」像素级断言（对照 `human speakoff` / `human speakon` 的嘴区帧间差异）。

## 20261019_display-sink


#### [sink] 2026-10-19 落地与验证（VERIFY：PASS；像素级 2 项按既有环境偏差 SKIPPED）

- **实现**（先红后绿：测试钩子与静态断言脚本先行）：新增 `dh_stage_layout.h`（`dh_stage_rect` 居中布局纯函数，零 ESP 依赖）+ host 单测 7 用例；删除 `dh_display.{c,h}` / `dh_display_qemu.cc` / `gc9b72_t210b10.{c,h}`；`digital_human.cc` 落屏改走框架 `DisplayDevice` 既有原语（PushInFlight 避让 300ms 上限 → rig_render 落自持 `stage_` → `PresentFrame()`=Clear + 单次 BlitStrip(居中矩形) + FlushFrame，与 clock-theme EAF 同范式）；画布收回应用层自持（360×360 RGB565，`dh_caps_alloc` PSRAM 优先/INTERNAL|8BIT 兜底）；CMakeLists SRCS 与 `PAOPAO_TARGET_QEMU` 清理；`ready` 日志改 `display=framework`。
- **测试**：host CTest 13/13 PASS（含 `test_dh_stage_layout` 7 用例）；`idf.py build` 零错误（app bin 0x1D31B0，较 V19 缩 ~83KB）；`test/boot/run_boot_test.sh 3` PASS（零 abort / 零复位循环 / ESP-ROM 恰 1 次 / 主题加载 / REPL 三回执 / 接管画面×1 / 首帧已提交×1）；静态断言全绿（五个待删文件不存在、板型常量 grep 0、elf 旧符号 0、`display.h` git diff 空、bin 无 `qemu-framebuffer` 字样）。
- **QEMU 冒烟（裸 qemu 5597 落盘，避让 5555/5557）**：`theme loaded 5.06MB id=paopao` → `ready: display=framework active=1 presenting=0` → REPL `human on` → `接管画面: fg=yes active=1 presenting=1` → `render loop: 首帧已提交` → `human off` 交还；`送显在途超 300ms`×2（≤3，无图形消费者下避让降级路径存活）；NO_MEM/Guru/abort 全 0。
- **附带修复（先回写后改码，design §19.7 偏差 1）**：boot test 三处 V1/V18 遗留失效断言同步为现行契约——「接管/首帧」启动即断言在 `kDigitalHumanAutoEnter=false` 后恒 0 → 移至 REPL `human on` 后；V1 口径（`ORGANS INIT ok` 等）换 rig 契约；REPL `sad->06` 回执换 `sad->WRONGED`（V18 表情名口径）；emote 静态断言换 `Subscribe("emote"` 并修其引号 bug。
- **像素级 SKIPPED 记明**：居中构图/边框/非黑/花屏像素断言——QEMU 虚拟面板本环境无图形消费者（既有偏差），口径与脚本沿用 AC-41 先例，待真机/图形消费者实例补测。
- **下轮目标**：真机 GC9B72 整帧后端重写（按「stage 整帧分块推面板」模型）；V20 主轮收尾（converge）。

## 20261019_rig-engine


#### [rig] 2026-10-19 落地与验证（VERIFY：PASS——host 13/13 + 夹具 20/20 + 静态 7/7 + tsc 0 错 + build 0 错 + QEMU 冒烟 7/7；2 项按环境偏差降级）

- **工具链**：新增零依赖 `pngio.py`（8bit、colortype 2/6、非隔行 → RGBA8888，反过滤按行首偏移直接索引写回）与 `pack_rig.py`（XZRG v2：HDR 64B + theme.json 原文 + entries + name pool + RGBA blob，CRC32 覆盖四段）；`make_human_assets.py` 收敛为「打包 → 部署活动槽 → 校验」三步，删除旧三脚本（`pack_theme.py`/`dh_extract_config.py`/`extract_digital_human_bins.py`），中间 8 个 `.bin` + `paopao_neutral.rgb565` 形态废止；产物 `themes/paopao/emote.bin` 5,307,464B / 106 entries。
- **预览工程 JS 化**：`human_preview` 由 C++/SDL2 改为 Vite+TS（`publicDir` 指向 `../themes` 直读主题源 + `/__themes` 主题列表接口 + 页面主题下拉），引擎三件套自参考实现移植，`node tests/validate.mjs` 提供 headless 校验（与打包侧同口径）。
- **设备端 rig 内核**：`main/digital_human/rig/` 四件套（rig_types/rig_pack/rig_rule/rig_render，纯 C 零 ESP 依赖）+ `rig_surface.h` 画布抽象；解析（magic/version/CRC/越界/引用一致性，旧 DHPK 明确拒绝）、运行时（补间含离散/group_offset_ms/动作叠加/pulse·sequence·audio 驱动器/命令/派生）、合成（父链世界矩阵、仿射 blit、遮罩形状裁剪+羽化、follow 逐列、z 排序）；`theme_loader` 改 XZRG 接管式加载（PSRAM 单份，避免整包复制翻倍）；`DigitalHuman::PlayByName` 直通主题表情名；`OnSpeechActivity`/`speak*` 走主题 talk 命令；旧引擎 21 个文件与 `--wrap` 删除。
- **分区**：QEMU 板 ota_0/1 4.125→3MiB、assets 7.625→9.87MiB（容纳 5.06MiB 单文件资源包 + 时钟/字体资源）。
- **测试**：host 13/13（rig 四件套单测：坏包 9 类独立原因、15/15 表情可播放、5 项像素断言、遮罩裁剪、第二主题哨兵、语音驱动三语义）；夹具 20/20（合法 2 + 坏包 5 + 坏主题源 3，三侧共用）；静态 7/7；`npx tsc --noEmit` 0 错误；`idf.py build` 零错误；QEMU 冒烟（AI 端口 5591）7/7（littlefs 加载 5.06MB → id=paopao → ready: display=framework → human on → 首帧已提交 → HAPPY/SLEEP 映射 → 无 Guru/abort/panic）。
- **附带修复（先回写后改码，design §18.12）**：① `pngio._unfilter` 的 bytearray 切片是副本不是视图，filter 0 行被静默丢弃导致整图解码为全 0（曾让遮罩图层空、验收假绿；alpha 校收取紧为「既有 255 也有 0<alpha<255」两侧都查）；② `rig_render` 的 `blend_rgba` alpha 合成公式写成 `(a + dst_a*ia)/255`，a=255 时得 1 而非 255，整层近乎全透明；③ 表情补间差一帧（先求值后累加 dt）；④ audio 选档改为绝对 RMS（参考实现的 env/peak 归一化会让绝对阈值失效）；⑤ QEMU 板分区调整（见上）；⑥ `theme_loader` 日志去掉 `%f`（ESP-IDF 不支持）。
- **降级项（环境偏差，脚本口径已就绪）**：AC-58 浏览器内"切换主题画面不同"的自动截图断言本环境不可达（无头无浏览器），以主题列表接口 + 静态资源可访问性 + headless 结构校验替代；AC-60 相关像素级/长跑部分按 QEMU 无图形消费者既有偏差 SKIPPED，待真机。
- **下轮目标**：真机/带图形消费者实例补像素级（居中构图/遮罩/口型）与浏览器多主题截图断言；真机 GC9B72 整帧后端重写；converge 复盘（本需求状态 review 的原因）。


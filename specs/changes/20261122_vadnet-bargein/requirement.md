# 20261122_vadnet-bargein — 播放期 barge-in 抗噪加固（vadnet 神经 VAD + 起音去抖）

## 1. 用户原始需求

> 播放到"刚才"这就突然断了（真机日志：14:04:56.955 `barge-in：播放期检测到用户起音 → 打断播报`，随后 abort + 本地清队列）
> 那有噪声时也会被打断，这是怎么办，老的 embedded 好像没这问题。

会话推进留痕：

1. AI 取证定位根因：F-18 的 barge-in 判定（`barge_in_gate.h` 三条件）吃的是 AFE VAD **单帧起音边沿**（`afe_audio_engine.cc:213-221`），且 embedded2 无模型分区 → 退化为 **WebRTC VAD（VAD_MODE_0 最灵敏）**；真机日志显示播报期 MIC 峰值削波 32768（`当前用L ×4` 增益 + 大音量播报），非线性失真残留漏进 VAD → 瞬态噪声/回声残留即可触发 abort。
2. 用户问「老的 embedded 为什么没这问题」→ 取证确认：老工程 `kDeviceStateSpeaking` 态直接 `EnableVoiceProcessing(false)`（半双工，VAD 只在 listening 态刷 LED），且 AFE 配了 **vadnet 神经 VAD 模型**（`esp_srmodel_filter(models_, ESP_VADN_PREFIX, nullptr)`）——老工程"没事"是半双工 + 神经 VAD 双重原因。
3. AI 给出三方向（A 判定加固 / B 对齐老工程半双工 / C vadnet 模型）并评估存储与内存：
   - 存储：assets 分区 8MiB、现用 ≈2.7MiB，vadnet1_medium ≈287KiB，余量 ~18 倍，零分区表改动；
   - 内存：模型物化 ≈287KiB 落 PSRAM（8MiB 充裕）；运行时片内 RAM 增量约 10~15KiB（benchmark：AEC FD_LOW_COST + vadnet + WN9 管线 internal 60.2KB / PSRAM 777.7KB / feed 12.1% + fetch 9.8%），需真机回归；
4. 用户评估追问后拍板：**确认实施**（方向 A + C 组合；B 的"半双工回退"不采纳，保留全双工体验）。

## 2. 归属判定（受影响聚合根）

| 聚合根 | 角色 | 改动性质 |
| --- | --- | --- |
| `specs/specs/xiaozhi-service/`（主） | F-18/T-20 barge-in 判定契约修订：VAD 起音需去抖 + VAD 源升级 vadnet | 已冻结契约增量修订（回流） |
| `specs/specs/wake/`（次） | 统一模型根（`/assets/wake_word`）语义扩为「统一 SR 模型根」（新增 VADN 前缀模型物化与长寿命缓存约束） | 就地增量 |

## 3. 方案要点（A + C 组合，用户拍板）

### 3.1 判定加固（A，纯代码，先落地）

- **起音去抖**：`barge_in_gate.h` 新增纯逻辑 `VadEdgeDebouncer`（连续 ≥3 帧 VAD_SPEECH @60ms ≈ 180ms 才发 `kStart` 边沿；`kStop` 边沿立即发并复位计数）。`AfeAudioEngine::HandleFetchResult` 的 VAD 边沿改经去抖器——真人插话必然超过 180ms，削波/噪声瞬态过不了。生产代码与 host 单测共用同一份判定（沿用 T-20 纪律）。
- **WebRTC VAD 灵敏度**：WebRTC 回退路径（无 vadnet 模型时）`VAD_MODE_0` → `VAD_MODE_2`（aggressiveness 提高，误触发下降）；vadnet 生效时 vad_mode 由 vadnet 语义接管。
- **vadnet 内建去抖**：`cfg->vad_min_speech_ms = 200`（esp-sr AFE config 原生字段）。
- **诊断增强**：barge-in 触发时打印「去抖计数 + 原始麦克风峰值/RMS + AFE 输出 RMS」，用于区分"真人起音"与"回声泄漏/削波残留"。

### 3.2 vadnet 神经 VAD（C）

- **模型**：`vadnet1_medium`（esp-sr 2.4.6 自带，`vadn1_data` 286,700B + `vadn1_index` 1,176B）复制到 `main/assets/wake_word/vadnet1_medium/`，随 asset-build 烤入 `assets` littlefs 分区（8MiB，余量充足）。
- **装载机制（关键设计，esp-sr 单例约束）**：esp-sr 2.4.6 全部 srmodel 装载路径（`esp_srmodel_init` / `srmodel_load`）共享**全局单例** `static_srmodels`，且 `libvadnet.a` 的 `create(model_name)` **仅按名查单例**（与 wakenet 同构，wake_net.cc 物化补丁的成因）。故：
  1. vadnet 模型目录置于**唤醒词统一扫描根** `/assets/wake_word/` 下，由 `EspWakeWord::MaterializeSdcardModelData`（boot 时）一并物化进单例——`esp_srmodel_filter(models, ESP_WN_PREFIX, ...)` 不受干扰（"vadnet" 不含 "wn" 子串，已核对）；
  2. `AfeAudioEngine::Init` 用**同一根**调 `esp_srmodel_init`（若单例已由 wake 初始化则直接复用其列表），`esp_srmodel_filter(models, ESP_VADN_PREFIX, nullptr)` 命中且 `model_data` 已物化 → 设 `cfg->vad_model_name` → AFE create 经单例取数据；未命中或未物化 → 不设名（WebRTC 回退，AEC 不受影响）；
  3. **UAF 治理（长寿命缓存）**：唤醒词热切换（`EspWakeWord::SetModel` → 单例 deinit → 重扫重物化）会 free `owned_model_bufs_` 中全部物化内容。vadnet 字节若在其中，AFE 已创建的 vadn 运行时实例（按地址引用权重）即悬垂。故 `MaterializeSdcardModelData` 对 **VADN 前缀模型**改走**进程级长寿命静态缓存**（key=文件名；vadnet 模型出厂固定、生命周期=设备运行期，≈287KiB PSRAM 常驻）：重复物化**复用同一缓冲地址**，热切换全程 vadnet 字节地址不变 → AFE 永不悬垂，wake 侧零接口新增。
- **Kconfig 零改动**：`libvadnet.a` 无条件链接（esp-sr CMakeLists），`CONFIG_SR_VADN_*` 仅影响 srmodels.bin 打包（本工程走 MODEL_IN_SDCARD 目录模式，不使用）。

## 4. 范围外（本期不做）

- 不治 MIC 增益削波根因（动态增益/限幅另案，AGC 已有 20261111_dh-lipsync-agc 语境）；
- 不改服务端 abort 管道；
- 不做 QEMU 音频后端 hiss 根修；
- 运行级调参（`vad_min_speech_ms` / 去抖帧数 / VAD_MODE）按真机回归微调，不进本期 spec。

## 5. 阶段状态

- ② SPEC：本文件落盘；`specs/specs/xiaozhi-service/` F-18/T-20 判定契约修订与 `specs/specs/wake/` 统一 SR 模型根增量随实现回流。
- ③ IMPLEMENT：用户已确认（2026-11-22），随本需求直接推进。
- ⑤ 验收：host 单测（VadEdgeDebouncer）+ moe 板构建 + QEMU AFE 链路冒烟（vadnet 启用日志）+ 真机播放期抗噪回归（用户配合）。

## 6. 真机复盘修订（2026-11-22 首烧崩溃）

**现象**：moe 板首烧即重启——`assert failed: esp_task_stack_is_sane_cache_disabled() (cache_utils.c:126)`，backtrace：`AudioInputTask → InitAfeEngine → AfeAudioEngine::Init → esp_srmodel_init → srmodel_sdcard_init → opendir → littlefs → esp_partition_read → 关 cache`。

**根因**：audio_input 任务栈在 PSRAM（`task::TaskDomain::kPsramOnly`），而本工程已有硬纪律「PSRAM 栈任务调用链禁读 flash」（cache 关闭期间访问 PSRAM 栈即断言；`wake_model_update.cc` 栈纪律注释、`xiaozhi_app.cc:1193-1194` 同源留痕）。初版实现在引擎 `Init` 里调 `esp_srmodel_init`——boot 期音频任务抢跑（codec 先于板级 wake 设备就绪），首次目录扫描的 littlefs opendir 在 PSRAM 栈上下文关 cache 读 flash → 断言复位。

**取证（nm）**：`libvadnet.a` 的 `vadnet1_quantized.c.obj` 引用 `U get_static_srmodels` —— 预编译库 create 时**只按名查 esp-sr 全局单例**（与 wakenet 同构），`afe_config_init` 传什么列表无关紧要。

**修订**（两条，均为最小侵入）：
1. `AfeAudioEngine::Init` 删除 `esp_srmodel_init` 调用，改 `get_static_srmodels()`（`model_path.h:137` 公开声明，仅返回单例指针，零 flash IO）：单例未建 / 未物化 `model_data` / 唤醒词热切换重扫窗口 → 回退 WebRTC VAD，下一会话自愈重解析（引擎随会话 Stop/重建）。`afe_config_init` 维持传空列表（F-18 原口径）。
2. `AudioInputTask` 的引擎创建条件加 `running_`（会话期才创建）：boot 期抢跑窗口整体消除，且空闲期不再占 AFE 内存；wake 单例在会话期必已物化。

**时序自愈性**：引擎随 StopChat 逐会话重建 → 每次会话 Init 都按当前单例重新解析 vadnet（唤醒词热切换后自动适配新单例），无需 boot 期一次性解析。

### 6.1 第二次真机崩溃复盘（同日，get_static_srmodels 修订后）

**现象**：会话期 `VAD 采用 vadnet 神经模型: vadnet1_medium` 日志后仍关 cache 断言复位。backtrace：`AudioInputTask → InitAfeEngine → AfeAudioEngine::Init → create_from_config → afe_init_vad → model_create（vadnet1_quantized.c:215）→ get_spiffs_index → fopen → littlefs → esp_partition_read`。

**根因**：`get_static_srmodels()` 零 IO 修订只消掉了**模型目录扫描**的 flash 读，但 sdcard（MODEL_IN_SDCARD）模式下 libvadnet 的 `model_create` 会**按 base path 重开模型文件**（`hufzip_model.c get_spiffs_index → fopen`）——vadnet create 本身就含 flash IO，在 PSRAM 栈任务（audio_input）调用链里必然断言。

**修订（终态）**：引擎 `create_from_config` 整体挪进**片内栈短命任务**同步执行（`xiaozhi_app.cc` InitAfeEngine 内）：
- 用 `xTaskCreate`（非 WithCaps）：FreeRTOS 保证任务栈只从片内堆分配，**不可能落 PSRAM**（任务门面 `kInternalFirst` 会回退 PSRAM，不满足红线，故不用门面）；
- 上下文经栈上 `AfeInitCtx` + 二值信号量同步（give→take 保证载体任务先于返回退出）；栈 8KB 对齐 WakeNet create 口径（moe_wake 实证），vadnet 模型更小；
- 片内连续块不足时任务创建失败 → **不回退 PSRAM**，本轮装配降级（半双工），采集任务下轮循环重试；
- 装配超时（8s）视为失败走降级。

**红线口径沉淀**：audio_input（PSRAM 栈 40KB opus 开销）调用链上，任何含 flash IO 的调用（esp_srmodel_init 首次扫描、vadnet/wakenet create、littlefs/NVS 读写）都必须经片内栈上下文（主任务 / 片内栈短命任务）执行。

### 6.2 第三次复盘（同日：vadnet 生效后 OOM abort + 打断失效）

**现象**：vadnet 成功装载（`MC Quantized vadnet1:... min speech:192 ms`）后播放期 `abort() at __cxa_allocate_exception` —— `AfeAudioEngine::Feed` 的 `feed_buffer_::insert` 抛 `std::bad_alloc`（异常桩直接 abort）。

**根因**：`Feed` 的待喂缓冲**无界**（只进不丢）；vadnet 装载后 PSRAM 多吃 ~300KiB+（长寿命缓存 + 运行时结构），fetch 链路（NN 推理）消费变慢 → 缓冲无界累积 → OOM。同一机理解释「无法打断」：fetch 链路积压饿着，VAD 边沿迟迟不出口。

**修订**：
1. `Feed` 有界化：上限 `feed_chunk × 8`（≈128ms 蓄水），超限丢最旧 + 按幂次节流告警（`feed 缓冲超限丢旧`）——上行音频短暂缺口远好于崩溃；
2. 去抖窗按 VAD 源自适应：vadnet 自带 min_speech_ms=192ms 内建去抖，引擎层窗收窄为 1 帧（原来 3 帧叠加成 ~370ms 双重延迟）；WebRTC 维持 3 帧；
3. Init 成功后打印「装配后内存」水位（片内/PSRAM free + largest），供后续 OOM 复盘对照。




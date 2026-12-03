#include "afe_audio_engine.h"

#include <cstring>  // memcpy / memmove（固定缓冲搬运）
#include <string>

#include <esp_err.h>
#include <esp_heap_caps.h>  // heap_caps_get_free_size / largest_free_block（内存水位诊断）
#include <esp_log.h>
#include <esp_vadn_models.h>  // ESP_VADN_PREFIX（vadnet 模型按前缀检索）

#include "task_launcher.h"  // 统一任务创建门面（F-9：audio_afe 经 Launch，AC-148）

namespace app {
namespace {

constexpr const char* kTag = "afe.engine";

// vadnet 神经 VAD 内建起音去抖（ms）：起音需持续 ≥200ms 才判有效（vadnet 生效时）。
constexpr int kVadMinSpeechMs = 200;

// Feed 待喂缓冲上限（feed chunk 倍数）：fetch 任务消费跟不上时超限丢旧，防无界累积
// OOM（2026-11-22 真机 std::bad_alloc 复盘）。
// 2026-11-27 真机复盘：原 8 chunk（≈128ms 蓄水）在播报期被反复打满（累计丢旧 128 次），
// 丢旧 = 直接切掉未处理音频段 ⇒ 上行语音出现空洞，云端 ASR 收到残缺语句后识别成乱码。
// 上调到 16 chunk（≈256ms 蓄水，交织 2 通道约 32KB）：宁可增加一点链路延迟，也不要
// 切碎语音。仍保留有界化丢旧。
//
// 2026-11-27 22:03 二次崩溃复盘（另一处根因，已修）：上限本身不是问题，「用 vector 承载
// 并在运行期扩容」才是。原 FetchTask 每轮 swap 走 feed_buffer_ 的容量，下一轮 Feed 又从
// 0 按 2 倍扩容重新申请（size 16384 时一次要 32768 元素 = 64KB 连续块），播报 + dhuman
// 渲染同期的堆碎片使该请求失败 → operator new 抛 bad_alloc → -fno-exceptions 下
// __cxa_allocate_exception 直接 abort。现改为 Init 期一次性固定分配（PSRAM 优先），
// 运行期零动态分配，此常量只表示固定容量。
constexpr size_t kFeedBufferMaxChunks = 16;

// AFE 输出峰值埋点统计窗（帧，60ms/帧 → 50 帧 ≈3s）：与上行批峰值日志口径对齐
//（AC-166 三案区分埋点；DEBUG 级周期打印，符合 AC-27 采集热路径日志纪律）。
constexpr int kAfeOutPeakWindowFrames = 50;

}  // namespace

AfeAudioEngine::~AfeAudioEngine() {
    Stop();
}

bool AfeAudioEngine::Init(int channels, bool has_reference, int frame_duration_ms,
                          bool enable_wakenet) {
    if (afe_data_ != nullptr) {
        return true;
    }
    if (channels < 1) {
        ESP_LOGE(kTag, "非法通道数 %d", channels);
        return false;
    }
    channels_ = channels;
    frame_samples_ = frame_duration_ms * 16000 / 1000;
    if (frame_samples_ <= 0) {
        frame_samples_ = 960;
    }

    // input_format：'M' = 麦克风通道，'R' = 播放参考通道（须置于末位，AFE 据此解交错）。
    const int ref_num = has_reference ? 1 : 0;
    std::string input_format(static_cast<size_t>(channels_ - ref_num), 'M');
    if (ref_num > 0) {
        input_format.push_back('R');
    }

    // 模型装载（20261122_vadnet-bargein；2026-11-22 真机崩溃复盘后修订）：
    //   · AEC 为纯算法，不依赖模型；VAD 优先 vadnet 神经模型（噪声鲁棒，根治 WebRTC
    //     VAD 对削波残留/突发噪声的单帧误报）。
    //   · vadnet 模型目录置于唤醒词统一扫描根 /assets/wake_word 下，由板级 EspWakeWord
    //     随 boot 物化进 esp-sr 全局单例（static_srmodels）。nm 实证：libvadnet.a 引用
    //     U get_static_srmodels —— 预编译库 create 时**只按名查全局单例**（与 wakenet
    //     同构），afe_config_init 传什么列表无关紧要，故维持传空列表（F-18 原口径）。
    //   · 本 Init 运行在 audio_input（PSRAM 栈）上下文，**禁读 flash**（cache 关闭期间
    //     PSRAM 栈访问即触发 esp_task_stack_is_sane_cache_disabled 断言，2026-11-22 真机
    //     复盘；wake_model_update 栈纪律同源）。故不调 esp_srmodel_init（首次扫描含
    //     littlefs opendir IO），改用 get_static_srmodels() 零 IO 读单例指针：单例未建
    //     （wake 未初始化）/ 未物化 model_data / 唤醒词热切换重扫窗口 → 一律回退
    //     WebRTC VAD（纯算法，AEC 不受影响），下一会话自愈重解析。
    srmodel_list_t empty_models = {};
    empty_models.num = 0;
    srmodel_list_t* models = get_static_srmodels();  // 仅读指针，零 flash IO
    bool vadnet_active = false;
    char* vad_name = (models != nullptr && models->model_data != nullptr)
                         ? esp_srmodel_filter(models, ESP_VADN_PREFIX, nullptr)
                         : nullptr;
    if (vad_name != nullptr) {
        ESP_LOGI(kTag, "VAD 采用 vadnet 神经模型: %s（起音内建去抖 %dms）", vad_name,
                 kVadMinSpeechMs);
        vadnet_active = true;
    } else {
        ESP_LOGW(kTag, "vadnet 模型不可用（单例未建/未物化）→ 回退 WebRTC VAD");
    }

    afe_config_t* cfg = afe_config_init(input_format.c_str(), &empty_models, AFE_TYPE_FD,
                                        AFE_MODE_LOW_COST);
    if (cfg == nullptr) {
        ESP_LOGE(kTag, "afe_config_init 失败 (format=%s)", input_format.c_str());
        return false;
    }
    // ── AEC/NS 开关（20261203_disable-aec / F-30 · AC-203，裁定与依据见
    // afe_assembly_config.h 常量注释）──AEC 恒关闭（不随 has_reference 变化），
    // NS 恒关闭（老固件同参）。moe 板参考时延校准对齐不稳，非线性压制把近端弱音节
    // 当残留回声削掉（真机「请关机」→「关」）；老固件运行期上行 disable_aec 直通
    // 不丢字；半双工回退后聆听期无回声可消。回退：常量翻回 true。
    cfg->aec_init = app::kAfeAecEnabled && has_reference;  // 恒 false（AC-203）
    cfg->aec_mode = AEC_MODE_FD_LOW_COST;  // 随 aec_init=false 不生效（结构保留便于回退）
    // 非线性残留压制档位：VERYAGGR → AGGR（2026-11-27 真机复盘）。参考时延校准在
    // 64ms/80ms 之间来回跳（相关仅 0.5~0.7），对齐不准时 VERYAGGR 会把近端语音
    // 当残留回声一并削掉——实测 mic 峰值 ~19456 而 AFE 输出常只剩 1200~3000，
    // 上行语音被切碎后云端 ASR 出「我妈是黄飞鸿」这类乱码。降一档保留语音，
    // 残留回声由 barge-in 回声门控（相关系数判据）兜底。
    // 〔20261203_disable-aec〕随 aec_init=false 整体不生效（20261127 降档与其后
    // 的弱音丢字证明非线性压制路径无法兼顾弱音节，最终裁定关闭，见常量注释）。
    cfg->aec_nlp_level = AEC_NLP_LEVEL_AGGR;
    cfg->ns_init = app::kAfeNsEnabled;  // 恒 false（AC-203：老固件同参，显式常量承载）
    cfg->vad_init = true;      // VAD：vadnet 神经模型（可用时）/ WebRTC VAD（回退）
    // WebRTC 回退档 VAD_MODE_0→2：aggressiveness 提高，噪声误触发下降（vadnet 生效时
    // 该档由 vadnet 语义接管，仅影响回退路径）。
    cfg->vad_mode = VAD_MODE_2;
    cfg->vad_min_noise_ms = 100;
    if (vadnet_active) {
        cfg->vad_model_name = vad_name;       // 神经 VAD：按名取单例数据
        cfg->vad_min_speech_ms = kVadMinSpeechMs;  // 内建起音去抖（与引擎层去抖双保险）
    }
    // wakenet（可选，20261122_music-afe-bargein）：音乐态打断通路在 AEC 后信号上检出
    // 唤醒词。模型同走全局单例按名取用（wn 前缀，boot 期已物化）；未物化时关闭 wakenet
    //（音乐态仍有板级裸麦检测兜底，安静音乐可命中）。
    char* wn_name = (enable_wakenet && models != nullptr && models->model_data != nullptr)
                        ? esp_srmodel_filter(models, ESP_WN_PREFIX, nullptr)
                        : nullptr;
    if (enable_wakenet && wn_name != nullptr) {
        cfg->wakenet_init = true;
        cfg->wakenet_model_name = wn_name;
        ESP_LOGI(kTag, "wakenet 已装载: %s（AEC 后信号检出）", wn_name);
    } else {
        cfg->wakenet_init = false;  // 唤醒词由板级 wake_word 组件承载 / 未物化降级
        if (enable_wakenet) {
            ESP_LOGW(kTag, "wakenet 模型不可用（单例未建/未物化）→ 音乐态唤醒打断降级");
        }
    }
    cfg->agc_init = false;
    cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;

    afe_iface_ = esp_afe_handle_from_config(cfg);
    if (afe_iface_ != nullptr) {
        afe_data_ = afe_iface_->create_from_config(cfg);
    }
    afe_config_free(cfg);

    if (afe_iface_ == nullptr || afe_data_ == nullptr) {
        ESP_LOGE(kTag, "AFE 实例创建失败（format=%s ref=%d）→ 降级为半双工", input_format.c_str(),
                 has_reference ? 1 : 0);
        afe_iface_ = nullptr;
        afe_data_ = nullptr;
        return false;
    }

    vadnet_active_ = vadnet_active;  // 供上层诊断（vadnet_active()）
    // 去抖窗按 VAD 源自适应（2026-11-22 复盘）：vadnet 自带 min_speech_ms=192ms 内建
    // 去抖，引擎层窗收窄到 1 帧（避免双重延迟拖慢 barge-in 响应）；WebRTC 无内建去抖，
    // 维持 3 帧（≈180ms）。
    vad_debouncer_.SetMinSpeechFrames(vadnet_active ? 1 : kVadDebounceFrames);
    // 内存水位诊断：vadnet 模型（≈287KiB 长寿命缓存 + 运行时结构）装载后的余量，供
    // OOM 复盘对照。
    ESP_LOGI(kTag, "装配后内存：片内 free=%zu largest=%zu / PSRAM free=%zu largest=%zu",
             heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
             heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
    afe_iface_->print_pipeline(afe_data_);

    // 固定缓冲一次性分配（2026-11-27 std::bad_alloc 复盘）：运行期零动态分配，
    // 失败即降级半双工（不抛异常、不崩溃）。
    if (!AllocBuffers()) {
        ESP_LOGE(kTag, "AFE PCM 缓冲分配失败（PSRAM/内部堆均不足）→ 降级为半双工");
        afe_iface_->destroy(afe_data_);
        afe_data_ = nullptr;
        afe_iface_ = nullptr;
        return false;
    }

    stop_requested_.store(false);
    task_exited_.store(false);
    // audio_afe 经统一任务门面 Launch（F-9 基线，20261123_bargein-echo-gate AC-148）：
    // 原裸 xTaskCreate（prio 3）在播报期被 audio_output(4)/audio_input(5) 挤压、与
    // dhuman 渲染(3) 同级争抢，vadnet NN 推理跟不上 → feed 缓冲持续超限丢旧（真机
    // 实证单次播报累计 64 次）→ mic/参考对齐被破坏 → AEC 残留 → 误打断。提升到
    // prio 4（对齐播放级 audio_output、高于 dhuman）；栈 4096 片内原值平移（kInternalFirst）。
    framework::task::TaskSpec fetch_spec{"audio_afe", 4096, 4, -1,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(fetch_spec, FetchTaskEntry, this, &fetch_task_)) {
        ESP_LOGE(kTag, "AFE fetch 任务创建失败");
        FreeBuffers();
        afe_iface_->destroy(afe_data_);
        afe_data_ = nullptr;
        afe_iface_ = nullptr;
        return false;
    }

    ESP_LOGI(kTag, "AFE 就绪：format=%s 通道=%d 参考=%d feed=%d fetch=%d 帧=%d 样本",
             input_format.c_str(), channels_, has_reference ? 1 : 0, feed_chunk_samples(),
             afe_iface_->get_fetch_chunksize(afe_data_), frame_samples_);
    return true;
}

// ── 固定缓冲管理（2026-11-27 std::bad_alloc 复盘，见 kFeedBufferMaxChunks 注释）──

int16_t* AfeAudioEngine::AllocSamples(size_t samples) {
    if (samples == 0) {
        return nullptr;
    }
    const size_t bytes = samples * sizeof(int16_t);
    // PSRAM 优先（数十 KB 缓冲不挤占片内 ~20KB 余量），失败回退内部堆
    int16_t* p =
        static_cast<int16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (p == nullptr) {
        p = static_cast<int16_t*>(
            heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    }
    return p;
}

bool AfeAudioEngine::AllocBuffers() {
    const int chunk = feed_chunk_samples();
    if (chunk <= 0) {
        ESP_LOGE(kTag, "feed chunk 无效（%d）→ 无法分配 PCM 缓冲", chunk);
        return false;
    }
    const size_t chunk_interleaved =
        static_cast<size_t>(chunk) * static_cast<size_t>(channels_);
    feed_cap_samples_ = chunk_interleaved * kFeedBufferMaxChunks;
    // 输出成帧缓冲：两帧 + 一次 fetch 块（单声道），确保两次消费间隙也不丢数据。
    const int fetch_chunk =
        (afe_iface_ != nullptr && afe_data_ != nullptr) ? afe_iface_->get_fetch_chunksize(afe_data_)
                                                        : 0;
    out_cap_samples_ = static_cast<size_t>(frame_samples_) * 2 +
                       (fetch_chunk > 0 ? static_cast<size_t>(fetch_chunk) : 0);
    feed_buf_ = AllocSamples(feed_cap_samples_);
    fetch_scratch_ = AllocSamples(feed_cap_samples_);
    out_buf_ = AllocSamples(out_cap_samples_);
    if (feed_buf_ == nullptr || fetch_scratch_ == nullptr || out_buf_ == nullptr) {
        FreeBuffers();
        return false;
    }
    feed_len_ = 0;
    out_len_ = 0;
    ESP_LOGI(kTag, "PCM 缓冲固定分配完成：feed=%uB scratch=%uB out=%uB（运行期零动态分配）",
             static_cast<unsigned>(feed_cap_samples_ * sizeof(int16_t)),
             static_cast<unsigned>(feed_cap_samples_ * sizeof(int16_t)),
             static_cast<unsigned>(out_cap_samples_ * sizeof(int16_t)));
    return true;
}

void AfeAudioEngine::FreeBuffers() {
    if (feed_buf_ != nullptr) {
        heap_caps_free(feed_buf_);
        feed_buf_ = nullptr;
    }
    if (fetch_scratch_ != nullptr) {
        heap_caps_free(fetch_scratch_);
        fetch_scratch_ = nullptr;
    }
    if (out_buf_ != nullptr) {
        heap_caps_free(out_buf_);
        out_buf_ = nullptr;
    }
    feed_cap_samples_ = 0;
    feed_len_ = 0;
    out_cap_samples_ = 0;
    out_len_ = 0;
}

void AfeAudioEngine::NoteFeedOverflow() {
    feed_overflow_count_.fetch_add(1, std::memory_order_relaxed);
    const uint32_t overflow_total = feed_overflow_count_.load(std::memory_order_relaxed);
    if ((overflow_total & (overflow_total - 1)) == 0) {  // 1,2,4,8… 节流告警
        ESP_LOGW(kTag, "feed 缓冲超限丢旧（fetch 消费跟不上，累计 %u 次）",
                 static_cast<unsigned>(overflow_total));
    }
}

void AfeAudioEngine::PrependToFeed(const int16_t* src, size_t n) {
    if (feed_buf_ == nullptr || src == nullptr || n == 0) {
        return;
    }
    // 调用方已持 feed_mutex_；src 为 fetch_scratch_（不同缓冲），前置不产生重叠。
    if (n > feed_cap_samples_) {  // 尾块自身超容量：只保留最新尾部
        src += n - feed_cap_samples_;
        n = feed_cap_samples_;
        feed_len_ = 0;
        NoteFeedOverflow();
    }
    if (feed_len_ + n > feed_cap_samples_) {
        const size_t need_drop = feed_len_ + n - feed_cap_samples_;
        if (need_drop >= feed_len_) {
            feed_len_ = 0;
        } else {
            memmove(feed_buf_, feed_buf_ + need_drop,
                    (feed_len_ - need_drop) * sizeof(int16_t));
            feed_len_ -= need_drop;
        }
        NoteFeedOverflow();
    }
    if (feed_len_ > 0) {
        memmove(feed_buf_ + n, feed_buf_, feed_len_ * sizeof(int16_t));  // 现有数据后移
    }
    memcpy(feed_buf_, src, n * sizeof(int16_t));  // 尾块时序在前
    feed_len_ += n;
}

void AfeAudioEngine::Feed(const int16_t* interleaved, size_t frames) {
    if (afe_data_ == nullptr || interleaved == nullptr || frames == 0) {
        return;
    }
    if (feed_buf_ == nullptr) {
        return;  // 缓冲不可用（Init 已降级半双工，正常不会到达）
    }
    size_t total = frames * static_cast<size_t>(channels_);
    if (total == 0) {
        return;
    }
    const int16_t* src = interleaved;
    // 只入队：afe_feed 内含 AEC FFT，是重计算，不能留在高优先级采集任务上下文。
    // 锁内仅一次 memcpy（固定容量、绝不扩容分配）：持锁时间与数据量成正比、不随计算耗时放大。
    std::lock_guard<std::mutex> lock(feed_mutex_);
    // 有界化：超限丢最旧——上行音频短暂缺口远好于崩溃（2026-11-22 复盘口径保留）。
    if (total > feed_cap_samples_) {  // 单批超容量：只保留最新尾部
        src += total - feed_cap_samples_;
        total = feed_cap_samples_;
        NoteFeedOverflow();
    }
    if (feed_len_ + total > feed_cap_samples_) {
        const size_t need_drop = feed_len_ + total - feed_cap_samples_;
        if (need_drop >= feed_len_) {
            feed_len_ = 0;
        } else {
            memmove(feed_buf_, feed_buf_ + need_drop,
                    (feed_len_ - need_drop) * sizeof(int16_t));
            feed_len_ -= need_drop;
        }
        NoteFeedOverflow();
    }
    memcpy(feed_buf_ + feed_len_, src, total * sizeof(int16_t));
    feed_len_ += total;
    // 标记最近有数据流入：fetch 任务据此保持活跃；会话外无 feed 则转空闲空等。
    last_feed_tick_.store(xTaskGetTickCount());
}

void AfeAudioEngine::Reset() {
    {
        std::lock_guard<std::mutex> lock(feed_mutex_);
        feed_len_ = 0;  // 固定缓冲只清长度，容量长期保留（零动态分配）
        out_len_ = 0;
        feed_overflow_count_.store(0, std::memory_order_relaxed);  // 会话边界重置丢旧统计
    }
    // AFE 内部 ring buffer 的复位（reset_buffer）会与并发 fetch 竞态，故不在此调用：
    // 残留仅约 1~2 帧（几十毫秒），对 barge-in 判定无实质影响。
    vad_debouncer_.Reset();  // 丢弃去抖窗内半程累计，避免上一会话残留起音跨会话误确认
}

void AfeAudioEngine::Stop() {
    stop_requested_.store(true);
    // fetch_with_delay 带 200ms 超时，故任务最多约 200ms 内自行退出；此处轮询等待。
    for (int i = 0; i < 100 && !task_exited_.load(); ++i) {
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    // 兜底删除只针对未退出任务（已自删路径在 FetchTaskEntry 内先 UnregisterTask 再
    // vTaskDelete）；Launch 以 WithCaps 分配栈/TCB，须走门面 DeleteWithCaps（严格先
    // 注销后删除，防 TaskMon 采样悬垂句柄）。
    if (fetch_task_ != nullptr && !task_exited_.load()) {
        framework::task::DeleteWithCaps(fetch_task_);
    }
    fetch_task_ = nullptr;
    if (afe_data_ != nullptr && afe_iface_ != nullptr) {
        afe_iface_->destroy(afe_data_);
    }
    afe_data_ = nullptr;
    afe_iface_ = nullptr;
    // fetch 任务已退出，固定缓冲此时释放（运行期只分配/释放一次，无碎片压力）。
    FreeBuffers();
}

int AfeAudioEngine::feed_chunk_samples() const {
    if (afe_data_ == nullptr || afe_iface_ == nullptr) {
        return 0;
    }
    return afe_iface_->get_feed_chunksize(afe_data_);
}

void AfeAudioEngine::FetchTaskEntry(void* arg) {
    auto* self = static_cast<AfeAudioEngine*>(arg);
    if (self != nullptr) {
        self->FetchTask();
    }
    // 自删前先从门面运行时注册表注销（F-9 纪律：防 TaskMon 采样悬垂句柄）。
    framework::task::UnregisterTask(xTaskGetCurrentTaskHandle());
    vTaskDelete(nullptr);
}

void AfeAudioEngine::FetchTask() {
    while (!stop_requested_.load()) {
        // 会话外空闲（长时间无 feed）时**不调用** fetch_with_delay：
        // esp-sr 预编译库在 ringbuffer 空时每 200ms 打一条 "Ringbuffer is empty" WARN，
        // 会话外将持续刷屏（QEMU 下 CPU/串口洪泛足以拖死 Booting 屏与 REPL）。会话期由
        // audio_input 持续 Feed 刷新 last_feed_tick_，此处判为非空闲、正常 fetch。
        if (AfeFetchIdle(xTaskGetTickCount(), last_feed_tick_.load(),
                         kAfeFetchIdleThresholdTicks)) {
            // 空闲轮询间隔取 200ms（< Stop() 的 500ms 等待窗口），保证 Stop 可自然退出。
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        // afe_feed（含 AEC FFT 重计算）下沉到本低优先级任务执行。先把待喂缓冲
        // 拷到任务私有 scratch 再喂：锁内只做一次 memcpy，高优先级采集任务仅在入队时
        // 短暂等锁，不会在本任务的 FFT 计算期间被阻塞（避免优先级反转）。
        // scratch 为 Init 期固定分配（容量 = feed 上限），不随每轮 fetch 申请/释放。
        {
            size_t pending_len = 0;
            {
                std::lock_guard<std::mutex> lock(feed_mutex_);
                pending_len = feed_len_;
                if (pending_len > 0) {
                    memcpy(fetch_scratch_, feed_buf_, pending_len * sizeof(int16_t));
                    feed_len_ = 0;
                }
            }
            const int chunk = feed_chunk_samples();
            if (chunk <= 0) {
                // AFE 不可用：原样写回，避免丢数据（Stop 路径会销毁实例）。
                std::lock_guard<std::mutex> lock(feed_mutex_);
                PrependToFeed(fetch_scratch_, pending_len);
            } else if (pending_len > 0) {
                const size_t chunk_interleaved =
                    static_cast<size_t>(chunk) * static_cast<size_t>(channels_);
                size_t consumed = 0;
                while (pending_len - consumed >= chunk_interleaved) {
                    afe_iface_->feed(afe_data_, fetch_scratch_ + consumed);
                    consumed += chunk_interleaved;
                    // 每喂一个 chunk 让出一个 tick（2026-11-24 真机复盘）：prio 4 高于
                    // IDLE(0)，批量连续 AEC 计算期间无阻塞调用，一旦落在 CPU 0 且积压
                    // 满载（8 chunk 连算超 5s 喂狗窗），IDLE0 被饿死 → task_wdt 超时。
                    // 须用 vTaskDelay(1) 强制阻塞（taskYIELD 只让同级/更高，IDLE 仍饿），
                    // 调度器借此必然调度 IDLE 喂狗。代价每 chunk 一个 tick（100Hz 下
                    // 10ms），远小于 AEC 本身计算耗时，对上行延迟无可感影响。
                    vTaskDelay(1);
                }
                // 不足一个 chunk 的尾块写回队首，保持采样时序连续。
                if (consumed < pending_len) {
                    std::lock_guard<std::mutex> lock(feed_mutex_);
                    PrependToFeed(fetch_scratch_ + consumed, pending_len - consumed);
                }
            }
        }
        auto* result = afe_iface_->fetch_with_delay(afe_data_, pdMS_TO_TICKS(200));
        if (result == nullptr) {
            continue;  // 超时无数据（尚未喂入足量音频），继续等待
        }
        if (result->ret_value == ESP_FAIL) {
            // ESP_FAIL(-1) 表示 AFE 环形缓冲暂无数据（库内已打印 "Ringbuffer is empty"），
            // 属"尚未喂入足量音频"的常态而非真实故障。空闲期 fetch 每 200ms 空转一次，
            // 降为 Verbose 避免刷屏误导（全局 Debug 级别下 ESP_LOGV 不输出），
            // 真正异常仍由上层喂数链路日志体现。
            ESP_LOGV(kTag, "AFE fetch 失败 ret=%d", result->ret_value);
            continue;
        }
        HandleFetchResult(result);
    }
    task_exited_.store(true);
}

void AfeAudioEngine::HandleFetchResult(const afe_fetch_result_t* result) {
    // VAD 边沿（消回声后的信号判定，比原始麦克风更可信）。
    // 起音侧经 VadEdgeDebouncer 去抖（连续 kVadDebounceFrames 帧才确认）：WebRTC VAD /
    // vadnet 帧级输出对削波残留、突发噪声会报单帧 VAD_SPEECH，单帧边沿即打断会把噪声
    // 误判为用户插话（真机复盘：播报期 MIC 削波 32768 → 单帧起音 → abort 截断播报）。
    // 止音侧立即发（撤销未消费的起音标志，延迟无益）。
    const auto edge = vad_debouncer_.Feed(result->vad_state == VAD_SPEECH);
    if (edge == VadEdgeDebouncer::Edge::kStart || edge == VadEdgeDebouncer::Edge::kStop) {
        if (vad_cb_) {
            vad_cb_(edge == VadEdgeDebouncer::Edge::kStart);
        }
    }
    // wakenet 命中（enable_wakenet=true 时有效；20261122_music-afe-bargein）：AEC 后信号
    // 检出唤醒词。仅发边沿（命中帧级），无去抖——wakenet 自带 1.5s 感受窗 + 阈值判定。
    if (result->wakeup_state == WAKENET_DETECTED && wake_cb_) {
        wake_cb_();
    }

    if (!frame_cb_) {
        return;
    }
    // result->data 在下次 fetch 后失效，须立即拷贝到本地缓冲。
    const size_t samples = static_cast<size_t>(result->data_size) / sizeof(int16_t);
    if (samples == 0 || out_buf_ == nullptr) {
        return;
    }
    // AFE 输出帧峰值埋点（AC-166 三案区分之一）：本帧消回声后信号峰值入窗；窗满
    // （≈3s）DEBUG 级打印一次并复位。诊断口径：上行批原始 mic 峰值活跃而本值长期
    // ≈0 ⇒ AEC 消光/切碎案定案；mic 原始也静音 ⇒ I2S RX 案。仅 fetch 任务读写，
    // 轻量单遍扫描，热路径零阻塞调用（AC-27 纪律）。
    {
        int frame_peak = 0;
        for (size_t i = 0; i < samples; ++i) {
            const int v = result->data[i];
            if (v > frame_peak) frame_peak = v;
        }
        if (frame_peak > afe_out_peak_) afe_out_peak_ = frame_peak;
        if (++afe_out_frame_cnt_ >= kAfeOutPeakWindowFrames) {
            ESP_LOGD(kTag, "AFE 输出近 %d 帧峰值=%d（消回声后信号，三案区分埋点）",
                     afe_out_frame_cnt_, afe_out_peak_);
            afe_out_peak_ = 0;
            afe_out_frame_cnt_ = 0;
        }
    }
    {
        std::lock_guard<std::mutex> lock(feed_mutex_);
        // 固定容量成帧（2026-11-27 复盘）：超容量丢最旧，绝不动态扩容（原 vector insert
        // 在播报期扩容失败即 bad_alloc → abort）。
        const int16_t* data = result->data;
        size_t n = samples;
        if (n > out_cap_samples_) {  // 单次输出超容量：只保留最新尾部
            data += n - out_cap_samples_;
            n = out_cap_samples_;
            out_len_ = 0;
        }
        if (out_len_ + n > out_cap_samples_) {
            const size_t need_drop = out_len_ + n - out_cap_samples_;
            if (need_drop >= out_len_) {
                out_len_ = 0;
            } else {
                memmove(out_buf_, out_buf_ + need_drop,
                        (out_len_ - need_drop) * sizeof(int16_t));
                out_len_ -= need_drop;
            }
        }
        memcpy(out_buf_ + out_len_, data, n * sizeof(int16_t));
        out_len_ += n;
        size_t off = 0;
        while (out_len_ - off >= static_cast<size_t>(frame_samples_)) {
            frame_cb_(out_buf_ + off, static_cast<size_t>(frame_samples_));
            off += static_cast<size_t>(frame_samples_);
        }
        if (off > 0) {  // 残余不足一帧：前移保存，等下次 fetch 拼帧
            memmove(out_buf_, out_buf_ + off, (out_len_ - off) * sizeof(int16_t));
            out_len_ -= off;
        }
    }
}

}  // namespace app

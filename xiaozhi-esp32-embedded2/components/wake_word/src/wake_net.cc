// 共享唤醒词检测器实现（esp-sr WakeNet）。
//
// 模型加载优先 esp_srmodel_init(path)（MODEL_IN_SDCARD 目录模式），失败回退 srmodel_load(buffer)
// （assets 下的打包 srmodel 二进制，历史形态兼容）。热装载切换（SetModel）经「销毁句柄 →
// esp_srmodel_deinit 复位扫描单例 → 重新 init 重扫目录 → 按名装载」实现——esp-sr 2.4.7 的
// sdcard 扫描单例（static_srmodels）只在 init 首次扫描，deinit 复位后重扫即见新落盘模型。

#include "wake_word/wake_net.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <map>
#include <memory>
#include <string>
#include <sys/stat.h>

#include "esp_log.h"
#include "esp_vadn_models.h"  // ESP_VADN_PREFIX（vadnet 模型前缀识别）

namespace {

constexpr char kTag[] = "EspWakeWord";

// ── VADN（vadnet）模型内容长寿命缓存（20261122_vadnet-bargein）──
//
// 背景：vadnet 神经 VAD 模型与唤醒词模型共用同一扫描根（/assets/wake_word）与
// esp-sr 全局单例（static_srmodels），随 MaterializeSdcardModelData 一并物化进内存。
// 但唤醒词热切换（SetModel → esp_srmodel_deinit → 重扫重物化）会经 ReleaseOwnedModelBufs
// 释放 owned_model_bufs_ 中的全部物化内容——vadnet 字节若在其中，AFE 侧已按地址创建的
// vadn 运行时实例（权重按指针引用）即悬垂 → UAF 崩溃。
//
// 治理：VADN 前缀模型的内容缓冲不登记 owned_model_bufs_，改入本进程级缓存：
//   · 生命周期 = 设备运行期（vadnet 模型出厂固定，不随 OTA 变更）；
//   · key = 文件名；重复物化（热切换重扫）直接复用同一缓冲地址，**地址永不搬迁**；
//   · 缓冲容量常驻 ≈287KiB（vadnet1_medium），落 PSRAM（>4KB 分配走 PSRAM）。
struct VadModelCacheEntry {
    std::unique_ptr<char[]> data;  // 文件内容（长寿命，永不随热切换释放）
    size_t size = 0;               // 内容字节数
    std::string fname;             // 文件名（md->files[j] 引用其持久 c_str）
};

std::map<std::string, VadModelCacheEntry>& VadModelCache() {
    static std::map<std::string, VadModelCacheEntry> cache;
    return cache;
}

}  // namespace

EspWakeWord::~EspWakeWord() {
    if (wakenet_data_ != nullptr && wakenet_iface_ != nullptr) {
        wakenet_iface_->destroy(wakenet_data_);
    }
    SafeDeinitModels();
    if (model_buf_ != nullptr) {
        free(model_buf_);
    }
}

void EspWakeWord::ReleaseOwnedModelBufs() {
    // 物化文件内容与文件名字符串的统一释放点：srmodel_mmap_deinit 只释放三数组与
    // srmodel_data_t 结构，不 free 它们指向的内容；须在列表 deinit 之后调用本函数
    //（SetModel 热切换与析构两处，均为 CleanupHandle → deinit → 本函数顺序）。
    for (void* p : owned_model_bufs_) {
        free(p);
    }
    owned_model_bufs_.clear();
}

void EspWakeWord::SafeDeinitModels() {
    // 〔纵深防御〕deinit 单点：esp-sr 2.4.7 的 srmodel_mmap_deinit 对「num>0 但
    // model_data 数组缺失/含 NULL」的列表无条件解引用（LoadProhibited）。故 deinit
    // 前先补齐/校验形状；形状不可恢复（如历史 bug 产生的非法列表）则放弃清理、只
    // 丢弃指针——宁可泄漏不可崩溃。owned 物化缓冲随本函数一并释放。
    if (wakenet_model_ == nullptr || !owns_models_) {
        return;
    }
    srmodel_list_t* models = wakenet_model_;
    bool shape_ok = true;
    if (models->num > 0) {
        if (models->model_data == nullptr) {
            PadSdcardListForDeinit(models);  // sdcard 原始形态补影子（见上注释）
        }
        if (models->model_data == nullptr) {
            shape_ok = false;  // Pad 分配失败，形状仍不齐
        } else {
            for (int i = 0; i < models->num; ++i) {
                if (models->model_data[i] == nullptr) {
                    shape_ok = false;
                    break;
                }
            }
        }
    }
    if (shape_ok) {
        esp_srmodel_deinit(models);
    } else {
        ESP_LOGE(kTag, "模型列表形状异常，跳过 deinit（放弃清理防崩，仅泄漏）");
    }
    wakenet_model_ = nullptr;
    owns_models_ = false;
    ReleaseOwnedModelBufs();
}

void EspWakeWord::PadSdcardListForDeinit(srmodel_list_t* models) {
    // esp-sr 2.4.7 非对称缺陷规避（UT 实证口径）：esp_srmodel_init 在 ESP_PLATFORM +
    // MODEL_IN_SDCARD 下走 srmodel_sdcard_init（只填 model_name/model_info，model_data
    // 保持 NULL、mmap_handle 为 NULL），而 esp_srmodel_deinit 走 srmodel_mmap_deinit，
    // 无条件解引用 models->model_data[i]->files ⇒ 对 sdcard 列表直接崩（LoadProhibited）。
    // 规避：按 mmap_deinit 期望的形状补齐影子 model_data（files/data/sizes 各 1 项空数组、
    // mmap_handle 保持 NULL——munmap 分支被 if 跳过、free(NULL) 安全），使 deinit 干净
    // 释放并复位 static_srmodels 单例（mmap_deinit 末尾 static_srmodels = NULL），下次
    // init 即重扫目录。数组元素指针不额外分配（mmap_deinit 不 free data[j] 元素）。
    if (models == nullptr || models->model_data != nullptr || models->num <= 0) {
        return;
    }
    models->model_data = static_cast<srmodel_data_t**>(
        calloc(static_cast<size_t>(models->num), sizeof(srmodel_data_t*)));
    if (models->model_data == nullptr) {
        return;
    }
    for (int i = 0; i < models->num; ++i) {
        auto* md = static_cast<srmodel_data_t*>(calloc(1, sizeof(srmodel_data_t)));
        if (md == nullptr) {
            models->model_data[i] = nullptr;
            continue;
        }
        md->num = 1;
        md->files = static_cast<char**>(calloc(1, sizeof(char*)));
        md->data = static_cast<char**>(calloc(1, sizeof(char*)));
        md->sizes = static_cast<int*>(calloc(1, sizeof(int)));
        models->model_data[i] = md;
    }
}

bool EspWakeWord::MaterializeSdcardModelData(srmodel_list_t* models, const char* model_root) {
    // esp-sr 2.4.7 MODEL_IN_SDCARD 扫描（srmodel_sdcard_init）只填 model_name/model_info，
    // model_data 保持 NULL；wakenet 预编译库 create() 按 mmap 形态取 data[j]（wn9_data 等），
    // 拿到 NULL 即对空地址 memset 崩溃（LoadProhibited）。此处把 <model_root>/<模型名>/ 下
    // 全部常规文件读进内存，按 mmap 形状补齐 model_data（files/data/sizes），等价旧
    // 「打包二进制 → srmodel_load」的内存装载口径。内存归属：三数组与 srmodel_data_t 由
    // srmodel_mmap_deinit 释放；文件内容与文件名字符串不归它管，登记进 owned_model_bufs_
    // 随实例释放（SetModel 热切换在列表 deinit 后调用 ReleaseOwnedModelBufs）。
    if (models == nullptr || models->model_data != nullptr || models->num <= 0 ||
        model_root == nullptr) {
        return false;
    }
    auto** data = static_cast<srmodel_data_t**>(
        calloc(static_cast<size_t>(models->num), sizeof(srmodel_data_t*)));
    if (data == nullptr) {
        return false;
    }
    models->model_data = data;
    // 局部登记，整体成功才移交 owned_model_bufs_（失败就地释放，不留半挂状态）。
    std::vector<void*> owned;
    bool ok = true;
    for (int i = 0; ok && i < models->num; ++i) {
        const char* name = models->model_name[i];
        const std::string dir =
            std::string(model_root) + "/" + (name != nullptr ? name : "");
        DIR* d = opendir(dir.c_str());
        if (d == nullptr) {
            ok = false;
            break;
        }
        std::vector<std::string> files;
        struct dirent* ent;
        while ((ent = readdir(d)) != nullptr) {
            if (ent->d_type == DT_DIR) {
                continue;  // 与 esp-sr sdcard 扫描同口径：只收常规文件
            }
            files.emplace_back(ent->d_name);
        }
        closedir(d);
        if (files.empty()) {
            ok = false;
            break;
        }
        auto* md = static_cast<srmodel_data_t*>(calloc(1, sizeof(srmodel_data_t)));
        if (md == nullptr) {
            ok = false;
            break;
        }
        models->model_data[i] = md;
        md->num = static_cast<int>(files.size());
        md->files = static_cast<char**>(calloc(files.size(), sizeof(char*)));
        md->data = static_cast<char**>(calloc(files.size(), sizeof(char*)));
        md->sizes = static_cast<int*>(calloc(files.size(), sizeof(int)));
        // VADN 前缀模型（vadnet）走长寿命缓存：内容地址跨唤醒词热切换不变，且**不登记
        // owned**——否则热切换释放物化内容时会把 AFE 正按地址引用的 vadnet 权重一并
        // 释放 → UAF（20261122_vadnet-bargein，详见文件头缓存注释）。
        const bool is_vadn = name != nullptr &&
            strncmp(name, ESP_VADN_PREFIX, strlen(ESP_VADN_PREFIX)) == 0;
        for (size_t j = 0; ok && j < files.size(); ++j) {
            if (is_vadn) {
                auto& entry = VadModelCache()[files[j]];
                if (entry.data == nullptr) {
                    const std::string path = dir + "/" + files[j];
                    FILE* f = fopen(path.c_str(), "rb");
                    if (f == nullptr) {
                        ok = false;
                        break;
                    }
                    fseek(f, 0, SEEK_END);
                    const long sz = ftell(f);
                    fseek(f, 0, SEEK_SET);
                    if (sz <= 0) {
                        fclose(f);
                        ok = false;
                        break;
                    }
                    entry.data.reset(static_cast<char*>(malloc(static_cast<size_t>(sz))));
                    if (entry.data == nullptr ||
                        fread(entry.data.get(), 1, static_cast<size_t>(sz), f) !=
                            static_cast<size_t>(sz)) {
                        entry.data.reset();
                        fclose(f);
                        ok = false;
                        break;
                    }
                    fclose(f);
                    entry.size = static_cast<size_t>(sz);
                    entry.fname = files[j];
                }
                // files/data/sizes 指向长寿命缓存（deinit / 失败清理均不释放这些内容）。
                md->files[j] = const_cast<char*>(entry.fname.c_str());
                md->data[j] = entry.data.get();
                md->sizes[j] = static_cast<int>(entry.size);
                continue;
            }
            const std::string path = dir + "/" + files[j];
            FILE* f = fopen(path.c_str(), "rb");
            if (f == nullptr) {
                ok = false;
                break;
            }
            fseek(f, 0, SEEK_END);
            const long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz <= 0) {
                fclose(f);
                ok = false;
                break;
            }
            auto* buf = static_cast<char*>(malloc(static_cast<size_t>(sz)));
            if (buf == nullptr ||
                fread(buf, 1, static_cast<size_t>(sz), f) != static_cast<size_t>(sz)) {
                free(buf);
                fclose(f);
                ok = false;
                break;
            }
            fclose(f);
            char* fname = strdup(files[j].c_str());
            if (fname == nullptr) {
                free(buf);
                ok = false;
                break;
            }
            md->files[j] = fname;
            md->data[j] = buf;
            md->sizes[j] = static_cast<int>(sz);
            owned.push_back(fname);
            owned.push_back(buf);
        }
    }
    if (!ok) {
        // 失败清理：逐项释放已物化内容，并把列表恢复为 sdcard 原始形态
        //（model_data = nullptr，调用方走既有 PadSdcardListForDeinit → deinit 降级路径）。
        for (int i = 0; i < models->num; ++i) {
            auto* md = models->model_data[i];
            if (md == nullptr) {
                continue;
            }
            // vadnet 内容归长寿命缓存（跨热切换复用），失败清理不得释放其内容。
            const bool row_is_vadn = models->model_name[i] != nullptr &&
                strncmp(models->model_name[i], ESP_VADN_PREFIX, strlen(ESP_VADN_PREFIX)) == 0;
            for (int j = 0; j < md->num; ++j) {
                if (!row_is_vadn) {
                    free(md->files[j]);
                    free(md->data[j]);
                }
            }
            free(md->files);
            free(md->data);
            free(md->sizes);
            free(md);
            models->model_data[i] = nullptr;
        }
        free(models->model_data);
        models->model_data = nullptr;
        for (void* p : owned) {
            free(p);
        }
        return false;
    }
    owned_model_bufs_.insert(owned_model_bufs_.end(), owned.begin(), owned.end());
    ESP_LOGI(kTag, "sdcard 模型目录已物化进内存（%d 个模型，%zu 项持久缓冲）", models->num,
             owned_model_bufs_.size());
    return true;
}

bool EspWakeWord::CreateFromRoot(const char* model_root, const char* exact_name) {
    wakenet_model_ = esp_srmodel_init(model_root);
    if (wakenet_model_ == nullptr) {
        ESP_LOGW(kTag, "wake model not found: %s (set model path / flash assets)", model_root);
        return false;
    }
    owns_models_ = true;
    if (wakenet_model_->num <= 0) {
        ESP_LOGW(kTag, "No model found under %s", model_root);
        return false;
    }
    //〔修复 2026-11-19 QEMU 黑屏启动循环〕esp-sr 2.4.7 MODEL_IN_SDCARD 扫描只登记模型名，
    // model_data 保持 NULL——wakenet 预编译库 create() 按 mmap 形态取 wn9_data 指针，
    // 拿到 NULL 即对空地址 memset（LoadProhibited，EXCVADDR=0x0），启动即崩、显示永不出帧。
    // 处置：把模型目录文件物化进内存、按 mmap 形态补齐 model_data（等价旧「打包二进制 →
    // srmodel_load」的内存装载口径，用户拍板方案 A）；物化失败（目录残缺/读盘失败）⇒
    // 清理后返回 false 走既有降级，永不崩。
    if (wakenet_model_->model_data == nullptr &&
        !MaterializeSdcardModelData(wakenet_model_, model_root)) {
        ESP_LOGW(kTag, "wake 模型目录物化失败: %s（降级不崩）", model_root);
        return false;
    }
    char* model_name = esp_srmodel_filter(wakenet_model_, ESP_WN_PREFIX, exact_name);
    if (model_name == nullptr) {
        ESP_LOGW(kTag, "No WakeNet model%s%s", exact_name != nullptr ? " named " : "",
                 exact_name != nullptr ? exact_name : "");
        return false;
    }
    wakenet_iface_ = esp_wn_handle_from_name(model_name);
    if (wakenet_iface_ == nullptr) {
        ESP_LOGE(kTag, "No WakeNet interface found for %s", model_name);
        return false;
    }
    wakenet_data_ = wakenet_iface_->create(model_name, DET_MODE_95);
    if (wakenet_data_ == nullptr) {
        ESP_LOGE(kTag, "Failed to create WakeNet model %s", model_name);
        return false;
    }
    current_model_name_ = model_name;
    const int frequency = wakenet_iface_->get_samp_rate(wakenet_data_);
    const int audio_chunksize = wakenet_iface_->get_samp_chunksize(wakenet_data_);
    ESP_LOGI(kTag, "Wake word(%s), freq: %d, chunksize: %d", model_name, frequency,
             audio_chunksize);
    return true;
}

void EspWakeWord::CleanupHandle() {
    if (wakenet_data_ != nullptr && wakenet_iface_ != nullptr) {
        wakenet_iface_->destroy(wakenet_data_);
    }
    wakenet_data_ = nullptr;
    wakenet_iface_ = nullptr;
}

bool EspWakeWord::Initialize(const char* model_path) {
    if (model_path == nullptr) {
        return false;
    }
    // 〔修复 2026-11-19 竞态〕与 SetModel/析构互斥：启动装载（esp_srmodel_init + 物化 +
    // wakenet create，QEMU 下 create 可达数秒）与热切换并发时，SetModel 的幂等检查会
    // 看到 wakenet_data_ 尚未赋值而误判「未装载」，进而 SafeDeinitModels 释放启动装载
    // 正在使用的物化缓冲（数据竞争 → 堆损坏 → panic，实测于 qemu 冒烟）。持同一
    // mutex_ 后，并发受理将阻塞至启动装载完成、随后幂等命中零开销返回。
    std::lock_guard<std::mutex> lock(mutex_);
    // 1) 目录 / 分区路径方式：双槽按序尝试（槽内 _MODEL_INFO_ 在位 = 上次完整下载的
    //    活跃模型；缺失 ⇒ esp-sr 扫描跳过该目录 ⇒ filter 找不到 ⇒ 落到下一槽/默认词），
    //    都无效回退首个 WN 前缀模型（出厂默认词「你好小智」）。
    if (CreateFromRoot(model_path, kWakeSlot0Name) ||
        CreateFromRoot(model_path, kWakeSlot1Name)) {
        return true;
    }
    if (CreateFromRoot(model_path, nullptr)) {
        return true;
    }
    CleanupHandle();
    // 2) assets 下的打包 srmodel 二进制：仅常规文件可整读进内存（〔2026-11-19〕目录路径
    // 在 littlefs VFS 上 fopen 不报错、读出的是目录 inode 数据——喂给 srmodel_load 即
    // 垃圾解析并覆写全局扫描单例，后续热切换 deinit 该非法列表必崩（LoadProhibited，
    // 实测于 qemu 冒烟）。先 stat 判型：目录一律判不可用（降级不崩）。
    struct stat st;
    if (stat(model_path, &st) != 0 || !S_ISREG(st.st_mode)) {
        ESP_LOGW(kTag, "wake 模型路径非常规文件: %s（降级不崩）", model_path);
        return false;
    }
    FILE* f = fopen(model_path, "rb");
    if (f == nullptr) {
        ESP_LOGW(kTag, "wake model not found: %s (set model path / flash assets)", model_path);
        return false;
    }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) {
        fclose(f);
        return false;
    }
    model_buf_ = static_cast<uint8_t*>(malloc(static_cast<size_t>(sz)));
    if (model_buf_ == nullptr) {
        fclose(f);
        return false;
    }
    const size_t rd = fread(model_buf_, 1, static_cast<size_t>(sz), f);
    fclose(f);
    if (rd != static_cast<size_t>(sz)) {
        free(model_buf_);
        model_buf_ = nullptr;
        return false;
    }
    wakenet_model_ = srmodel_load(model_buf_);
    owns_models_ = true;
    if (wakenet_model_ == nullptr || wakenet_model_->num <= 0) {
        ESP_LOGE(kTag, "Failed to initialize wakenet model (buffer mode)");
        return false;
    }
    char* model_name = esp_srmodel_filter(wakenet_model_, ESP_WN_PREFIX, nullptr);
    if (model_name == nullptr) {
        ESP_LOGE(kTag, "No WakeNet model found (buffer mode)");
        return false;
    }
    wakenet_iface_ = esp_wn_handle_from_name(model_name);
    if (wakenet_iface_ == nullptr) {
        ESP_LOGE(kTag, "No WakeNet interface found for %s", model_name);
        return false;
    }
    wakenet_data_ = wakenet_iface_->create(model_name, DET_MODE_95);
    if (wakenet_data_ == nullptr) {
        ESP_LOGE(kTag, "Failed to create WakeNet model %s", model_name);
        return false;
    }
    current_model_name_ = model_name;
    const int frequency = wakenet_iface_->get_samp_rate(wakenet_data_);
    const int audio_chunksize = wakenet_iface_->get_samp_chunksize(wakenet_data_);
    ESP_LOGI(kTag, "Wake word(%s), freq: %d, chunksize: %d", model_name, frequency,
             audio_chunksize);
    return true;
}

bool EspWakeWord::SetModel(const char* model_root, const char* model_name,
                           bool force_reload) {
    if (model_root == nullptr || model_name == nullptr || model_name[0] == '\0') {
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    // 同名幂等：已在位 ⇒ 直接成功（OTA/WS 重复下发同一词零开销）；force_reload=true
    // 跳过幂等强制重装载——固定槽覆盖下载后槽名不变但内容已换，必须重扫。
    if (!force_reload && wakenet_data_ != nullptr && current_model_name_ == model_name) {
        return true;
    }
    // 销毁旧句柄 + 复位扫描单例（deinit 单点做形状补齐/校验，见 SafeDeinitModels）。
    CleanupHandle();
    SafeDeinitModels();
    if (model_buf_ != nullptr) {
        free(model_buf_);
        model_buf_ = nullptr;
    }
    // 按名精确装载（重扫后的列表含新落盘模型）。
    if (CreateFromRoot(model_root, model_name)) {
        ESP_LOGI(kTag, "唤醒词模型切换: %s", model_name);
        return true;
    }
    // 目标缺失/失败 ⇒ 回退出厂默认词（按 kWakeDefaultModelName 精确匹配——双槽
    // 口径下「首个 WN」可能恰是下载槽自身，回退不能落回可疑槽），返回 false
    //（调用方映射 ESP_ERR_NOT_FOUND；检测器保持可用，语义为「保持/回退默认词」）。
    CleanupHandle();
    ESP_LOGW(kTag, "唤醒词模型不可用(%s)，回退默认词", model_name);
    if (CreateFromRoot(model_root, kWakeDefaultModelName) ||
        CreateFromRoot(model_root, nullptr)) {
        ESP_LOGI(kTag, "唤醒词模型不可用, 回退默认词");
        return false;
    }
    ESP_LOGE(kTag, "默认词回退失败，唤醒能力不可用（不崩，能力查询为假）");
    return false;
}

void EspWakeWord::Feed(const int16_t* data, size_t count) {
    if (wakenet_data_ == nullptr || data == nullptr || count == 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex_);
    // 检查 running 状态避免与 Stop() 的 TOCTOU 竞争。
    if (!running_) {
        return;
    }

    input_buffer_.insert(input_buffer_.end(), data, data + count);

    const int chunksize = wakenet_iface_->get_samp_chunksize(wakenet_data_);
    while (input_buffer_.size() >= static_cast<size_t>(chunksize)) {
        const int res = wakenet_iface_->detect(wakenet_data_, input_buffer_.data());
        if (res > 0) {
            last_wake_word_ = wakenet_iface_->get_word_name(wakenet_data_, res);
            running_ = false;
            input_buffer_.clear();

            if (wake_cb_) {
                wake_cb_(last_wake_word_);
            }
            break;
        }
        input_buffer_.erase(input_buffer_.begin(), input_buffer_.begin() + chunksize);
    }
}

void EspWakeWord::Stop() {
    running_ = false;

    std::lock_guard<std::mutex> lock(mutex_);
    input_buffer_.clear();
}

int EspWakeWord::SampleRate() const {
    if (wakenet_data_ == nullptr) {
        return 0;
    }
    return wakenet_iface_->get_samp_rate(wakenet_data_);
}

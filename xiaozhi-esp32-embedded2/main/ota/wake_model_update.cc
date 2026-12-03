// 唤醒词模型热更新编排器（20261118_wakenet-switch；2026-11-22 双槽翻槽设计）。
//
// 双槽口径（对齐数字人 xiaozhi/0|1 与睡眠 sleep/0|1 的既有模式）：出厂预置两个下载槽
// /assets/wake_word/wn9_slot0|1/，下发模型覆盖下载进**备槽**（活动槽不动），完整落盘后
// 按备槽名热装载、成功后降级旧活动槽（删其 _MODEL_INFO_）。esp-sr 模型名 = 目录名，
// 槽名即装载名。与 dh 翻槽的差异：活动指针不用 NVS——「槽内 _MODEL_INFO_ 是否在位」
// 即活动指针（有效槽 = 完整下载的模型），flash 自描述；任意时刻崩溃都一致：
//   · 下载中崩溃 ⇒ 备槽残缺（无 _MODEL_INFO_）、活动槽完好；
//   · 装载前崩溃 ⇒ 双槽均有效（boot 取先者，短暂装错词，OTA 每次开机重下发自动收敛）；
//   · 装载成功后崩溃 ⇒ 稳态恰一槽有效。
// 覆盖下载一致性顺序：先删备槽 _MODEL_INFO_（esp-sr 扫描立即跳过本槽）→ 数据文件落齐
// → 最后写 _MODEL_INFO_；任一步失败 ⇒ 本槽无效、活动槽未被触碰 ⇒ 回退出厂默认词，
// 绝无「新数据 + 旧信息」混搭。
//
// 在位/对账判定：两槽 _MODEL_INFO_ 的 sha256 与 manifest 声明比对——任一槽命中 ⇒ 零下载
//（重试场景不重复下载）；两槽皆未命中 ⇒ 下载进备槽。
//
// 任务形态对齐 sleep_theme_download（共享 worker + 任务通知；HTTP/TLS + 文件 IO）。
// 栈口径（2026-11-21 真机复盘）：worker 同步读 littlefs/NVS（fopen/remove），栈必须片内、
// 不得回退 PSRAM。懒加载：worker 经统一预留池锁片内创建，栈维持 20KB 安全值。
// 下载客户端用 esp-ml307 Http（分块 Read，与时钟/数字人/睡眠下载同款）；sha256 用零依赖
// 纯实现（wake_sha256.c，NIST 向量 host UT 锁死）。

#include "wake_model_update.h"

#include <cstdio>
#include <cstring>
#include <vector>

#include <http.h>  // esp-ml307 Http（分块 Read）

#include "esp_log.h"
#include "wake_sha256.h"      // 零依赖 SHA-256（FIPS 180-4 纯实现；IDF v6 vendored mbedtls 4.x 已无 legacy 公共头）
#include "storage.h"          // framework::storage::ScopedFileLock（littlefs 文件锁单点）
#include "device/board.h"     // framework::Board::GetWake（装载出口，20261118_wakenet-switch）
#include "shared_download.h"  // app::SharedDownloadService（合并后的共享下载 worker）
#include "wake_word/wake_net.h"  // 双槽/默认词常量（单一真源，2026-11-22 双槽翻槽设计）

#include "wake_model_gate.h"
#include "wake_word_display.h"  // kWakeWordTextNvsKey（词文本持久化键，20261203_wakeword-match-source）

namespace app {
namespace {

constexpr const char* kTag = "WakeModelDl";

constexpr const char* kWakeWordRoot = "/assets/wake_word";  // 统一模型根（三板同口径）
constexpr const char* kSlotInfoName = "_MODEL_INFO_";       // 槽内信息文件（esp-sr 扫描依据）
constexpr const char* kSlotNames[2] = {kWakeSlot0Name, kWakeSlot1Name};  // 双槽名（esp-sr 装载名）
// 20KB 片内静态栈（原始安全值，对齐 sleep_theme_download）：崩溃主因是回退 PSRAM 而非栈深，
// 故维持 20KB 不放大——放大到 32KB 开机预留会挤掉 WiFi 初始化所需片内连续块。
constexpr uint32_t kTaskStack = 20480;
constexpr UBaseType_t kTaskPrio = 5;
constexpr size_t kChunk = 4096;          // 分块下载（写盘 + sha256 流式更新）
constexpr int kTimeoutMs = 60000;        // 单请求超时
constexpr size_t kMaxManifestBytes = 4u << 10;  // manifest 上限（解析器同步上限）

// 槽目录 / 槽内信息文件路径（双槽翻槽设计）。
std::string SlotDir(int slot) { return std::string(kWakeWordRoot) + "/" + kSlotNames[slot]; }
std::string SlotInfoPath(int slot) { return SlotDir(slot) + "/" + kSlotInfoName; }

// 词文本持久化（20261203_wakeword-match-source / AC-34）：装载成功出口把服务端
// 下发词文本写 NVS（kWakeWordTextNvsKey），供唤醒上报解析（ResolveWakeReportText）
// 与服务端识别匹配集合（wakenet.json 词表派生）对齐。空串不写（保持既有值）；
// 写失败仅告警不断链（上报解析有默认词文本兜底）。切换失败/降级路径不调用本
// 函数——持久化值与实际装载模型保持一致。
void PersistWakeWordText(const std::string& text) {
    if (text.empty()) {
        ESP_LOGW(kTag, "下发词文本为空，跳过词文本持久化");
        return;
    }
    const esp_err_t err =
        framework::storage::Storage::nvs().SetStr(kWakeWordTextNvsKey, text.c_str());
    if (err != ESP_OK) {
        ESP_LOGW(kTag, "词文本持久化失败 (err=%d)，上报回退默认词文本",
                 static_cast<int>(err));
        return;
    }
    ESP_LOGI(kTag, "词文本已持久化: %s", text.c_str());
}

}  // namespace

WakeModelUpdate& WakeModelUpdate::GetInstance() {
    static WakeModelUpdate instance;
    return instance;
}

void WakeModelUpdate::JobThunk(void* arg) {
    static_cast<WakeModelUpdate*>(arg)->RunOnce();
}

void WakeModelUpdate::ApplyWakeWord(const std::string& model, const std::string& text) {
    // 门控前置（双保险：WS 路径受理处已过 gate，OTA 路径来自服务端仍再过一道）。
    if (!WakeModelNameValid(model.c_str())) {
        ESP_LOGW(kTag, "唤醒词模型名非法: %s（拒绝，不拼路径）", model.c_str());
        return;
    }
    if (busy_.exchange(true)) {
        ESP_LOGW(kTag, "已有唤醒词装载在跑，本次丢弃（model=%s，下一轮下发兜底）", model.c_str());
        busy_.store(false);
        return;
    }
    pending_model_ = model;
    pending_text_ = text;
    // 投递到共享下载 worker（懒加载 20KB 片内统一栈；读 flash 栈锁片内不回退 PSRAM）。
    if (SharedDownloadService::Instance().Submit(&JobThunk, this) != ESP_OK) {
        ESP_LOGE(kTag, "共享下载 worker 不可用，本次唤醒词下发丢弃");
        busy_.store(false);
        pending_model_.clear();
        pending_text_.clear();
        return;
    }
    ESP_LOGI(kTag, "受理唤醒词下发: %s（%s）", model.c_str(),
             text.empty() ? "无词文本" : text.c_str());
}

// 槽内 _MODEL_INFO_ 的 sha256（十六进制小写，'\0' 结尾）；文件缺失/读失败 ⇒ false
//（槽无效 = 非活动槽，双槽口径的活动指针）。
bool WakeModelUpdate::SlotInfoSha256(int slot, char hex[65]) {
    framework::storage::ScopedFileLock lk;
    FILE* f = fopen(SlotInfoPath(slot).c_str(), "rb");
    if (f == nullptr) {
        return false;
    }
    WakeSha256 ctx;
    wake_sha256_init(&ctx);
    std::vector<uint8_t> buf(kChunk);
    size_t n;
    while ((n = fread(buf.data(), 1, buf.size(), f)) > 0) {
        wake_sha256_update(&ctx, buf.data(), n);
    }
    const bool ok = (ferror(f) == 0);
    fclose(f);
    if (!ok) {
        return false;
    }
    uint8_t sum[32];
    wake_sha256_final(&ctx, sum);
    for (int i = 0; i < 32; ++i) {
        snprintf(&hex[i * 2], 3, "%02x", sum[i]);
    }
    hex[64] = '\0';
    return true;
}

// manifest 文件表中取指定文件名的 sha256；未列出 ⇒ nullptr。
const char* WakeModelUpdate::FindFileSha(const WakeModelManifest& m, const char* name) {
    for (size_t i = 0; i < m.file_count; ++i) {
        if (std::strcmp(m.files[i].name, name) == 0) {
            return m.files[i].sha256;
        }
    }
    return nullptr;
}

void WakeModelUpdate::RemoveFile(const std::string& path) {
    framework::storage::ScopedFileLock lk;
    remove(path.c_str());
}

bool WakeModelUpdate::DownloadFile(const std::string& url, const std::string& part_path,
                                   uint32_t expect_size, const char* expect_sha256) {
    if (net_if_ == nullptr || url.empty()) {
        return false;
    }
    auto http = net_if_->CreateHttp();
    if (http == nullptr) {
        ESP_LOGW(kTag, "HTTP 客户端创建失败: %s", url.c_str());
        return false;
    }
    http->SetTimeout(kTimeoutMs);
    if (!http->Open("GET", url)) {
        ESP_LOGW(kTag, "模型文件请求失败: %s", url.c_str());
        return false;
    }
    // 服务端白名单端点：非 200 一律视为失败（404=清单外/穿越，由服务端把口）。
    auto status = http->GetStatusCode();
    if (!status || *status != 200) {
        ESP_LOGW(kTag, "模型文件非 200 响应: %s", url.c_str());
        return false;
    }

    //〔实现期取证：IDF v6.0.2 vendored mbedtls 为 4.x（tf-psa-crypto 重构），legacy
    // mbedtls/sha256.h 公共头已移除、三板 include 链不稳（首次构建实证）⇒ 换用零依赖
    // 纯 C SHA-256（main/ota/wake_sha256.c，NIST/RFC 6234 标准向量由 host UT 锁死）；
    // 属基础设施选型偏差，复杂度表登记，归因 I-4.4.1 非规范漏洞。〕
    WakeSha256 ctx;
    wake_sha256_init(&ctx);
    std::vector<uint8_t> buf(kChunk);
    uint32_t total = 0;
    bool io_ok = true;
    framework::storage::ScopedFileLock lk;
    FILE* f = fopen(part_path.c_str(), "wb");
    if (f == nullptr) {
        ESP_LOGW(kTag, "半成品文件创建失败: %s", part_path.c_str());
        return false;
    }
    for (;;) {
        auto n = http->Read(reinterpret_cast<char*>(buf.data()), buf.size());
        if (!n) {
            io_ok = false;
            break;
        }
        if (*n == 0) {
            break;  // 响应体读完
        }
        if (fwrite(buf.data(), 1, static_cast<size_t>(*n), f) != static_cast<size_t>(*n)) {
            io_ok = false;
            break;
        }
        wake_sha256_update(&ctx, buf.data(), static_cast<size_t>(*n));
        total += static_cast<uint32_t>(*n);
        if (total > expect_size) {
            io_ok = false;  // 超长 ⇒ 响应与 manifest 不符
            break;
        }
    }
    fclose(f);
    uint8_t sum[32];
    wake_sha256_final(&ctx, sum);
    if (!io_ok) {
        RemoveFile(part_path);
        ESP_LOGW(kTag, "模型文件下载/校验失败: %s", url.c_str());
        return false;
    }
    // size + sha256 双对账（AC-32：写盘前校验，不落脏文件）。
    char hex[65];
    for (int i = 0; i < 32; ++i) {
        snprintf(&hex[i * 2], 3, "%02x", sum[i]);
    }
    hex[64] = '\0';
    if (total != expect_size || std::strcmp(hex, expect_sha256) != 0) {
        RemoveFile(part_path);
        ESP_LOGW(kTag, "唤醒词模型校验失败, 清理半成品（%s：size=%u sha 不符或对不上）",
                 url.c_str(), total);
        return false;
    }
    return true;
}

// manifest 获取 + 严格解析 + 模型名对账（文件清单交 DownloadIntoSlot 落备槽）。
bool WakeModelUpdate::FetchManifest(const std::string& model, WakeModelManifest* m) {
    const std::string manifest_url = model_base_ + model + "/manifest.json";
    auto http = net_if_->CreateHttp();
    if (http == nullptr) {
        ESP_LOGW(kTag, "HTTP 客户端创建失败（manifest）");
        return false;
    }
    http->SetTimeout(kTimeoutMs);
    if (!http->Open("GET", manifest_url)) {
        ESP_LOGW(kTag, "manifest 请求失败: %s", manifest_url.c_str());
        return false;
    }
    auto status = http->GetStatusCode();
    if (!status || *status != 200) {
        ESP_LOGW(kTag, "manifest 非 200: %s", manifest_url.c_str());
        return false;
    }
    const std::string body = http->ReadAll();
    if (body.empty() || body.size() > kMaxManifestBytes) {
        ESP_LOGW(kTag, "manifest 响应异常（长度 %u）", (unsigned)body.size());
        return false;
    }
    if (!ParseWakeModelManifest(body.data(), body.size(), m)) {
        ESP_LOGW(kTag, "manifest 解析失败（严格 schema）");
        return false;
    }
    if (std::strcmp(m->model, model.c_str()) != 0) {
        ESP_LOGW(kTag, "manifest model 不符（%s ≠ %s）", m->model, model.c_str());
        return false;
    }
    if (m->file_count == 0) {
        ESP_LOGW(kTag, "manifest 无文件清单");
        return false;
    }
    return true;
}

// 单文件下载 + 原子落槽（.part 半成品 → sha256/size 对账 → rename 覆盖；littlefs
// rename 覆盖可能失败，先删后改名，对齐 sleep 同款）。
bool WakeModelUpdate::DownloadSlotFile(const std::string& model, int slot,
                                       const WakeModelFile& f) {
    const std::string final_path = SlotDir(slot) + "/" + f.name;
    const std::string part_path = final_path + ".part";
    const std::string file_url = model_base_ + model + "/" + f.name;
    if (!DownloadFile(file_url, part_path, f.size, f.sha256)) {
        return false;
    }
    {
        framework::storage::ScopedFileLock lk;
        remove(final_path.c_str());
        if (rename(part_path.c_str(), final_path.c_str()) != 0) {
            ESP_LOGW(kTag, "半成品改名失败: %s", final_path.c_str());
            return false;
        }
    }
    ESP_LOGI(kTag, "模型文件落槽(%s): %s（%u 字节）", kSlotNames[slot], f.name, f.size);
    return true;
}

// 覆盖下载整个模型进指定槽（一致性顺序：先删槽内 _MODEL_INFO_ → 数据文件 → 信息文件
// 最后写；任一步失败即停——本槽无效，esp-sr 自动跳过，活动槽未被触碰）。
bool WakeModelUpdate::DownloadIntoSlot(const std::string& model, int slot,
                                       const WakeModelManifest& m) {
    RemoveFile(SlotInfoPath(slot));
    const WakeModelFile* info = nullptr;
    for (size_t i = 0; i < m.file_count; ++i) {
        const WakeModelFile& f = m.files[i];
        if (std::strcmp(f.name, kSlotInfoName) == 0) {
            info = &f;  // 信息文件延后到最后（一致性顺序）
            continue;
        }
        if (!DownloadSlotFile(model, slot, f)) {
            return false;
        }
    }
    if (info != nullptr && !DownloadSlotFile(model, slot, *info)) {
        return false;
    }
    ESP_LOGI(kTag, "唤醒词模型覆盖下载完成: %s (%u 文件 → 槽 %s)", model.c_str(),
             (unsigned)m.file_count, kSlotNames[slot]);
    return true;
}

// 装载出口：按槽名装载（esp-sr 模型名 = 槽目录名）。force 不再必要——双槽口径下切槽
// 本就换名（幂等检查自然放行），保留参数仅为防御性透传。返回是否装载成功
//（调用方据结果翻槽/降级旧活动槽）。
bool WakeModelUpdate::SwitchTo(const char* slot_name) {
    if (board_ == nullptr || board_->GetWake() == nullptr) {
        ESP_LOGW(kTag, "板级 wake 设备未就绪，热装载跳过（模型文件已落槽，下次启动生效）");
        return false;
    }
    const esp_err_t err = board_->GetWake()->SetWakeWordModel(slot_name);
    if (err == ESP_OK) {
        ESP_LOGI(kTag, "唤醒词模型切换: %s", slot_name);
        return true;
    }
    if (err == ESP_ERR_NOT_FOUND) {
        ESP_LOGW(kTag, "唤醒词模型不可用, 回退默认词（%s）", slot_name);
    } else {
        ESP_LOGW(kTag, "唤醒词热装载被拒绝（err=0x%x，model=%s）", err, slot_name);
    }
    return false;
}

void WakeModelUpdate::RunOnce() {
    const std::string model = pending_model_;
    const std::string text = pending_text_;
    pending_model_.clear();
    pending_text_.clear();

    if (model.empty()) {
        busy_.store(false);  // 早退也须复位，否则后续下发被 busy 永久丢弃
        return;
    }
    if (!WakeModelNameValid(model.c_str())) {
        ESP_LOGW(kTag, "唤醒词模型名非法: %s（拒绝）", model.c_str());
        busy_.store(false);
        return;
    }

    // 早退分支统一在此复位判忙位（对齐原实现：整轮完成/失败才开下一轮）。
    if (model_base_.empty()) {
        ESP_LOGW(kTag, "无下载根（OTA 未下发 wake_model_url），保持当前词: %s", model.c_str());
        busy_.store(false);
        return;
    }
    if (net_if_ == nullptr) {
        ESP_LOGW(kTag, "网络接口未注入，无法下载模型，保持当前词: %s", model.c_str());
        busy_.store(false);
        return;
    }

    WakeModelManifest m;
    if (!FetchManifest(model, &m)) {
        ESP_LOGW(kTag, "manifest 获取失败, 保持当前词: %s", model.c_str());
        busy_.store(false);
        return;
    }
    const char* remote_sha = FindFileSha(m, kSlotInfoName);

    // 双槽对账：任一槽 _MODEL_INFO_ sha256 命中 manifest ⇒ 该槽即目标词（零下载，
    // 重试场景不重复下载）；命中槽视作活动槽。
    int match = -1;
    bool valid[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
        char local_sha[65];
        valid[i] = SlotInfoSha256(i, local_sha);
        if (valid[i] && remote_sha != nullptr && std::strcmp(local_sha, remote_sha) == 0) {
            match = i;
        }
    }
    if (match >= 0) {
        ESP_LOGI(kTag, "槽(%s)已是目标词(%s)，零下载直接装载", kSlotNames[match],
                 model.c_str());
        if (SwitchTo(kSlotNames[match])) {
            // 成功后收敛稳态：降级另一槽（若有效）——「恰一槽有效」的自描述指针口径，
            // 顺带清掉崩溃窗口遗留的双有效态。
            const int other = 1 - match;
            if (valid[other]) {
                RemoveFile(SlotInfoPath(other));
            }
            // 装载成功出口：持久化词文本（AC-34，上报与服务端匹配集合对齐）。
            PersistWakeWordText(text);
        }
        busy_.store(false);
        return;
    }

    // 未命中 ⇒ 下载进备槽：活动槽 = 首个有效槽（皆无效取槽 0，新机口径）。
    const int active = valid[0] ? 0 : (valid[1] ? 1 : 0);
    const int standby = 1 - active;
    if (!DownloadIntoSlot(model, standby, m)) {
        ESP_LOGW(kTag, "唤醒词模型下载失败, 保持当前词: %s", model.c_str());
        busy_.store(false);
        return;
    }
    // 完整落盘 ⇒ 装载备槽；成功才翻槽（降级旧活动槽），失败保留旧活动槽待下轮重试。
    if (SwitchTo(kSlotNames[standby])) {
        if (valid[active]) {
            RemoveFile(SlotInfoPath(active));
            ESP_LOGI(kTag, "翻槽完成: %s → %s（旧槽已降级）", kSlotNames[active],
                     kSlotNames[standby]);
        }
        // 装载成功出口：持久化词文本（AC-34，上报与服务端匹配集合对齐）。
        PersistWakeWordText(text);
    } else {
        ESP_LOGW(kTag, "备槽(%s)装载失败，保留旧活动槽(%s)，下轮下发兜底",
                 kSlotNames[standby], kSlotNames[active]);
    }
    // 整轮完成后才复位判忙位：期间 ApplyWakeWord 的 exchange 拒绝并发下发
    //（对齐 SleepThemeDownloader 不排队口径）；复位后下次 notify 开新轮。
    busy_.store(false);
}

}  // namespace app

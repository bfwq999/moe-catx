// 20261201_offline-prompt-asset-ogg：离线提示音 assets 资产访问实现（AC-201）。
//
// - ReadOgg：片内栈上下文经 framework::storage::Storage::file() 门面整段预读
//   （FileHandle 独立句柄，与其它文件流并发互不覆盖，范例 sleep_dial.cc ReadAsset）。
// - DecodeToPcm：复用 esp_audio_codec 组件自带 OGG simple decoder
//   （CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT=y）做容器解析 + Opus 解码，
//   不自写跨页 lacing（20261201_offline-prompt-asset-ogg DEC-11 口径）；
//   输入为内存缓冲（片内栈预读产物），运行时零 flash 读。

#include "offline_prompt_asset.h"

#include <cstring>

#include "esp_audio_simple_dec.h"
#include "esp_log.h"
#include "storage.h"  // framework::storage::Storage 文件门面

namespace app::offline_prompt_asset {

namespace {
constexpr const char* kTag = "OfflinePrompt";
constexpr size_t kReadChunk = 512;      // 预读块大小（片内栈局部缓冲，不占大栈）
constexpr size_t kPcmOutBytes = 8192;   // 解码输出缓冲（约 4 帧余量；不够时按 needed_size 扩）
}  // namespace

bool ReadOgg(std::vector<uint8_t>* out) {
    if (out == nullptr) return false;
    auto file = framework::storage::Storage::file().Open(kOggPath, "rb");
    if (!file.valid()) {
        ESP_LOGW(kTag, "资产不存在: %s", kOggPath);
        return false;
    }
    out->clear();
    out->reserve(kOggMaxBytes);  // 上限已知，避免反复扩容
    uint8_t chunk[kReadChunk];
    while (true) {
        size_t n = 0;
        if (file.Read(chunk, kReadChunk, &n) != ESP_OK) {
            ESP_LOGW(kTag, "资产读取失败: %s", kOggPath);
            return false;  // 句柄析构自动关闭
        }
        if (n == 0) break;  // EOF
        if (out->size() + n > kOggMaxBytes) {
            ESP_LOGW(kTag, "资产超上限: %s（>%u B）", kOggPath, static_cast<unsigned>(kOggMaxBytes));
            return false;
        }
        out->insert(out->end(), chunk, chunk + n);
        if (n < kReadChunk) {
            // 短读：再读一次确认 EOF（littlefs 行为稳妥化，同 sleep_dial 范式）
            size_t more = 0;
            if (file.Read(chunk, 1, &more) != ESP_OK || more == 0) break;
            if (out->size() + 1 > kOggMaxBytes) {
                ESP_LOGW(kTag, "资产超上限: %s", kOggPath);
                return false;
            }
            out->push_back(chunk[0]);
        }
    }
    file.Close();
    if (out->empty()) {
        ESP_LOGW(kTag, "资产为空: %s", kOggPath);
        return false;
    }
    if (out->size() < 4 || std::memcmp(out->data(), "OggS", 4) != 0) {
        ESP_LOGW(kTag, "资产不是合法 ogg 容器: %s", kOggPath);
        return false;
    }
    ESP_LOGI(kTag, "离线提示资产就绪: %s（%u B）", kOggPath, static_cast<unsigned>(out->size()));
    return true;
}

bool DecodeToPcm(const std::vector<uint8_t>& ogg,
                 const std::function<bool(const int16_t*, size_t)>& on_pcm) {
    if (ogg.empty() || !on_pcm) return false;
    // OpusHead pre_skip（包内第 10-11 字节 LE，48kHz 域）：16kHz 输出域按 /3 丢弃，
    // 保证首帧不携带解码器 warm-up 杂音（AC-201）。ffmpeg 产物首页含且仅含 OpusHead
    // 单段：payload 起点 = 27（页头）+ n_segs（offset 26 的 lacing 表长度）。
    int skip_16k = 0;
    if (ogg.size() > 27) {
        const size_t payload = 27 + ogg[26];
        if (payload + 12 <= ogg.size() && std::memcmp(ogg.data() + payload, "OpusHead", 8) == 0) {
            const uint16_t pre_skip =
                static_cast<uint16_t>(ogg[payload + 10] | (ogg[payload + 11] << 8));
            skip_16k = static_cast<int>(pre_skip) / 3;
        } else {
            // 首包非 OpusHead：保守跳过 pre_skip 处理（资产由固定脚本产出，此分支仅防御
            // 未来资产替换者改动容器结构）
            ESP_LOGW(kTag, "资产首包非 OpusHead，跳过 pre_skip 处理");
        }
    }

    esp_audio_simple_dec_cfg_t cfg = {};
    cfg.dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_OGG;
    cfg.dec_cfg = nullptr;
    cfg.cfg_size = 0;
    cfg.use_frame_dec = false;  // 含容器解析：喂入任意分片，解析出完整帧再解码
    esp_audio_simple_dec_handle_t dec = nullptr;
    const esp_audio_err_t open_ret = esp_audio_simple_dec_open(&cfg, &dec);
    if (open_ret != ESP_AUDIO_ERR_OK || dec == nullptr) {
        ESP_LOGE(kTag, "OGG simple decoder 打开失败 (%d)", (int)open_ret);
        return false;
    }

    // 输出缓冲放堆（PSRAM heap，播报任务栈不承载 8KB 大缓冲）
    std::vector<uint8_t> out_buf(kPcmOutBytes);
    size_t pos = 0;
    bool aborted = false;
    bool fed = false;
    while (!aborted) {
        esp_audio_simple_dec_raw_t raw = {};
        if (pos < ogg.size()) {
            raw.buffer = const_cast<uint8_t*>(ogg.data() + pos);
            raw.len = static_cast<uint32_t>(ogg.size() - pos);
            raw.eos = false;
        } else {
            raw.buffer = nullptr;  // 仅 EOS 冲刷
            raw.len = 0;
            raw.eos = true;
        }
        raw.consumed = 0;
        esp_audio_simple_dec_out_t out = {};
        out.buffer = out_buf.data();
        out.len = static_cast<uint32_t>(out_buf.size());
        out.decoded_size = 0;
        const esp_audio_err_t dr = esp_audio_simple_dec_process(dec, &raw, &out);
        if (dr == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH && out.needed_size > out_buf.size()) {
            out_buf.resize(out.needed_size);  // 输出缓冲不足：按提示扩容后重试
            continue;
        }
        if (dr != ESP_AUDIO_ERR_OK) {
            if (raw.eos) break;  // EOS 冲刷返回非 OK：正常收尾
            ESP_LOGE(kTag, "OGG 解码失败 (%d) @%u", (int)dr, static_cast<unsigned>(pos));
            break;
        }
        pos += raw.consumed;
        if (out.decoded_size > 0) {
            fed = true;
            // 按 int16 样本切块回调；pre_skip（16kHz 域）跨块丢弃
            const int16_t* samples = reinterpret_cast<const int16_t*>(out_buf.data());
            size_t count = out.decoded_size / sizeof(int16_t);
            if (skip_16k > 0) {
                const size_t drop = (skip_16k < static_cast<int>(count))
                                        ? static_cast<size_t>(skip_16k) : count;
                samples += drop;
                count -= drop;
                skip_16k -= static_cast<int>(drop);
            }
            if (count > 0 && !on_pcm(samples, count)) aborted = true;
        }
        if (pos >= ogg.size() && out.decoded_size == 0) {
            if (raw.eos) break;  // EOS 轮也无产出：收尾
            // 数据喂尽且本次无产出：转入 EOS 冲刷轮（下一轮 raw.eos=true）
        }
    }
    esp_audio_simple_dec_close(dec);
    if (aborted) return false;  // on_pcm 中止（取消/输出异常）：由调用方语义决定
    if (!fed) {
        ESP_LOGE(kTag, "OGG 解码无有效输出");
        return false;
    }
    return true;
}

}  // namespace app::offline_prompt_asset

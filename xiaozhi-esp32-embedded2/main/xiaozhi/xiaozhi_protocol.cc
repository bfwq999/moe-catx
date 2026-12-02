// 小智云端会话服务实现（REQ-2 / REQ-3 / REQ-4 / REQ-5 / REQ-7 / REQ-8 / REQ-45~47 / REQ-49）。
//
// 2026-10-17 单文件化（REQ-49 / design D21）：原「会话协议抽象」`app::Protocol` 的实现
// （`protocol.cc`：业务消息构造 + `SendTyped` / `SetError`）已并入本文件；本文件是协议层的
// **唯一实现单元**，与 `include/xiaozhi_protocol.h` 一一对应。协议行为零变更。
//
// 2026-10-16 改造要点（主 spec specs/transport REQ-8~12）：
//   - 本层**不再持有传输实例**（REQ-47）：收发经 framework::message::MessageChannel；
//   - 上行：只构造 payload，信封 `{session_id,type,payload}` 由通道封装（REQ-45）；
//   - 下行：binary 经通道转交 OnBinary 解封；内部类型 hello / ping 由本层**订阅**消化；
//     业务类型由各应用自行订阅，不再经单一回调全量上送（REQ-46）；
//   - session_id 不再本地持有：协商成功后 SetSessionId 到通道，后续所有上行自动携带。
//
// 2026-10-18 改造要点（specs/transport 增量 B，REQ-17~REQ-21）：
//   - **会话协商握手（hello）下沉消息通道层**：连接建立即由 MessageChannel 自动组包发出
//     （保留类型，内部消化响应）；本层不再自订阅 hello、不再拼接 hello 报文；
//   - 本层只注入字段语义（SetHelloConfig + features provider）与消费握手结果
//     （SetOnHelloAck ⇒ 提取服务端 audio_params + 帧格式声明 + 投 kCloudUp）；
//   - 协商态跟踪（C1 / 超时回落）保留在本层；按需重协商经 OpenAudioChannel ⇒ SendHello。
//
// 不引第三方 JSON 库（IDF v6.0.2 不再自带该组件）：JSON 以轻量字段提取处理，
// 与 `main/ota` 的取舍一致；消息体一律以「字符串拼接」构造（design.md §0）。

#include "xiaozhi_protocol.h"

#include "ai_language.h"          // 聊天输出语言 NVS 键与取值校验（20261121_ai-settings-relocate）
#include "storage.h"              // framework::storage::Storage（NVS 门面）

#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <arpa/inet.h>  // htons / htonl / ntohs / ntohl
#include <esp_log.h>
#include <esp_timer.h>

#include "app_events.h"        // kAppEventBase / AppEventId（云端会话轴 C 轴，REQ-4）
#include "device_report_policy.h"  // 设备事实上报载荷构造单点（moecat-home T22，host 可测）
#include "event_bus.h"         // framework::EventBus（Post 投应用事件）
#include "json_util.h"         // framework::message 轻量 JSON 提取（零 ESP 依赖，可单测）
#include "message_channel.h"   // framework::message::MessageChannel（框架消息通道）
#include "message_envelope.h"  // framework::message::BuildEnvelope（上行帧观测埋点用）
#include "mcp_server.h"        // framework::mcp::McpServer（连接建立即激活，REQ-10 本 feature）
#include "ws_service.h"        // framework::WebSocketService（hello 超时强断假连接，20261128）

namespace app {

namespace {

constexpr char kTag[] = "xiaozhi";

// JSON 字符串最小转义：仅转义 `"` `\` 与 ASCII 控制字符（< 0x20）；UTF-8 多字节序列
// （如中文）按原样保留（JSON 字符串允许直接内嵌 UTF-8，无需 \u 转义）。
std::string EscapeJsonString(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (const unsigned char c : s) {
        if (c == '"') {
            out += "\\\"";
        } else if (c == '\\') {
            out += "\\\\";
        } else if (c < 0x20) {
            char buf[8];
            snprintf(buf, sizeof(buf), "\\u%04x", c);
            out += buf;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

// 轻量 JSON 字段提取（跳过空白 / 读转义串 / 取字符串 / 整数 / 布尔）已抽到
// components/framework/message/json_util.{h,cc}（零 ESP 依赖，可宿主机单测）；
// 本协议层只复用其 JsonGetInt / JsonGetBool（见下方 using）。
using framework::message::JsonGetBool;
using framework::message::JsonGetInt;

}  // namespace

XiaozhiProtocol::~XiaozhiProtocol() { Stop(); }

esp_err_t XiaozhiProtocol::Start(const XiaozhiConfig& cfg) {
    cfg_ = cfg;
    if (started_) {
        return ESP_OK;   // 幂等：只更新配置（回调已注册）
    }
    // 传输装配已归 OTA（REQ-10 / REQ-47）：此处只注册消息通道回调，不创建/持有传输。
    // 通道未装配传输时 Send 安全失败，与旧实现「transport_ 为空」口径一致。
    auto& channel = framework::message::MessageChannel::Instance();
    channel.SetOnStateChange([this](framework::xiaozhi::TransportState state) {
        OnTransportState(state);
    });
    channel.SetOnBinary(nullptr);  // 旧独占入口摘除（收敛为 route 0 订阅，见 Start）
    // 下行语音（REQ-13）：注册为 route 0 默认监听者。交付内容为**整帧**（design D4：
    // 本层仍按协商版本自行解封 v2/v3/裸流，通道不剥帧头）；route > 0 的其它应用各自
    // 注册自己的 route，互不经过本层。
    audio_sub_id_ = channel.SubscribeAudio(
        0, [this](const char* data, size_t len, uint8_t route) {
            (void)route;  // 默认路由，无需按 route 分流
            OnBinary(data, len);
        });
    // 内部类型自订阅（REQ-46）：协议层探活由本层消化，业务 type 由应用订阅。
    using framework::message::IncomingMessage;
    ping_sub_id_ = channel.Subscribe("ping", [this](const IncomingMessage& m) { OnPing(m); });
    // 会话协商握手（REQ-17~REQ-20，specs/transport 增量 B）：字段语义由本层注入通道
    // （基础协商字段 + features 扩展片段），握手响应经 ack 回调回本层消费；
    // hello 为通道保留类型，本层不再自订阅、不再自行拼接报文。
    framework::message::MessageChannel::HelloConfig hello_cfg;
    hello_cfg.protocol_version = cfg_.protocol_version;
    hello_cfg.sample_rate = cfg_.audio_sample_rate;
    hello_cfg.channels = cfg_.audio_channels;
    hello_cfg.frame_duration = cfg_.audio_frame_duration;
    channel.SetHelloConfig(hello_cfg);
    hello_provider_token_ = channel.AddHelloProvider([this]() { return BuildFeaturesFragment(); });
    // 聊天输出语言上报（20261121_ai-settings-relocate，CHK-1：hello 协商帧携带）：
    // 握手即定、与会话同步、零额外帧；服务端据此渲染 {{language}} 约束大模型回答语种。
    language_provider_token_ = channel.AddHelloProvider([this]() { return BuildLanguageFragment(); });
    channel.SetOnHelloAck([this](const std::string& hello_json) { OnServerHelloAck(hello_json); });
    started_ = true;
    ESP_LOGI(kTag, "xiaozhi 会话服务已启动（协议版本 %d）", cfg_.protocol_version);
    return ESP_OK;
}

void XiaozhiProtocol::Stop() {
    StopHelloTimer();
    // 退订并摘除通道回调：协议层停止后不再消费任何下行（析构 / 重配置场景）。
    if (started_) {
        auto& channel = framework::message::MessageChannel::Instance();
        channel.Unsubscribe(ping_sub_id_);
        channel.SetOnStateChange(nullptr);
        channel.UnsubscribeAudio(audio_sub_id_);
        audio_sub_id_ = 0;
        ping_sub_id_ = 0;
        // 摘除握手注入与 ack 回调（REQ-17）：停止后不再参与握手语义。
        channel.RemoveHelloProvider(hello_provider_token_);
        hello_provider_token_ = 0;
        if (language_provider_token_ != 0) {
            channel.RemoveHelloProvider(language_provider_token_);
            language_provider_token_ = 0;
        }
        channel.SetOnHelloAck(nullptr);
        // 帧格式版本复位（REQ-16）：下次连接重新按 hello 声明决定，不残留上一轮协商结果。
        channel.SetAudioFrameVersion(framework::message::AudioFrameVersion::kRaw);
    }
    connecting_ = false;
    session_opened_ = false;
    started_ = false;
}

void XiaozhiProtocol::OnTransportState(framework::xiaozhi::TransportState state) {
    if (state == framework::xiaozhi::TransportState::kConnected) {
        // REQ-10（本 feature）：WebSocket 连接建立即激活 MCP 服务（注册/可服务），
        // 不等待 hello 握手往返；MCP 可用性不依赖 hello 声明。
        // 顺序：本回调由通道 OnState 先调用（先于其自动发出的握手，D6.1），
        // 保证 MCP 的握手扩展字段 provider 已注册完毕后才组包。
        framework::mcp::McpServer::GetInstance().Activate();

        // REQ-17：握手（hello）由消息通道层在连接建立时自动组包发出，本层不再触发发送，
        // 只跟踪协商态：C1 + 超时兜底（回落语义与既有一致，REQ-18）。
        error_occurred_ = false;
        session_opened_ = false;
        connecting_ = true;
        framework::EventBus::Instance().Post(
            kAppEventBase, static_cast<int32_t>(AppEventId::kCloudConnecting), nullptr, 0);
        ESP_LOGI(kTag, "CloudConnecting posted（握手由通道层自动发出）");
        StartHelloTimer();
    } else if (state == framework::xiaozhi::TransportState::kDisconnected ||
               state == framework::xiaozhi::TransportState::kError) {
        CloseAudioChannel();
        // 连接断开：停用 MCP 服务（未激活时 mcp 消息被忽略）。
        framework::mcp::McpServer::GetInstance().Deactivate();
    }
}

bool XiaozhiProtocol::OpenAudioChannel() {
    error_occurred_ = false;
    // 传输未装配（OTA 未取得连接参数 / 未起连）⇒ 会话不可达（唤醒链路据此判离线）。
    if (!framework::message::MessageChannel::Instance().HasTransport()) {
        ESP_LOGW(kTag, "OpenAudioChannel: 通道未装配传输，会话不可达");
        return false;
    }
    // 会话已就绪：无需重新协商（StopChat 后再唤醒的常见路径）。
    if (session_opened_) return true;

    // 云端会话轴：发起协商 ⇒ C1（REQ-4）。
    framework::EventBus::Instance().Post(
        kAppEventBase, static_cast<int32_t>(AppEventId::kCloudConnecting), nullptr, 0);
    ESP_LOGI(kTag, "CloudConnecting posted");

    // hello 的组包与发送归消息通道层（REQ-17）；本层只发起协商请求。
    connecting_ = true;
    if (!framework::message::MessageChannel::Instance().SendHello()) {
        ESP_LOGE(kTag, "发送 hello 失败，会话回落");
        connecting_ = false;
        CloseAudioChannel();
        return false;
    }
    ESP_LOGI(kTag, "hello requested (version %d, %dHz/%dms)",
             cfg_.protocol_version, cfg_.audio_sample_rate, cfg_.audio_frame_duration);

    // 协商超时兜底：超时未收到服务端 hello ⇒ 会话回落（REQ-4）。
    StartHelloTimer();
    return true;
}

void XiaozhiProtocol::CloseAudioChannel() {
    StopHelloTimer();
    const bool was_active = connecting_ || session_opened_;
    connecting_ = false;
    session_opened_ = false;
    if (was_active) {
        // 云端会话轴：会话结束 ⇒ C0（REQ-4）。
        framework::EventBus::Instance().Post(
            kAppEventBase, static_cast<int32_t>(AppEventId::kCloudDown), nullptr, 0);
        ESP_LOGI(kTag, "CloudDown posted");
    }
    if (on_session_closed_ != nullptr) {
        on_session_closed_();
    }
}

bool XiaozhiProtocol::IsAudioChannelOpened() const {
    return session_opened_ && !error_occurred_;
}

bool XiaozhiProtocol::SendAudio(std::unique_ptr<AudioStreamPacket> packet) {
    // 未建立会话时安全失败（REQ-7）。
    if (!IsAudioChannelOpened() || packet == nullptr) {
        return false;
    }
    // 二进制音频帧不经信封封装：直接经通道 SendBinary 透传（REQ-11）。
    auto& channel = framework::message::MessageChannel::Instance();

    if (cfg_.protocol_version == 2) {
        std::string buf;
        buf.resize(sizeof(BinaryProtocol2) + packet->payload.size());
        auto* bp2 = reinterpret_cast<BinaryProtocol2*>(buf.data());
        bp2->version = htons(static_cast<uint16_t>(cfg_.protocol_version));
        bp2->type = 0;
        bp2->reserved = 0;
        bp2->timestamp = htonl(packet->timestamp);
        bp2->payload_size = htonl(static_cast<uint32_t>(packet->payload.size()));
        if (!packet->payload.empty()) {
            memcpy(bp2->payload, packet->payload.data(), packet->payload.size());
        }
        return channel.SendBinary(buf.data(), buf.size());
    }
    if (cfg_.protocol_version == 3) {
        std::string buf;
        buf.resize(sizeof(BinaryProtocol3) + packet->payload.size());
        auto* bp3 = reinterpret_cast<BinaryProtocol3*>(buf.data());
        bp3->type = 0;
        bp3->reserved = 0;
        bp3->payload_size = htons(static_cast<uint16_t>(packet->payload.size()));
        if (!packet->payload.empty()) {
            memcpy(bp3->payload, packet->payload.data(), packet->payload.size());
        }
        return channel.SendBinary(buf.data(), buf.size());
    }
    return channel.SendBinary(packet->payload.data(), packet->payload.size());
}

void XiaozhiProtocol::OnBinary(const char* data, size_t len) {
    last_incoming_time_ = std::chrono::steady_clock::now();
    if (on_incoming_audio_ == nullptr) return;

    // 帧格式以 hello 协商结果为准（REQ-16 / design D4「本层按协商版本自行解封」）：
    // 服务端在 hello 响应声明 audio_route=true 后，每个音频包前置 v3 头
    // （type|route|payload_size(2,BE)）。此前本层按 cfg_.protocol_version（默认 1=裸流）
    // 整帧解封——帧头字节被当 Opus 数据解码 → 全程咔咔噪声（且解码不报错）。
    // 故协商为带路由帧格式时先剥头取净荷；裸流协商（kRaw）再走下方 cfg 兜底分支。
    const auto negotiated = framework::message::MessageChannel::Instance().audio_frame_version();
    if (negotiated == framework::message::AudioFrameVersion::kV3 ||
        negotiated == framework::message::AudioFrameVersion::kV2) {
        framework::message::AudioFrameView view;
        if (!framework::message::ParseAudioFrame(data, len, negotiated, &view)) {
            ESP_LOGW(kTag, "v%u 音频帧解析失败（%u 字节），丢弃",
                     static_cast<unsigned>(negotiated), static_cast<unsigned>(len));
            return;
        }
        auto packet = std::make_unique<AudioStreamPacket>(AudioStreamPacket{
            .sample_rate = server_sample_rate_,
            .frame_duration = server_frame_duration_,
            .timestamp = 0,
            .payload = std::vector<uint8_t>(view.payload, view.payload + view.payload_size),
        });
        on_incoming_audio_(std::move(packet));
        return;
    }

    if (cfg_.protocol_version == 2 && len >= sizeof(BinaryProtocol2)) {
        auto* bp2 = reinterpret_cast<BinaryProtocol2*>(const_cast<char*>(data));
        const uint32_t payload_size = ntohl(bp2->payload_size);
        if (len < sizeof(BinaryProtocol2) + payload_size) {
            ESP_LOGW(kTag, "v2 音频帧长度不足（%u < %u），丢弃",
                     static_cast<unsigned>(len),
                     static_cast<unsigned>(sizeof(BinaryProtocol2) + payload_size));
            return;
        }
        auto packet = std::make_unique<AudioStreamPacket>(AudioStreamPacket{
            .sample_rate = server_sample_rate_,
            .frame_duration = server_frame_duration_,
            .timestamp = ntohl(bp2->timestamp),
            .payload = std::vector<uint8_t>(bp2->payload, bp2->payload + payload_size),
        });
        on_incoming_audio_(std::move(packet));
    } else if (cfg_.protocol_version == 3 && len >= sizeof(BinaryProtocol3)) {
        auto* bp3 = reinterpret_cast<BinaryProtocol3*>(const_cast<char*>(data));
        const uint16_t payload_size = ntohs(bp3->payload_size);
        if (len < sizeof(BinaryProtocol3) + payload_size) {
            ESP_LOGW(kTag, "v3 音频帧长度不足（%u < %u），丢弃",
                     static_cast<unsigned>(len),
                     static_cast<unsigned>(sizeof(BinaryProtocol3) + payload_size));
            return;
        }
        auto packet = std::make_unique<AudioStreamPacket>(AudioStreamPacket{
            .sample_rate = server_sample_rate_,
            .frame_duration = server_frame_duration_,
            .timestamp = 0,
            .payload = std::vector<uint8_t>(bp3->payload, bp3->payload + payload_size),
        });
        on_incoming_audio_(std::move(packet));
    } else {
        // 未协商版本（v1）：整帧即裸音频数据。
        auto packet = std::make_unique<AudioStreamPacket>(AudioStreamPacket{
            .sample_rate = server_sample_rate_,
            .frame_duration = server_frame_duration_,
            .timestamp = 0,
            .payload = std::vector<uint8_t>(data, data + len),
        });
        on_incoming_audio_(std::move(packet));
    }
}

void XiaozhiProtocol::OnServerHelloAck(const std::string& hello_json) {
    last_incoming_time_ = std::chrono::steady_clock::now();
    // 双模：新格式为业务字段对象、旧平铺格式为整条消息 —— 两者按 key 提取等价；
    // session_id 已由通道层提取并持有（REQ-20），本层只取服务端音频参数。
    ParseServerHello(hello_json);
}

void XiaozhiProtocol::OnPing(const framework::message::IncomingMessage& msg) {
    (void)msg;
    last_incoming_time_ = std::chrono::steady_clock::now();
    // 协议层探活：回 pong（REQ-5；与传输层的 Ping 控制帧保活互不替代）。
    SendPong();
}

bool XiaozhiProtocol::ParseServerHello(const std::string& json) {
    // session_id 已由消息通道层从握手响应提取并持有（REQ-20）：后续上行信封自动携带。
    const std::string session_id = framework::message::MessageChannel::Instance().session_id();
    int sample_rate = JsonGetInt(json, "sample_rate", -1);
    int frame_duration = JsonGetInt(json, "frame_duration", -1);
    // 标准小智 v3 hello 将采样率/帧长置于 audio_params 子对象内（原 embedded 即从此处解析）。
    // 若顶层缺失则回退到 audio_params 子对象，避免永远取不到（server_* 保持默认值）。
    const size_t ap_pos = json.find("\"audio_params\"");
    if (ap_pos != std::string::npos) {
        if (sample_rate <= 0) sample_rate = JsonGetInt(json.substr(ap_pos), "sample_rate", -1);
        if (frame_duration <= 0) frame_duration = JsonGetInt(json.substr(ap_pos), "frame_duration", -1);
    }
    if (sample_rate > 0) server_sample_rate_ = sample_rate;
    if (frame_duration > 0) server_frame_duration_ = frame_duration;

    // 帧格式声明（REQ-14 / REQ-16）：仅当服务端在 hello 响应中显式声明 audio_route 时，
    // 设备才启用带 route_id 的帧格式解析；未声明一律按裸流（kRaw）—— 绝不能凭猜测启用，
    // 否则裸流首字节会被误判为 type 字段而损坏音频（design §5.8）。
    const bool audio_route = JsonGetBool(json, "audio_route", false);
    framework::message::MessageChannel::Instance().SetAudioFrameVersion(
        audio_route ? framework::message::AudioFrameVersion::kV3
                    : framework::message::AudioFrameVersion::kRaw);
    ESP_LOGI(kTag, "audio_route=%d（帧格式=%u）", audio_route ? 1 : 0,
             audio_route ? 3u : 0u);

    StopHelloTimer();
    connecting_ = false;
    session_opened_ = true;
    error_occurred_ = false;

    ESP_LOGI(kTag, "session ready (id=%s, %dHz/%dms)",
             session_id.c_str(), server_sample_rate_, server_frame_duration_);

    // 云端会话轴：协商成功 ⇒ C2（REQ-4）。
    framework::EventBus::Instance().Post(
        kAppEventBase, static_cast<int32_t>(AppEventId::kCloudUp), nullptr, 0);
    ESP_LOGI(kTag, "CloudUp posted");
    if (on_session_opened_ != nullptr) {
        on_session_opened_();
    }
    return true;
}

std::string XiaozhiProtocol::BuildFeaturesFragment() const {
    // hello 的 features 扩展字段片段（REQ-19：组包与信封归通道层，本层只产字段语义）。
    char buf[96];
    snprintf(buf, sizeof(buf), "{\"features\":{\"mcp\":%s%s}}",
             cfg_.feature_mcp ? "true" : "false",
             cfg_.feature_aec ? ",\"aec\":true" : "");
    return std::string(buf);
}

std::string XiaozhiProtocol::BuildLanguageFragment() const {
    // hello 的 language 扩展字段片段（20261121，CHK-1）：读 NVS 当前语言。
    // 键缺失 / 非法 → 空串 = 本次不携带（服务端按 AC-140 回退默认中文；不得抛异常）。
    char buf[40];
    size_t len = sizeof(buf);
    char stored[40] = {0};
    esp_err_t err = framework::storage::Storage::nvs().GetStr(
        ai_language::kLanguageKey, stored, &len);
    std::string language;
    if (err == ESP_OK) {
        ai_language::ResolveStoredLanguage(std::string(stored), true, &language);
    } else {
        ai_language::ResolveStoredLanguage("", false, &language);  // 键缺失 → 默认 zh
    }
    snprintf(buf, sizeof(buf), "{\"language\":\"%s\"}", language.c_str());
    return std::string(buf);
}

void XiaozhiProtocol::SendPong() {
    SendTyped("pong", "{\"transport\":\"websocket\"}");
}

// ── 业务消息（原 Protocol 基类实现，REQ-49 合并后同属本类）──

void XiaozhiProtocol::SendWakeWordDetected(const std::string& wake_word,
                                           const std::string& extra_fields) {
    // 唤醒词上报：payload 为 {"state":"detect","text":"<唤醒词>"}（type=listen）。
    // extra_fields（F-12 交互记忆）：调用方产出的合法 JSON 片段（如 `,"last_interaction":123`）
    // 原样追加；空串时载荷与既有形态完全一致（AC-63 兼容，新增字段可选、旧服务端忽略）。
    const std::string payload = "{\"state\":\"detect\",\"text\":\"" + EscapeJsonString(wake_word) +
                                "\"" + extra_fields + "}";
    SendTyped("listen", payload);
}

void XiaozhiProtocol::SendStartListening(ListeningMode mode) {
    const char* mode_str = "manual";
    if (mode == ListeningMode::kRealtime) {
        mode_str = "realtime";
    } else if (mode == ListeningMode::kAutoStop) {
        mode_str = "auto";
    }
    const std::string payload = std::string("{\"state\":\"start\",\"mode\":\"") + mode_str + "\"}";
    SendTyped("listen", payload);
}

void XiaozhiProtocol::SendStopListening() {
    SendTyped("listen", "{\"state\":\"stop\"}");
}

void XiaozhiProtocol::SendAbortSpeaking(AbortReason reason) {
    const std::string payload = (reason == AbortReason::kWakeWordDetected)
                                    ? "{\"reason\":\"wake_word_detected\"}"
                                    : "{}";
    SendTyped("abort", payload);
}

void XiaozhiProtocol::SendMcpMessage(const std::string& payload) {
    // MCP 消息：payload 为业务载荷本身（工具声明 / 调用），原样透传。
    SendTyped("mcp", payload);
}

void XiaozhiProtocol::SendUserText(const std::string& text) {
    // 用户说话文本（say 命令）：listen detect + text，与小智协议「文本直接输入」同构。
    // 文本经最小 JSON 转义；UTF-8 多字节（中文）原样保留，服务端按 UTF-8 解析。
    const std::string payload = "{\"state\":\"detect\",\"text\":\"" + EscapeJsonString(text) + "\"}";
    SendTyped("listen", payload);
}

// ── 设备事实上报（moecat-home · embedded2-api §1.3/§1.4，任务 T22）──

void XiaozhiProtocol::SendDeviceState(int battery, bool charging) {
    // 载荷构造单点（device_report_policy，host 可测）：battery 越界钳制 [0,100]、
    // payload 精确为 {"battery":N,"charging":bool}（INV-6：不含心情值字段）。
    const std::string payload = BuildDeviceStatePayload(battery, charging);
    // 观测埋点：打印 SendTyped 的**完整产物 JSON**（信封与线上逐字一致，QEMU 抓帧判据，
    // embedded2-api §5）。发送结果由通道层 / 传输层另行留痕（失败不崩溃）。
    const std::string envelope = framework::message::BuildEnvelope(
        framework::message::MessageChannel::Instance().session_id(), "device_state", payload);
    ESP_LOGI(kTag, "上行帧 %s", envelope.c_str());
    SendTyped("device_state", payload);
}

void XiaozhiProtocol::SendDeviceEvent(const std::string& action) {
    // 载荷构造单点：非法 action 返回空串 ⇒ 不出帧（§1.4 失败语义）。
    const std::string payload = BuildDeviceEventPayload(action.c_str());
    if (payload.empty()) {
        ESP_LOGW(kTag, "device_event 非法 action '%s'，不出帧", action.c_str());
        return;
    }
    const std::string envelope = framework::message::BuildEnvelope(
        framework::message::MessageChannel::Instance().session_id(), "device_event", payload);
    ESP_LOGI(kTag, "上行帧 %s", envelope.c_str());
    SendTyped("device_event", payload);
}

void XiaozhiProtocol::SendXiaozhiThemeProgress(const char* theme_id, int progress,
                                               bool failed) {
    // 载荷构造单点（device_report_policy，host 可测）：progress 钳制 [0,100]、
    // theme_id 为空 ⇒ 不出帧（AC-93 失败语义的发送侧单点）。
    const std::string payload = BuildThemeProgressPayload(theme_id, progress, failed);
    if (payload.empty()) {
        ESP_LOGW(kTag, "xiaozhi_theme_progress 非法 theme_id，不出帧");
        return;
    }
    const std::string envelope = framework::message::BuildEnvelope(
        framework::message::MessageChannel::Instance().session_id(),
        "xiaozhi_theme_progress", payload);
    ESP_LOGI(kTag, "上行帧 %s", envelope.c_str());
    SendTyped("xiaozhi_theme_progress", payload);
}

bool XiaozhiProtocol::SendTyped(const std::string& type, const std::string& payload) {
    // 经框架消息通道封 envelopes 发出：通道持有会话标识并在每条报文自动携带；
    // 传输未装配（OTA 未取得连接参数 / 未起连）时安全失败（REQ-7 同口径）。
    return framework::message::MessageChannel::Instance().Send(type, payload);
}

void XiaozhiProtocol::SetError(const std::string& message) {
    error_occurred_ = true;
    ESP_LOGE(kTag, "network error: %s", message.c_str());
    if (on_network_error_ != nullptr) {
        on_network_error_(message);
    }
}

void XiaozhiProtocol::StopHelloTimer() {
    if (hello_timer_ == nullptr) return;
    esp_timer_stop(hello_timer_);
    esp_timer_delete(hello_timer_);
    hello_timer_ = nullptr;
}

void XiaozhiProtocol::StartHelloTimer() {
    // 协商超时兜底：超时未收到服务端握手响应 ⇒ 会话回落（REQ-4 / REQ-18）。
    StopHelloTimer();
    esp_timer_create_args_t args = {};
    args.callback = &HelloTimeoutCb;
    args.arg = this;
    args.name = "xiaozhi_hello";
    if (esp_timer_create(&args, &hello_timer_) != ESP_OK) {
        ESP_LOGW(kTag, "协商超时定时器创建失败（本次不做超时回落）");
        hello_timer_ = nullptr;
        return;
    }
    esp_timer_start_once(hello_timer_, static_cast<uint64_t>(cfg_.hello_timeout_ms) * 1000ULL);
}

void XiaozhiProtocol::HelloTimeoutCb(void* arg) {
    auto* self = static_cast<XiaozhiProtocol*>(arg);
    if (self == nullptr || self->session_opened_) return;
    ESP_LOGE(kTag, "hello timeout (%d ms)，会话未就绪，回落", self->cfg_.hello_timeout_ms);
    self->SetError("hello timeout");
    self->CloseAudioChannel();
    // 2026-11-28 假连接加固：hello 已写入 TCP 而服务端始终未收到（未见握手响应），
    // 即判定底层链路已不可用（半开假连接）。旧行为只回落会话，假连接还要再挂 50~90s
    // 等死链兜底 / TCP 报错才重连，期间每次唤醒都 hello timeout。现强断当前 WS 并立即
    // 调度重连，新连接建立后由通道层自动补发握手（20261128 半开连接自愈）。
    framework::WebSocketService::Instance().ForceReconnect();
}

}  // namespace app

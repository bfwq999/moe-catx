// 类型化消息通道实现（specs/transport REQ-8 / REQ-9 / REQ-10 / REQ-11）。
//
// 日志隔离：固件侧经 esp_log（tag FW-MSG）；宿主机测试构建（定义 MSG_CHANNEL_HOST_BUILD）
// 时日志为空 —— 本层唯一的 ESP 依赖就是日志，隔离后可在 PC gcc 下以替身传输驱动分发链路
// 做自动判定（test/message/），不改任何产品行为。

#include "message_channel.h"

#include <cctype>
#include <cstdio>
#include <utility>  // std::move

#ifdef MSG_CHANNEL_HOST_BUILD
#define MSG_LOGI(...) ((void)0)
#define MSG_LOGW(...) ((void)0)
#define MSG_LOGD(...) ((void)0)
#else
#include <esp_log.h>
#define MSG_LOGI(...) ESP_LOGI(kTag, __VA_ARGS__)
#define MSG_LOGW(...) ESP_LOGW(kTag, __VA_ARGS__)
#define MSG_LOGD(...) ESP_LOGD(kTag, __VA_ARGS__)
#endif

namespace framework {
namespace message {
namespace {

#ifndef MSG_CHANNEL_HOST_BUILD
constexpr char kTag[] = "FW-MSG";
#endif

// 保留类型（REQ-17 显式例外 / REQ-11）：会话协商握手由本层自持，内部消化、
// 不向业务订阅者分发。本常量是本组件内**唯一**的小智类型名字面量（AC-12 判据）。
constexpr char kReservedHelloType[] = "hello";

// 从 JSON 对象文本中提取指定字符串字段的值（最小提取，容忍冒号两侧空格）。
// 仅用于握手响应的 session_id 提取（双模：新格式 payload 对象 / 旧平铺整条）。
bool JsonGetStringValue(const std::string& json, const std::string& key, std::string* out) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return false;
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return false;
    ++pos;
    while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t')) ++pos;
    if (pos >= json.size() || json[pos] != '"') return false;
    ++pos;
    std::string value;
    while (pos < json.size() && json[pos] != '"') {
        if (json[pos] == '\\' && pos + 1 < json.size()) {
            value += json[pos + 1];
            pos += 2;
            continue;
        }
        value += json[pos++];
    }
    if (pos >= json.size()) return false;
    *out = value;
    return true;
}

// 合并扩展字段片段（完整 JSON 对象文本）进基础 payload：取片段内部字段插入 payload 尾部。
// 片段为空 / 首尾非花括号 / 内部为空白 ⇒ 返回 false（调用方按缺席处理）。
bool MergeHelloFragment(std::string* payload, const std::string& fragment) {
    size_t begin = fragment.find_first_of("{");
    size_t end = fragment.find_last_of("}");
    if (begin == std::string::npos || end == std::string::npos || end <= begin) return false;
    const std::string inner = fragment.substr(begin + 1, end - begin - 1);
    // 内部必须含至少一个非空白字符（纯 {} 视为无字段）
    bool has_field = false;
    for (char c : inner) {
        if (!isspace(static_cast<unsigned char>(c))) {
            has_field = true;
            break;
        }
    }
    if (!has_field) return false;

    const size_t close = payload->find_last_of("}");
    if (close == std::string::npos) return false;
    payload->insert(close, "," + inner);
    return true;
}

}  // namespace

MessageChannel& MessageChannel::Instance() {
    static MessageChannel channel;   // 惰性单例（C++11 线程安全静态初始化）
    return channel;
}

void MessageChannel::Start(std::unique_ptr<framework::xiaozhi::Transport> transport) {
    framework::xiaozhi::Transport* bound = nullptr;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (transport_ != nullptr) {
            // 幂等：重复装配先停旧传输（避免两次订阅事件总线 / 重复注册收数回调）。
            transport_->Stop();
            transport_.reset();
        }
        transport_ = std::move(transport);
        if (transport_ == nullptr) {
            MSG_LOGW("注入传输为空，通道未装配");
            return;
        }
        transport_->SetOnData([this](const char* data, size_t len, bool binary) {
            OnData(data, len, binary);
        });
        transport_->SetOnStateChange([this](framework::xiaozhi::TransportState state) {
            OnState(state);
        });
        bound = transport_.get();
    }
    // 传输自身的 Start（订阅事件总线）在锁外执行：不持通道锁进入事件总线内部锁，
    // 且收数回调注册早于真实层起连（ota design §10.1 顺序约束）。
    bound->Start();
    MSG_LOGI("消息通道已装配（传输已启动监听）");
}

void MessageChannel::Stop() {
    std::unique_ptr<framework::xiaozhi::Transport> releasing;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (transport_ == nullptr) return;
        releasing = std::move(transport_);
        hello_sent_ = false;   // 拆除装配 = 连接结束：下次装配重新协商（REQ-18）
    }
    // 在锁外释放（Stop 内部退订事件总线，可能触发其它锁）。
    releasing->Stop();
    MSG_LOGI("消息通道已停止（传输监听已解除）");
}

void MessageChannel::SetSessionId(const std::string& id) {
    std::lock_guard<std::mutex> lock(mtx_);
    session_id_ = id;
    MSG_LOGD("session_id=%s（后续上行信封自动携带）", session_id_.c_str());
}

bool MessageChannel::HasTransport() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return transport_ != nullptr;
}

std::string MessageChannel::session_id() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return session_id_;
}

bool MessageChannel::Send(const std::string& type, const std::string& payload_json) {
    std::string text;
    framework::xiaozhi::Transport* transport = nullptr;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (transport_ == nullptr) {
            MSG_LOGD("send type=%s 失败：通道未装配传输", type.c_str());
            return false;
        }
        text = BuildEnvelope(session_id_, type, payload_json);
        transport = transport_.get();
    }
    // 发送在锁外：不持通道锁进入传输层内部锁。
    return transport->SendText(text);
}

bool MessageChannel::SendBinary(const void* data, size_t len) {
    framework::xiaozhi::Transport* transport = nullptr;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (transport_ == nullptr) {
            MSG_LOGD("send binary %u 字节失败：通道未装配传输", static_cast<unsigned>(len));
            return false;
        }
        transport = transport_.get();
    }
    return transport->SendBinary(data, len);
}

int MessageChannel::Subscribe(const std::string& type, MessageHandler handler) {
    if (type.empty() || !handler) return 0;   // 空 type 与空回调不可订阅
    std::lock_guard<std::mutex> lock(mtx_);
    const int id = next_sub_id_++;
    subs_.push_back(Subscription{id, type, std::move(handler)});
    MSG_LOGI("subscribe type=%s (id=%d, 订阅数=%u)", type.c_str(), id,
             static_cast<unsigned>(subs_.size()));
    return id;
}

void MessageChannel::Unsubscribe(int sub_id) {
    if (sub_id <= 0) return;
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto it = subs_.begin(); it != subs_.end(); ++it) {
        if (it->id == sub_id) {
            MSG_LOGI("unsubscribe type=%s (id=%d)", it->type.c_str(), sub_id);
            subs_.erase(it);
            return;
        }
    }
}

void MessageChannel::SetOnBinary(BinaryHandler cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    on_binary_ = std::move(cb);
}

int MessageChannel::SubscribeAudio(uint8_t route_id, AudioHandler handler) {
    if (!handler) return 0;   // 空回调不可订阅
    std::lock_guard<std::mutex> lock(mtx_);
    const int id = next_sub_id_++;
    audio_subs_.push_back(AudioSubscription{id, route_id, std::move(handler)});
    MSG_LOGI("subscribe audio route=%u (id=%d, 订阅数=%u)", static_cast<unsigned>(route_id), id,
             static_cast<unsigned>(audio_subs_.size()));
    return id;
}

void MessageChannel::UnsubscribeAudio(int sub_id) {
    if (sub_id <= 0) return;
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto it = audio_subs_.begin(); it != audio_subs_.end(); ++it) {
        if (it->id == sub_id) {
            MSG_LOGI("unsubscribe audio route=%u (id=%d)", static_cast<unsigned>(it->route_id),
                     sub_id);
            audio_subs_.erase(it);
            return;
        }
    }
}

void MessageChannel::SetAudioFrameVersion(AudioFrameVersion version) {
    std::lock_guard<std::mutex> lock(mtx_);
    frame_version_ = version;
    MSG_LOGI("下行语音帧格式版本=%u", static_cast<unsigned>(version));
}

AudioFrameVersion MessageChannel::audio_frame_version() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return frame_version_;
}

void MessageChannel::SetOnStateChange(StateHandler cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    on_state_ = std::move(cb);
}

void MessageChannel::OnData(const char* data, size_t len, bool binary) {
    // 二进制帧（下行语音）：取路由 → 按 route 分发给该路由的**多个**监听者（REQ-13）。
    // 交付内容为整帧字节 + route_id（design D4：协议层仍按协商版本自行解封，本层不剥帧头）。
    if (binary) {
        AudioFrameVersion version;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            version = frame_version_;
        }
        AudioFrameView view;
        if (!ParseAudioFrame(data, len, version, &view)) {
            MSG_LOGD("丢弃不可解析的下行语音帧（%u 字节，version=%u）",
                     static_cast<unsigned>(len), static_cast<unsigned>(version));
            return;
        }

        // 锁内快照该 route 的监听者，锁外逐个回调（回调内可再订阅 / 退订而不死锁）。
        std::vector<AudioSubscription> matched;
        BinaryHandler legacy;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            for (const auto& sub : audio_subs_) {
                if (sub.route_id == view.route_id) matched.push_back(sub);
            }
            legacy = on_binary_;
        }

        if (matched.empty()) {
            // 兼容回落：route 0 尚未注册音频监听者时，交既有单一二进制消费者（等价迁移前行为）。
            if (view.route_id == 0 && legacy) {
                legacy(data, len);
                return;
            }
            MSG_LOGD("下行语音 route=%u 无监听者，忽略（%u 字节）",
                     static_cast<unsigned>(view.route_id), static_cast<unsigned>(len));
            return;
        }
        for (const auto& sub : matched) {
            if (sub.handler) sub.handler(data, len, view.route_id);
        }
        return;
    }

    IncomingMessage msg;
    if (!ParseEnvelope(data, len, &msg)) {
        MSG_LOGD("丢弃不可解析的下行 JSON（%u 字节：既无 type 也无 payload）",
                 static_cast<unsigned>(len));
        return;
    }

    // 保留类型（会话协商握手响应，REQ-17）：本层内部消化，不再向业务订阅者分发。
    if (msg.type == kReservedHelloType) {
        HandleServerHello(msg.payload);
        return;
    }

    // 锁内快照该 type 的订阅者，锁外逐个回调（回调内可再订阅 / 退订而不死锁）。
    std::vector<Subscription> matched;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& sub : subs_) {
            if (sub.type == msg.type) matched.push_back(sub);
        }
    }
    if (matched.empty()) {
        MSG_LOGD("下行 type=%s 无订阅者，忽略", msg.type.c_str());
        return;
    }
    for (const auto& sub : matched) {
        if (sub.handler) sub.handler(msg);   // 每次回调一份值拷贝，无指针共享
    }
}

void MessageChannel::OnState(framework::xiaozhi::TransportState state) {
    StateHandler handler;
    bool need_hello = false;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        handler = on_state_;
        // 非连接态（连接中 / 断开 / 错误）复位「已发握手」标志：下次建立连接重新协商；
        // 已连接的重复 kConnected 不重复发（每条连接恰好一次，REQ-18）。
        if (state == framework::xiaozhi::TransportState::kConnected) {
            if (!hello_sent_ && transport_ != nullptr) need_hello = true;
        } else {
            hello_sent_ = false;
        }
    }
    // 先通知应用层（kConnected 时其完成挂载，如 MCP 服务激活注册扩展 provider），
    // 再发握手 —— 保证组包时扩展字段提供者已就位（D6.1 顺序前提）。
    if (handler) handler(state);
    if (need_hello && !hello_sent_) {
        hello_sent_ = true;
        SendHello();
    }
}

// ── 会话协商握手（REQ-17~REQ-21）──

void MessageChannel::SetHelloConfig(const HelloConfig& cfg) {
    std::lock_guard<std::mutex> lock(mtx_);
    hello_cfg_ = cfg;
}

int MessageChannel::AddHelloProvider(HelloProvider provider) {
    if (!provider) return 0;
    std::lock_guard<std::mutex> lock(mtx_);
    const int token = next_provider_token_++;
    hello_providers_.emplace_back(token, std::move(provider));
    MSG_LOGI("注册握手扩展字段提供者（token=%d，共 %u 个）", token,
             static_cast<unsigned>(hello_providers_.size()));
    return token;
}

void MessageChannel::RemoveHelloProvider(int token) {
    if (token <= 0) return;
    std::lock_guard<std::mutex> lock(mtx_);
    for (auto it = hello_providers_.begin(); it != hello_providers_.end(); ++it) {
        if (it->first == token) {
            hello_providers_.erase(it);
            return;
        }
    }
}

void MessageChannel::SetOnHelloAck(HelloAckHandler cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    on_hello_ack_ = std::move(cb);
}

std::string MessageChannel::BuildHelloPayload(const HelloConfig& cfg,
                                              const std::vector<HelloProvider>& providers) {
    char base[192];
    snprintf(base, sizeof(base),
             "{\"version\":%d,\"transport\":\"websocket\",\"audio_params\":"
             "{\"format\":\"opus\",\"sample_rate\":%d,\"channels\":%d,\"frame_duration\":%d}}",
             cfg.protocol_version, cfg.sample_rate, cfg.channels, cfg.frame_duration);
    std::string payload(base);
    // 注：固件构建禁用异常（-fno-exceptions），provider 契约为「不得抛异常」；
    // 对不可靠产出只做值防御：空串 / 非完整 JSON 对象 ⇒ 按缺席处理（REQ-19）。
    for (const auto& provider : providers) {
        const std::string fragment = provider();
        if (fragment.empty()) continue;   // 缺席：本次不带该组字段（REQ-19）
        if (!MergeHelloFragment(&payload, fragment)) {
            MSG_LOGW("忽略非法的握手扩展字段片段（非完整 JSON 对象或无字段）");
        }
    }
    return payload;
}

bool MessageChannel::SendHello() {
    framework::xiaozhi::Transport* transport = nullptr;
    HelloConfig cfg;
    std::vector<HelloProvider> providers;
    std::string session_id;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        if (transport_ == nullptr) {
            MSG_LOGD("发送握手失败：通道未装配传输");
            return false;
        }
        transport = transport_.get();
        cfg = hello_cfg_;
        session_id = session_id_;
        providers.reserve(hello_providers_.size());
        for (const auto& entry : hello_providers_) providers.push_back(entry.second);
    }
    // 组包与 provider 调用均在锁外执行（provider 可能回调本通道其它接口）。
    const std::string payload = BuildHelloPayload(cfg, providers);
    const std::string text = BuildEnvelope(session_id, kReservedHelloType, payload);
    const bool ok = transport->SendText(text);
    MSG_LOGI("握手已发送（%u 字节，扩展字段组数=%u，ok=%d）", static_cast<unsigned>(text.size()),
             static_cast<unsigned>(providers.size()), ok ? 1 : 0);
    return ok;
}

void MessageChannel::HandleServerHello(const std::string& hello_json) {
    std::string session_id;
    if (JsonGetStringValue(hello_json, "session_id", &session_id) && !session_id.empty()) {
        SetSessionId(session_id);
        MSG_LOGI("握手响应已处理（session_id=%s）", session_id.c_str());
    } else {
        MSG_LOGD("握手响应缺 session_id，保持原值");
    }
    HelloAckHandler handler;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        handler = on_hello_ack_;
    }
    if (!handler) return;
    // 注：固件构建禁用异常，回调契约为「不得抛异常」；其内部只做字段提取与事件投递。
    handler(hello_json);
}

}  // namespace message
}  // namespace framework

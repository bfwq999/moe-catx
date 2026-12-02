#ifndef FRAMEWORK_MESSAGE_CHANNEL_H_
#define FRAMEWORK_MESSAGE_CHANNEL_H_

// 类型化消息通道（specs/transport REQ-8 / REQ-9 / REQ-10 / REQ-11）。
//
// 定位：Transport（字节管道）之上的**消息化层**——
//   - 上行：Send(type, payload) 统一封 envelopes `{session_id,type,payload}` 后经传输发出；
//   - 下行：binary 原样转交二进制消费者；文本 JSON 解析 {type,payload} 后按 type 分发给
//     该类型的**多个订阅者**（无订阅者安全忽略）；
//   - 会话标识（session_id）由本通道统一持有，协商成功后由本层从服务端握手响应中提取。
//
// 边界（REQ-11）：本层只承载「信封编解码 + type 分发 + session_id 持有」机制，
// **不含**任何具体小智消息类型名与音频帧编解码语义（那些归 main/xiaozhi）。
// **显式例外（REQ-17，2026-10-18）**：会话协商握手由本层承载 —— 连接建立即发、
// 服务端握手响应在本层闭环（提取 session_id 后经 SetOnHelloAck 通知上层）。
// 握手类型为本层**保留类型**（常量 kReservedHelloType，仅定义于 message_channel.cc）：
// 内部消化，不再向业务订阅者分发。这是 REQ-11 唯一豁免的小智类型名。
//
// 线程模型：OnData 在传输收数上下文（如 WS 接收任务）被调；Subscribe / Send 可在任意任务调。
// 订阅者与回调在锁内快照、锁外调用（避免回调内再订阅 / 退订死锁）。

#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "audio_route.h"           // framework::message::AudioFrameVersion / ParseAudioFrame
#include "message_envelope.h"      // framework::message::IncomingMessage
#include "transport.h"             // framework::xiaozhi::Transport / TransportState

namespace framework {
namespace message {

class MessageChannel {
public:
    // 进程内唯一通道（对齐 WebSocketService 单例模式；惰性创建，构造期无副作用）。
    static MessageChannel& Instance();

    MessageChannel(const MessageChannel&) = delete;
    MessageChannel& operator=(const MessageChannel&) = delete;

    // 装配（REQ-10，由 app::OtaService 调用）：注入传输实现并启动监听。
    // 幂等：重复调用先停旧传输再换新（不叠加监听）。
    void Start(std::unique_ptr<framework::xiaozhi::Transport> transport);
    // 停止监听并释放传输（OTA 销毁路径调用；未装配时无副作用）。
    void Stop();

    // 传输可达性（上层据此区分「连接中」与「不可用」，如唤醒链路离线反馈）。
    bool HasTransport() const;

    // 会话标识（REQ-8）：协商成功后由本层从握手响应提取；每条上行信封自动携带。
    void SetSessionId(const std::string& id);
    std::string session_id() const;

    // ── 会话协商握手（REQ-17~REQ-21，2026-10-18 增量 B）──
    // 基础协商字段（协议层经 Start 时注入；本层不读 NVS、不持有业务配置源）。
    struct HelloConfig {
        int protocol_version = 1;   // hello.version
        int sample_rate = 16000;    // hello.audio_params（期望上送参数）
        int channels = 1;
        int frame_duration = 60;
    };
    void SetHelloConfig(const HelloConfig& cfg);

    // 扩展字段提供者：返回要合并进 hello payload 的 JSON **对象片段**
    // （如客户端特性 / 本机工具清单等，由各自归属方注入）；返回空串 = 本次不带扩展字段。
    // 契约：**不得抛异常**（固件构建禁用异常）；非完整 JSON 对象的产出按缺席处理并记日志。
    using HelloProvider = std::function<std::string()>;
    int AddHelloProvider(HelloProvider provider);   // 返回 token（>0；失败 0）
    void RemoveHelloProvider(int token);

    // 握手响应（服务端 hello）回调：本层双模解析（payload 对象 / 旧平铺）并先行
    // SetSessionId 后触发；入参为整条握手响应文本。契约：不得抛异常（固件禁异常）。
    using HelloAckHandler = std::function<void(const std::string& hello_json)>;
    void SetOnHelloAck(HelloAckHandler cb);

    // 组装并发送握手报文（kConnected 时本层自动调用；未装配传输 ⇒ false，不崩溃）。
    bool SendHello();

    // 上行（REQ-8）：封 envelopes 后经传输发文本帧；未装配传输 ⇒ 返回 false（不崩溃）。
    bool Send(const std::string& type, const std::string& payload_json);
    // 二进制直发（音频等；不封 envelopes、不做业务解释，REQ-11）。
    bool SendBinary(const void* data, size_t len);

    // 订阅（REQ-9）：返回订阅 id（>0；失败 0）。同一 type 的多个订阅者各自收到一份
    // IncomingMessage（值拷贝）。退订须在订阅者析构前完成（回调在锁外执行）。
    using MessageHandler = std::function<void(const IncomingMessage& msg)>;
    int Subscribe(const std::string& type, MessageHandler handler);
    void Unsubscribe(int sub_id);

    // 二进制消费者（下行音频帧原样转交；单回调，由小智协议层注册，REQ-9）。
    // 注（2026-10-18 增量）：本接口保留为「route 0 默认监听者」的兼容入口 —— 语义等价于
    // `SubscribeAudio(0, ...)`，供尚未迁移的既有调用方使用；新代码请用 SubscribeAudio。
    using BinaryHandler = std::function<void(const char* data, size_t len)>;
    void SetOnBinary(BinaryHandler cb);

    // ── 下行语音按路由分发（REQ-13 / REQ-14 / REQ-15）──
    // 监听者按 route_id 注册；同一 route 的**多个监听者各自收到一份**（值拷贝式投递，
    // 交付内容为整帧字节 + route_id，偏差见 design D4）。route_id 由监听方注册时声明，
    // 本层不内置任何业务名称（REQ-11）。
    using AudioHandler = std::function<void(const char* frame, size_t len, uint8_t route_id)>;
    int SubscribeAudio(uint8_t route_id, AudioHandler handler);   // 返回订阅 id（>0；失败 0）
    void UnsubscribeAudio(int sub_id);

    // 下行语音帧格式版本（REQ-16）：由协议层在 hello 协商后设置；默认 kRaw（整帧即净荷，
    // route 恒为 0），保证未协商 / 老服务端链路行为不变。**格式判定只依据本值**，
    // 禁止凭长度 / 首字节猜测。
    void SetAudioFrameVersion(AudioFrameVersion version);
    AudioFrameVersion audio_frame_version() const;

    // 传输状态转发（协议层注册；kConnected ⇒ 发起协商等，REQ-3 语义不变）。
    using StateHandler = std::function<void(framework::xiaozhi::TransportState state)>;
    void SetOnStateChange(StateHandler cb);

private:
    MessageChannel() = default;

    // 传输收数入口（锁内快照、锁外回调）。
    void OnData(const char* data, size_t len, bool binary);
    void OnState(framework::xiaozhi::TransportState state);

    // 握手响应内部消化（保留类型）：提取 session_id ⇒ SetSessionId ⇒ ack 回调。
    void HandleServerHello(const std::string& hello_json);
    // 组包（锁外调用；入参为锁内快照）。
    static std::string BuildHelloPayload(const HelloConfig& cfg,
                                         const std::vector<HelloProvider>& providers);

    struct Subscription {
        int id = 0;
        std::string type;
        MessageHandler handler;
    };

    struct AudioSubscription {
        int id = 0;
        uint8_t route_id = 0;
        AudioHandler handler;
    };

    mutable std::mutex mtx_;
    std::unique_ptr<framework::xiaozhi::Transport> transport_;  // 注入的传输实现（受 mtx_ 保护）
    std::string session_id_;                                     // 会话标识（受 mtx_ 保护）
    std::vector<Subscription> subs_;                             // 订阅表（受 mtx_ 保护）
    std::vector<AudioSubscription> audio_subs_;                  // 语音订阅表（受 mtx_ 保护）
    int next_sub_id_ = 1;                                        // 订阅 id 发号（受 mtx_ 保护）
    AudioFrameVersion frame_version_ = AudioFrameVersion::kRaw;  // 语音帧格式版本（受 mtx_ 保护）
    BinaryHandler on_binary_;                                    // 受 mtx_ 保护
    StateHandler on_state_;                                      // 受 mtx_ 保护

    // 会话协商握手（REQ-17~REQ-21；均受 mtx_ 保护）
    HelloConfig hello_cfg_;                                      // 基础协商字段
    std::vector<std::pair<int, HelloProvider>> hello_providers_; // 扩展字段提供者表
    int next_provider_token_ = 1;                                // provider token 发号
    HelloAckHandler on_hello_ack_;                               // 握手响应回调
    bool hello_sent_ = false;                                    // 本连接是否已发握手（REQ-18）
};

}  // namespace message
}  // namespace framework

#endif  // FRAMEWORK_MESSAGE_CHANNEL_H_

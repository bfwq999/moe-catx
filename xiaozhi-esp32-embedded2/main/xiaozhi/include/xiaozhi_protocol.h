#ifndef APP_XIAOZHI_XIAOZHI_PROTOCOL_H_
#define APP_XIAOZHI_XIAOZHI_PROTOCOL_H_

// 小智云端会话服务（REQ-1 / REQ-2 / REQ-3 / REQ-4 / REQ-5 / REQ-7 / REQ-8 / REQ-49）。
//
// 2026-10-17 单文件化（REQ-49 / design D21）：原「会话协议抽象」`app::Protocol`
// （`protocol.{h,cc}`）已并入本文件的 `app::XiaozhiProtocol` —— 抽象层自建成起只有本类
// 一个派生实现（工程不迁 MQTT），双文件只增跳转成本。对外类型（`AudioStreamPacket` /
// `BinaryProtocol2` / `BinaryProtocol3` / `AbortReason` / `ListeningMode`）与消息接口
// **签名与语义不变**，调用方（`XiaozhiApp`）零改动，协议行为零变更（纯结构重构）。
//
// 与老工程 `embedded/main/protocols/websocket_protocol.cc` 的对应关系：
//   - 建连 / 心跳控制帧 / 指数退避重连 / 网络耦合 ⇒ 由框架真实网络层承担
//     （framework/ws、framework/mqtt），本文件**不重复实现**（REQ-2）；
//   - 2026-10-16 改造（REQ-45~47）：本层**不再创建 / 持有传输实例** —— 收发一律经框架
//     消息通道 `framework::message::MessageChannel`（传输装配点已移到 OTA，
//     specs/transport REQ-10）；
//   - hello 协商、session_id（设置到通道）、服务端 audio_params、二进制音频帧 v2/v3 编解码、
//     协议层 ping/pong ⇒ 本文件（REQ-3 / REQ-5 / REQ-8）；
//   - 下行消费由「单一 JSON 回调全量上送」改为**按 type 订阅**：本层自订阅内部类型
//     ping 并消化，业务类型由各应用自行订阅（REQ-46）；
//   - 老工程在 `OpenAudioChannel()` 内以事件组**阻塞等待** 10s 服务端 hello；
//     重构工程改为**异步**：发 hello 后由收数回调驱动，超时经 esp_timer 回落。
//   - 2026-10-18（REQ-17，specs/transport 增量 B）：**会话协商握手（hello）下沉消息通道层** ——
//     连接建立即由 `MessageChannel` 自动组包发出（保留类型），本层经 `SetHelloConfig` +
//     features provider 注入字段语义、经 `SetOnHelloAck` 消费握手结果（session_id 由通道
//     提取持有）；本层不再自订阅 hello、不再自行拼接 hello 报文，只负责协商态跟踪
//     （C1 / 超时回落 / C2）与「按需发起协商」（`OpenAudioChannel` ⇒ `SendHello`）。
//
// 不引第三方 JSON 库（IDF v6.0.2 不再自带该组件）：JSON 以轻量字段提取处理，
// 与 `main/ota` 的取舍一致。

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <esp_err.h>
#include <esp_timer.h>

#include "message_channel.h"   // framework::message::MessageChannel / IncomingMessage（REQ-45~47）
#include "transport.h"         // framework::xiaozhi::TransportState（通道状态转发）

namespace app {

// 音频包：二进制帧解封的产物、上送封装的输入（REQ-7 / REQ-8）。
struct AudioStreamPacket {
    int sample_rate = 0;
    int frame_duration = 0;
    uint32_t timestamp = 0;
    std::vector<uint8_t> payload;
};

// 二进制音频帧头 v2（网络序：version / type / timestamp / payload_size）。
struct BinaryProtocol2 {
    uint16_t version;
    uint16_t type;  // 0: OPUS，1: JSON
    uint32_t reserved;
    uint32_t timestamp;
    uint32_t payload_size;
    uint8_t payload[];
} __attribute__((packed));

// 二进制音频帧头 v3（payload_size 为网络序）。
struct BinaryProtocol3 {
    uint8_t type;
    uint8_t reserved;
    uint16_t payload_size;
    uint8_t payload[];
} __attribute__((packed));

// 中止播报的原因。
enum class AbortReason {
    kNone,
    kWakeWordDetected,
};

// 收音模式。
enum class ListeningMode {
    kAutoStop,   // 自动停止（服务端判定）
    kManualStop, // 手动停止
    kRealtime,   // 实时（需 AEC 支持）
};

// 会话服务配置（design §1.3）：由调用方在 Start() 时注入，默认常量即可工作
// （REQ-9：不读 NVS、不依赖全局单例）。
struct XiaozhiConfig {
    int protocol_version = 1;        // hello.version 与二进制封装版本（REQ-3）
    int audio_sample_rate = 16000;   // hello.audio_params（期望上送参数）
    int audio_channels = 1;
    int audio_frame_duration = 60;   // OPUS 帧时长（ms）
    bool feature_mcp = true;         // hello.features
    bool feature_aec = false;
    int hello_timeout_ms = 10000;    // 协商超时 ⇒ 回落（REQ-4）
};

// 小智云端会话服务（REQ-1 / REQ-2 / REQ-3 / REQ-4 / REQ-5 / REQ-8）。
//
// 定位：只做**会话协议语义**（hello 协商 / session_id / 二进制 v2·v3 编解码 /
// 协议层 ping·pong / 业务消息构造 / C 轴上报），完全屏蔽真实传输 —— 经框架消息通道
// `framework::message::MessageChannel` 收发，不感知底层是 WebSocket 还是 MQTT
// （REQ-9 衍生；真实网络层在 framework/ws、framework/mqtt）。
// 不含任何传输实现、全局单例与存储访问 —— 传输差异由框架通道承担（REQ-2 / REQ-9）；
// 改造后连**传输实例**也不再持有（REQ-47）。
//
// 生命周期：
//   - `Start(cfg)`：注入配置并**只注册**通道回调（状态 / 二进制 / 握手 ack / ping）+
//     注入握手字段（`SetHelloConfig` + features provider），不创建传输、不发起物理连接
//     （传输由 OtaService 装配，websocket2 REQ-16）；
//   - 通道转发 kConnected ⇒ 通道自动发握手；本层投 kCloudConnecting 并起超时兜底；
//   - 握手响应经 `SetOnHelloAck` 回到本层 ⇒ 会话就绪（投 kCloudUp；session_id 由通道提取持有）；
//   - 通道断开 / 错误 / 协商超时 ⇒ 会话回落（投 kCloudDown）。
class XiaozhiProtocol {
public:
    // 下行音频回调（REQ-8 / REQ-29）：二进制帧解封后的音频包。
    using AudioCallback = std::function<void(std::unique_ptr<AudioStreamPacket> packet)>;

    XiaozhiProtocol() = default;
    ~XiaozhiProtocol();

    XiaozhiProtocol(const XiaozhiProtocol&) = delete;
    XiaozhiProtocol& operator=(const XiaozhiProtocol&) = delete;

    // 消费者回调注册（由上层注入，实现方在对应时机调用）。
    // 注：下行**业务 JSON** 不再经单一回调全量上送（REQ-46）—— 由各消费者在框架消息通道上
    // 按 type 订阅（`MessageChannel::Subscribe`），协议层只消化自己的内部类型。
    void OnIncomingAudio(AudioCallback callback) { on_incoming_audio_ = std::move(callback); }
    void OnSessionOpened(std::function<void()> callback) { on_session_opened_ = std::move(callback); }
    void OnSessionClosed(std::function<void()> callback) { on_session_closed_ = std::move(callback); }
    void OnNetworkError(std::function<void(const std::string&)> callback) {
        on_network_error_ = std::move(callback);
    }

    // 启动服务（幂等）：只注册消息通道回调与配置；重复调用只更新配置。
    // 注：**不注入传输**（REQ-47）——传输由 app::OtaService 装配到消息通道。
    esp_err_t Start(const XiaozhiConfig& cfg = XiaozhiConfig{});

    // 停止服务：退订通道、释放协商定时器并结束当前会话（不触碰传输层资源）。
    void Stop();

    // ── 会话生命周期 ──
    // 发起（或恢复）会话协商：传输未装配 ⇒ false（不可达）；已就绪 ⇒ true（无需重协商）；
    // 否则经消息通道请求发送握手（REQ-17：组包与发送归通道层），并起超时兜底。
    bool OpenAudioChannel();
    void CloseAudioChannel();   // 结束会话（保留底层连接，不发 goodbye）
    bool IsAudioChannelOpened() const;
    bool SendAudio(std::unique_ptr<AudioStreamPacket> packet);

    // ── 业务消息（只构造 payload，经框架消息通道封 envelopes 发出，REQ-45）──
    // extra_fields：调用方构造的**合法 JSON 片段**（如 `,"last_interaction":123`，交互记忆
    // F-12 经 interaction_memory::BuildReportFragment 产出），原样追加进 listen.detect 载荷；
    // 空串 ⇒ 载荷与既有形态完全一致（AC-63 兼容）。
    void SendWakeWordDetected(const std::string& wake_word, const std::string& extra_fields = "");
    void SendStartListening(ListeningMode mode);
    void SendStopListening();
    void SendAbortSpeaking(AbortReason reason);
    // MCP 消息：payload 为**业务载荷本身**（如 `{"tools":[]}`），不再携带 type / session_id。
    void SendMcpMessage(const std::string& payload);
    // 用户说话文本（say 命令）：listen detect + text，与小智协议「文本直接输入」同构。
    // 文本经最小 JSON 转义；UTF-8 多字节（中文）原样保留，服务端按 UTF-8 解析。
    void SendUserText(const std::string& text);

    // ── 设备事实上报（moecat-home · embedded2-api §1.3/§1.4，任务 T22）──
    // 两类沿既有 SendTyped 类型清册与信封 `{"session_id","type","payload"}`（信封零改动），
    // 通道未装配传输时安全失败（REQ-7 同口径）。载荷构造单点在 device_report_policy
    // （host 可测）；**两类载荷均不含「心情值」字段**（INV-6，host 单测断言）。
    // device_state：payload 精确为 {"battery":<0-100 int>,"charging":<bool>}（battery 越界
    //               由载荷构造单点钳制 [0,100]）。
    void SendDeviceState(int battery, bool charging);
    // device_event：payload 精确为 {"action":"touch"|"picked"|"shaken"}；非法 action 不出帧。
    void SendDeviceEvent(const std::string& action);

    // 主题包下载进度上报（20261106_dh-expr-pack-ui · AC-93）：type=xiaozhi_theme_progress，
    // payload {"theme_id":...,"progress":0-100}（失败终态附 "status":"failed"）；
    // theme_id 为空不出帧；通道未装配时安全失败（SendTyped 同口径）。
    void SendXiaozhiThemeProgress(const char* theme_id, int progress, bool failed);

    inline int server_sample_rate() const { return server_sample_rate_; }
    inline int server_frame_duration() const { return server_frame_duration_; }

private:
    // 通道转发的传输层状态：kConnected ⇒ 协商态跟踪（握手由通道自动发出）；
    // kDisconnected/kError ⇒ 回落（REQ-3/4）。
    void OnTransportState(framework::xiaozhi::TransportState state);
    // 下行二进制帧（音频）：按协商版本解封为音频包后交音频消费者（REQ-8 / REQ-11）。
    void OnBinary(const char* data, size_t len);
    // 握手响应（REQ-17：经通道 SetOnHelloAck 回调；session_id 已由通道提取持有）：
    // 提取服务端音频参数并完成协商态收尾。
    void OnServerHelloAck(const std::string& hello_json);
    // 下行 ping（内部类型，自订阅消化，REQ-46）：回协议层 pong。
    void OnPing(const framework::message::IncomingMessage& msg);
    // 解析服务端 hello 的 audio_params（REQ-3；session_id 归通道层持有，REQ-20）。
    bool ParseServerHello(const std::string& json);
    // 构造 hello 的 features 扩展字段片段（通道 provider 产出；组包归通道层，REQ-19）。
    std::string BuildFeaturesFragment() const;
    // 聊天输出语言握手片段（20261121_ai-settings-relocate，embedded2-api §1.25）：
    // 读 NVS language 键产 {"language":"xx"} 片段；键缺失/非法返回空串 = 本次不带该字段
    // （服务端回退默认中文，AC-140 老设备兼容口径）。只读 NVS，不缓存。
    std::string BuildLanguageFragment() const;
    // 协议层探活应答（REQ-5）。
    void SendPong();
    // 协商超时定时器（REQ-4）。
    void StopHelloTimer();
    void StartHelloTimer();
    static void HelloTimeoutCb(void* arg);

    // 经框架消息通道发送（REQ-45）：type + payload ⇒ 通道封
    // `{session_id,type,payload}` 后经传输发出；通道未装配传输时安全失败（返回 false）。
    bool SendTyped(const std::string& type, const std::string& payload);

    // 置错误态并通知上层（REQ-4 的回落场景之一）。
    void SetError(const std::string& message);

    // 消费者回调（原 Protocol 基类成员，REQ-49 合并后同为本类私有）。
    AudioCallback on_incoming_audio_;
    std::function<void()> on_session_opened_;
    std::function<void()> on_session_closed_;
    std::function<void(const std::string&)> on_network_error_;

    XiaozhiConfig cfg_{};
    bool started_ = false;
    bool connecting_ = false;       // 已发 hello，等待服务端回应
    bool session_opened_ = false;   // 会话已协商完成（C2 的依据）
    esp_timer_handle_t hello_timer_ = nullptr;
    int hello_provider_token_ = 0;  // 握手 features provider token（Stop 时移除，REQ-19）
    int language_provider_token_ = 0;  // 握手 language provider token（Stop 时移除，20261121）
    int ping_sub_id_ = 0;           // 通道订阅 id（ping，Stop 时退订）
    int audio_sub_id_ = 0;          // 通道语音订阅 id（route 0 默认监听者，REQ-13，Stop 时退订）

    int server_sample_rate_ = 24000;      // 协商前的默认音频参数
    int server_frame_duration_ = 60;
    bool error_occurred_ = false;
    std::chrono::time_point<std::chrono::steady_clock> last_incoming_time_{};
};

}  // namespace app

#endif  // APP_XIAOZHI_XIAOZHI_PROTOCOL_H_

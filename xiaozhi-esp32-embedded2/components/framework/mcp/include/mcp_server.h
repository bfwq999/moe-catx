#ifndef FRAMEWORK_MCP_SERVER_H_
#define FRAMEWORK_MCP_SERVER_H_

// MCP Server（固件侧）：进程内唯一单例，向云端暴露本地工具能力。
// 设计：解耦应用层（不依赖 main/Application）；发送出口与执行策略均可注入，
// 因此核心逻辑零 ESP 依赖、可在 host 纯编译与单测。
// 对接点：框架层 MessageChannel 的 "mcp" 类型消息（见 mcp_server.cc 的 ESP_PLATFORM 段）。

#include <string>
#include <vector>
#include <functional>
#include <memory>

#include "mcp_tool.h"

namespace framework {
namespace mcp {

class McpServer {
public:
    static McpServer& GetInstance() {
        static McpServer instance;
        return instance;
    }

    McpServer(const McpServer&) = delete;
    McpServer& operator=(const McpServer&) = delete;

    // 工具注册：应用层 / 板级组件在启动时累积调用。
    void AddTool(McpTool* tool);
    void AddTool(const std::string& name, const std::string& description,
                const PropertyList& properties, McpTool::Callback callback);
    void AddUserOnlyTool(const std::string& name, const std::string& description,
                        const PropertyList& properties, McpTool::Callback callback);

    // 激活 / 停用（由应用层在 transport kConnected / 断开时调用，REQ-10）。
    void Activate();
    void Deactivate();
    bool active() const { return active_; }

    // 发送出口注入（固件侧默认绑定 MessageChannel::Send("mcp", ...)，见 ESP_PLATFORM 段；
    // host 单测注入捕获器）。出口接收已经封装好的内层 JSON-RPC 文本。
    void SetSender(std::function<void(const std::string&)> sender) { sender_ = std::move(sender); }

    // 执行策略注入（tools/call 的处理函数投递方式）。默认同步；固件侧注入 FreeRTOS worker，
    // host 单测注入同步 lambda。内部对 std::function<void()> 执行。
    void SetExecutor(std::function<void(std::function<void()>)> executor) { executor_ = std::move(executor); }

    // 服务信息（initialize 响应）。默认占位；固件侧 Activate 时填充真实 name/version。
    void SetServerInfo(const std::string& name, const std::string& version) {
        server_name_ = name;
        server_version_ = version;
    }

    // 工具清单序列化为 JSON **数组文本**（无外层包裹），供连接握手扩展字段注入
    // （REQ-12：随 hello 一次性上报，免去服务端 tools/list 索取往返）。
    // - 与 tools/list 响应元素同构同源（REQ-13）：同一 tools_ 源、同一 to_json 渲染；
    // - user_only 工具默认不含（与 tools/list 默认口径一致）；
    // - 未注册任何工具 / 序列化超过 kHelloToolsMaxJsonBytes 时返回空串
    //   （REQ-14 缺席容错：由服务端回退 tools/list 索取）。
    static constexpr size_t kHelloToolsMaxJsonBytes = 3072;
    std::string SerializeToolsJson() const;

    // 内部消息入口：由 MessageChannel 订阅回调（或 host 单测）调用，payload 为内层 JSON-RPC 文本。
    void OnMessage(const std::string& jsonrpc_payload);

private:
    McpServer() = default;
    ~McpServer();

    void ParseMessage(const cJSON* json);
    void GetToolsList(int id, bool list_user_only_tools);
    void DoToolCall(int id, const std::string& tool_name, const cJSON* tool_arguments);
    void ReplyResult(int id, const std::string& result);
    void ReplyError(int id, const std::string& message);

    // ESP 专属装配（对接 MessageChannel / FreeRTOS worker）；仅在 ESP_PLATFORM 段定义与调用。
    void SetupEspTransport();

    std::vector<McpTool*> tools_;
    bool active_ = false;

    // 默认同步出口 / 执行策略；固件侧在 ESP_PLATFORM 段重设。
    std::function<void(const std::string&)> sender_ =
        [](const std::string&) {};
    std::function<void(std::function<void()>)> executor_ =
        [](std::function<void()> f) { f(); };

    std::string server_name_ = "xiaozhi";
    std::string server_version_ = "unknown";

    // 握手扩展字段 provider token（REQ-12；仅 ESP_PLATFORM 段使用，host 构建恒为 0）。
    int hello_provider_token_ = 0;
};

}  // namespace mcp
}  // namespace framework

#endif  // FRAMEWORK_MCP_SERVER_H_

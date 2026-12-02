#include "mcp_server.h"

#include <algorithm>
#include <cstring>

#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_app_desc.h"
#include "message_channel.h"  // framework::message::MessageChannel（框架层，mcp 类型订阅点）
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "task_launcher.h"  // 统一任务创建门面（F-9：mcp_worker 经 Launch，kInternalFirst 原值平移）
#endif

#define TAG "MCP"

namespace framework {
namespace mcp {

McpServer::~McpServer() {
    for (auto* tool : tools_) {
        delete tool;
    }
    tools_.clear();
}

void McpServer::AddTool(McpTool* tool) {
    if (std::find_if(tools_.begin(), tools_.end(),
                    [tool](const McpTool* t) { return t->name() == tool->name(); }) != tools_.end()) {
        // 重复工具：释放避免泄漏（不覆盖已注册项）。
        delete tool;
        return;
    }
    tools_.push_back(tool);
}

void McpServer::AddTool(const std::string& name, const std::string& description,
                       const PropertyList& properties, McpTool::Callback callback) {
    AddTool(new McpTool(name, description, properties, std::move(callback)));
}

void McpServer::AddUserOnlyTool(const std::string& name, const std::string& description,
                               const PropertyList& properties, McpTool::Callback callback) {
    auto* tool = new McpTool(name, description, properties, std::move(callback));
    tool->set_user_only(true);
    AddTool(tool);
}

void McpServer::OnMessage(const std::string& jsonrpc_payload) {
    // 未激活（连接未建立）时忽略所有 mcp 消息；连接建立即由应用层 Activate 开启（REQ-10）。
    if (!active_) return;
    cJSON* json = cJSON_Parse(jsonrpc_payload.c_str());
    if (json == nullptr) {
        return;
    }
    ParseMessage(json);
    cJSON_Delete(json);
}

void McpServer::ParseMessage(const cJSON* json) {
    auto version = cJSON_GetObjectItem(json, "jsonrpc");
    if (version == nullptr || !cJSON_IsString(version) || strcmp(version->valuestring, "2.0") != 0) {
        return;
    }
    auto method = cJSON_GetObjectItem(json, "method");
    if (method == nullptr || !cJSON_IsString(method)) {
        return;
    }
    std::string method_str(method->valuestring);
    // 通知类（notifications/xxx）无需响应，直接忽略。
    if (method_str.rfind("notifications/", 0) == 0) {
        return;
    }
    auto params = cJSON_GetObjectItem(json, "params");
    if (params != nullptr && !cJSON_IsObject(params)) {
        return;
    }
    auto id = cJSON_GetObjectItem(json, "id");
    if (id == nullptr || !cJSON_IsNumber(id)) {
        return;
    }
    int id_int = id->valueint;

    if (method_str == "initialize") {
        cJSON* msg = cJSON_CreateObject();
        cJSON_AddStringToObject(msg, "protocolVersion", "2024-11-05");
        cJSON* caps = cJSON_CreateObject();
        cJSON_AddItemToObject(caps, "tools", cJSON_CreateObject());
        cJSON_AddItemToObject(msg, "capabilities", caps);
        cJSON* server_info = cJSON_CreateObject();
        cJSON_AddStringToObject(server_info, "name", server_name_.c_str());
        cJSON_AddStringToObject(server_info, "version", server_version_.c_str());
        cJSON_AddItemToObject(msg, "serverInfo", server_info);
        char* s = cJSON_PrintUnformatted(msg);
        std::string result(s);
        cJSON_free(s);
        cJSON_Delete(msg);
        ReplyResult(id_int, result);
    } else if (method_str == "tools/list") {
        bool list_user_only = false;
        if (params != nullptr) {
            auto w = cJSON_GetObjectItem(params, "withUserTools");
            if (cJSON_IsBool(w)) list_user_only = w->valueint == 1;
        }
        GetToolsList(id_int, list_user_only);
    } else if (method_str == "tools/call") {
        if (!cJSON_IsObject(params)) {
            ReplyError(id_int, "Missing params");
            return;
        }
        auto name = cJSON_GetObjectItem(params, "name");
        if (!cJSON_IsString(name)) {
            ReplyError(id_int, "Missing name");
            return;
        }
        auto args = cJSON_GetObjectItem(params, "arguments");
        if (args != nullptr && !cJSON_IsObject(args)) {
            ReplyError(id_int, "Invalid arguments");
            return;
        }
        DoToolCall(id_int, std::string(name->valuestring), args);
    } else {
        ReplyError(id_int, "Method not implemented: " + method_str);
    }
}

void McpServer::GetToolsList(int id, bool list_user_only_tools) {
    std::string json = "{\"tools\":[";
    for (auto* tool : tools_) {
        if (!list_user_only_tools && tool->user_only()) continue;
        json += tool->to_json();
        json += ",";
    }
    if (!json.empty() && json.back() == ',') json.pop_back();
    json += "]}";
    ReplyResult(id, json);
}

void McpServer::DoToolCall(int id, const std::string& tool_name, const cJSON* tool_arguments) {
    auto it = std::find_if(tools_.begin(), tools_.end(),
                           [&tool_name](const McpTool* t) { return t->name() == tool_name; });
    if (it == tools_.end()) {
        ReplyError(id, "Unknown tool: " + tool_name);
        return;
    }

    PropertyList arguments = (*it)->properties();
    for (auto& argument : arguments.properties()) {
        bool found = false;
        if (cJSON_IsObject(tool_arguments)) {
            auto value = cJSON_GetObjectItem(tool_arguments, argument.name().c_str());
            if (argument.type() == kPropertyTypeBoolean && cJSON_IsBool(value)) {
                argument.set_value<bool>(value->valueint == 1);
                found = true;
            } else if (argument.type() == kPropertyTypeInteger && cJSON_IsNumber(value)) {
                argument.set_value<int>(value->valueint);
                found = true;
            } else if (argument.type() == kPropertyTypeString && value != nullptr &&
                       !cJSON_IsNull(value) && !cJSON_IsInvalid(value)) {
                // 字符串参数的**无失真透传**（moecat-remind F-7 / C-8 契约需要）：字符串原样
                // 接收；数字 / 布尔 / 数组 / 对象统一反序列化为 JSON 文本交付（回调侧自行解析）。
                // 背景：PropertyList 标量模型装不下 int64 时间戳（server_now_epoch_ms ≈ 1.76e12，
                // valueint 截断）与 alarms 数组；固件工具把此类参数声明为 string，由本层保证
                // 调用方拿到的文本与下发 JSON 逐字等值。对既有纯字符串参数零行为变化。
                if (cJSON_IsString(value)) {
                    argument.set_value<std::string>(value->valuestring);
                } else {
                    char* printed = cJSON_PrintUnformatted(value);
                    argument.set_value<std::string>(printed != nullptr ? printed : "");
                    cJSON_free(printed);
                }
                found = true;
            }
        }
        if (!argument.has_default_value() && !found) {
            ReplyError(id, "Missing valid argument: " + argument.name());
            return;
        }
    }

    // 经执行策略调用（固件=worker 任务，测试=同步），避免阻塞 WS 接收任务（REQ-7）。
    auto* tool = *it;
    executor_([this, id, tool, arguments = std::move(arguments)]() {
#ifndef ESP_PLATFORM
        // host 侧支持异常：捕获工具回调异常，以 result.isError=true 表达（MCP 规范）。
        try {
#endif
            ReplyResult(id, tool->Call(arguments));
#ifndef ESP_PLATFORM
        } catch (const std::exception& e) {
            // MCP 规范：工具调用失败以 result.isError=true 表达（而非 JSON-RPC 级 error）；
            // 协议级错误（未知方法 / 未注册工具）才走 ReplyError 的 JSON-RPC error。
            cJSON* result = cJSON_CreateObject();
            cJSON* content = cJSON_CreateArray();
            cJSON* text = cJSON_CreateObject();
            cJSON_AddStringToObject(text, "type", "text");
            cJSON_AddStringToObject(text, "text", e.what());
            cJSON_AddItemToArray(content, text);
            cJSON_AddItemToObject(result, "content", content);
            cJSON_AddBoolToObject(result, "isError", true);
            char* s = cJSON_PrintUnformatted(result);
            std::string result_str(s);
            cJSON_free(s);
            cJSON_Delete(result);
            ReplyResult(id, result_str);
        }
#endif
    });
}

void McpServer::ReplyResult(int id, const std::string& result) {
    std::string payload = "{\"jsonrpc\":\"2.0\",\"id\":";
    payload += std::to_string(id);
    payload += ",\"result\":";
    payload += result;
    payload += "}";
    sender_(payload);
}

void McpServer::ReplyError(int id, const std::string& message) {
    std::string payload = "{\"jsonrpc\":\"2.0\",\"id\":";
    payload += std::to_string(id);
    payload += ",\"error\":{\"message\":\"";
    payload += message;
    payload += "\"}}";
    sender_(payload);
}

std::string McpServer::SerializeToolsJson() const {
    // 与 GetToolsList 共用 tool->to_json() 元素渲染（同源保证 REQ-13），仅差异包裹与上限。
    std::string json = "[";
    for (const auto* tool : tools_) {
        if (tool->user_only()) continue;   // 与 tools/list 默认口径一致（REQ-13）
        json += tool->to_json();
        json += ",";
    }
    if (!json.empty() && json.back() == ',') json.pop_back();
    json += "]";
    if (json == "[]") return {};            // 未注册任何工具：缺席（REQ-14）
    if (json.size() > kHelloToolsMaxJsonBytes) return {};   // 超限：缺席，走 tools/list 回退
    return json;
}

void McpServer::Activate() {
    active_ = true;
#ifdef ESP_PLATFORM
    SetupEspTransport();
    // REQ-12：工具清单随连接握手上报 —— Activate 时向消息通道注册扩展字段 provider。
    // 顺序保证：应用层 OnTransportState 先调 Activate（注册完成），通道层后发握手（D6.1），
    // 故组包时工具清单必已就绪；清单为空 / 超限时 provider 产出空串（REQ-14 缺席容错）。
    hello_provider_token_ = framework::message::MessageChannel::Instance().AddHelloProvider(
        [this]() -> std::string {
            const std::string tools = SerializeToolsJson();
            if (tools.empty()) return {};
            return "{\"mcp_tools\":" + tools + "}";
        });
#endif
}

void McpServer::Deactivate() {
    active_ = false;
#ifdef ESP_PLATFORM
    // 连接断开：移除握手 provider（未激活时不再向 hello 注入工具清单）。
    framework::message::MessageChannel::Instance().RemoveHelloProvider(hello_provider_token_);
    hello_provider_token_ = 0;
#endif
}

#ifdef ESP_PLATFORM
namespace {

QueueHandle_t g_mcp_queue = nullptr;
TaskHandle_t g_mcp_task = nullptr;

// 工具调用 worker：从队列取任务执行，不阻塞 WS 接收任务。
void McpWorkerTask(void*) {
    std::function<void()>* fn = nullptr;
    while (true) {
        if (xQueueReceive(g_mcp_queue, &fn, portMAX_DELAY) == pdTRUE) {
            (*fn)();
            delete fn;
        }
    }
}

// 执行策略：投递到 worker 队列。
void EspExecutor(std::function<void()> f) {
    auto* p = new std::function<void()>(std::move(f));
    if (xQueueSend(g_mcp_queue, &p, 0) != pdTRUE) {
        delete p;  // 队列满时丢弃并回收，避免泄漏（极端背压场景）。
    }
}

// ESP 专属装配：绑定发送出口到 MessageChannel、建立 mcp 订阅、启动 worker。
void SetupEspTransport(McpServer& srv) {
    // 发送出口：内层 JSON-RPC 经 MessageChannel 封装为 {session_id,type:"mcp",payload} 上行。
    // 注意：mcp 类型消息的**订阅**由应用层 main/xiaozhi 负责（其 OnMcpMessage 已统一订阅
    // 业务类型并转发给本服务，见 xiaozhi_app.cc SubscribeDownlinkMessages），不在此处自订阅，
    // 避免与既有 "mcp" 订阅者重复消费。
    srv.SetSender([](const std::string& payload) {
        framework::message::MessageChannel::Instance().Send("mcp", payload);
    });

    // 服务信息（initialize 响应）：填充真实固件版本。
    const esp_app_desc_t* app_desc = esp_app_get_description();
    srv.SetServerInfo("xiaozhi", app_desc ? app_desc->version : "unknown");

    // 懒初始化 worker 队列 + 任务（仅一次），并切换为异步执行策略。
    if (g_mcp_queue == nullptr) {
        g_mcp_queue = xQueueCreate(8, sizeof(std::function<void()>*));
        // mcp_worker 经统一门面 Launch（kInternalFirst：片内优先、不足回退 PSRAM），原值平移
        // （8192B / 优先级5 / 不绑核），失败上报由门面统一处理（F-9 / design §5.1）。
        framework::task::TaskSpec mcp_spec{"mcp_worker", 8192, 5, -1,
                                           framework::task::TaskDomain::kInternalFirst,
                                           framework::task::TaskCriticality::kOptional};
        framework::task::Launch(mcp_spec, McpWorkerTask, nullptr, &g_mcp_task);
        srv.SetExecutor(EspExecutor);
    }
}

}  // namespace

// 由 McpServer::Activate() 在 ESP 段调用（定义见上匿名命名空间）。
// 注意：成员函数名与匿名命名空间自由函数同名，此处必须用命名空间限定，
// 否则会优先解析为自身（0 参成员）导致签名不匹配。
void McpServer::SetupEspTransport() {
    framework::mcp::SetupEspTransport(*this);
}
#endif

}  // namespace mcp
}  // namespace framework

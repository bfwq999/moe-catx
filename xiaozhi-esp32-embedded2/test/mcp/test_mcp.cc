// MCP 服务 host 单元测试（零 ESP 依赖）：覆盖注册 / initialize / tools/list /
// tools/call / 错误健壮 / 激活时机。发送出口经 SetSender 注入捕获器，直接断言
// 输出的 JSON-RPC 文本（符合 spec.md 验证方法：断言指向产出值）。
#include <cJSON.h>

extern "C" {
#include "unity.h"
}

#include <string>
#include <stdexcept>
#include <cstring>

#include "mcp_server.h"

using namespace framework::mcp;

// 捕获 sender 出口输出的内层 JSON-RPC 文本。
static std::string g_sent;

static void CaptureSender(const std::string& payload) { g_sent = payload; }

// 校验响应顶层结构，返回解析后的 cJSON（调用方负责 cJSON_Delete）。
static cJSON* ParseResponse() {
    TEST_ASSERT_FALSE_MESSAGE(g_sent.empty(), "MCP 服务未产生任何响应");
    cJSON* json = cJSON_Parse(g_sent.c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(json, "响应不是合法 JSON");
    return json;
}

void setUp(void) {
    g_sent.clear();
    McpServer::GetInstance().SetSender(CaptureSender);
}

void tearDown(void) {}

// AC-4：initialize 协商契约。
static void test_initialize() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}})");

    cJSON* j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    TEST_ASSERT_NOT_NULL(result);
    cJSON* proto = cJSON_GetObjectItem(result, "protocolVersion");
    TEST_ASSERT_TRUE(cJSON_IsString(proto));
    TEST_ASSERT_EQUAL_STRING("2024-11-05", proto->valuestring);

    cJSON* caps = cJSON_GetObjectItem(result, "capabilities");
    TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(caps, "tools"));

    cJSON* si = cJSON_GetObjectItem(result, "serverInfo");
    TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(si, "name"));

    cJSON* id = cJSON_GetObjectItem(j, "id");
    TEST_ASSERT_EQUAL(1, id->valueint);  // 请求 id 正确归属
    cJSON_Delete(j);
    srv.Deactivate();
}

// AC-5 / AC-9：tools/list 返回已注册工具 + id 归属。
static void test_tools_list() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.AddTool("tl.ping", "ping", PropertyList({Property("text", kPropertyTypeString)}),
                [](const PropertyList& p) -> ReturnValue { return p["text"].value<std::string>(); });
    srv.AddTool("tl.echo2", "echo2", PropertyList({Property("x", kPropertyTypeInteger)}),
                [](const PropertyList& p) -> ReturnValue { return p["x"].value<int>(); });

    srv.OnMessage(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})");

    cJSON* j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    cJSON* tools = cJSON_GetObjectItem(result, "tools");
    TEST_ASSERT_TRUE(cJSON_IsArray(tools));

    bool found_ping = false, found_echo2 = false;
    for (int i = 0; i < cJSON_GetArraySize(tools); ++i) {
        cJSON* t = cJSON_GetArrayItem(tools, i);
        const char* name = cJSON_GetObjectItem(t, "name")->valuestring;
        if (strcmp(name, "tl.ping") == 0) found_ping = true;
        if (strcmp(name, "tl.echo2") == 0) found_echo2 = true;
    }
    TEST_ASSERT_TRUE(found_ping);
    TEST_ASSERT_TRUE(found_echo2);
    TEST_ASSERT_EQUAL(2, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);
    srv.Deactivate();
}

// AC-6：tools/call 正确路由并返回 content。
static void test_tools_call() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.AddTool("call.ping", "ping", PropertyList({Property("text", kPropertyTypeString)}),
                [](const PropertyList& p) -> ReturnValue { return p["text"].value<std::string>(); });

    srv.OnMessage(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"call.ping","arguments":{"text":"hi"}}})");

    cJSON* j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    cJSON* content = cJSON_GetObjectItem(result, "content");
    cJSON* text = cJSON_GetArrayItem(content, 0);
    TEST_ASSERT_EQUAL_STRING("hi", cJSON_GetObjectItem(text, "text")->valuestring);
    TEST_ASSERT_FALSE(cJSON_GetObjectItem(result, "isError")->valueint);
    TEST_ASSERT_EQUAL(3, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);
    srv.Deactivate();
}

// AC-7：未知方法 → 标准 JSON-RPC 错误。
static void test_unknown_method() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":5,"method":"foobar"})");

    cJSON* j = ParseResponse();
    TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(j, "error"));
    TEST_ASSERT_EQUAL(5, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);
    srv.Deactivate();
}

// AC-7：未注册工具 → 错误。
static void test_unknown_tool() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"self.nonexist","arguments":{}}})");

    cJSON* j = ParseResponse();
    TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(j, "error"));
    cJSON_Delete(j);
    srv.Deactivate();
}

// AC-7：回调异常 → 捕获为 isError，进程不崩溃。
static void test_tool_exception() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.AddTool("exc.boom", "boom", PropertyList(),
                [](const PropertyList&) -> ReturnValue { throw std::runtime_error("boom"); });

    srv.OnMessage(R"({"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"exc.boom","arguments":{}}})");

    cJSON* j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    TEST_ASSERT_TRUE(cJSON_GetObjectItem(result, "isError")->valueint);
    cJSON_Delete(j);
    srv.Deactivate();
}

// AC-8：未激活（连接未建立）时忽略 mcp 消息，不产出任何响应。
static void test_inactive_ignored() {
    auto& srv = McpServer::GetInstance();
    srv.Deactivate();
    g_sent.clear();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":7,"method":"initialize"})");
    TEST_ASSERT_TRUE(g_sent.empty());
}

// AC-12（音量调节 MCP 工具）：模拟 device.set_volume 的注册→调用链路——
// 参数越界夹紧到 0-100，返回设置后的实际音量（对齐 main/xiaozhi 的注册语义）。
static void test_set_volume_tool() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();

    // 模拟 CodecDevice 的音量状态（夹紧 0-100）。
    int vol = 60;
    auto clamp = [](int v) { return v < 0 ? 0 : (v > 100 ? 100 : v); };
    srv.AddTool(
        "device.set_volume", "设置设备扬声器音量（0-100）",
        PropertyList({Property("volume", kPropertyTypeInteger, 60, 0, 100)}),
        [&vol, clamp](const PropertyList& p) -> ReturnValue {
            vol = clamp(p["volume"].value<int>());
            return vol;
        });

    // tools/list 应含 device.set_volume，且 inputSchema 含 0-100 范围。
    srv.OnMessage(R"({"jsonrpc":"2.0","id":20,"method":"tools/list"})");
    cJSON* j = ParseResponse();
    cJSON* tools = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "result"), "tools");
    bool found = false;
    for (int i = 0; i < cJSON_GetArraySize(tools); ++i) {
        cJSON* t = cJSON_GetArrayItem(tools, i);
        if (strcmp(cJSON_GetObjectItem(t, "name")->valuestring, "device.set_volume") == 0) {
            found = true;
            cJSON* props = cJSON_GetObjectItem(
                cJSON_GetObjectItem(t, "inputSchema"), "properties");
            cJSON* vol_prop = cJSON_GetObjectItem(props, "volume");
            TEST_ASSERT_EQUAL(0, cJSON_GetObjectItem(vol_prop, "minimum")->valueint);
            TEST_ASSERT_EQUAL(100, cJSON_GetObjectItem(vol_prop, "maximum")->valueint);
        }
    }
    TEST_ASSERT_TRUE(found);
    cJSON_Delete(j);

    // 越界值 150 → 夹紧为 100，返回 100。
    srv.OnMessage(R"({"jsonrpc":"2.0","id":21,"method":"tools/call","params":{"name":"device.set_volume","arguments":{"volume":150}}})");
    j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    cJSON* content = cJSON_GetArrayItem(cJSON_GetObjectItem(result, "content"), 0);
    TEST_ASSERT_EQUAL(100, atoi(cJSON_GetObjectItem(content, "text")->valuestring));
    TEST_ASSERT_FALSE(cJSON_GetObjectItem(result, "isError")->valueint);
    TEST_ASSERT_EQUAL(21, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);

    // 合法值 30 → 返回 30。
    srv.OnMessage(R"({"jsonrpc":"2.0","id":22,"method":"tools/call","params":{"name":"device.set_volume","arguments":{"volume":30}}})");
    j = ParseResponse();
    content = cJSON_GetArrayItem(cJSON_GetObjectItem(cJSON_GetObjectItem(j, "result"), "content"), 0);
    TEST_ASSERT_EQUAL(30, atoi(cJSON_GetObjectItem(content, "text")->valuestring));
    cJSON_Delete(j);

    srv.Deactivate();
}

// AC-13 / AC-14（REQ-12~REQ-14）：SerializeToolsJson 与 tools/list 同源同义、
// user_only 过滤、超限与空注册缺席容错。
static void test_serialize_tools_json() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    srv.AddTool("ser.ping", "ping", PropertyList({Property("text", kPropertyTypeString)}),
                [](const PropertyList& p) -> ReturnValue { return p["text"].value<std::string>(); });
    srv.AddTool("ser.echo", "echo", PropertyList({Property("x", kPropertyTypeInteger)}),
                [](const PropertyList& p) -> ReturnValue { return p["x"].value<int>(); });
    srv.AddUserOnlyTool("ser.secret", "secret", PropertyList(),
                        [](const PropertyList&) -> ReturnValue { return 0; });

    // ① 序列化数组元素集合 == tools/list（withUserTools=false）集合
    const std::string reported = srv.SerializeToolsJson();
    TEST_ASSERT_FALSE(reported.empty());
    cJSON* arr = cJSON_Parse(reported.c_str());
    TEST_ASSERT_NOT_NULL(arr);
    TEST_ASSERT_TRUE(cJSON_IsArray(arr));
    int reported_ping = 0, reported_echo = 0, reported_secret = 0;
    for (int i = 0; i < cJSON_GetArraySize(arr); ++i) {
        cJSON* t = cJSON_GetArrayItem(arr, i);
        const char* name = cJSON_GetObjectItem(t, "name")->valuestring;
        if (strcmp(name, "ser.ping") == 0) {
            ++reported_ping;
            // ③ 三键齐全
            TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(t, "description"));
            cJSON* schema = cJSON_GetObjectItem(t, "inputSchema");
            TEST_ASSERT_NOT_NULL(schema);
            TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(schema, "type"));
            TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(schema, "properties"));
            TEST_ASSERT_NOT_NULL(cJSON_GetObjectItem(schema, "required"));
        }
        if (strcmp(name, "ser.echo") == 0) ++reported_echo;
        if (strcmp(name, "ser.secret") == 0) ++reported_secret;   // ② user_only 不得出现
    }
    TEST_ASSERT_EQUAL(1, reported_ping);
    TEST_ASSERT_EQUAL(1, reported_echo);
    TEST_ASSERT_EQUAL(0, reported_secret);
    cJSON_Delete(arr);

    // ② tools/list（默认口径）与序列化同集合（user_only 不进默认清单）
    g_sent.clear();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":30,"method":"tools/list"})");
    cJSON* j = ParseResponse();
    cJSON* tools = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "result"), "tools");
    int list_ping = 0, list_echo = 0, list_secret = 0;
    for (int i = 0; i < cJSON_GetArraySize(tools); ++i) {
        cJSON* t = cJSON_GetArrayItem(tools, i);
        const char* name = cJSON_GetObjectItem(t, "name")->valuestring;
        if (strcmp(name, "ser.ping") == 0) ++list_ping;
        if (strcmp(name, "ser.echo") == 0) ++list_echo;
        if (strcmp(name, "ser.secret") == 0) ++list_secret;
    }
    TEST_ASSERT_EQUAL(1, list_ping);
    TEST_ASSERT_EQUAL(1, list_echo);
    TEST_ASSERT_EQUAL(0, list_secret);
    cJSON_Delete(j);

    // ④ withUserTools=true 时 user_only 才出现（证明 ② 的缺席是口径而非丢失）
    g_sent.clear();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":31,"method":"tools/list","params":{"withUserTools":true}})");
    j = ParseResponse();
    tools = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "result"), "tools");
    bool secret_listed = false;
    for (int i = 0; i < cJSON_GetArraySize(tools); ++i) {
        cJSON* t = cJSON_GetArrayItem(tools, i);
        if (strcmp(cJSON_GetObjectItem(t, "name")->valuestring, "ser.secret") == 0) secret_listed = true;
    }
    TEST_ASSERT_TRUE(secret_listed);
    cJSON_Delete(j);

    srv.Deactivate();
}

// AC-14：序列化超限的缺席容错（产出空串 ⇒ 服务端回退 tools/list，不撑大 hello 报文）。
// 注：McpServer 为进程单例，前置用例已注册若干工具；本用例追加一个超长描述工具，
// 使序列化总长超过 kHelloToolsMaxJsonBytes（3072）⇒ 必须返回空串。
static void test_serialize_tools_json_limits() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();
    const std::string big_desc(4096, 'x');
    srv.AddTool("lim.big", big_desc, PropertyList(),
                [](const PropertyList&) -> ReturnValue { return 0; });
    TEST_ASSERT_TRUE(srv.SerializeToolsJson().empty());
    srv.Deactivate();
}

// 时钟主题下发契约回归（clock-theme / clock_handler.MCP_CLOCK_TOOL）：
// 设备必须注册 user_only 工具 self.clock.update_and_reload，服务端经 MCP 直调
// （skip_has_tool=True），故默认 tools/list 不应暴露它、但 tools/call 必须可命中。
// 该用例锁定契约：一旦固件侧漏注册该工具，tools/call 会回 Unknown tool 导致
// 服务端报「设备未注册时钟下发工具」——本次 bug 的根因。
static void test_clock_update_tool_contract() {
    auto& srv = McpServer::GetInstance();
    srv.Activate();

    // 模拟 ClockApp::RegisterMcpTools 的注册（与 mcp_server.cc AddUserOnlyTool 同口径）。
    srv.AddUserOnlyTool(
        "self.clock.update_and_reload", "下载并热重载时钟主题",
        PropertyList({Property("url", kPropertyTypeString),
                      Property("task_id", kPropertyTypeString, std::string(""))}),
        [](const PropertyList& p) -> ReturnValue {
            if (p["url"].value<std::string>().empty()) {
                return std::string("地址为空");
            }
            return std::string("ok");
        });

    // ① 默认 tools/list 不暴露该 user_only 工具（服务端须用 skip_has_tool）。
    g_sent.clear();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":40,"method":"tools/list"})");
    cJSON* j = ParseResponse();
    cJSON* tools = cJSON_GetObjectItem(cJSON_GetObjectItem(j, "result"), "tools");
    bool listed = false;
    for (int i = 0; i < cJSON_GetArraySize(tools); ++i) {
        cJSON* t = cJSON_GetArrayItem(tools, i);
        if (strcmp(cJSON_GetObjectItem(t, "name")->valuestring,
                   "self.clock.update_and_reload") == 0) {
            listed = true;
        }
    }
    TEST_ASSERT_FALSE(listed);
    cJSON_Delete(j);

    // ② tools/call 必须命中并返回 ok（不再 Unknown tool）。
    g_sent.clear();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":41,"method":"tools/call","params":{"name":"self.clock.update_and_reload","arguments":{"url":"http://x/c.bin","task_id":"t1"}}})");
    j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    TEST_ASSERT_NOT_NULL_MESSAGE(result, "时钟工具调用未返回 result（疑似 Unknown tool）");
    if (cJSON_GetObjectItem(result, "isError") != NULL) {
        TEST_ASSERT_FALSE_MESSAGE(cJSON_GetObjectItem(result, "isError")->valueint,
                                  "时钟工具调用返回 isError");
    }
    cJSON* content = cJSON_GetObjectItem(result, "content");
    TEST_ASSERT_NOT_NULL(content);
    TEST_ASSERT_EQUAL_STRING(
        "ok", cJSON_GetObjectItem(cJSON_GetArrayItem(content, 0), "text")->valuestring);
    TEST_ASSERT_EQUAL(41, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);

    // ③ 空 url ⇒ 工具回调返回错误文本（仍非协议级 Unknown tool）。
    g_sent.clear();
    srv.OnMessage(R"({"jsonrpc":"2.0","id":42,"method":"tools/call","params":{"name":"self.clock.update_and_reload","arguments":{"url":""}}})");
    j = ParseResponse();
    result = cJSON_GetObjectItem(j, "result");
    TEST_ASSERT_NOT_NULL_MESSAGE(result, "空 url 调用也应返回 result（非 Unknown tool）");
    if (cJSON_GetObjectItem(result, "isError") != NULL) {
        TEST_ASSERT_FALSE_MESSAGE(cJSON_GetObjectItem(result, "isError")->valueint,
                                  "空 url 不应以 isError 表达");
    }
    cJSON* content3 = cJSON_GetObjectItem(result, "content");
    TEST_ASSERT_NOT_NULL(content3);
    cJSON* c3 = cJSON_GetArrayItem(content3, 0);
    TEST_ASSERT_EQUAL_STRING(
        "地址为空", cJSON_GetObjectItem(c3, "text")->valuestring);
    cJSON_Delete(j);

    srv.Deactivate();
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_initialize);
    RUN_TEST(test_tools_list);
    RUN_TEST(test_tools_call);
    RUN_TEST(test_unknown_method);
    RUN_TEST(test_unknown_tool);
    RUN_TEST(test_tool_exception);
    RUN_TEST(test_inactive_ignored);
    RUN_TEST(test_set_volume_tool);
    RUN_TEST(test_serialize_tools_json);
    RUN_TEST(test_serialize_tools_json_limits);
    RUN_TEST(test_clock_update_tool_contract);
    return UNITY_END();
}

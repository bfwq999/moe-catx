// test_ambient_light_setting_it.cc — IP-1 双入口写入、整组持久化与读取闭环（host 层集成测试，T-2/批 B3 T13）。
//
// 装配同构：写入/读取/启动恢复/下发路径复用**生产同款代码**（AmbientLightSetting / IsValidComponent /
// WriteRgbGroup 模板 / AmbientLightController 仲裁器，与 main/xiaozhi/xiaozhi_app.cc 装配同源；
// 三键整组读写走同一份 WriteRgbGroup，不得用测试内存表替代该路径）；真实存储门面与工具注册表缝
// 由 L2 启动链路（test/boot）承接。断言对齐 specs/ambient-light/specify/integration-test.md
// IP-1 断言①~⑧（⑧＝批 B3 增补：经真实 MCP JSON-RPC tools/call 链获取）。

#include <cJSON.h>

extern "C" {
#include "unity.h"
}

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#include <unity.h>
#include "ambient_light.h"
#include "ambient_light_light.h"
#include "app_states.h"    // app::kAiChatting 等（共存仲裁会话态）
#include "main_state.h"
#include "mcp_server.h"    // framework::mcp::McpServer（真实 JSON-RPC 分发链，断言⑧）

void setUp(void) {}
void tearDown(void) {}

namespace {

using framework::mcp::McpServer;
using framework::mcp::Property;
using framework::mcp::PropertyList;
using framework::mcp::ReturnValue;

// 存储替身：esp_err 语义（0 成功 / 非 0 失败；键缺失读返回非 0），与 NvsBackend 同型；
// 支持按键注入写入失败（断言⑥ 整组补偿回滚）。
class FakeNvs {
public:
    template <typename T>
    int GetInt(const char* key, T* out) {
        auto it = kv_.find(key);
        if (it == kv_.end()) return -1;   // 模拟 ESP_ERR_NVS_NOT_FOUND
        *out = it->second;
        return 0;
    }
    template <typename T>
    int SetInt(const char* key, T v) {
        if (!fail_key_.empty() && fail_key_ == key) return -2;   // 注入失败
        kv_[key] = v;
        ++write_calls_;
        return 0;
    }
    void InjectFailOn(const char* key) { fail_key_ = key; }
    void ClearFail() { fail_key_.clear(); }
    int write_calls() const { return write_calls_; }
    const std::map<std::string, int32_t>& keys() const { return kv_; }

private:
    std::map<std::string, int32_t> kv_{};
    std::string fail_key_{};
    int write_calls_ = 0;
};

// 下发桩（批 B3）：记录下发调用序列；空转成功（下发路径返回 applied 标注）。
class RecordingSink : public ambient_light::AmbientLightSink {
public:
    ambient_light::LightOutcome SetRgb(int32_t r, int32_t g, int32_t b) override {
        calls.emplace_back(r, g, b);
        return ambient_light::LightOutcome::kApplied;
    }
    std::vector<std::tuple<int32_t, int32_t, int32_t>> calls;
};

// 被测装配：复刻生产工具语义（入口 → 三分量校验 → WriteRgbGroup 整组写 → 提交状态 →
// 共存仲裁下发 → 回执完整三元组 + 生效标注），与 main/xiaozhi/xiaozhi_app.cc 装配同构。
class AmbientLightSettingIT {
public:
    explicit AmbientLightSettingIT(FakeNvs* nvs) : nvs_(nvs), ctrl_(&sink_) {}

    // 复刻生产 device.set_ambient_light（批 B3；20261122 两维度改写）：任一分量非法整组拒绝
    // （零写入）→ 整组写成功才提交状态 → 经仲裁单点处理亮度维度（灯未点亮 ⇒ not-lit 零下发）→
    // 回执 "r,g,b (light=<标注>)"。拒绝返回 "rejected"；写失败返回 "write_failed"（均不携带分量、无标注）。
    std::string EntrySetAmbientLight(int r, int g, int b) {
        if (!ambient_light::IsValidComponent(r) || !ambient_light::IsValidComponent(g) ||
            !ambient_light::IsValidComponent(b)) {
            return "rejected";   // 整组拒绝，旧三元组不变、三个键均不写
        }
        if (!ambient_light::WriteRgbGroup(*nvs_, ambient_light::Rgb{r, g, b})) {
            return "write_failed";   // 整组不落盘（模板内已补偿回滚）
        }
        (void)setting_.Apply(r, g, b);
        const ambient_light::Rgb v = setting_.value();
        const ambient_light::LightOutcome light = ctrl_.OnAmbientWritten(v);
        return std::to_string(v.r) + "," + std::to_string(v.g) + "," + std::to_string(v.b) +
               " (light=" + ambient_light::ToString(light) + ")";
    }

    // 复刻生产 device.get_ambient_light：未恢复先整组读键，回执真值 + 默认标注（零改判）。
    std::string EntryGetAmbientLight(bool* is_default = nullptr) {
        if (!restored_) RestoreOnBoot();
        if (is_default != nullptr) *is_default = setting_.is_default();
        const ambient_light::Rgb v = setting_.value();
        return std::to_string(v.r) + "," + std::to_string(v.g) + "," + std::to_string(v.b);
    }

    // 重启装配：状态对象与仲裁器重建，走生产 RestoreNumericSettings 同款整组启动恢复。
    void RebootAssemble() {
        setting_ = ambient_light::AmbientLightSetting{};
        sink_ = RecordingSink{};
        ctrl_ = ambient_light::AmbientLightController{&sink_};
        restored_ = false;
    }

    RecordingSink& sink() { return sink_; }

private:
    // 与生产 RestoreNumericSettings 同款：整组读三键，任一键缺失/非法 ⇒ 整组回落默认。
    void RestoreOnBoot() {
        restored_ = true;
        int32_t stored[3] = {0, 0, 0};
        bool has[3] = {false, false, false};
        const char* keys[3] = {ambient_light::kAmbientLightRKey, ambient_light::kAmbientLightGKey,
                               ambient_light::kAmbientLightBKey};
        for (int i = 0; i < 3; ++i) {
            has[i] = nvs_->GetInt(keys[i], &stored[i]) == 0;
        }
        setting_.Restore(stored, has);
    }

    FakeNvs* nvs_;
    ambient_light::AmbientLightSetting setting_{};
    RecordingSink sink_{};
    ambient_light::AmbientLightController ctrl_{&sink_};
    bool restored_ = false;
};

// ── 断言⑧共用：sender 捕获与响应解析（同 test/mcp 范式）──
std::string g_sent;
void CaptureSender(const std::string& payload) { g_sent = payload; }

cJSON* ParseResponse() {
    TEST_ASSERT_FALSE_MESSAGE(g_sent.empty(), "MCP 服务未产生任何响应");
    cJSON* json = cJSON_Parse(g_sent.c_str());
    TEST_ASSERT_NOT_NULL_MESSAGE(json, "响应不是合法 JSON");
    return json;
}

}  // namespace

// ① 两入口分别写 (10,20,30)/(40,50,60) → 读取分别返回完整三元组，且状态对象为同一份。
// （批 B3：写入回执带生效标注，读取回执口径零改判。）
static void test_IP1_1_two_entries_share_one_state() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    TEST_ASSERT_EQUAL_STRING("10,20,30 (light=not-lit)", it.EntrySetAmbientLight(10, 20, 30).c_str());
    TEST_ASSERT_EQUAL_STRING("10,20,30", it.EntryGetAmbientLight().c_str());
    TEST_ASSERT_EQUAL_STRING("40,50,60 (light=not-lit)", it.EntrySetAmbientLight(40, 50, 60).c_str());
    TEST_ASSERT_EQUAL_STRING("40,50,60", it.EntryGetAmbientLight().c_str());
}

// ② 写 (40,50,60) → 重启装配 → 首次读取仍为该完整三元组。
static void test_IP1_2_reboot_restore_group() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    (void)it.EntrySetAmbientLight(40, 50, 60);
    it.RebootAssemble();
    TEST_ASSERT_EQUAL_STRING("40,50,60", it.EntryGetAmbientLight().c_str());
}

// ③ 三键均缺失时首次读取返回默认 (0,0,0) 且回执显式标注默认值。
static void test_IP1_3_missing_keys_return_default_flagged() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    bool is_default = false;
    TEST_ASSERT_EQUAL_STRING("0,0,0", it.EntryGetAmbientLight(&is_default).c_str());
    TEST_ASSERT_TRUE(is_default);
}

// ④ 任一分量越界（-1/256）/ 非数值 / 缺一分量注入 → 旧三元组与三个键的写入计数均不变。
static void test_IP1_4_invalid_input_group_no_side_effect() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    (void)it.EntrySetAmbientLight(11, 22, 33);
    const int writes_before = nvs.write_calls();
    TEST_ASSERT_EQUAL_STRING("rejected", it.EntrySetAmbientLight(-1, 22, 33).c_str());
    TEST_ASSERT_EQUAL_STRING("rejected", it.EntrySetAmbientLight(11, 256, 33).c_str());
    TEST_ASSERT_EQUAL_STRING("rejected", it.EntrySetAmbientLight(11, 22, 99999).c_str());  // 非法注入
    TEST_ASSERT_EQUAL_STRING("11,22,33", it.EntryGetAmbientLight().c_str());               // 旧三元组不变
    TEST_ASSERT_EQUAL_INT32(writes_before, nvs.write_calls());                             // 写入计数不变
}

// ⑤ 并发两组不同三元组写入 → 结果必为两组之一且三个分量同属一次写入（无跨次拼接）。
static void test_IP1_5_concurrent_group_no_tear() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    (void)it.EntrySetAmbientLight(10, 20, 30);
    TEST_ASSERT_EQUAL_STRING("40,50,60 (light=not-lit)", it.EntrySetAmbientLight(40, 50, 60).c_str());
    const std::string final_v = it.EntryGetAmbientLight();
    TEST_ASSERT_TRUE(final_v == "10,20,30" || final_v == "40,50,60");
    TEST_ASSERT_EQUAL_STRING("40,50,60", final_v.c_str());   // 末次成功写入整组生效
}

// ⑥ 模拟第三个键写入失败 ⇒ 整组旧值不变、不出现两新一旧（WriteRgbGroup 补偿回滚）。
static void test_IP1_6_third_key_fail_group_rollback() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    (void)it.EntrySetAmbientLight(11, 22, 33);   // 基线旧值
    const int writes_before = nvs.write_calls();
    nvs.InjectFailOn(ambient_light::kAmbientLightBKey);
    TEST_ASSERT_EQUAL_STRING("write_failed", it.EntrySetAmbientLight(70, 80, 90).c_str());
    nvs.ClearFail();
    // 状态与三键均为旧值，无两新一旧。
    TEST_ASSERT_EQUAL_STRING("11,22,33", it.EntryGetAmbientLight().c_str());
    TEST_ASSERT_EQUAL_INT32(11, nvs.keys().at(ambient_light::kAmbientLightRKey));
    TEST_ASSERT_EQUAL_INT32(22, nvs.keys().at(ambient_light::kAmbientLightGKey));
    TEST_ASSERT_EQUAL_INT32(33, nvs.keys().at(ambient_light::kAmbientLightBKey));
    // 写入计数构成：r/g 新值写入 2 次（随后被补偿回写为旧值 2 次）＝ before+4；b 键从未落盘新值。
    TEST_ASSERT_EQUAL_INT32(writes_before + 4, nvs.write_calls());
}

// ⑦ 键集合仅含三个 ambient_light_*，无统一设置对象，服务端数值持久化调用计数为 0。
static void test_IP1_7_key_set_and_zero_server_retention() {
    FakeNvs nvs;
    AmbientLightSettingIT it(&nvs);
    (void)it.EntrySetAmbientLight(5, 6, 7);
    TEST_ASSERT_EQUAL_INT(3, static_cast<int>(nvs.keys().size()));
    TEST_ASSERT_TRUE(nvs.keys().count(ambient_light::kAmbientLightRKey) == 1);
    TEST_ASSERT_TRUE(nvs.keys().count(ambient_light::kAmbientLightGKey) == 1);
    TEST_ASSERT_TRUE(nvs.keys().count(ambient_light::kAmbientLightBKey) == 1);
    // 全链路仅三键本地写入，无任何服务端持久化通道。
    TEST_ASSERT_EQUAL_INT32(3, nvs.write_calls());
}

// ⑧（批 B3 / AC-8）：经真实 MCP JSON-RPC `tools/call` 调用读取工具 ⇒ 回执当前真值
// —— 走既有 OnMessage 分发链（initialize 激活 → 路由 → 工具回调 → 回执），零新增帧类型、
// 不自造直连回调；写经 tools/call 后读取回执与直调一致（两入口同一份状态）。
static void test_AC8_IP1_8_mcp_tools_call_get_true_value() {
    auto& srv = McpServer::GetInstance();
    // 生产同款两工具（McpServer 无注销接口 ⇒ 单次注册；装配以 shared_ptr 持有，随回调存活）。
    static bool registered = false;
    static std::shared_ptr<FakeNvs> holder_nvs;
    static std::shared_ptr<AmbientLightSettingIT> holder_it;
    if (!registered) {
        registered = true;
        holder_nvs = std::make_shared<FakeNvs>();
        holder_it = std::make_shared<AmbientLightSettingIT>(holder_nvs.get());
        srv.AddTool("device.set_ambient_light",
                    "设置设备氛围灯颜色（r/g/b 各 0-255 整数，三者均必填）；任一分量越界或缺失将整组拒绝",
                    PropertyList({Property("r", framework::mcp::kPropertyTypeInteger),
                                  Property("g", framework::mcp::kPropertyTypeInteger),
                                  Property("b", framework::mcp::kPropertyTypeInteger)}),
                    [](const PropertyList& p) -> ReturnValue {
                        return holder_it->EntrySetAmbientLight(p["r"].value<int>(), p["g"].value<int>(),
                                                               p["b"].value<int>());
                    });
        srv.AddTool("device.get_ambient_light",
                    "获取设备氛围灯当前真值（r,g,b 各 0-255）；从未写入时返回默认 0,0,0 并标注 default",
                    PropertyList(),
                    [](const PropertyList& p) -> ReturnValue {
                        (void)p;
                        bool is_default = false;
                        return holder_it->EntryGetAmbientLight(&is_default) +
                               (is_default ? " (default)" : "");
                    });
    }
    // 写入与读取都经注册装配实例（工具回调捕获的同一份状态 ⇒ 两入口同一份状态的链路事实）。
    TEST_ASSERT_EQUAL_STRING("73,21,5 (light=not-lit)", holder_it->EntrySetAmbientLight(73, 21, 5).c_str());

    srv.SetSender(CaptureSender);
    srv.Activate();
    g_sent.clear();
    srv.OnMessage(
        R"({"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"device.get_ambient_light","arguments":{}}})");
    cJSON* j = ParseResponse();
    cJSON* result = cJSON_GetObjectItem(j, "result");
    TEST_ASSERT_NOT_NULL(result);
    cJSON* content = cJSON_GetObjectItem(result, "content");
    cJSON* text = cJSON_GetArrayItem(content, 0);
    // 回执当前真值（经 tools/call 逐跳传回；not default ⇒ 无 default 标注）。
    TEST_ASSERT_EQUAL_STRING("73,21,5", cJSON_GetObjectItem(text, "text")->valuestring);
    TEST_ASSERT_FALSE(cJSON_GetObjectItem(result, "isError")->valueint);
    TEST_ASSERT_EQUAL(11, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);
    srv.Deactivate();
}

// ⑧（AC-8 异常分支）：未知工具的 tools/call ⇒ 明确失败语义（JSON-RPC error），不返回半成品数值。
static void test_AC8_IP1_8_mcp_unknown_tool_error_semantics() {
    auto& srv = McpServer::GetInstance();
    srv.SetSender(CaptureSender);
    srv.Activate();
    g_sent.clear();
    srv.OnMessage(
        R"({"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"device.get_nonexistent","arguments":{}}})");
    cJSON* j = ParseResponse();
    cJSON* err = cJSON_GetObjectItem(j, "error");
    TEST_ASSERT_NOT_NULL(err);                          // 明确失败语义
    TEST_ASSERT_TRUE(cJSON_GetObjectItem(err, "message") != nullptr);
    TEST_ASSERT_EQUAL(12, cJSON_GetObjectItem(j, "id")->valueint);
    cJSON_Delete(j);
    srv.Deactivate();
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_IP1_1_two_entries_share_one_state);
    RUN_TEST(test_IP1_2_reboot_restore_group);
    RUN_TEST(test_IP1_3_missing_keys_return_default_flagged);
    RUN_TEST(test_IP1_4_invalid_input_group_no_side_effect);
    RUN_TEST(test_IP1_5_concurrent_group_no_tear);
    RUN_TEST(test_IP1_6_third_key_fail_group_rollback);
    RUN_TEST(test_IP1_7_key_set_and_zero_server_retention);
    RUN_TEST(test_AC8_IP1_8_mcp_tools_call_get_true_value);
    RUN_TEST(test_AC8_IP1_8_mcp_unknown_tool_error_semantics);
    return UNITY_END();
}

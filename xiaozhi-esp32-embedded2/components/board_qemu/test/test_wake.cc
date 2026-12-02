// test_wake.cc — QEMU 唤醒词热装载 UT（specs/specs/qemu AC-24 + wake AC-30/31/32，L1-QEMU）。
//
// 在 QEMU 目标**真实运行** board_qemu::QemuWakeDevice + 真实 assets 模型（esp-sr 真实装载）：
//   ① Storage::Init() 挂载 littlefs /assets（UT 镜像经 assets_img 烤入默认词模型）；
//   ② Init() 从统一模型根加载出厂默认词 wn9l_nihaoxiaozhi_tts3 ⇒ IsAvailable()=true
//      （AC-30 正例，装载锚点「Wake word(wn9l_nihaoxiaozhi_tts3)」随串口留证）；
//   ③ SetWakeWordModel(默认词) ⇒ ESP_OK（AC-31：重装载走「销毁句柄 → sdcard 列表影子补齐
//      → esp_srmodel_deinit 复位单例 → 重扫 → create」全链，实证热装载机制本体）；
//   ④ SetWakeWordModel(镜像内缺失的词) ⇒ ESP_ERR_NOT_FOUND 且检测器回退默认词保持可用
//      （AC-32/qemu AC-24 降级分支）；非法名（空串）⇒ ESP_ERR_INVALID_ARG。
//
// 跑法（fork QEMU，AGENTS L1-QEMU；test/boot/run_wake_ut.sh 一键）：
//   idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=board_qemu -B build_ut build
//   merge-bin @flash_args（flash_args 含 assets 行 ⇒ UT 镜像含模型资产）→ fork QEMU 串口判定。

#include <unity.h>

#include <esp_log.h>

#include "qemu_devices.h"
#include "storage.h"             // framework::storage::Storage（littlefs 挂载 /assets）

using board_qemu::QemuWakeDevice;

namespace {

constexpr char kTag[] = "TestWake";

constexpr const char* kDefaultModel = "wn9l_nihaoxiaozhi_tts3";  // 出厂默认词
constexpr const char* kAbsentModel = "wn9_hilexin";              // 镜像内不存在（UT 降级分支）

QemuWakeDevice* g_wake = nullptr;

// 懒挂载 assets（Storage::Init 幂等；UT app 不经 framework::App::Init，须自行挂载）。
void ensure_storage(void) {
    TEST_ASSERT_EQUAL_INT(ESP_OK, framework::storage::Storage::Init());
}

void ensure_wake(void) {
    ensure_storage();
    if (g_wake == nullptr) {
        g_wake = new QemuWakeDevice();
        TEST_ASSERT_EQUAL_INT(ESP_OK, g_wake->Init());
    }
    TEST_ASSERT_NOT_NULL(g_wake);
}

}  // namespace

// AC-30（正例）：真实 assets 默认词模型加载成功 ⇒ 能力据实为真、当前模型名=出厂默认词。
// 串口日志伴随「Wake word(wn9l_nihaoxiaozhi_tts3), freq: 16000」装载锚点（运行级留证）。
extern "C" void AC_30_default_model_ready(void) {
    ensure_wake();
    TEST_ASSERT_TRUE(g_wake->IsAvailable());
    TEST_ASSERT_EQUAL_STRING(kDefaultModel, g_wake->CurrentModelNameForTest().c_str());
}

// AC-31（热装载正例）：SetWakeWordModel(默认词) ⇒ ESP_OK、能力保持、模型名不变。
// 本用例真实走「销毁句柄 → PadSdcardListForDeinit 影子补齐 → esp_srmodel_deinit 复位
// static_srmodels 单例 → esp_srmodel_init 重扫 → esp_wn_handle_from_name → create」全链
// ——热装载机制本体（影子补齐规避 esp-sr 2.4.7 sdcard 列表 deinit 非对称缺陷）由此实证；
// 下载落盘的新模型走同一条链（仅目录内容不同），真机在线热更归 ⑤。
extern "C" void AC_31_reload_default_model(void) {
    ensure_wake();
    ESP_LOGI(kTag, "热装载重装载默认词（AC-31 运行级锚点验证）");
    TEST_ASSERT_EQUAL_INT(ESP_OK, g_wake->SetWakeWordModel(kDefaultModel));
    TEST_ASSERT_TRUE(g_wake->IsAvailable());
    TEST_ASSERT_EQUAL_STRING(kDefaultModel, g_wake->CurrentModelNameForTest().c_str());
}

// AC-16/AC-19（降级分支矩阵）：未初始化（等价无模型状态）⇒ IsAvailable=false、
// 开/关检测空操作返 ESP_OK，全程不崩。
// 注：esp-sr 目录模式（MODEL_IN_SDCARD）下 esp_srmodel_init 为全局单例缓存，同镜像内无法用
// 伪路径二次扫描构造「缺模型」运行级场景（首扫已缓存正例列表）——镜像级缺模型对照升级条件
// 登记 integration-test.md「本期不做」表；本用例锁死降级分支的机器判据（与静态 grep 互证）。
extern "C" void AC_16_wake_unavailable_degradation_branches(void) {
    QemuWakeDevice raw;  // 未 Init：检测器未加载（等价无模型状态）
    TEST_ASSERT_FALSE(raw.IsAvailable());
    TEST_ASSERT_EQUAL_INT(ESP_OK, raw.StartDetection());    // 能力不可用 ⇒ 空操作（AC-19）
    TEST_ASSERT_EQUAL_INT(ESP_OK, raw.StopDetection());     // 未运行 ⇒ 空操作/幂等（AC-19）
}

// AC-32 / qemu AC-24（降级分支）：目标模型本地缺失 ⇒ ESP_ERR_NOT_FOUND，且检测器**回退
// 默认词重装载保持可用**（IsAvailable=true、模型名=默认词），全程不崩；再切默认词恢复 ESP_OK。
extern "C" void AC_32_missing_model_falls_back_to_default(void) {
    ensure_wake();
    TEST_ASSERT_EQUAL_INT(ESP_ERR_NOT_FOUND, g_wake->SetWakeWordModel(kAbsentModel));
    TEST_ASSERT_TRUE(g_wake->IsAvailable());  // 回退默认词装载，能力不丢
    TEST_ASSERT_EQUAL_STRING(kDefaultModel, g_wake->CurrentModelNameForTest().c_str());
    // 回退后重切默认词：幂等成功（AC-31 不回归）
    TEST_ASSERT_EQUAL_INT(ESP_OK, g_wake->SetWakeWordModel(kDefaultModel));
}

// AC-32（非法名拒绝）：空串 ⇒ ESP_ERR_INVALID_ARG（不发起装载、能力不受影响）。
extern "C" void AC_32_invalid_name_rejected(void) {
    ensure_wake();
    TEST_ASSERT_EQUAL_INT(ESP_ERR_INVALID_ARG, g_wake->SetWakeWordModel(""));
    TEST_ASSERT_TRUE(g_wake->IsAvailable());
    TEST_ASSERT_EQUAL_STRING(kDefaultModel, g_wake->CurrentModelNameForTest().c_str());
}

// 入口转发：由 display_flush UT 的 app_main 调用（组件级 UT 单一 app_main 约定，AGENTS L1-QEMU）。
extern "C" void run_wake_tests(void) {
    RUN_TEST(AC_30_default_model_ready);
    RUN_TEST(AC_16_wake_unavailable_degradation_branches);
    RUN_TEST(AC_31_reload_default_model);
    RUN_TEST(AC_32_missing_model_falls_back_to_default);
    RUN_TEST(AC_32_invalid_name_rejected);
}

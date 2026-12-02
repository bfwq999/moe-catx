// 统一任务创建门面：注册表一致性 / 删除前必注销 不变量 host 单测。
//
// 背景（根因）：2026-11-05 真机 Guru Meditation——已注册任务被 vTaskDelete 删除，
// 却未先 UnregisterTask，注册表残留悬垂 TaskHandle_t；TaskMon 的 SampleTask 每周期
// 对该句柄调 uxTaskGetStackHighWaterMark，解引用已释放 TCB → LoadProhibited。
//
// 本测试用 FreeRTOS/ESP 桩在 host 侧编译 task_launcher.cc（无需 IDF 运行环境），
// 锁定核心不变量：
//   - Delete(handle) 必须先 UnregisterTask 再 vTaskDelete（注册表不残留悬垂句柄）
//   - DeleteWithCaps(handle) 必须先 UnregisterTask 再 vTaskDeleteWithCaps
//     （2026-11-06 真机复盘：moe_wake 裸调 vTaskDeleteWithCaps 漏注销导致悬垂 TCB）
//   - 注册表计数与 ForEach 遍历在删除后不再含该句柄
//   - UnregisterTask(nullptr) / Delete(nullptr) / DeleteWithCaps(nullptr) 安全
//   - 外部登记条目（handle=nullptr）被安全遍历（对应 SampleTask 的跳过语义）
#include "task_launcher.h"

#include "unity.h"

// 来自 host_stubs/stubs.cc 的桩计数，用于断言 Delete 确实走了 vTaskDelete 且仅一次。
extern "C" {
extern int g_vtaskdelete_count;
extern void* g_last_deleted;
extern int g_vtaskdeletewithcaps_count;
extern void* g_last_deleted_with_caps;
}

using framework::task::RegistryEntry;
using framework::task::TaskCriticality;
using framework::task::TaskDomain;
using framework::task::TaskSpec;

static TaskSpec MakeSpec(const char* name) {
    TaskSpec s{};
    s.name = name;
    s.stack_bytes = 4096;
    s.domain = TaskDomain::kInternalFirst;
    s.critical = TaskCriticality::kOptional;
    return s;
}

// 伪造非零句柄（无需真实任务，仅验证注册表记账）。
static TaskHandle_t FakeHandle(int tag) {
    static int counters[16];
    return reinterpret_cast<TaskHandle_t>(&counters[tag % 16]);
}

static int g_visited_count = 0;
static bool g_visited_nullptr = false;
static TaskHandle_t g_probe_handle = nullptr;  // 探测目标：遍历中是否仍能见到该句柄
static bool g_probe_found = false;
static bool VisitCollect(const RegistryEntry& e, void*) {
    ++g_visited_count;
    if (e.handle == nullptr) g_visited_nullptr = true;
    if (g_probe_handle != nullptr && e.handle == g_probe_handle) g_probe_found = true;
    return true;
}

// ① 注册后计数 +1；注销后计数归零；ForEach 不再访问该句柄。
static void test_register_until_unregister_consistency(void) {
    TaskHandle_t h = FakeHandle(1);
    TEST_ASSERT_EQUAL_size_t(0, framework::task::RegisteredTaskCount());
    framework::task::RegisterTask(MakeSpec("t1"), h);
    TEST_ASSERT_EQUAL_size_t(1, framework::task::RegisteredTaskCount());
    framework::task::UnregisterTask(h);
    TEST_ASSERT_EQUAL_size_t(0, framework::task::RegisteredTaskCount());
}

// ② 核心回归：Delete(handle) 须先注销再 vTaskDelete，注册表不含悬垂句柄。
static void test_delete_unregisters_before_vtaskdelete(void) {
    TaskHandle_t h = FakeHandle(2);
    g_vtaskdelete_count = 0;
    g_last_deleted = nullptr;
    framework::task::RegisterTask(MakeSpec("t2"), h);
    TEST_ASSERT_EQUAL_size_t(1, framework::task::RegisteredTaskCount());

    framework::task::Delete(h);  // 跨任务删除唯一入口

    // 注册表已不含该句柄——TaskMon 不会采样到悬垂 TCB。
    TEST_ASSERT_EQUAL_size_t(0, framework::task::RegisteredTaskCount());
    g_visited_count = 0;
    framework::task::ForEachRegisteredTask(&VisitCollect, nullptr);
    TEST_ASSERT_EQUAL_INT(0, g_visited_count);  // 没有任何条目残留
    // vTaskDelete 确实被调用一次，且传的是同一句柄。
    TEST_ASSERT_EQUAL_INT(1, g_vtaskdelete_count);
    TEST_ASSERT_EQUAL_PTR(h, g_last_deleted);
}

// ③ 重复删除安全：第二次 Delete 同句柄时注册表已空、不重复计数、不崩溃。
//    （真实环境句柄已失效，调用方不应二次删除；此处仅验证注册表侧行为稳定。）
static void test_delete_idempotent_on_registry(void) {
    TaskHandle_t h = FakeHandle(3);
    framework::task::RegisterTask(MakeSpec("t3"), h);
    framework::task::Delete(h);
    TEST_ASSERT_EQUAL_size_t(0, framework::task::RegisteredTaskCount());
    g_vtaskdelete_count = 0;
    framework::task::Delete(h);  // 第二次：注册表已空
    TEST_ASSERT_EQUAL_size_t(0, framework::task::RegisteredTaskCount());
    TEST_ASSERT_EQUAL_INT(1, g_vtaskdelete_count);  // Delete 仍会调一次 vTaskDelete
}

// ④ UnregisterTask(nullptr) 安全返回 false，不改动注册表。
static void test_unregister_nullptr_safe(void) {
    TaskHandle_t h = FakeHandle(4);
    framework::task::RegisterTask(MakeSpec("t4"), h);
    bool ret = framework::task::UnregisterTask(nullptr);
    TEST_ASSERT_FALSE(ret);
    TEST_ASSERT_EQUAL_size_t(1, framework::task::RegisteredTaskCount());
    framework::task::UnregisterTask(h);  // 清理
}

// ⑤ 外部登记条目（handle=nullptr）遍历时可达且 handle 为 nullptr：对应 SampleTask
//    「if (e.handle == nullptr) return true;」的跳过语义——绝不对其采样悬垂/无效 TCB。
static void test_external_nullptr_entry_skipped_like_sampletask(void) {
    framework::task::RegisterExternalTasks();  // 6 个 handle=nullptr 的外部条目
    g_visited_count = 0;
    g_visited_nullptr = false;
    framework::task::ForEachRegisteredTask(&VisitCollect, nullptr);
    TEST_ASSERT_TRUE(g_visited_nullptr);  // 确实遍历到 handle=nullptr 条目
}

// ⑥ 核心回归（2026-11-06 真机）：DeleteWithCaps 须先注销再 vTaskDeleteWithCaps。
//    moe_wake 此前裸调 vTaskDeleteWithCaps，注册表残留悬垂句柄被 TaskMon 采样即崩。
//    用相对判据（计数差 + 遍历中目标句柄消失），避免依赖前序用例的注册表残留状态。
static void test_delete_with_caps_unregisters_before_delete(void) {
    TaskHandle_t h = FakeHandle(5);
    g_vtaskdeletewithcaps_count = 0;
    g_last_deleted_with_caps = nullptr;
    const size_t before = framework::task::RegisteredTaskCount();
    framework::task::RegisterTask(MakeSpec("moe_wake"), h);
    TEST_ASSERT_EQUAL_size_t(before + 1, framework::task::RegisteredTaskCount());

    framework::task::DeleteWithCaps(h);

    // 删除后回到原计数；且遍历中绝不再出现该句柄（TaskMon 不会采样到悬垂 TCB）。
    TEST_ASSERT_EQUAL_size_t(before, framework::task::RegisteredTaskCount());
    g_probe_handle = h;
    g_probe_found = false;
    framework::task::ForEachRegisteredTask(&VisitCollect, nullptr);
    TEST_ASSERT_FALSE(g_probe_found);
    TEST_ASSERT_EQUAL_INT(1, g_vtaskdeletewithcaps_count);
    TEST_ASSERT_EQUAL_PTR(h, g_last_deleted_with_caps);
}

// ⑦ DeleteWithCaps(nullptr) 安全返回，不调用删除 API、不改动注册表。
static void test_delete_with_caps_nullptr_safe(void) {
    TaskHandle_t h = FakeHandle(6);
    const size_t before = framework::task::RegisteredTaskCount();
    framework::task::RegisterTask(MakeSpec("t7"), h);
    g_vtaskdeletewithcaps_count = 0;
    framework::task::DeleteWithCaps(nullptr);
    TEST_ASSERT_EQUAL_INT(0, g_vtaskdeletewithcaps_count);
    TEST_ASSERT_EQUAL_size_t(before + 1, framework::task::RegisteredTaskCount());
    framework::task::UnregisterTask(h);  // 清理
}

// ⑧ 开机片内预留：ReserveInternalStack 返回有效句柄，Release 后清零（幂等）。
static void test_reserve_internal_stack_valid_and_release(void) {
    framework::task::StaticStackReservation r =
        framework::task::ReserveInternalStack("ut_reserve", 32768);
    TEST_ASSERT_TRUE(r.valid());
    TEST_ASSERT_EQUAL_size_t(32768, r.stack_bytes);
    TEST_ASSERT_NOT_NULL(r.stack);
    TEST_ASSERT_NOT_NULL(r.tcb);
    framework::task::ReleaseStaticStackReservation(r);
    TEST_ASSERT_FALSE(r.valid());
    TEST_ASSERT_EQUAL_size_t(0, r.stack_bytes);
    TEST_ASSERT_NULL(r.stack);
    TEST_ASSERT_NULL(r.tcb);
    // 重复释放安全
    framework::task::ReleaseStaticStackReservation(r);
    TEST_ASSERT_FALSE(r.valid());
}

// ⑨ LaunchReserved：静态创建成功登记总账；任务名与栈深一致；注销后计数归零。
static void test_launch_reserved_registers_and_tracks(void) {
    framework::task::StaticStackReservation r =
        framework::task::ReserveInternalStack("ut_static", 8192);
    TEST_ASSERT_TRUE(r.valid());
    framework::task::TaskSpec spec = MakeSpec("ut_static");
    spec.stack_bytes = 8192;
    const size_t before = framework::task::RegisteredTaskCount();
    TaskHandle_t h = framework::task::LaunchReserved(
        spec, r, [](void*) {}, nullptr);
    TEST_ASSERT_NOT_NULL(h);
    TEST_ASSERT_EQUAL_size_t(before + 1, framework::task::RegisteredTaskCount());
    // 静态创建走的就是预留块的 TCB 地址（与生产侧 OtaTaskExit 的判定口径一致）。
    TEST_ASSERT_EQUAL_PTR(reinterpret_cast<TaskHandle_t>(r.tcb), h);
    framework::task::UnregisterTask(h);
    TEST_ASSERT_EQUAL_size_t(before, framework::task::RegisteredTaskCount());
    // 注册任务销毁后，调用方释放预留块（生产侧常驻任务不释放）。
    framework::task::ReleaseStaticStackReservation(r);
}

// ⑩ LaunchReserved 参数非法（预留块无效 / 栈深不匹配）返回 nullptr、不登记、不崩溃。
static void test_launch_reserved_invalid_args_rejected(void) {
    const size_t before = framework::task::RegisteredTaskCount();
    framework::task::StaticStackReservation invalid;  // 全空
    framework::task::TaskSpec spec = MakeSpec("ut_bad");
    TEST_ASSERT_NULL(framework::task::LaunchReserved(spec, invalid, [](void*) {}, nullptr));
    TEST_ASSERT_EQUAL_size_t(before, framework::task::RegisteredTaskCount());

    framework::task::StaticStackReservation r =
        framework::task::ReserveInternalStack("ut_mismatch", 4096);
    spec.stack_bytes = 9999;  // 与预留块不一致
    TEST_ASSERT_NULL(framework::task::LaunchReserved(spec, r, [](void*) {}, nullptr));
    TEST_ASSERT_EQUAL_size_t(before, framework::task::RegisteredTaskCount());
    framework::task::ReleaseStaticStackReservation(r);
}

void setUp(void) {
    g_vtaskdelete_count = 0;
    g_last_deleted = nullptr;
    g_vtaskdeletewithcaps_count = 0;
    g_last_deleted_with_caps = nullptr;
    g_visited_count = 0;
    g_visited_nullptr = false;
    g_probe_handle = nullptr;
    g_probe_found = false;
}

void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_register_until_unregister_consistency);
    RUN_TEST(test_delete_unregisters_before_vtaskdelete);
    RUN_TEST(test_delete_idempotent_on_registry);
    RUN_TEST(test_unregister_nullptr_safe);
    RUN_TEST(test_external_nullptr_entry_skipped_like_sampletask);
    RUN_TEST(test_delete_with_caps_unregisters_before_delete);
    RUN_TEST(test_delete_with_caps_nullptr_safe);
    RUN_TEST(test_reserve_internal_stack_valid_and_release);
    RUN_TEST(test_launch_reserved_registers_and_tracks);
    RUN_TEST(test_launch_reserved_invalid_args_rejected);
    return UNITY_END();
}

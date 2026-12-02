// test_app_provision_need.cc — 启动分支「是否进配网态」纯判定 UT
// （specs/wifi-provisioning REQ-24 / AC-38，20261025_skip-provision-unsupported）。
//
// host 纯逻辑测试：直接包含纯判定模块 app_provision_need.h（零依赖，无 RTOS / 框架 / 板级）。
// 覆盖四分支：
//   ① 无网络设备（moe 真机）⇒ 不进配网态（修复点：否则永久停留 Provisioning、画面停 boot screen）；
//   ② 有设备但不支持配网（以太网 / 4G 直连）⇒ 不进配网态；
//   ③ 有设备支持且需配网 ⇒ 进配网态；
//   ④ 有设备支持且已配网 ⇒ 不进配网态。
// 并锁定跳过原因枚举（供启动诊断日志观测）。
//
// 运行：
//   cmake -S test/state -B /tmp/state_host_test && cmake --build /tmp/state_host_test -j$(nproc)
//   ctest --test-dir /tmp/state_host_test --output-on-failure

#include "unity.h"

#include "app_provision_need.h"

namespace {

using app::ProvisionBranch;
using app::ProvisionSkip;
using app::provision_branch;

// ① 无网络设备 ⇒ 不进配网态，原因 kNoNetwork。
// 修复核心：moe 板无网络设备 + 无凭据，旧口径会进配网态并永久停留
// （配网服务在不支持分支只打印、不投出口事件）。
void no_network_device_skips_provisioning(void) {
    const ProvisionBranch br = provision_branch(false, false, true);
    TEST_ASSERT_FALSE(br.need);
    TEST_ASSERT_TRUE(br.skip == ProvisionSkip::kNoNetwork);
    // 即便「设备口径」说需要配网（无凭据），无设备也不进（能力前置优先于需求）。
    const ProvisionBranch br2 = provision_branch(false, true, true);
    TEST_ASSERT_FALSE(br2.need);
    TEST_ASSERT_TRUE(br2.skip == ProvisionSkip::kNoNetwork);
}

// ② 有网络设备但明确不支持配网（以太网 / 4G 直连）⇒ 不进配网态，原因 kUnsupported。
void unsupported_device_skips_provisioning(void) {
    const ProvisionBranch br = provision_branch(true, false, true);
    TEST_ASSERT_FALSE(br.need);
    TEST_ASSERT_TRUE(br.skip == ProvisionSkip::kUnsupported);
}

// ③ 有设备支持配网且判定需要配网 ⇒ 进配网态（常规配网链路，虚拟板 / 真机 WiFi 板不受影响）。
void supported_and_needed_enters_provisioning(void) {
    const ProvisionBranch br = provision_branch(true, true, true);
    TEST_ASSERT_TRUE(br.need);
    TEST_ASSERT_TRUE(br.skip == ProvisionSkip::kNone);
}

// ④ 有设备支持配网但已配网（无需配网）⇒ 不进配网态，且不属「跳过」。
void supported_and_not_needed_runs_directly(void) {
    const ProvisionBranch br = provision_branch(true, true, false);
    TEST_ASSERT_FALSE(br.need);
    TEST_ASSERT_TRUE(br.skip == ProvisionSkip::kNone);
}

}  // namespace

// Unity 生命周期桩（本测试无逐用例前后置需求；vanilla Unity 要求定义）。
extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(no_network_device_skips_provisioning);
    RUN_TEST(unsupported_device_skips_provisioning);
    RUN_TEST(supported_and_needed_enters_provisioning);
    RUN_TEST(supported_and_not_needed_runs_directly);
    return UNITY_END();
}

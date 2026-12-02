/* test_aec_uplink_gate.cc — 上行抑制门控 host 断言（20261128 回退口径 / AC-170、AC-171、AC-174）。
 *
 * 纯逻辑零硬件依赖：ShouldSuppressUplink 在播报期无条件抑制、思考期放行。
 * 20261128 撤销 F-18 播报期全双工：aec_capable 不再作为播报期放行条件。
 */
#include <cassert>

#include "device/audio_uplink_gate.h"

namespace {

static void test_gate() {
    using framework::ShouldSuppressUplink;
    // AC-170：播报期（真在播音频）无条件抑制，不论 AEC 能力（第三参数应为放行值 false）
    assert(ShouldSuppressUplink(/*playing=*/true, /*uplink_paused=*/false, /*aec_capable=*/false) == true);
    assert(ShouldSuppressUplink(/*playing=*/true, /*uplink_paused=*/false, /*aec_capable=*/true) == true);   // 20261128：旧全双工断言反转
    // AC-171：思考期/空闲（未真在播音频）放行上行
    assert(ShouldSuppressUplink(/*playing=*/false, /*uplink_paused=*/false, /*aec_capable=*/false) == false);
    assert(ShouldSuppressUplink(/*playing=*/false, /*uplink_paused=*/false, /*aec_capable=*/true) == false);
    // 显式上行暂停始终抑制
    assert(ShouldSuppressUplink(/*playing=*/false, /*uplink_paused=*/true, /*aec_capable=*/false) == true);
    assert(ShouldSuppressUplink(/*playing=*/true, /*uplink_paused=*/true, /*aec_capable=*/true) == true);
}

}  // namespace

// Unity 框架桩（本测试用纯 assert + main，不依赖 Unity 运行时；unity.c 以 C 链接引用，
// 故必须以 extern "C" 提供，否则 C++ 名字改编后与 unity.c 的引用符号不匹配 → 链接失败）。
extern "C" {
void setUp(void) {}
void tearDown(void) {}
}

int main() {
    test_gate();
    return 0;
}

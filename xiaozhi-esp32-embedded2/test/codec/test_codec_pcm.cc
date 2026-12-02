// test_codec_pcm.cc — QEMU 音频 codec 写路径 PCM 处理纯逻辑 host 单测（AC-11 限幅/缩放判据）。
//
// 覆盖 board_qemu::ClampPcm / board_qemu::VolumeToScale（components/board_qemu/include/codec_pcm.h）：
//   ClampPcm 把溢出 int16 的样本截断到 [−32768, 32767]；
//   VolumeToScale 把音量(0-100) 线性映射为 [0.0, 1.0] 缩放系数。
// 零环境依赖，纯 C++ 标准库 + Unity，host 编译（PC gcc），由 test/run_all_host_tests.sh 统一跑。
//
// 运行（本模块）：
//   cmake -S test/codec -B /tmp/codec_test && cmake --build /tmp/codec_test -j"$(nproc)" &&
//   ctest --test-dir /tmp/codec_test --output-on-failure

#include <cstdint>

#include <unity.h>

#include "codec_pcm.h"  // board_qemu::ClampPcm / VolumeToScale（裸名引用，CMake 注入 include）

namespace {

// AC-11（限幅）：Write 路径对超幅样本截断到 int16 范围，防溢出失真。
void AC_11_clamp_pcm_range(void) {
    TEST_ASSERT_EQUAL_INT16(32767, board_qemu::ClampPcm(32767));
    TEST_ASSERT_EQUAL_INT16(32767, board_qemu::ClampPcm(32768));
    TEST_ASSERT_EQUAL_INT16(32767, board_qemu::ClampPcm(2147483647));
    TEST_ASSERT_EQUAL_INT16(-32768, board_qemu::ClampPcm(-32768));
    TEST_ASSERT_EQUAL_INT16(-32768, board_qemu::ClampPcm(-32769));
    TEST_ASSERT_EQUAL_INT16(-32768, board_qemu::ClampPcm(-2147483647 - 1));
}

// AC-11（限幅）：int16 范围内样本原样通过。
void AC_11_clamp_pcm_passthrough(void) {
    TEST_ASSERT_EQUAL_INT16(0, board_qemu::ClampPcm(0));
    TEST_ASSERT_EQUAL_INT16(-100, board_qemu::ClampPcm(-100));
    TEST_ASSERT_EQUAL_INT16(100, board_qemu::ClampPcm(100));
    TEST_ASSERT_EQUAL_INT16(-1, board_qemu::ClampPcm(-1));
}

// AC-11（缩放）：ApplyVolume 按音量(0-100)→[0.0,1.0]；满幅经 50% 缩放恰半幅。
void AC_11_volume_to_scale(void) {
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, board_qemu::VolumeToScale(0));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, board_qemu::VolumeToScale(50));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, board_qemu::VolumeToScale(100));
    // 满幅样本经 50% 音量缩放后恰为半幅（限幅前的缩放结果可被 ClampPcm 截尾）。
    const int scaled = static_cast<int>(static_cast<float>(32767) * board_qemu::VolumeToScale(50));
    TEST_ASSERT_EQUAL_INT(16383, scaled);  // 32767 * 0.5 = 16383.5 → 16383
}

}  // namespace

extern "C" void setUp(void) {}
extern "C" void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(AC_11_clamp_pcm_range);
    RUN_TEST(AC_11_clamp_pcm_passthrough);
    RUN_TEST(AC_11_volume_to_scale);
    return UNITY_END();
}

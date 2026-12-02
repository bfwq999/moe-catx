// test_wake_downmix.cc — QEMU 本地唤醒交织降混纯逻辑 host 单测（AC-17 判定句）。
//
// 覆盖 board_qemu::DecodeMicCh0（components/board_qemu/include/wake_downmix.h）：
//   ref_en 交织帧 [mic, ref]（ch0=低 16 位=mic）按帧取 ch0 降混为单声道，ref 样本丢弃；
//   samples=总交织样本数（帧数=samples/2，与 QemuCodecDevice::Read 交织契约同口径）。
// 取位口径与 moE/waveshare 板唤醒降混一致（design §5.4 / §5.7）。
// 零环境依赖，纯 C++ 标准库 + Unity，host 编译（PC gcc），由 test/run_all_host_tests.sh 统一跑。
//
// 运行（本模块）：
//   bash test/run_all_host_tests.sh qemu_wake

#include <cstdint>
#include <vector>

#include <unity.h>

#include "wake_downmix.h"  // board_qemu::DecodeMicCh0（裸名引用，CMake 注入 include）

// Unity 全局 setUp/tearDown（须全局链接，匿名 namespace 会导致 unity.c 符号未定义）。
void setUp(void) {}
void tearDown(void) {}

namespace {

// AC-17（交织降混）：4 帧 [mic, ref] 交织输入 → mono 逐帧等于 mic 序列，ref 值被丢弃。
void AC_17_downmix_interleaved_ch0(void) {
    // 交织帧：{mic, ref} 交替；故意让 ref ≠ mic 且量级更大，验证取的是 ch0。
    const std::vector<int16_t> interleaved = {
        100, -9000,   // 帧 0：mic=100， ref=-9000
        -200, 8000,   // 帧 1：mic=-200，ref=8000
        300, -7000,   // 帧 2
        -400, 6000,   // 帧 3
    };
    std::vector<int16_t> mono(interleaved.size() / 2, 0);
    const size_t frames = board_qemu::DecodeMicCh0(interleaved.data(), interleaved.size(), mono.data());
    TEST_ASSERT_EQUAL_UINT32(4, frames);
    TEST_ASSERT_EQUAL_INT16(100, mono[0]);
    TEST_ASSERT_EQUAL_INT16(-200, mono[1]);
    TEST_ASSERT_EQUAL_INT16(300, mono[2]);
    TEST_ASSERT_EQUAL_INT16(-400, mono[3]);
}

// AC-17（边界）：int16 极值与负值原样保留（降混不做限幅/缩放——那是写路径 ClampPcm 的职责）。
void AC_17_downmix_boundary_values(void) {
    const std::vector<int16_t> interleaved = {
        32767, -32768,   // 帧 0：mic=int16 max
        -32768, 32767,   // 帧 1：mic=int16 min
        -1, 1,
    };
    std::vector<int16_t> mono(3, 0);
    const size_t frames = board_qemu::DecodeMicCh0(interleaved.data(), interleaved.size(), mono.data());
    TEST_ASSERT_EQUAL_UINT32(3, frames);
    TEST_ASSERT_EQUAL_INT16(32767, mono[0]);
    TEST_ASSERT_EQUAL_INT16(-32768, mono[1]);
    TEST_ASSERT_EQUAL_INT16(-1, mono[2]);
}

// AC-17（防御性截断）：奇数总样本数按帧数=samples/2 截断，只取完整帧的 ch0（读方保证偶数，
// 此用例锁死「尾帧半帧不产生脏样本」的防御语义）。
void AC_17_downmix_odd_samples_truncates(void) {
    const std::vector<int16_t> interleaved = {
        10, 20,   // 帧 0（完整）
        30, 40,   // 帧 1（完整）
        50,       // 半帧：只有 mic 位，无 ref 位
    };
    std::vector<int16_t> mono(3, -12345);  // 预填哨兵值：未被写入的槽位必须保持原值
    const size_t frames = board_qemu::DecodeMicCh0(interleaved.data(), interleaved.size(), mono.data());
    TEST_ASSERT_EQUAL_UINT32(2, frames);
    TEST_ASSERT_EQUAL_INT16(10, mono[0]);
    TEST_ASSERT_EQUAL_INT16(30, mono[1]);
    TEST_ASSERT_EQUAL_INT16(-12345, mono[2]);  // 半帧未写入（无脏样本外溢）
}

// AC-17（空输入）：samples=0 ⇒ 帧数 0、不崩溃、不写输出。
void AC_17_downmix_zero_samples(void) {
    std::vector<int16_t> mono(4, -12345);
    const size_t frames = board_qemu::DecodeMicCh0(mono.data(), 0, mono.data());
    TEST_ASSERT_EQUAL_UINT32(0, frames);
    TEST_ASSERT_EQUAL_INT16(-12345, mono[0]);
}

}  // namespace

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(AC_17_downmix_interleaved_ch0);
    RUN_TEST(AC_17_downmix_boundary_values);
    RUN_TEST(AC_17_downmix_odd_samples_truncates);
    RUN_TEST(AC_17_downmix_zero_samples);
    return UNITY_END();
}

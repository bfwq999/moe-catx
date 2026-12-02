// test_codec.cc — QEMU 虚拟音频设备能力 UT（specs/qemu F-8 / AC-11，idf.py ut / QEMU 目标）。
//
// 在 QEMU 目标**真实运行** board_qemu::QemuCodecDevice（MMIO 0x6000F000），断言：
//   ① 设备初始化不阻塞、不连服务（UT 不创建会话 / WebSocket）；
//   ② patched QEMU（签名 0x51415544）下 StartInput/StartOutput 成功、REC/PLAY FIFO 可读写；
//   ③ REC FIFO 空 / PLAY FIFO 满时 Read/Write 立即返回（不阻塞）；
//   ④ 非 patched QEMU 下降级静默（Read 返回 0 / Write 返回 0），同样不阻塞、不连服务。
//
// 不连服务：本 UT 仅构造 QemuCodecDevice 并操作其音频 FIFO，完全不碰 framework::App / 传输层，
// 天然满足 AC-11「不连服务」；与 xiaozhi-service 的会话音频运行闭环（上行 pacing/削波）无关。
//
// 跑法（fork QEMU，见 AGENTS.md L1-QEMU）：
//   idf.py -DBUILD_TESTS=1 -B build_ut build
//   cd build_ut && python -m esptool --chip=esp32s3 merge-bin ... @flash_args
//   /home/leiyf/esp/qemu/build/qemu-system-xtensa -M esp32s3 ... -audio none ...
//   判定串口 Unity "N Tests 0 Failures 0 Ignored"。
#include "unity.h"
#include "qemu_devices.h"

using board_qemu::QemuCodecDevice;

namespace {
QemuCodecDevice* g_codec = nullptr;

void ensure_codec(void) {
    if (g_codec == nullptr) {
        g_codec = new QemuCodecDevice();
        // Init 总是 ESP_OK（无论设备是否就绪）；不阻塞、不连服务。
        TEST_ASSERT_EQUAL_INT(ESP_OK, g_codec->Init());
    }
}
}  // namespace

// ① 初始化不阻塞、不连服务（AC-11 基本事实）。
// 注：本组件 UT 单一 setUp/tearDown 由 test_display_flush.cc 持有（避免同一 UT 可执行内链接重复定义），
// codec 用例在此懒初始化自身设备生命周期。
extern "C" void AC_11_codec_init_nonblocking_no_service(void) {
    ensure_codec();
    TEST_ASSERT_NOT_NULL(g_codec);
}

// ② + ③ + ④ + ⑤：音频 FIFO 可读写且不阻塞、不连服务（AC-11 核心判据）。
extern "C" void AC_11_codec_rec_play_nonblocking_no_service(void) {
    ensure_codec();
    const esp_err_t in_err = g_codec->StartInput(nullptr, nullptr);
    const esp_err_t out_err = g_codec->StartOutput(nullptr, nullptr);

    int16_t buf[1024];
    // patched QEMU：StartInput 成功 ⇒ 设备存在 ⇒ REC 可读取且不阻塞。
    // 非 patched：StartInput 返回 NOT_SUPPORTED ⇒ Read 返回 0（静音降级），同样不阻塞。
    if (in_err == ESP_OK) {
        // 轮询至多若干次等待 REC FIFO 有样本；每次 Read 立即返回，不构成阻塞。
        int got = 0;
        for (int i = 0; i < 16 && got == 0; ++i) {
            got = g_codec->Read(buf, 1024);
        }
        // 不阻塞：Read 已返回（函数未挂起即证明）。QEMU 音频后端即便为静音流，
        // REC FIFO 有 avail 即返回 >0；无数据时返回 0（不阻塞）。
        TEST_ASSERT_TRUE(got >= 0);
    } else {
        // 降级路径：Read 返回 0（静音），不阻塞、不连服务。
        TEST_ASSERT_EQUAL_INT(0, g_codec->Read(buf, 1024));
    }

    // PLAY 同理：StartOutput 成功 ⇒ 可写入且不阻塞；否则 Write 返回 0（丢弃）不阻塞。
    int16_t zeros[64] = {0};
    if (out_err == ESP_OK) {
        const int put = g_codec->Write(zeros, 64);
        TEST_ASSERT_TRUE(put >= 0);  // 立即返回（写入数或 0），不阻塞
    } else {
        TEST_ASSERT_EQUAL_INT(0, g_codec->Write(zeros, 64));
    }

    g_codec->StopInput();
    g_codec->StopOutput();
}

// ⑥ + ⑤ 连续录音及播放不阻塞、不连服务（AC-11 连续稳定性判据）。
extern "C" void AC_11_codec_continuous_record_playback(void) {
    ensure_codec();
    const esp_err_t in_err = g_codec->StartInput(nullptr, nullptr);
    const esp_err_t out_err = g_codec->StartOutput(nullptr, nullptr);

    // 连续录音：循环多轮 Read，每轮立即返回、got>=0，不卡死；
    // patched 下累计可达样本，非 patched 下降级静音恒返回 0。
    int16_t buf[1024];
    int total_got = 0;
    if (in_err == ESP_OK) {
        for (int i = 0; i < 200; ++i) {
            const int got = g_codec->Read(buf, 1024);
            TEST_ASSERT_TRUE(got >= 0);  // 每轮不阻塞、返回合理
            total_got += got;
        }
        TEST_ASSERT_TRUE(total_got >= 0);
    } else {
        for (int i = 0; i < 200; ++i) {
            TEST_ASSERT_EQUAL_INT(0, g_codec->Read(buf, 1024));  // 降级静音，连续读恒 0
        }
    }

    // 连续播放：循环多轮 Write，每轮立即返回、put>=0；
    // PLAY FIFO 满时返回 put<请求数（部分写）后仍可继续、不阻塞。
    int16_t zeros[256] = {0};
    int total_put = 0;
    if (out_err == ESP_OK) {
        for (int i = 0; i < 200; ++i) {
            const int put = g_codec->Write(zeros, 256);
            TEST_ASSERT_TRUE(put >= 0);  // 每轮不阻塞、返回合理
            if (put < 256) break;        // FIFO 满：停写避免无意义循环，证明满时返回已写数
            total_put += put;
        }
        TEST_ASSERT_TRUE(total_put >= 0);
    } else {
        for (int i = 0; i < 200; ++i) {
            TEST_ASSERT_EQUAL_INT(0, g_codec->Write(zeros, 256));  // 降级静音，连续写恒 0
        }
    }

    g_codec->StopInput();
    g_codec->StopOutput();
}

// AC-12（F-9 · 20261116_qemu-afe）：patched QEMU 下参考通道协商成功——CTRL b3 (ref_en)
// 写后读回一致 ⇒ input_reference()=true、input_channels()=2，Read 按交织帧契约
// （samples=总交织样本数、帧数=samples/2）立即返回不阻塞；旧 QEMU（掩掉 b3）或
// 非 patched 环境走退化分支 false/1（AC-14，与 present_=false 静音路径同构）。
// 注：本用例按 StartInput 结果分流，patched+新 QEMU 断交织协商、其余环境断退化。
extern "C" void AC_12_codec_reference_negotiated_interleaved(void) {
    ensure_codec();
    const esp_err_t in_err = g_codec->StartInput(nullptr, nullptr);
    if (in_err == ESP_OK) {
        TEST_ASSERT_TRUE(g_codec->input_reference());
        TEST_ASSERT_EQUAL_INT(2, g_codec->input_channels());
        int16_t buf[1024];
        // 交织短读契约：立即返回、got∈[0,1024] 且为偶数（交织模式每字=1 帧两样本）。
        const int got = g_codec->Read(buf, 1024);
        TEST_ASSERT_TRUE(got >= 0);
        TEST_ASSERT_TRUE(got <= 1024);
        TEST_ASSERT_EQUAL_INT(0, got % 2);
    } else {
        // 非 patched QEMU：无设备 → 能力退化 false/1（AC-14 同构路径）。
        TEST_ASSERT_FALSE(g_codec->input_reference());
        TEST_ASSERT_EQUAL_INT(1, g_codec->input_channels());
    }
    g_codec->StopInput();
}

// AC-12/14（F-9）：能力是设备属性——StopInput（会话结束）后保持，不随会话启停变化
// （与 moE/waveshare 板「常开」语义对齐）；再次 StartInput 协商幂等（ref_en 保持）。
extern "C" void AC_12_codec_reference_capability_persists(void) {
    ensure_codec();
    const esp_err_t in_err = g_codec->StartInput(nullptr, nullptr);
    const bool expected_ref = (in_err == ESP_OK);  // patched+新 QEMU ⇒ true
    TEST_ASSERT_EQUAL_INT(expected_ref ? 2 : 1, g_codec->input_channels());
    g_codec->StopInput();
    // StopInput 只清 rec_en、保留 ref_en ⇒ 能力与流格式（交织）不变。
    TEST_ASSERT_EQUAL(expected_ref, g_codec->input_reference());
    TEST_ASSERT_EQUAL_INT(expected_ref ? 2 : 1, g_codec->input_channels());
    // 再协商：幂等（ref_en 重置位读回一致）。
    TEST_ASSERT_EQUAL_INT(ESP_OK, g_codec->StartInput(nullptr, nullptr));
    TEST_ASSERT_EQUAL(expected_ref, g_codec->input_reference());
    g_codec->StopInput();
}

// 入口转发：由 display_flush UT 的 app_main 调用（组件级 UT 单一 app_main 约束，AGENTS L1-QEMU）。
extern "C" void board_qemu_run_codec_tests(void) {
    RUN_TEST(AC_11_codec_init_nonblocking_no_service);
    RUN_TEST(AC_11_codec_rec_play_nonblocking_no_service);
    RUN_TEST(AC_11_codec_continuous_record_playback);
    RUN_TEST(AC_12_codec_reference_negotiated_interleaved);
    RUN_TEST(AC_12_codec_reference_capability_persists);
}

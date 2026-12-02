// test_file_backend.cc — framework storage file 后端 host 单元测试（2026-10-25）。
//
// 背景（移动端睡眠播放重启复盘的 host 侧回归锁）：
//   FileBackend 原为进程单例且仅一个 fp_：两个逻辑流交错 Open/Read/Close 时后一个
//   Open 覆盖 fp_（前句柄丢失 / 读到别人数据 / 提前 fclose ⇒ UAF）。现每次 Open
//   返回独立 FileHandle（RAII），并在方法内持 littlefs 全局文件互斥。
//   host 侧用真实 stdio 文件即可确定性地验证这套语义（littlefs 挂载与真机路径属
//   QEMU 目标端 UT 职责，见 main/test/test_sleep_dial_qemu.cc）。
//
// 覆盖：正向读写/定位/关闭、打开失败语义、句柄隔离（两流交错不串数据）、
//       移动语义（不 double close）、Remove/Exists、双线程并发压力。
// 跑法：见同目录 CMakeLists.txt（cmake + ctest，无需 IDF 环境）。

#include "unity.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "file_backend.h"   // framework::storage::FileBackend / FileHandle / ScopedFileLock

namespace {

const char* kDir = "/tmp/fb_ut";

void make_file(const std::string& path, const void* data, size_t n) {
    FILE* f = fopen(path.c_str(), "wb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, path.c_str());
    TEST_ASSERT_EQUAL(n, fwrite(data, 1, n, f));
    fclose(f);
}

}  // namespace

extern "C" void setUp(void) {
    TEST_ASSERT_EQUAL(0, system("rm -rf /tmp/fb_ut && mkdir -p /tmp/fb_ut"));
}

extern "C" void tearDown(void) {
    TEST_ASSERT_EQUAL(0, system("rm -rf /tmp/fb_ut"));
}

// ── ① 正向：Open(写) → Write → Close → 重开(读) → Read → Seek → Read ──────────
extern "C" void file_handle_open_write_read_seek(void) {
    const std::string path = std::string(kDir) + "/basic.bin";
    const char payload[] = "0123456789ABCDEF";  // 17 字节（含结尾 \0）

    framework::storage::FileBackend fb;
    {
        auto w = fb.Open(path.c_str(), "wb");
        TEST_ASSERT_TRUE_MESSAGE(w.valid(), "创建文件失败");
        TEST_ASSERT_EQUAL(ESP_OK, w.Write(payload, sizeof(payload)));
        TEST_ASSERT_EQUAL(ESP_OK, w.Close());
        TEST_ASSERT_FALSE(w.valid());   // Close 后句柄失效
        w.Close();                      // 幂等：重复 Close 不崩
    }

    auto r = fb.Open(path.c_str(), "rb");
    TEST_ASSERT_TRUE_MESSAGE(r.valid(), "重新打开失败");
    uint8_t buf[32] = {0};
    size_t n = 0;
    TEST_ASSERT_EQUAL(ESP_OK, r.Read(buf, 8, &n));
    TEST_ASSERT_EQUAL(8, n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, buf, 8);

    // Seek 回起点再读
    TEST_ASSERT_EQUAL(ESP_OK, r.Seek(0, SEEK_SET));
    memset(buf, 0, sizeof(buf));
    TEST_ASSERT_EQUAL(ESP_OK, r.Read(buf, sizeof(payload), &n));
    TEST_ASSERT_EQUAL(sizeof(payload), n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, buf, sizeof(payload));

    // 越过 EOF：短读返回 ESP_OK + *read < len（stdio fread 语义）
    TEST_ASSERT_EQUAL(ESP_OK, r.Seek(0, SEEK_END));
    TEST_ASSERT_EQUAL(ESP_OK, r.Read(buf, 8, &n));
    TEST_ASSERT_EQUAL(0, n);

    // 失效句柄操作返回 ESP_FAIL（不崩）
    r.Close();
    TEST_ASSERT_EQUAL(ESP_FAIL, r.Read(buf, 1, &n));
}

// ── ② 打开失败语义：不存在文件 → 空句柄；且不影响已打开的其他句柄 ─────────────
// （旧单例缺陷的 host 侧确定性复现：Open 失败曾把共享 fp_ 清空，拖垮在用它流。）
extern "C" void open_failure_returns_invalid_handle_only(void) {
    const std::string good = std::string(kDir) + "/good.bin";
    const char payload[] = "GOODDATA";
    make_file(good, payload, sizeof(payload));

    framework::storage::FileBackend fb;
    auto a = fb.Open(good.c_str(), "rb");
    TEST_ASSERT_TRUE(a.valid());

    // 打开不存在文件：仅本次失败（空句柄），不动流 A
    auto bad = fb.Open((std::string(kDir) + "/nope.bin").c_str(), "rb");
    TEST_ASSERT_FALSE_MESSAGE(bad.valid(), "不存在文件应返回空句柄");
    uint8_t tmp[4] = {0};
    size_t nb = 0;
    TEST_ASSERT_EQUAL(ESP_FAIL, bad.Read(tmp, sizeof(tmp), &nb));   // 空句柄读直接失败

    // 流 A 仍可正常读（旧缺陷下这里会拿到失败/空数据）
    uint8_t buf[16] = {0};
    size_t n = 0;
    TEST_ASSERT_EQUAL(ESP_OK, a.Read(buf, sizeof(payload), &n));
    TEST_ASSERT_EQUAL(sizeof(payload), n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, buf, sizeof(payload));
}

// ── ③ 句柄隔离：两流交错读不同文件，各自数据不串 ───────────────────────────────
// 旧单例语义下：流 B 的 Open 覆盖 fp_ ⇒ 流 A 读到流 B 的数据（确定性 FAIL）。
extern "C" void two_open_handles_do_not_interfere(void) {
    const std::string p1 = std::string(kDir) + "/stream_a.bin";
    const std::string p2 = std::string(kDir) + "/stream_b.bin";
    const char d1[] = "AAAAAAAAAAAAAAAA";  // 17B
    const char d2[] = "BBBBBBBBBBBBBBBB";  // 17B
    make_file(p1, d1, sizeof(d1));
    make_file(p2, d2, sizeof(d2));

    framework::storage::FileBackend fb;
    auto a = fb.Open(p1.c_str(), "rb");
    auto b = fb.Open(p2.c_str(), "rb");
    TEST_ASSERT_TRUE(a.valid());
    TEST_ASSERT_TRUE(b.valid());

    // 交错读：A 读 8 → B 读 8 → A 读 8 → B 读 8，各自内容必须自洽
    uint8_t ba[32] = {0};
    uint8_t bb[32] = {0};
    size_t na = 0;
    size_t nb = 0;
    TEST_ASSERT_EQUAL(ESP_OK, a.Read(ba, 8, &na));
    TEST_ASSERT_EQUAL(8, na);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(d1, ba, 8);
    TEST_ASSERT_EQUAL(ESP_OK, b.Read(bb, 8, &nb));
    TEST_ASSERT_EQUAL(8, nb);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(d2, bb, 8);
    TEST_ASSERT_EQUAL(ESP_OK, a.Read(ba + 8, 8, &na));
    TEST_ASSERT_EQUAL(8, na);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(d1 + 8, ba + 8, 8);
    TEST_ASSERT_EQUAL(ESP_OK, b.Read(bb + 8, 8, &nb));
    TEST_ASSERT_EQUAL(8, nb);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(d2 + 8, bb + 8, 8);

    // A 先关闭不波及 B
    a.Close();
    TEST_ASSERT_EQUAL(ESP_OK, b.Read(bb + 16, 1, &nb));
    TEST_ASSERT_EQUAL(1, nb);
    TEST_ASSERT_EQUAL(d2[16], bb[16]);
}

// ── ④ 移动语义：移动后原句柄失效、目标接管；不 double close ───────────────────
extern "C" void file_handle_move_transfers_ownership(void) {
    const std::string path = std::string(kDir) + "/move.bin";
    const char payload[] = "MOVEDATA";
    make_file(path, payload, sizeof(payload));

    framework::storage::FileBackend fb;
    auto a = fb.Open(path.c_str(), "rb");
    TEST_ASSERT_TRUE(a.valid());

    framework::storage::FileHandle b = std::move(a);   // 移动构造
    TEST_ASSERT_FALSE_MESSAGE(a.valid(), "移动后原句柄应失效");
    TEST_ASSERT_TRUE(b.valid());

    framework::storage::FileHandle c;
    c = std::move(b);                                   // 移动赋值
    TEST_ASSERT_FALSE(b.valid());
    TEST_ASSERT_TRUE(c.valid());

    uint8_t buf[16] = {0};
    size_t n = 0;
    TEST_ASSERT_EQUAL(ESP_OK, c.Read(buf, sizeof(payload), &n));
    TEST_ASSERT_EQUAL(sizeof(payload), n);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, buf, sizeof(payload));
    // c 析构自动关闭（无 double close 崩溃即通过）
}

// ── ⑤ Remove / Exists 语义 ─────────────────────────────────────────────────────
extern "C" void remove_and_exists(void) {
    const std::string path = std::string(kDir) + "/rm.bin";
    const char payload[] = "x";
    make_file(path, payload, sizeof(payload));

    framework::storage::FileBackend fb;
    bool exists = false;
    TEST_ASSERT_EQUAL(ESP_OK, fb.Exists(path.c_str(), &exists));
    TEST_ASSERT_TRUE(exists);

    TEST_ASSERT_EQUAL(ESP_OK, fb.Remove(path.c_str()));
    TEST_ASSERT_EQUAL(ESP_OK, fb.Exists(path.c_str(), &exists));
    TEST_ASSERT_FALSE(exists);

    // 删不存在文件：返回 ESP_FAIL（remove 语义），不崩
    TEST_ASSERT_EQUAL(ESP_FAIL, fb.Remove(path.c_str()));
}

// ── ⑥ 双线程并发压力：各持锁路径高频 Open/Read/Close，数据必须零差错 ───────────
// 模拟生产并发面（SleepDial::ReadAsset 与其他文件流）。FileHandle 方法内部持锁
// ⇒ 每条流读数自洽；若锁失效/句柄串流，差错计数 > 0 即 FAIL。
extern "C" void concurrent_streams_keep_data_intact(void) {
    const int kStreams = 4;
    const int kRounds = 300;
    std::vector<std::string> paths;
    std::vector<std::string> datas;
    for (int i = 0; i < kStreams; ++i) {
        const std::string p = std::string(kDir) + "/conc_" + std::to_string(i) + ".bin";
        std::string d;
        for (int j = 0; j < 64; ++j) d.push_back(static_cast<char>('a' + i));
        make_file(p, d.data(), d.size());
        paths.push_back(p);
        datas.push_back(d);
    }

    std::atomic<int> errors{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < kStreams; ++i) {
        threads.emplace_back([&, i] {
            framework::storage::FileBackend fb;
            for (int r = 0; r < kRounds; ++r) {
                auto h = fb.Open(paths[i].c_str(), "rb");
                if (!h.valid()) {
                    ++errors;
                    continue;
                }
                uint8_t buf[64] = {0};
                size_t n = 0;
                if (h.Read(buf, datas[i].size(), &n) != ESP_OK || n != datas[i].size() ||
                    memcmp(buf, datas[i].data(), n) != 0) {
                    ++errors;
                }
                h.Close();
            }
        });
    }
    for (auto& t : threads) t.join();
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, errors.load(),
                                  "并发流读数差错（句柄串流或锁失效）");
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(file_handle_open_write_read_seek);
    RUN_TEST(open_failure_returns_invalid_handle_only);
    RUN_TEST(two_open_handles_do_not_interfere);
    RUN_TEST(file_handle_move_transfers_ownership);
    RUN_TEST(remove_and_exists);
    RUN_TEST(concurrent_streams_keep_data_intact);
    return UNITY_END();
}

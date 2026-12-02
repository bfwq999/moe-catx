// test_server_emotion_retired.cc — AC-110 / DEC-2（T38-11）：server_emotion_map 硬编码映射表退役守护。
//
// 本文件由 test_server_emotion_map.cc 改写（原「服务端情绪名 → 主题表情名」23 名映射表及其
// 单测一并退役）：PushServerEmotion 语义换代为**直连直播**——emote/llm 携带的 emotion 字段
// 即当前主题的表情形象名（服务端已完成「符号→表情卡→形象」全部解析），设备不做任何跨语义
// 映射；主题未声明该名 → 忽略不兜底（服务端下发应可信，未知即协议不同步）。
//
// 三重守护（对应 specs AC-110）：
//   AC110_1 头文件已删除（文件系统断言：main/digital_human/include/server_emotion_map.h 不存在）；
//   AC110_2 main/ 源码零残留（递归扫描退役标识符，排除测试目录自身）；
//   AC110_3 下行未声明形象名 → 引擎拒绝：不崩溃、无表情切换（沿既有 downlink 测试可观测
//           口径：真实主题 + rig_rule_play，与 PlayByName 同源）。

#define UNITY_INCLUDE_DOUBLE

#include "unity.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "rig/rig_pack.h"
#include "rig/rig_rule.h"
#include "rig/rig_types.h"

#ifndef kThemeBin
#define kThemeBin DH_THEME_BIN
#endif

void setUp(void) {}
void tearDown(void) {}

// ── AC110_1：头文件已删除（文件系统断言）─────────────────────────────────
// DH_MAIN_DIR 由 CMakeLists 注入工程根 main/ 绝对路径（ctest 工作目录是 build 目录）。
static void test_AC110_1_header_file_absent(void) {
    const std::string path =
        std::string(DH_MAIN_DIR) + "/digital_human/include/server_emotion_map.h";
    TEST_ASSERT_EQUAL_MESSAGE(-1, access(path.c_str(), F_OK),
                              "server_emotion_map.h 已退役（DEC-2），不得重新出现");
}

// ── AC110_2：main/ 源码零残留（递归扫描退役标识符）───────────────────────
namespace {

// 递归收集 dir 下源码文本文件（排除名为 test/tests 的目录——守护测试自身不在 main/ 下，
// 此为双保险；二进制资产按扩展名过滤，不参与文本扫描）。
void collect_source_files(const std::string& dir, std::vector<std::string>* out) {
    DIR* d = opendir(dir.c_str());
    if (d == nullptr) return;
    struct dirent* e = nullptr;
    while ((e = readdir(d)) != nullptr) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        const std::string full = dir + "/" + name;
        struct stat st {};
        if (stat(full.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (name == "test" || name == "tests") continue;  // 排除测试目录自身
            collect_source_files(full, out);
            continue;
        }
        if (!S_ISREG(st.st_mode)) continue;
        static const char* const kTextExts[] = {".h", ".hh", ".hpp", ".c",  ".cc", ".cpp",
                                                ".py", ".cmake", ".txt", ".json", ".csv"};
        bool text = false;
        for (const char* ext : kTextExts) {
            const size_t n = name.size();
            const size_t m = strlen(ext);
            if (n >= m && name.compare(n - m, m, ext) == 0) {
                text = true;
                break;
            }
        }
        if (!text) {
            text = (name.rfind("CMakeLists", 0) == 0 || name.rfind("Kconfig", 0) == 0);
        }
        if (text) out->push_back(full);
    }
    closedir(d);
}

// 文件文本是否含任一退役标识符；命中时给出「路径:行内容」便于定位。
bool contains_retired_identifier(const std::string& path, std::string* first_hit) {
    static const char* const kRetired[] = {
        "server_emotion_map",     // 表名 / 头名 / 头文件引用
        "server_emotion_resolve", // 解析函数
        "server_emotion_name",    // 比较函数
        "kServerEmotion",         // kServerEmotionMap / kServerEmotionMapLen（驼峰常量）
        "ServerEmotionEntry",     // 条目结构体
    };  // 注意：不得用裸 "ServerEmotion"——会误命中保留 API PushServerEmotion。
    FILE* f = fopen(path.c_str(), "rb");
    if (f == nullptr) return false;
    std::string content;
    char buf[4096];
    size_t n = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) content.append(buf, n);
    fclose(f);
    for (const char* ident : kRetired) {
        const size_t pos = content.find(ident);
        if (pos == std::string::npos) continue;
        size_t line_start = content.rfind('\n', pos);
        line_start = (line_start == std::string::npos) ? 0 : line_start + 1;
        size_t line_end = content.find('\n', pos);
        if (line_end == std::string::npos) line_end = content.size();
        *first_hit = path + ":" + content.substr(line_start, line_end - line_start);
        return true;
    }
    return false;
}

}  // namespace

static void test_AC110_2_source_scan_zero_hits(void) {
    std::vector<std::string> files;
    collect_source_files(DH_MAIN_DIR, &files);
    TEST_ASSERT_TRUE_MESSAGE(files.size() > 0, "main/ 源码扫描应收集到文件（目录非空）");
    for (const std::string& path : files) {
        std::string hit;
        if (contains_retired_identifier(path, &hit)) {
            TEST_FAIL_MESSAGE(hit.c_str());  // 退役标识符残留：列出「路径:行内容」
        }
    }
    TEST_PASS();
}

// ── AC110_3：下行未声明形象名 → 忽略不兜底（不崩溃、无表情切换）──────────
// 可观测口径沿既有 downlink 用例：真实主题 + rig_rule_play（PlayByName 底层入口）。
// PushServerEmotion 直传形象名后，未声明名到达引擎必被拒绝——拒绝路径不得改动任何参数。
namespace {

uint8_t* read_all(const char* path, size_t* out_size) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* buf = static_cast<uint8_t*>(malloc(static_cast<size_t>(n)));
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, static_cast<size_t>(n), f) != static_cast<size_t>(n)) {
        free(buf);
        fclose(f);
        return nullptr;
    }
    fclose(f);
    *out_size = static_cast<size_t>(n);
    return buf;
}

RigTheme* load(const char* path) {
    size_t size = 0;
    uint8_t* buf = read_all(path, &size);
    if (!buf) return nullptr;
    char err[192] = {0};
    RigTheme* t = nullptr;
    if (rig_pack_load(buf, size, &t, err, sizeof(err)) != RIG_OK) {
        printf("  主题加载失败：%s\n", err);
        free(buf);
        return nullptr;
    }
    free(buf);
    return t;
}

}  // namespace

static void test_AC110_3_downlink_unknown_expression_ignored(void) {
    RigTheme* t = load(kThemeBin);
    TEST_ASSERT_NOT_NULL(t);
    if (!t) return;
    RigRule* r = rig_rule_new(t);
    TEST_ASSERT_NOT_NULL(r);
    if (!r) { rig_theme_free(t); return; }

    // 未声明名（含退役前服务端 23 名小写风格样例）：引擎拒绝，参数快照不变（无表情切换）。
    const char* undeclared[] = {"NO_SUCH_EXPRESSION", "smile", "crying",
                                "angry", "neutral", "wink"};
    const int nparams = (t->param_count < 64) ? t->param_count : 64;
    for (const char* name : undeclared) {
        double snap[64];
        for (int i = 0; i < nparams; ++i) snap[i] = rig_rule_get_index(r, i);
        TEST_ASSERT_FALSE_MESSAGE(rig_rule_play(r, name, nullptr), name);
        for (int i = 0; i < nparams; ++i) {
            TEST_ASSERT_EQUAL_DOUBLE_MESSAGE(snap[i], rig_rule_get_index(r, i), name);
        }
    }
    // 规则未被污染：已声明形象名随后可正常播放（无崩溃）。
    TEST_ASSERT_TRUE_MESSAGE(rig_rule_play(r, "HAPPY", nullptr), "拒绝路径不得污染规则状态");

    rig_rule_free(r);
    rig_theme_free(t);
}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_AC110_1_header_file_absent);
    RUN_TEST(test_AC110_2_source_scan_zero_hits);
    RUN_TEST(test_AC110_3_downlink_unknown_expression_ignored);
    return UNITY_END();
}

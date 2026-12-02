// 打包产物契约往返（IT-7 / UT-40，T-25）：**消费者**侧校验。
//
// 输入：由 `gen_pack_fixture.py`（调用真实生产者 `build_clock_theme.pack_container`）
//       产出的 CLKP 容器文件路径（argv[1]）。
// 校验：用设备侧**真实解析器** `clock_container.h` 逐字段核对——magic / 版本 / 设计基准 /
//       保留位（days 已移除）/ 条目表边界 / 4 字节对齐 / 整包 CRC / 每条目 CRC /
//       必需条目齐备（layout + bg + anim，条目名无星期下标）。
//
// 不用 Unity 的 RUN_TEST 形态：本用例是「读文件 → 断言 → 退出码」的工具式集成测试，
// 由 ctest 串联（先 python 产出、再本程序消费），任一侧失败即 ctest 判定失败。

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "clock_container.h"

using app::clock::Crc32;
using app::clock::Entry;
using app::clock::FindEntry;
using app::clock::Header;
using app::clock::kEntrySize;
using app::clock::kHeaderSize;
using app::clock::kVersion;
using app::clock::ParseEntryTable;
using app::clock::ParseHeader;

namespace {

int g_failed = 0;

void Check(bool ok, const char* what) {
    if (!ok) {
        ++g_failed;
        printf("FAIL  %s\n", what);
    } else {
        printf("PASS  %s\n", what);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        printf("usage: %s <container.bin>\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "rb");
    if (f == nullptr) {
        printf("FAIL  无法打开容器文件：%s\n", argv[1]);
        return 1;
    }
    fseek(f, 0, SEEK_END);
    const long file_size = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> blob(static_cast<size_t>(file_size));
    const size_t got = fread(blob.data(), 1, blob.size(), f);
    fclose(f);
    if (got != blob.size()) {
        printf("FAIL  读取容器不完整\n");
        return 1;
    }

    // ① 头（含 magic / 版本 / 头校验 / 条目表范围）
    Header h;
    Check(ParseHeader(blob.data(), blob.size(), &h), "头解析通过（magic + 头 CRC + 范围）");
    if (g_failed > 0) {
        return 1;
    }
    Check(h.version == kVersion, "容器版本为 1");
    Check(h.design_size == 360, "设计基准为 360");
    Check(blob[12] == 0 && blob[13] == 0 && blob[14] == 0 && blob[15] == 0,
          "偏移 12 的 4 字节为保留位（days 字段已移除）");
    Check(static_cast<long>(h.total_size) == file_size, "声明长度与实际文件长度一致");

    // ② 条目表
    std::vector<Entry> table(h.entry_count);
    Check(ParseEntryTable(blob.data(), blob.size(), h, table.data(), h.entry_count),
          "条目表无越界（offset + size 不超 total_size、4 字节对齐）");
    if (g_failed > 0) {
        return 1;
    }

    // ③ 整包 CRC（header 之后的全部字节）
    Check(Crc32(blob.data() + kHeaderSize, blob.size() - kHeaderSize) == h.total_crc32,
          "整包 CRC 与实际字节一致");

    // ④ 每条目 CRC 与实际载荷一致
    bool all_crc_ok = true;
    for (uint16_t i = 0; i < h.entry_count; ++i) {
        const Entry& e = table[i];
        if (Crc32(blob.data() + e.offset, e.size) != e.crc32) {
            all_crc_ok = false;
            printf("      条目 %s CRC 不符\n", e.name);
        }
    }
    Check(all_crc_ok, "每条目 CRC 与实际载荷一致");

    // ⑤ 必需条目齐备（DEC-8 / DEC-10：单条 bg、单条 anim，无星期下标）
    const Entry* layout = FindEntry(table.data(), h.entry_count, "layout");
    const Entry* bg = FindEntry(table.data(), h.entry_count, "bg");
    const Entry* anim = FindEntry(table.data(), h.entry_count, "anim");
    Check(layout != nullptr, "layout 条目存在（装载必需）");
    Check(bg != nullptr, "bg 条目存在（单张固定底图，无星期下标）");
    Check(anim != nullptr, "anim 条目存在（单条动态描述）");
    Check(FindEntry(table.data(), h.entry_count, "bg/1") == nullptr, "不存在带星期下标的 bg/1");
    Check(FindEntry(table.data(), h.entry_count, "anim/1") == nullptr, "不存在带星期下标的 anim/1");

    // ⑥ layout 载荷是合法的顶层布局 JSON（顶层 time / date / weekday / tint）
    if (layout != nullptr) {
        const char* json = reinterpret_cast<const char*>(blob.data() + layout->offset);
        Check(strstr(json, "\"time\"") != nullptr && strstr(json, "\"date\"") != nullptr &&
                  strstr(json, "\"weekday\"") != nullptr && strstr(json, "\"tint\"") != nullptr,
              "layout 含顶层 time / date / weekday / tint");
        Check(strstr(json, "\"days\"") == nullptr, "layout 不再含 days 数组");
    }

    printf("%s：失败项 %d\n", (g_failed == 0) ? "全部通过" : "存在失败", g_failed);
    return (g_failed == 0) ? 0 : 1;
}

// test/sleep/test_sleep_theme_download.cc — 主题资源运行期下载的纯逻辑 host 单测（T-22）。
//
// 覆盖 F-1 AC-9（主题包由服务端下发、设备运行期下载后动态可用）与
// F-1 AC-11（无主题资源时退化为纯时钟呈现 —— 本文件覆盖其前置判定）：
//   · 备用槽选择：双槽 0/1 交替
//   · 底图校验：JPEG 头解析出 360×360（严格尺寸，data-model §5.2）
//   · 动画资源校验：SFXZ 头合法
//   · 色度采样判定（4:4:4 vs 4:2:0）
// 注（20261105 纠正）：下载基址不再由编译期 CONFIG_OTA_URL 推导，一律由睡眠下发 URL 权威给出
// （self.sleep.start 随调 theme_pack_url / 服务端推送完整直链），设备零拼装；故原 OTA 基址推导 /
// 容器直链拼装 / 清单地址拼装相关单测已随实现移除。

#include "sleep_theme_pack.h"
#include "sleep_themes.h"

#include <cstring>
#include <string>
#include <vector>

#include "unity.h"

namespace {

using app::ParseJpegInfo;
using app::ParseJpegSize;
using app::SleepThemeRegistry;
using app::StandbySlot;
using app::ValidateSfxzHeader;

// 构造最小 JPEG 头：SOI + APP0(16B) + SOF0(17B)；sampling 为各分量采样因子（0x11=4:4:4）
std::vector<uint8_t> MakeJpegHeader(uint8_t sof_marker, int width, int height,
                                   uint8_t sampling = 0x11) {
  std::vector<uint8_t> d;
  d.push_back(0xFF);
  d.push_back(0xD8);  // SOI
  // APP0 段：FF E0 + len=0x0010 + 14 字节负载
  d.push_back(0xFF);
  d.push_back(0xE0);
  d.push_back(0x00);
  d.push_back(0x10);
  for (int i = 0; i < 14; ++i) {
    d.push_back(0x00);
  }
  // SOF 段：FF Cx + len=0x0011 + 精度 + 高(2) + 宽(2) + 分量数(1) + 分量(3×3)
  d.push_back(0xFF);
  d.push_back(sof_marker);
  d.push_back(0x00);
  d.push_back(0x11);
  d.push_back(0x08);  // 精度
  d.push_back(static_cast<uint8_t>((height >> 8) & 0xFF));
  d.push_back(static_cast<uint8_t>(height & 0xFF));
  d.push_back(static_cast<uint8_t>((width >> 8) & 0xFF));
  d.push_back(static_cast<uint8_t>(width & 0xFF));
  d.push_back(0x03);
  for (int k = 0; k < 3; ++k) {
    d.push_back(static_cast<uint8_t>(k + 1));  // 分量 id
    d.push_back(sampling);                    // 采样因子
    d.push_back(0x00);                        // 量化表
  }
  return d;
}

}  // namespace

void setUp(void) {}
void tearDown(void) {}

// AC-9：备用槽选择（双槽交替；非法活动槽归一到 0）
static void test_ac9_standby_slot(void) {
  TEST_ASSERT_EQUAL_INT(1, StandbySlot(0));
  TEST_ASSERT_EQUAL_INT(0, StandbySlot(1));
  TEST_ASSERT_EQUAL_INT(1, StandbySlot(7));
}

// AC-9：底图尺寸校验（严格 360×360）
static void test_ac9_jpeg_size_parsing(void) {
  int w = 0;
  int h = 0;
  const std::vector<uint8_t> ok = MakeJpegHeader(0xC0, 360, 360);
  TEST_ASSERT_TRUE(ParseJpegSize(ok.data(), ok.size(), &w, &h));
  TEST_ASSERT_EQUAL_INT(360, w);
  TEST_ASSERT_EQUAL_INT(360, h);

  // 尺寸不符 → 解析出真实值（调用方据此拒收）
  const std::vector<uint8_t> bad = MakeJpegHeader(0xC0, 320, 240);
  TEST_ASSERT_TRUE(ParseJpegSize(bad.data(), bad.size(), &w, &h));
  TEST_ASSERT_EQUAL_INT(320, w);
  TEST_ASSERT_EQUAL_INT(240, h);

  // progressive（SOF2）同样可解析
  const std::vector<uint8_t> prog = MakeJpegHeader(0xC2, 360, 360);
  TEST_ASSERT_TRUE(ParseJpegSize(prog.data(), prog.size(), &w, &h));
  TEST_ASSERT_EQUAL_INT(360, w);

  // 非 JPEG / 截断 / 空指针 → 失败
  const uint8_t raw[4] = {0x00, 0x01, 0x02, 0x03};
  TEST_ASSERT_FALSE(ParseJpegSize(raw, sizeof(raw), &w, &h));
  TEST_ASSERT_FALSE(ParseJpegSize(nullptr, 0, &w, &h));
  const std::vector<uint8_t> truncated = MakeJpegHeader(0xC0, 360, 360);
  TEST_ASSERT_FALSE(ParseJpegSize(truncated.data(), 6, &w, &h));
}

// AC-9：动画资源头校验（SFXZ magic + 解压后长度）
static void test_ac9_sfxz_header_validation(void) {
  uint8_t buf[16] = {0};
  std::memcpy(buf, "SFXZ", 4);
  buf[4] = 0x34;  // raw = 0x1234（小端）
  buf[5] = 0x12;
  buf[6] = 0x00;
  buf[7] = 0x00;
  uint32_t raw = 0;
  TEST_ASSERT_TRUE(ValidateSfxzHeader(buf, sizeof(buf), &raw));
  TEST_ASSERT_EQUAL_UINT32(0x1234, raw);

  // magic 不符 / 长度不足 → 失败
  uint8_t bad[16] = {0};
  std::memcpy(bad, "SFXA", 4);
  TEST_ASSERT_FALSE(ValidateSfxzHeader(bad, sizeof(bad), &raw));
  TEST_ASSERT_FALSE(ValidateSfxzHeader(buf, 4, &raw));
  TEST_ASSERT_FALSE(ValidateSfxzHeader(nullptr, 0, &raw));
}

// AC-9：色度采样判定（设备端解码器只接受 4:4:4；4:2:0 底图解析失败、宽高读出 0×0，
// 属「下载成功但呈现不出图」的隐性损坏 → 下载校验须一并核对）
static void test_ac9_jpeg_subsampling_detection(void) {
  app::JpegInfo info;
  const std::vector<uint8_t> s444 = MakeJpegHeader(0xC0, 360, 360, 0x11);
  TEST_ASSERT_TRUE(ParseJpegInfo(s444.data(), s444.size(), &info));
  TEST_ASSERT_EQUAL_INT(360, info.width);
  TEST_ASSERT_EQUAL_INT(360, info.height);
  TEST_ASSERT_TRUE_MESSAGE(info.is_444, "1×1 采样应判定为 4:4:4");

  const std::vector<uint8_t> s420 = MakeJpegHeader(0xC0, 360, 360, 0x12);
  TEST_ASSERT_TRUE(ParseJpegInfo(s420.data(), s420.size(), &info));
  TEST_ASSERT_FALSE_MESSAGE(info.is_444, "1×2 采样（4:2:0）不应判定为 4:4:4");
}

int main(int, char** argv) {
  UNITY_BEGIN();
  RUN_TEST(test_ac9_standby_slot);
  RUN_TEST(test_ac9_jpeg_size_parsing);
  RUN_TEST(test_ac9_jpeg_subsampling_detection);
  RUN_TEST(test_ac9_sfxz_header_validation);
  return UNITY_END();
}

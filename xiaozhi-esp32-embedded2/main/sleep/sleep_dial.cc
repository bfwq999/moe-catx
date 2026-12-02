// 睡眠表盘管理器实现（sleep 组件 T-7）。
//
// 资源流：assets 分区活动槽 → FileBackend 读入内存 → JPEG 解码（esp_new_jpeg）/
// SFXZ 解压（ROM tinfl）→ 引擎 sfx_render 合成 → 时间文字叠加 → BlitStrip 条带 +
// FlushFrameRect 局部送显（PushInFlight 避让）。
//
// 生命周期：Init 分配双缓冲并起常驻渲染任务；Show/Hide 控制可见性；Stop 仅令其
// 休眠（进程生命周期内缓冲常驻 PSRAM，与「资源常驻」基线一致，避免任务自删竞态）。

#include "sleep_dial.h"

#include <cstring>

#include "display_font.h"  // SetFontSize / blit_glyph / FontAscent（框架字体引擎）
#include "dh_stage_layout.h"  // dh_stage_rect（360×360 画布居中到面板的通用布局，与数字人同源）
#include "esp_heap_caps.h"
#include "esp_jpeg_dec.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "storage.h"  // framework::storage::Storage（REQ-38）
#include "task_launcher.h"  // 统一任务创建门面（F-9：sleep_fx 经 Launch，kInternalFirst 原值平移）

extern "C" {
#include "miniz.h"  // ROM tinfl：解压 .fxz（zlib 流）
}

namespace app {
namespace {

constexpr const char* kTag = "SleepDial";
constexpr size_t kFrameBytes = (size_t)SFX_W * SFX_H * sizeof(uint16_t);
// 时间文字带（F-1 AC-8：顶部居中留白区，20261202_sleep-dial-top-band 自底部 292~340 上移——
// PAOPAO SleepOS 场景底图顶部为暗色留白、底部为猫与桌面主体，顶部带白字可读且避开画面主体；
// 取值见 plan/embedded2-api §2.7）
constexpr int kClockBandY0 = 10;
constexpr int kClockBandY1 = 58;
constexpr int kClockFontPx = 32;
constexpr size_t kReadChunk = 4096;

// 引擎内置场景描述（T-21 前：新主题 id 无描述时退化为静态底图）。
const sfx_scene_t* SceneFx(const std::string& scene) {
  if (scene == "fireplace") return sfx_scene_fireplace();
  if (scene == "ocean") return sfx_scene_ocean();
  if (scene == "purr") return sfx_scene_purr();
  if (scene == "cafe") return sfx_scene_cafe();
  if (scene == "forest") return sfx_scene_forest();
  if (scene == "rain") return sfx_scene_rain();
  return nullptr;
}

}  // namespace

SleepDial& SleepDial::GetInstance() {
  static SleepDial instance;
  return instance;
}

bool SleepDial::Init(framework::DisplayDevice* display) {
  if (display == nullptr) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  display_ = display;
  if (base_ == nullptr) {
    // 16 字节对齐：JPEG 解码器输出缓冲要求（参考工程 sleep_dial.cc:74）
    base_ = (uint16_t*)heap_caps_aligned_alloc(16, kFrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    fb_ = (uint16_t*)heap_caps_aligned_alloc(16, kFrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (base_ == nullptr || fb_ == nullptr) {
      ESP_LOGE(kTag, "双缓冲分配失败（PSRAM 不足）");
      base_ = fb_ = nullptr;
      return false;
    }
    memset(base_, 0, kFrameBytes);
    memset(fb_, 0, kFrameBytes);
    sfx_init(&fx_, nullptr, nullptr);
  }
  if (task_ == nullptr) {
    // 任务模型见 plan/embedded2-api §2.6：prio 2 / core 0 / 栈 8192
    // sleep_fx 经统一门面 Launch（kInternalFirst），原值平移（8192/优先级2/绑核0，F-9）
    framework::task::TaskSpec sleep_fx_spec{"sleep_fx", 8192, 2, 0,
        framework::task::TaskDomain::kInternalFirst, framework::task::TaskCriticality::kOptional};
    if (!framework::task::Launch(sleep_fx_spec, TaskEntry, this, &task_)) {
      ESP_LOGE(kTag, "渲染任务创建失败");
      task_ = nullptr;
      return false;
    }
  }
  return true;
}

void SleepDial::Stop() {
  // 仅令其休眠并交还屏幕，不删任务/不释放缓冲（常驻 PSRAM，避免自删竞态）
  std::lock_guard<std::mutex> lock(mutex_);
  visible_ = false;
  animating_ = false;
  clock_only_ = false;  // 收摊后下次 Show 须重新尝试主题资源，不再沿用兜底态
  scene_def_.Reset();  // 释放包内场景定义占用的内存
  if (task_ != nullptr) {
    xTaskNotifyGive(task_);
  }
}

bool SleepDial::ReadAsset(const std::string& path, std::vector<uint8_t>* out) {
  // FileHandle 独立句柄（2026-10-25）：不再经单例 FileBackend 的共享 fp_，与其他
  // 文件流并发时互不覆盖；句柄操作内部自持 littlefs 全局文件互斥。
  auto file = framework::storage::Storage::file().Open(path.c_str(), "rb");
  if (!file.valid()) {
    ESP_LOGW(kTag, "资产不存在: %s", path.c_str());
    return false;
  }
  out->clear();
  uint8_t chunk[kReadChunk];
  while (true) {
    size_t n = 0;
    if (file.Read(chunk, kReadChunk, &n) != ESP_OK) {
      ESP_LOGW(kTag, "资产读取失败: %s", path.c_str());
      return false;  // 句柄析构自动关闭
    }
    if (n == 0) {
      break;  // EOF
    }
    out->insert(out->end(), chunk, chunk + n);
    if (n < kReadChunk) {
      // 短读：再读一次确认 EOF（littlefs 行为稳妥化）
      size_t more = 0;
      if (file.Read(chunk, 1, &more) != ESP_OK || more == 0) {
        break;
      }
      out->push_back(chunk[0]);
    }
  }
  file.Close();
  if (out->empty()) {
    ESP_LOGW(kTag, "资产为空: %s", path.c_str());
    return false;
  }
  return true;
}

bool SleepDial::DecodeScene(int slot, const std::string& scene) {
  const std::string path = "/assets/sleep/" + std::to_string(slot) + "/sleep_" + scene + ".jpg";
  std::vector<uint8_t> jpg;
  if (!ReadAsset(path, &jpg)) {
    return false;
  }
  const int64_t start = esp_timer_get_time();
  jpeg_dec_config_t config = DEFAULT_JPEG_DEC_CONFIG();
  config.output_type = JPEG_PIXEL_FORMAT_RGB565_LE;
  config.rotate = JPEG_ROTATE_0D;
  jpeg_dec_handle_t dec = nullptr;
  if (jpeg_dec_open(&config, &dec) != JPEG_ERR_OK) {
    ESP_LOGE(kTag, "%s 解码器打开失败", path.c_str());
    return false;
  }
  jpeg_dec_io_t io = {};
  io.inbuf = jpg.data();
  io.inbuf_len = (int)jpg.size();
  jpeg_dec_header_info_t info = {};
  bool ok = false;
  int out_len = 0;
  // 尺寸与输出长度须严格匹配（参考工程 sleep_dial.cc:132）
  if (jpeg_dec_parse_header(dec, &io, &info) == JPEG_ERR_OK && info.width == SFX_W &&
      info.height == SFX_H && jpeg_dec_get_outbuf_len(dec, &out_len) == JPEG_ERR_OK &&
      out_len == (int)kFrameBytes) {
    io.outbuf = (uint8_t*)base_;
    ok = jpeg_dec_process(dec, &io) == JPEG_ERR_OK;
  } else {
    ESP_LOGE(kTag, "%s 尺寸异常 %dx%d", path.c_str(), (int)info.width, (int)info.height);
  }
  jpeg_dec_close(dec);
  ESP_LOGI(kTag, "%s 解码 %lu ms（%u B）", path.c_str(),
           (unsigned long)((esp_timer_get_time() - start) / 1000), (unsigned)jpg.size());
  return ok;
}

bool SleepDial::LoadResources(int slot, const std::string& scene) {
  const std::string path = "/assets/sleep/" + std::to_string(slot) + "/sleep_" + scene + ".fxz";
  std::vector<uint8_t> fxz;
  if (!ReadAsset(path, &fxz)) {
    return false;
  }
  // SFXZ：magic(4) + u32 LE 解压后长度 + zlib 流（参考工程 sleep_dial.cc:155）
  if (fxz.size() < 8 || memcmp(fxz.data(), "SFXZ", 4) != 0) {
    ESP_LOGW(kTag, "%s 非 SFXZ 格式", path.c_str());
    return false;
  }
  uint32_t raw = 0;
  for (int i = 0; i < 4; ++i) {
    raw |= (uint32_t)fxz[4 + i] << (8 * i);
  }
  heap_caps_free(res_buf_);
  res_buf_ = nullptr;
  res_buf_ = (uint8_t*)heap_caps_malloc(raw, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (res_buf_ == nullptr) {
    ESP_LOGW(kTag, "%s 资源缓冲分配失败（%u B）", path.c_str(), (unsigned)raw);
    return false;
  }
  // tinfl 解压器走堆（~11KB 不上任务栈，2026-11-22 修复 mcp_worker 栈溢出崩溃）：
  // ROM tinfl_decompress_mem_to_mem 会在调用者栈上构造 tinfl_decompressor
  // （3×哈夫曼表 ≈ 11KB），而 self.sleep.start 工具回调 → Show → LoadResources
  // 在 8KB 栈的 mcp_worker 上执行，实测溢出崩溃。改为堆分配解压器 + 直调 ROM
  // tinfl_decompress（S3 ROM 已导出，IDF esp_rom 自测同款用法），循环语义与
  // mem_to_mem 对齐（输出缓冲起点即 LZ 字典窗口起点）。
  tinfl_decompressor* decomp = (tinfl_decompressor*)heap_caps_malloc(
      sizeof(tinfl_decompressor), MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
  if (decomp == nullptr) {
    decomp = (tinfl_decompressor*)heap_caps_malloc(sizeof(tinfl_decompressor),
                                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  }
  if (decomp == nullptr) {
    ESP_LOGW(kTag, "%s tinfl 解压器堆分配失败", path.c_str());
    return false;
  }
  tinfl_init(decomp);
  const int64_t start = esp_timer_get_time();
  const mz_uint8* in_next = fxz.data() + 8;
  size_t in_left = fxz.size() - 8;
  mz_uint8* out_next = res_buf_;
  size_t out_left = raw;
  tinfl_status status;
  for (;;) {
    size_t in_bytes = in_left;
    size_t out_bytes = out_left;
    status = tinfl_decompress(decomp, in_next, &in_bytes, res_buf_, out_next, &out_bytes,
                              TINFL_FLAG_PARSE_ZLIB_HEADER);
    if (status < 0) {
      break;  // 数据/流校验失败
    }
    in_next += in_bytes;
    in_left -= in_bytes;
    out_next += out_bytes;
    out_left -= out_bytes;
    if (status == TINFL_STATUS_DONE) {
      break;
    }
    // 输入耗尽仍要数据（截断）或输出缓冲用尽未解完（长度不符）：与 mem_to_mem 同判失败
    if (status == TINFL_STATUS_NEEDS_MORE_INPUT ||
        (status == TINFL_STATUS_HAS_MORE_OUTPUT && out_left == 0)) {
      status = TINFL_STATUS_FAILED;
      break;
    }
  }
  heap_caps_free(decomp);
  const size_t out = (status == TINFL_STATUS_DONE) ? raw : TINFL_DECOMPRESS_MEM_TO_MEM_FAILED;
  ESP_LOGI(kTag, "%s 解压 %u -> %u B（%lu ms）", path.c_str(), (unsigned)fxz.size(), (unsigned)out,
           (unsigned long)((esp_timer_get_time() - start) / 1000));
  if (out != raw) {
    return false;
  }
  return sfx_res_parse(&res_, res_buf_, raw) == 0;
}

const sfx_scene_t* SleepDial::LoadSceneDef(int slot, const std::string& scene) {
  // 包内场景定义（主题包容器条目 scene.json，服务端托管）：解析成功则用动态场景
  const std::string path = "/assets/sleep/" + std::to_string(slot) + "/sleep_" + scene + ".scene.json";
  std::vector<uint8_t> raw;
  if (!ReadAsset(path, &raw)) {
    return nullptr;  // 无场景定义 → 调用方回落内置同名场景
  }
  std::string err;
  const std::string json(reinterpret_cast<const char*>(raw.data()), raw.size());
  if (!scene_def_.LoadFromJson(json, &err)) {
    ESP_LOGW(kTag, "%s 场景定义非法（%s）：回落内置场景", path.c_str(), err.c_str());
    return nullptr;
  }
  ESP_LOGI(kTag, "%s 场景定义已载入（数据驱动）", path.c_str());
  return scene_def_.scene();
}

bool SleepDial::Show(int slot, const std::string& scene) {
  if (base_ == nullptr || display_ == nullptr) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  // clock_only_ 亦触发重载：纯时钟兜底期间资源就位后，即便 slot/scene 未变也须重新解码。
  if (!visible_ || scene_ != scene || slot_ != slot || clock_only_) {
    if (!DecodeScene(slot, scene)) {
      return false;  // 保持当前呈现，不崩溃（F-1 AC-5）
    }
    // 场景定义：包内 scene.json 优先（服务端下发，数据驱动）；缺失/非法 → 内置同名场景兜底
    scene_def_.Reset();
    const sfx_scene_t* fx_scene = LoadSceneDef(slot, scene);
    if (fx_scene == nullptr) {
      fx_scene = SceneFx(scene);
    }
    if (fx_scene != nullptr && !LoadResources(slot, scene)) {
      // 资源缺失/损坏：退化为静态底图，不阻断进入（F-1 AC-5）
      ESP_LOGW(kTag, "sleep_%s.fxz 缺失或损坏：以静态底图呈现", scene.c_str());
      fx_scene = nullptr;
    }
    slot_ = slot;
    scene_ = scene;
    sfx_init(&fx_, fx_scene, &res_);
    t0_us_ = esp_timer_get_time();
    full_redraw_ = true;
    clock_only_ = false;  // 资源就位：退出纯时钟兜底模式，恢复主题呈现
  }
  memcpy(fb_, base_, kFrameBytes);
  visible_ = true;
  animating_ = true;
  clock_redraw_ = true;
  if (task_ != nullptr) {
    xTaskNotifyGive(task_);  // 立即起帧（不等节拍）
  }
  return true;
}

bool SleepDial::ShowClockOnly() {
  if (base_ == nullptr || display_ == nullptr) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  // 占位底图：整屏铺纯色（无主题底图可用时的兜底画面，F-1 AC-11「仅时间文字 + 占位底图」）
  for (size_t i = 0; i < kFrameBytes / sizeof(uint16_t); ++i) {
    base_[i] = kPlaceholderBg;
  }
  // 纯时钟无动画引擎参与（fx_.scene 为空，RenderFrame 不做合成），底图须自行进当前帧，
  // 否则送显内容是上一帧残留。
  memcpy(fb_, base_, kFrameBytes);
  sfx_init(&fx_, nullptr, nullptr);
  clock_only_ = true;
  visible_ = true;
  clock_redraw_ = true;  // 立即叠加时间文字
  full_redraw_ = true;   // 整屏推送
  // animating_ 不动：熄屏（SetAnimating(false)）期间不刷新，与 F-1 AC-7 同口径
  if (task_ != nullptr) {
    xTaskNotifyGive(task_);  // 立即起帧（不等节拍）
  }
  return true;
}

void SleepDial::Hide() {
  std::lock_guard<std::mutex> lock(mutex_);
  visible_ = false;
  clock_only_ = false;  // 交还屏幕后再 Show 须重新尝试主题资源
}

void SleepDial::SetAnimating(bool on) {
  std::lock_guard<std::mutex> lock(mutex_);
  animating_ = on;
  if (on && task_ != nullptr) {
    xTaskNotifyGive(task_);
  }
}

void SleepDial::SetFrameRate(int fps) {
  if (fps >= 5 && fps <= 30) {
    std::lock_guard<std::mutex> lock(mutex_);
    frame_ms_ = 1000 / fps;
  }
}

void SleepDial::SetShowClock(bool on) {
  std::lock_guard<std::mutex> lock(mutex_);
  show_clock_ = on;
  clock_redraw_ = true;
}

void SleepDial::SetClockText(const char* text) {
  if (text == nullptr) {
    return;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (clock_text_ != text) {
    clock_text_ = text;
    clock_redraw_ = true;
  }
}

void SleepDial::DrawClockBand(sfx_dirty_t* dirty) {
  // 文字带先从未触碰底图恢复（擦掉上一分钟的文字），再绘制当前文字
  for (int y = kClockBandY0; y < kClockBandY1; ++y) {
    memcpy(fb_ + (size_t)y * SFX_W, base_ + (size_t)y * SFX_W, SFX_W * sizeof(uint16_t));
  }
  if (show_clock_) {
    // RGB565 合成（与板级文字渲染同口径：4bit 覆盖度按 alpha 混入前景色）
    auto blend = [](uint16_t* p, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
      const uint16_t bg = *p;
      const uint8_t br = (bg >> 11) & 0x1F;
      const uint8_t bg6 = (bg >> 5) & 0x3F;
      const uint8_t bb = bg & 0x1F;
      const uint8_t br8 = (uint8_t)((br << 3) | (br >> 2));
      const uint8_t bg8 = (uint8_t)((bg6 << 2) | (bg6 >> 4));
      const uint8_t bb8 = (uint8_t)((bb << 3) | (bb >> 2));
      const float t = a / 15.0f;
      const uint8_t nr = (uint8_t)(br8 + (r - br8) * t);
      const uint8_t ng = (uint8_t)(bg8 + (g - bg8) * t);
      const uint8_t nb = (uint8_t)(bb8 + (b - bb8) * t);
      *p = (uint16_t)(((nr >> 3) << 11) | ((ng >> 2) << 5) | (nb >> 3));
    };

    SetFontSize(kClockFontPx);
    // 水平居中：先量总宽度，再定落笔起点
    int width = 0;
    for (int i = 0; clock_text_[i] != '\0';) {
      const uint32_t cp = utf8_next(clock_text_.c_str(), &i);
      if (cp == 0) break;
      width += font_has_glyph(cp) ? font_adv_px(cp, 1) : 8;
    }
    int pen_x = (SFX_W - width) / 2;
    if (pen_x < 0) pen_x = 0;
    const int baseline_y = kClockBandY0 + 4 + FontAscent();
    for (int i = 0; clock_text_[i] != '\0';) {
      const uint32_t cp = utf8_next(clock_text_.c_str(), &i);
      if (cp == 0) break;
      if (font_has_glyph(cp)) {
        blit_glyph(cp, pen_x, baseline_y, 0xFFFFFFFFu, 1, fb_, SFX_W, SFX_H, blend);
        pen_x += font_adv_px(cp, 1);
      } else {
        pen_x += 8;  // 缺字形占位
      }
    }
  }
  // 文字带计入脏区（与动画脏区一并送显）
  if (dirty->count < SFX_MAX_RECTS) {
    sfx_rect_t& r = dirty->rects[dirty->count++];
    r.x0 = 0;
    r.y0 = (int16_t)kClockBandY0;
    r.x1 = (int16_t)SFX_W;
    r.y1 = (int16_t)kClockBandY1;
    dirty->pixels += (uint32_t)(SFX_W * (kClockBandY1 - kClockBandY0));
  }
  clock_redraw_ = false;
}

void SleepDial::PushDirty(const sfx_dirty_t& dirty) {
  if (display_ == nullptr || dirty.count <= 0) {
    return;
  }
  // 居中布局：与数字人同源（dh_stage_rect，V20.5 REQ-25.2）—— 睡眠画布固定 360×360，
  // 须居中到面板（466×466 板偏移 53；360×360 板偏移 0）。否则画面被画到面板左上角，
  // 与数字人舞台错位（睡眠表盘偏左、露出设备上一界面的残留，QEMU 实测：左上蓝块 +
  // 右下"不想开机"残留）。
  int off_x = 0, off_y = 0;
  dh_stage_rect(display_->Width(), display_->Height(), SFX_W, SFX_H, &off_x, &off_y);
  // 送显在途避让（异步送显设备，同数字人纪律）
  int guard = 0;
  while (display_->PushInFlight() && guard++ < 200) {
    vTaskDelay(pdMS_TO_TICKS(1));
  }
  // BlitStrip 源要求紧凑矩形（板级按 cols 逐行读）；fb_ 行跨距为 SFX_W，故按行喂入
  // 行内连续像素（每行即一条紧凑带）。目标坐标经居中偏移映射到面板子矩形。
  int ux0 = SFX_W;
  int uy0 = SFX_H;
  int ux1 = 0;
  int uy1 = 0;
  for (int i = 0; i < dirty.count; ++i) {
    const sfx_rect_t& r = dirty.rects[i];
    if (r.x1 <= r.x0 || r.y1 <= r.y0) continue;
    for (int y = r.y0; y < r.y1; ++y) {
      display_->BlitStrip(off_x + r.x0, off_y + y, off_x + r.x1, off_y + y + 1,
                          fb_ + (size_t)y * SFX_W + r.x0);
    }
    if (r.x0 < ux0) ux0 = r.x0;
    if (r.y0 < uy0) uy0 = r.y0;
    if (r.x1 > ux1) ux1 = r.x1;
    if (r.y1 > uy1) uy1 = r.y1;
  }
  if (ux1 > ux0 && uy1 > uy0) {
    display_->FlushFrameRect(off_x + ux0, off_y + uy0, off_x + ux1, off_y + uy1);
  }
}

void SleepDial::RenderFrame(uint32_t t_ms) {
  sfx_dirty_t dirty;
  dirty.count = 0;
  dirty.pixels = 0;
  if (fx_.scene != nullptr) {
    // sfx_render 以「输出参数」语义在入口清零 dirty（sleep_fx.c），故全屏矩形必须排在它
    // 之后写入，否则会被丢弃。
    sfx_render(&fx_, base_, fb_, t_ms, &dirty);
  }
  if (clock_redraw_) {
    DrawClockBand(&dirty);
  }
  if (full_redraw_) {
    // 整屏推送（首帧 / 切换主题 / 纯时钟兜底后恢复主题）：必须排在 sfx_render 之后 ——
    // 该函数在入口重置 dirty（输出参数语义），此前写入的全屏矩形会被丢弃，导致动画未覆盖的
    // 画布边缘永远停在上一幅画面（现场：主题上屏后四周残留纯时钟占位蓝块）。此处以整屏矩形
    // 覆盖全部脏区（fb_ 内容已由 sfx_render 完整合成，整屏 blit 即为完整帧，无需重复 blit）。
    dirty.count = 1;
    dirty.pixels = (uint32_t)(SFX_W * SFX_H);
    sfx_rect_t& r = dirty.rects[0];
    r.x0 = 0;
    r.y0 = 0;
    r.x1 = (int16_t)SFX_W;
    r.y1 = (int16_t)SFX_H;
    full_redraw_ = false;
  }
  PushDirty(dirty);
}

void SleepDial::TaskEntry(void* arg) { static_cast<SleepDial*>(arg)->Run(); }

void SleepDial::Run() {
  TickType_t wake = xTaskGetTickCount();
  while (true) {
    bool render = false;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      render = visible_ && animating_;
    }
    if (!render) {
      // 不可见/熄屏：休眠等待 Show()/SetAnimating(true) 唤醒（§2.6 休眠口径）。
      // 纪律：休眠**不得持锁** —— 持锁睡眠会让本任务（prio 2）在每次释放锁后立即
      // 重新获得锁，低优先级调用者（如 UT 主任务 prio 1）被无限期饿死（2026-10-25
      // QEMU UT 实测卡死；真机事件任务优先级较高才未暴露，但同样违反锁纪律）。
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
      wake = xTaskGetTickCount();
      continue;
    }
    int frame_ms = 66;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      const int64_t now = esp_timer_get_time();
      RenderFrame(static_cast<uint32_t>((now - t0_us_) / 1000));
      frame_ms = frame_ms_;
    }
    vTaskDelayUntil(&wake, pdMS_TO_TICKS(frame_ms));
  }
}

}  // namespace app

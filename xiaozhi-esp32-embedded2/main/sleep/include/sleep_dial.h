// 睡眠表盘管理器（sleep 组件 T-7）：主题包资源加载 + 动画合成 + 时间文字叠加 + 局部送显。
//
// 与参考工程（moe-cat-xd sleep_dial）的差异：
//   · 送显不用 LVGL，改走框架 DisplayDevice 条带原语（BlitStrip / FlushFrameRect /
//     PushInFlight 避让）——不引入 LVGL 显示栈；
//   · 资源不来自构建期烤入的 assets 镜像，改从 assets 分区**活动槽**
//     /assets/sleep/<slot>/sleep_<id>.* 读取（主题包运行期由服务端下载，见
//     ../plan/data-model.md §5/§6）；
//   · 时间文字叠加在本模块内完成（display_font 光栅化进 fb_，文字带局部重绘），
//     满足 F-1 AC-8（底部居中、每分钟更新、未校时占位、可读对比）。
//
// 线程：渲染任务（sleep_fx）独占 base_/fb_ 读写；对外方法经 mutex_ 保护。
// 场景来源：优先用主题包内下发的场景定义（scene.json，数据驱动，服务端新增主题无需
// 改设备代码）；无/非法时回落引擎内置同名场景；再无则退化为静态底图。

#ifndef SLEEP_DIAL_H_
#define SLEEP_DIAL_H_

#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "device/display.h"  // framework::DisplayDevice
#include "sleep_fx.h"
#include "sleep_scene_def.h"  // SleepSceneDef（包内场景定义 → 动态场景）

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

namespace app {

class SleepDial {
 public:
  static SleepDial& GetInstance();

  // 注入显示设备：分配双缓冲（PSRAM，16 字节对齐）并起渲染任务。幂等保护由调用方保证。
  bool Init(framework::DisplayDevice* display);
  // 收摊：停任务、释放缓冲（进程退出/组件卸载时用）。
  void Stop();

  // 显示/切换到指定主题（slot = 资源槽，scene = 主题 id）。资源缺失/解码失败返回
  // false 且不改变当前呈现（F-1 AC-5：不崩溃、不影响当前界面）。
  bool Show(int slot, const std::string& scene);
  void Hide();
  bool visible() const { return visible_; }
  const std::string& scene() const { return scene_; }

  // 纯时钟兜底呈现（F-1 AC-11）：无任何主题包可用（首次开机未下载 / 无网络）时，以
  // 「占位底图 + 时间文字」呈现，睡眠模式仍进入并正常计时 —— 不因缺主题而拒绝进入或
  // 崩溃，也不停留在进入前的界面（后者仅满足 AC-5 的「当前界面不受影响」）。
  // 由调用方在 Show() 失败（AC-5）后转调降级；退出本模式只有两条途径：Show() 成功
  // （资源就位后自动恢复主题呈现）或 Hide()/Stop()。
  bool ShowClockOnly();
  bool clock_only() const { return clock_only_; }

  // 占位底图色（RGB565 近黑深炭）：仅无主题包时的纯时钟兜底底图（F-1 AC-11）。
  // 须为真正深色 —— 原 0x0A56 换算为 RGB(8,72,180) 是饱和宝蓝，与「深色」注释不符，
  // 主题未就绪时铺满高饱和蓝、刺眼（现场「先蓝色方块再出主题」即此）。与时间文字（白）
  // 保持可读对比（F-1 AC-8）。
  static constexpr uint16_t kPlaceholderBg = 0x0861;  // RGB(8,24,8)

  void SetAnimating(bool on);        // false = 熄屏停动画（F-1 AC-7）
  void SetFrameRate(int fps);        // 5..30（内部集成参数，F-1 AC-6）
  void SetShowClock(bool on);        // 时间文字叠加开关（F-1 AC-8）
  void SetClockText(const char* text);  // 时间文字内容（HH:MM 或未校时占位）

 private:
  SleepDial() = default;

  // 读 assets 文件到内存（littlefs，经框架 storage 门面）。
  bool ReadAsset(const std::string& path, std::vector<uint8_t>* out);
  bool DecodeScene(int slot, const std::string& scene);    // jpg → base_
  bool LoadResources(int slot, const std::string& scene);  // fxz → res_buf_ + 解析
  // 载入包内场景定义（scene.json → 动态场景，数据驱动）；无/非法返回 nullptr
  // （调用方回落引擎内置同名场景 → 静态底图）
  const sfx_scene_t* LoadSceneDef(int slot, const std::string& scene);
  void DrawClockBand(sfx_dirty_t* dirty);                  // 文字带重绘并计入脏区
  void PushDirty(const sfx_dirty_t& dirty);                // 紧凑条带送显（避让在途）
  void RenderFrame(uint32_t t_ms);
  static void TaskEntry(void* arg);
  void Run();

  framework::DisplayDevice* display_ = nullptr;
  uint16_t* base_ = nullptr;  // 未触碰底图（RGB565 360×360）
  uint16_t* fb_ = nullptr;    // 当前帧（引擎合成 + 时间文字）
  TaskHandle_t task_ = nullptr;

  std::mutex mutex_;
  std::string scene_;
  int slot_ = 0;
  sfx_state_t fx_ = {};
  sfx_res_t res_ = {};
  SleepSceneDef scene_def_;  // 包内场景定义（随主题包下发；空 = 用内置同名场景）
  uint8_t* res_buf_ = nullptr;  // 解压后的 .fxz 资源（PSRAM，≤0.5MB）
  bool visible_ = false;
  bool animating_ = true;
  bool show_clock_ = true;
  int frame_ms_ = 66;  // 默认 15fps（F-1 AC-2）
  int64_t t0_us_ = 0;
  std::string clock_text_ = "--:--";  // 未校时占位口径
  bool clock_redraw_ = true;          // 文字带需重绘（首次/内容变化）
  bool full_redraw_ = true;           // 整屏推送（首帧/重入）
  bool clock_only_ = false;           // 纯时钟兜底呈现中（F-1 AC-11，无主题包可用）
};

}  // namespace app

#endif  // SLEEP_DIAL_H_

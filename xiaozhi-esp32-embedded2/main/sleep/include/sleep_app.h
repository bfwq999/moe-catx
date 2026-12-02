// 睡眠模式前台应用（sleep 组件 T-9，spec F-4 / embedded2-api §1.1）。
//
// 职责：实现 app::Application 生命周期接口并注册到睡眠二级态（app::kSleepMode），
// 由 AppManager 在状态迁移时统一编排（Start / Pause / Resume）；持有表盘管理器
// SleepDial（T-7/T-8）完成「上屏 / 隐藏 / 停动画」，并维护睡眠会话（场景 + 剩余时长）。
//
// 两个标志的语义（F-4 AC-6 / AC-8）：
//   entered_ = 睡眠**会话**是否存活（唤醒打断后仍存活，回睡眠态 Resume 不重置）；
//   active_  = 表盘是否正在前台呈现（Pause 即隐藏、停表盘与节拍）。
// 退出路径 ExitSleep(reason) 只认 entered_，故重复退出（Pause 后再 stop）不重复上报、
// 不二次迁移；Pause/Resume 只切 active_，剩余时长继续计时（AC-8）。

#ifndef SLEEP_APP_H_
#define SLEEP_APP_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "app_interface.h"  // app::Application（生命周期接口，app-manager REQ-1）
#include "main_state.h"     // framework::MainState（二级态类型）
#include "sleep_audio.h"    // app::SleepAudioSink（独立睡眠音频管线，T-13/T-19）
#include "sleep_config.h"   // app::SleepConfig / ValidateDuration / ValidateTheme
#include "sleep_dial.h"     // app::SleepDial（表盘管理器，T-7）

#include <esp_timer.h>

namespace app {

class SleepApp : public Application {
 public:
  SleepApp() = default;
  ~SleepApp() override;

  esp_err_t Init() override;      // 一次性：订阅 music 信令 + 建节拍定时器
  esp_err_t Start() override;     // 进入前台：表盘上屏 + 起倒计时 + 上报 playing/start
  esp_err_t Stop() override;      // 应用生命周期结束：收摊（同 Pause，另清会话）
  esp_err_t Pause() override;     // 让出前台：表盘隐藏 + 停动画 + 停节拍（会话保留，reason=wake）
  esp_err_t Resume() override;    // 回到前台：表盘重新上屏（定时不重置；用户暂停期间早退）
  esp_err_t UserPause();          // 用户主动暂停：置位会话级暂停态 + reason=pause 上报
  esp_err_t UserResume();         // 用户主动恢复：复位暂停态后再恢复呈现（唯一越权入口）
  bool user_paused() const { return user_paused_; }
  framework::MainState State() const override;

  // 命令执行入口（embedded2-api §1.2 / F-3）：JSON 对象或文本短形式 → JSON 应答。
  // 串口控制台（T-15）与虚拟板 REPL（T-14）两通道共用，保证行为一致。
  std::string Execute(const std::string& line);

  // 进入 / 退出睡眠（外部入口：MCP 工具 T-11、定时 T-15、手势 T-14）：
  //   EnterSleep：非睡眠态投 kSleepEnter（由状态机迁移）；已在睡眠态则只刷新场景/定时
  //               （CHK-6「退出优先、进入复位」：不重复上报 playing）。
  //   ExitSleep ：幂等；清音频残留 + 上报 stopped(reason) + 投 kSleepExit。
  void EnterSleep(const std::string& scene, int duration_min);
  void ExitSleep(const char* reason);

  // 服务端/移动端主动推送主题包（xiaozhi 消息 action=update_sleep_theme）：
  //   url 指向主题包容器（.../xiaozhi/sleep/download/<scene>/sleep_<scene>.sltp），
  //   受理后后台下载-校验-解包-翻槽；下载完成即热替换呈现（睡眠态中）或下次进入生效。
  //   url 非法 / 非容器地址 → 拒绝受理（返回 false，不改当前主题）。
  bool UpdateThemeFromUrl(const std::string& url);

  // 状态查询（外部装配用：TTS 守卫 §1.8、会话态判定等）
  bool IsActive() const { return entered_; }
  bool active() const { return active_; }
  const std::string& scene() const { return scene_; }
  int remaining_seconds() const;

  // 上报出口注入（§1.6）：由应用入口绑定到 XiaozhiApp 的 MCP 消息发送封装（T-12）。
  // 未注入时上报仅记日志、不阻塞状态迁移。
  void SetSender(std::function<void(const std::string&)> sender);

  // 配置取用（F-7 / 配置工具）：当前生效配置（持久化键见 data-model §4）。
  const SleepConfig& config() const { return cfg_; }

 private:
  void RegisterMcpTools();           // MCP 睡眠工具注册（F-5 / T-11）
  esp_err_t DoPause(const char* reason);  // 暂停共用实现：reason 由调用方如实给出
  void LoadConfig();                 // 启动时读 NVS（缺键取默认，无需迁移）
  void SaveConfig();                 // 逐字段写 NVS（配置工具与命令生效时）
  void ResetCountdown(int minutes);  // 重设退出倒计时（分钟）
  void EnsureDial();                 // 装配表盘（注入显示设备，幂等）
  void EnsureTimer();                // 建 1s 节拍定时器（时钟文字更新 + 倒计时）
  void StartBeat();                  // 起节拍并记录计时基准
  void StopBeat();                   // 停节拍并记账剩余时长
  static void BeatCb(void* arg);
  void OnBeat();
  void UpdateClockText();            // HH:MM（未校时占位 "--:--"），内容变化才重绘
  static std::string FormatClock();
  void ShowDial();
  void HideDial();
  void EnsureThemeDownloaded();      // 主题资源缺失 → 触发运行期下载（T-22 / F-1 AC-9）
  void ReleaseScreen();              // 数字人接管画面时交还（F-4 AC-2）
  void ClearAudioQueues();           // 清睡眠音频管线残留（T-13/T-19 接线点）
  void SendState(const char* state, const char* reason);
  void OnMusicMessage(const std::string& payload);

  SleepDial& dial_{SleepDial::GetInstance()};
  std::unique_ptr<SleepAudioSink> sink_;  // 独立睡眠音频管线（T-13/T-19；Init 创建、Start 订阅）
  bool dial_ready_ = false;          // 表盘已装配（显示设备注入成功）
  bool inited_ = false;

  SleepConfig cfg_;                  // 当前生效配置（NVS 持久化，data-model §4）
  int slot_ = 0;                     // 活动资源槽（NVS sleep_theme_slot；翻槽随 T-20）
  std::string scene_ = "rain";       // 当前主题标识（默认 rain，可由配置/工具改写）
  std::string pending_pack_url_;      // self.sleep.start 随调下发的主题包容器直链（会话级缓存；空 = 无下发地址、纯时钟兜底）
  int duration_min_ = 0;             // 睡眠定时（分钟，0 = 不限时）
  int64_t remain_ms_ = 0;            // 剩余时长（毫秒；0 = 不限时）
  int64_t started_us_ = 0;           // 本段计时基准（esp_timer_get_time）

  bool entered_ = false;             // 睡眠会话存活（Pause 后仍为 true）
  bool active_ = false;              // 表盘前台呈现中
  bool user_paused_ = false;         // 用户主动暂停态（会话级内存态；自动 Resume 不得越过）
  bool screen_on_ = true;            // 亮屏 / 熄屏（熄屏停动画，F-1 AC-7）
  int volume_ = -1;                  // 最近一次 volume 命令值（-1 = 未设置）
  int brightness_ = -1;              // 最近一次 brightness 命令值（板级 PWM 待 board-moe/T-2）

  std::string clock_text_;           // 最近一次上屏的时间文字（分钟粒度去重）
  esp_timer_handle_t beat_ = nullptr;
  int music_sub_id_ = 0;             // music 消息订阅 id（退订须早于本对象析构）
  bool music_active_ = false;        // 服务端音乐流是否激活（音频到 T-13 接续）
  std::function<void(const std::string&)> sender_;
};

}  // namespace app

#endif  // SLEEP_APP_H_

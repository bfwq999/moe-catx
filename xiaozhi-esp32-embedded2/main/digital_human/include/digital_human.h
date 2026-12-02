#pragma once
#include <cstdint>
#include <atomic>   // render_idle_ 握手标志（std::atomic）

#include "theme_updater.h"   // V15：主题包动态更新器（REQ-15，design §15.4）

namespace framework { class DisplayDevice; }  // V20.5：框架显示设备（REQ-25，design §19）
namespace framework { class App; }              // Start 仅依赖基类 GetBoard()，无需完整 app::App

// 引擎主题（rig_types.h，C 链接，全局命名空间）；StartForTest 注入用，前向声明即可。
struct RigTheme;

// PAOPAO Expression Master V1 数字人引擎的 C++ 封装，承接 framework 的 DigitalHuman 接入点。
//
// V20（design §18）：渲染内核为通用部件树引擎（main/digital_human/rig），形象完全由主题
// 资源描述驱动；本文件不出现任何部件名 / 表情名 / 换算系数，只做「加载资源包 → 每帧
// 求值 → 整帧合成 → 整帧提交」的固定编排。
// V20.5（REQ-25，design §19）：落屏收敛到框架 DisplayDevice 既有原语（PushInFlight 避让 /
// Clear / BlitStrip / FlushFrame，与 clock-theme EAF 同范式），画布由本类自持
// （360×360 RGB565，PSRAM 优先）；main 内不再含任何板型常量与自建显示后端。
namespace app {

// framework::App 所需的数字人视图接口：构造即就绪，Start 触发一次性初始化与渲染任务，
// Active 反映显示后端是否成功初始化，PlayByName 透传动作/表情指令给引擎命令解析。
class DigitalHuman {
public:
    DigitalHuman();
    ~DigitalHuman();

    // 启动（轻量）：只取框架显示设备并创建渲染任务（未接管时 200ms 空转）。
    // 主题装载由**开机预装载**驱动（kBootComplete → kDigitalHumanPreload → 片内栈事件循环
    // 调 EnsureLoaded，20261110_dh-resident-load）：装载成功即长驻（压缩流/结构/画布/运行时
    // 常驻 PSRAM，稳态 ≈2.0MB，与时钟皮肤共存）；预装载失败（水位门禁不过/装载失败）仅告警，
    // 回退「首次接管时装载」的延迟语义。形参取基类 framework::App*
    //（仅用其 GetBoard()）；app::App 为派生类，调用方传 app::App* 仍隐式兼容。
    void Start(framework::App* app);

    // 重量级资源加载（幂等、开机预装载与接管路径共用单入口）：分配自持画布 → 注入网络接口 →
    // 从活动槽加载主题 → 建引擎运行时。已装载则直接返回 true（零开销，长驻形态下二次接管
    // 零装载）；失败返回 false 并保持未装载态（降级为无渲染）。
    bool EnsureLoaded();

    // 交还画面（长驻形态：**轻量释放**）。**非阻塞**：仅停接管态并标记 unloading_，真正的
    // 轻量释放由渲染任务在确认空闲（render_idle_==true，已不在任何一帧里访问缓冲）后于其
    // 任务上下文执行（ReleaseVolatile：只清 LRU 展开缓存，压缩流/结构/画布/运行时保留驻留）。
    // 这样避免在 esp_timer 定时器上下文（EmoteReturnTimerCb）同步阻塞数秒导致栈溢出，也避免与
    // 随后并发的接管（EnsureLoaded 误判已装载）竞争内存。交还完成后的后置动作（恢复被暂停前台）
    // 经 SetReleaseDoneHandler 注册的回调延后到轻量释放完成再执行。
    void Unload();

    // 交还是否仍在进行（供 App 超时兜底判定，跨任务原子读）。
    bool Unloading() const { return unloading_.load(std::memory_order_acquire); }

    // 渲染任务是否已自报空闲（兜底判定用：已空闲则让正常路径清缓存并投递完成事件）。
    bool RenderIdle() const { return render_idle_.load(std::memory_order_acquire); }

    // 渲染任务未回空闲导致交还超时时，由片内栈事件侧强制清标记并收尾。
    // 本方法只做纯内存动作（不读 flash、不释放主题），完成事件由调用方按幂等口径投递。
    void CancelUnloadForTimeout();

    // 交还完成后的回调钩子（仅非阻塞 Unload 路径使用）：渲染任务在 ReleaseVolatile
    // 轻量释放后、于其任务上下文触发 cb(arg)。用于「交还后再 Resume 被暂停前台（钟表）」
    // 这类延后执行的后置动作——长驻形态下无需等大块内存归位，保留机制以维持前台恢复的
    // 时序契约。Cb 在交还前注册、轻量释放后消费一次。
    // **栈域红线（2026-11-05 崩溃复盘，强制）**：dhuman 渲染任务栈在 PSRAM（kPsramOnly），
    // cb 在其上下文执行时**严禁读取 littlefs / NVS / esp_partition**（关 cache 期间访问
    // PSRAM 栈会触发 esp_task_stack_is_sane_cache_disabled() 断言并 rst:0xc）。cb 只可做
    // 纯内存动作（如投递事件），把会读 flash 的后置动作转交片内栈任务执行。
    void SetReleaseDoneHandler(void (*cb)(void*), void* arg);

    // 是否处于激活（已成功初始化显示后端）状态。注：此态自启动即成立（供渲染 Loop 运行），
    // 与「是否接管画面（human_takeover_）」是两回事（见 app::App::EnterDigitalHuman）。
    bool Active();

    // 驱动一个动作 / 表情指令。框架传入 "on" / "off" 或情绪名；
    // 直接透传给引擎命令解析（PAOPAO 命令形如 "1".."12" / "N" / "Q" / "L" / "M" / "H"）。
    void PlayByName(const char* text);

    // 标记「中性底图待重画」（specs/digital-human 接管修复）：接管画面时前台应用（钟表）可能已把
    // 帧缓冲擦写成其它内容，须补回整张中性底图，叠加层（眼/嘴/眉）才有正确底（引擎 commit 只绘
    // 叠加层）。仅置标记、不当场绘制——实际由渲染 Loop 在「送显不在途」时重画，避免与在途送显
    // 并发写帧缓冲造成撕裂（2026-10-09）。
    void ResetBase();

    // 设置是否处于「接管画面并持续渲染」态：仅此态下渲染 Loop 全速出画，否则低频空转，
    // 避免 prio 3 持续占用 core0 饿死其它 prio 2 任务与系统任务（详见 digital_human.cc）。
    // 由 app::App::EnterDigitalHuman 在接管/交还边沿切换。
    //
    // 返回值（20261026 接管失败回滚）：on=true 时若重量级资源加载失败，则不进入呈现态并
    // 返回 false —— 调用方据此撤销已经施加到前台应用的动作（暂停 / 交还重资源）。
    // 这是「接管是否成立」的唯一可靠出口：presenting_ 为真不代表加载成功，反之亦然。
    bool SetPresenting(bool on);

    // 当前是否真的处于接管呈现态（供诊断打印取真值，禁止用写死字面量冒充）。
    bool Presenting() const { return presenting_; }

    // 渲染 Loop 是否应全速出画（active_ 且 presenting_，且无装载/重建在途）。
    // rebuild_busy_ 是原子兜底：即便 presenting_ 的跨任务可见性滞后，重建窗口内也绝不出帧
    // （20261109_dh-render-uaf / AC-96）。
    bool ShouldRender() const {
        return active_ && presenting_ && !rebuild_busy_.load(std::memory_order_acquire);
    }

    // 取出并清除「底图待重画」标记（渲染 Loop 调用）：接管/重置时 ResetBase 置位，实际重画由
    // 渲染 Loop 在「送显不在途」时执行，避免与前台应用的在途送显并发写帧缓冲造成撕裂（2026-10-09）。
    bool TakeBaseDirty() { const bool d = base_dirty_; base_dirty_ = false; return d; }

    // V20.5：渲染 Loop（文件级静态 RenderTask）需要读显示设备与自持画布，
    // 故以只读访问器暴露，避免把内部状态改成 public。
    framework::DisplayDevice* display_device() const { return disp_; }
    uint16_t* stage() const { return stage_; }

    // 测试 seam（仅 BUILD_TESTS 下可见，发布构建不含，运行行为零变化）：在不依赖完整
    // app.Init() 的前提下注入「显示设备 + 已加载主题」，使 dhuman_render_task 进入接管态
    // （presenting=true）真实跑起，用于复现 AiChatting→SleepMode 未交还时持续渲染踩堆的
    // 崩溃（与生产同源，不复制渲染逻辑）。theme 须先经 theme_load_file 加载（theme_current()
    // 返回）；display 须提供帧缓冲。返回 nullptr 表示注入失败（无帧缓冲 / 引擎运行时建立失败 /
    // 渲染任务创建失败）。返回的 DigitalHuman* 由测试持有，测试结束不 delete（避免触发 ThemeUpdater
    // 析构链路，详见 digital_human.cc 的 StartForTest 实现）。
    // 模拟修复路径（迁移 SleepMode 交还）只需调用公开的 SetPresenting(false)。
#ifdef BUILD_TESTS
    static DigitalHuman* StartForTest(framework::DisplayDevice* display, const ::RigTheme* theme);

    // 测试 seam：读取已送显帧计数（PresentFrame 每次落屏 +1），供 UT 判定渲染任务确实在跑。
    uint32_t PresentFrameCountForTest() const;
#endif

    // V10/V21：语音活动事件入口（design §12.11；20261020_listen-on-uplink 起按来源拆两向）——
    // 由 app::App 经语音活动出口装配，两向语义互斥（tts 播报期间上行采集暂停）：
    //   · OnSpeechActivity：下行（服务端播报，AI 在说话）⇒ 驱动主题 talk 行为，嘴部开合；
    //   · OnUplinkSpeechActivity：上行（用户在说话，AI 在听）⇒ 叠加主题聆听形态参数，嘴不动。
    // 转发给运行时（rig_rule），由 RenderTask 在帧内求值，任务安全；数字人未激活时忽略。
    // 注：事件在接管画面渲染时才产生可见效果（REPL 接管 / 自动接管场景下可见）。
    void OnSpeechActivity(bool speaking);
    void OnUplinkSpeechActivity(bool speaking);
    // V21（口型同步）：下行每播放块的能量回调（RMS + 块时长）。经输出延迟补偿延迟线后转发
    // 给 rig 的 voice 行为（连续 RMS → MouthShape 开合度），使嘴在样本离开 DAC 时才开，消除
    // 恒定提前量。数字人未激活时忽略。
    void OnDownlinkAudio(float rms, uint32_t dt_ms);

    // 20261030：human speak 自播放说话口型（非音量同步，合成 RMS 驱动 voice 行为）。
    // 渲染 Loop 每帧调用：命令路径不接真实音频流，故注入一段正弦包络使嘴随合成节奏开合。
    void TickSpeakAnimation(double dt_ms);

    // V21（口型同步）：下行每播放块的能量回调节点（RMS + 块时长）。经输出延迟补偿延迟线后转发
    // 给 rig 的 voice 行为（连续 RMS → MouthShape 开合度），使嘴在样本离开 DAC 时才开。须与
    // OnSpeechActivity(talk:start/stop，二值激活 voice 行为) 配合：激活 + 能量共同驱动开合。
    // 数字人未激活时忽略。
    // 注：与上方的 OnDownlinkAudio 为同一接口，此处不再重复声明（重复声明会导致重载冲突）。

    // V15/V16：主题包动态更新器（REQ-15，design §15.4/§16.5）——REPL `human update <url>` /
    // 服务端 xiaozhi 消息触发，下载→校验→翻槽闭环；翻槽成功后经 committed 回调调
    // ReloadTheme() 热替换（V16，REQ-15.3/REQ-17，无需重启）。网络接口在 Start() 注入。
    ThemeUpdater& theme_updater() { return theme_updater_; }

    // T38-12（AC-107/110）：当前已装载主题的 meta.theme_id（未装载/无 id 返回 nullptr）。
    // 只读转发 theme_loader 的 theme_loaded_id()——供 WS 会话建立（hello 完成）时机上报
    // 当前主题（XiaozhiApp 接线用，避免跨目录直连模块内 C 装载器）。
    const char* loaded_theme_id() const;

    // V16：运行中热替换（REQ-17，design §16.3）——停渲染 → 等 worker 空闲 → 从活动槽
    // 重新加载主题（失败回挂一次）→ 重画中性底 → 子模块幂等重 init → 恢复渲染。
    // 可从任意任务上下文调用（更新任务 committed 回调 / REPL `human reload`）；
    // 未激活（Start 未成功）时安全早退。
    void ReloadTheme();

private:
    // 落屏一帧（V20.5，design §19.4）：Clear 铺设备默认底色（边框）→ BlitStrip 把画布
    // 将 stage_ 画布的指定矩形（stage 逻辑坐标、开区间端点）写入面板居中布局对应区域，
    // 并 FlushFrameRect 仅推该子矩形送显；need_clear_ 置位时先整屏清底并退化为整舞台推送。
    // 由渲染 Loop（文件级静态 RenderTask）调用，故声明为友元。
    void PresentFrame(int dx0, int dy0, int dx1, int dy1);
    // 轻量交还释放（仅由渲染任务在确认空闲、unloading_ 为真时调用，20261110_dh-resident-load /
    // AC-99）：只清 LRU 展开缓存（rig_theme_evict_pixel_cache）并复位重画标记，压缩流/结构/
    // 画布/运行时保留驻留；清 unloading_。非阻塞 Unload 的收尾，确保在渲染任务空闲
    // （不访问任何缓冲）后才清，杜绝 use-after-free；调用方（esp_timer 任务）无需阻塞等待。
    void ReleaseVolatile();
    friend void dhuman_render_task(void* arg);

    bool active_ = false;       // 引擎是否就绪（= loaded_ 且运行时建立成功；仅供渲染 Loop 运行；
                                // 长驻形态下交还不清零——运行时保留驻留，二次接管幂等早退复用）
    bool loaded_ = false;       // 重量级资源（画布 + 主题 + 运行时）是否已装载（长驻形态下交还
                                // 后保持 true，仅预装载失败/装载失败回滚为 false）
    bool presenting_ = false;   // 是否接管画面并持续渲染（human_takeover_ 为真时置位）
    bool need_clear_ = true;    // 边框底色待整屏清一次（仅接管首帧清，之后舞台不透明覆盖、无需每帧清）
    bool base_dirty_ = false;   // 底图待重画（接管/重置时置位，渲染 Loop 避让在途送显后重画）
    // 装载/重建全程互斥（20261109_dh-render-uaf / AC-95、AC-96）：判忙+置忙用
    // exchange(true)，覆盖 EnsureLoaded 与 ReloadTheme；为 true 时 ShouldRender() 恒 false。
    std::atomic<bool> rebuild_busy_{false};
    // 停呈现后等渲染任务自报空闲的有界上限（超时即放弃重建，不静默放行）。
    static constexpr uint32_t kLifecycleWaitLimitMs = 1200;
    // 渲染任务空闲握手（20261030 修复 IT-7 捕获的「off→on 重载崩溃」）：渲染 Loop 进入空闲分支
    // 时置 true、将渲染时置 false；Unload 释放画布/运行时前必须等其转为 true，否则释放瞬间
    // 渲染任务仍在当前帧访问这些缓冲 → use-after-free（破坏在下一轮 reload 重新分配后被访问时爆发）。
    std::atomic<bool> render_idle_{false};
    // 交还进行中标记（非阻塞 Unload）：Unload 仅停接管态并置此标记，真正的轻量释放由渲染任务在
    // render_idle_==true（已停渲染、不访问任何缓冲）后执行（ReleaseVolatile）。EnsureLoaded 在
    // 接管前等待此标记清零，避免「交还清缓存窗口内」并发取用（半清态 / 踩内存）。
    std::atomic<bool> unloading_{false};
    // 交还完成回调（SetReleaseDoneHandler 注册，ReleaseVolatile 后消费一次）：用于延后执行
    // 交还后的后置动作（如 Resume 被暂停前台），避免在 Unload 调用方
    // （esp_timer 任务）同步等待/竞争。渲染任务轻量释放后于其任务上下文触发 cb(arg)，随后置空。
    // 本回调运行在 PSRAM 栈上下文，只可投递事件等纯内存动作，不得读 flash（见 SetReleaseDoneHandler 红线）。
    void (*release_done_cb_)(void*) = nullptr;
    void* release_done_arg_ = nullptr;

    // 20261030：human speak 触发的自播放说话口型动画态（合成 RMS 驱动 voice 行为，非音量同步）。
    bool speak_anim_ = false;     // human speak 激活时为 true（speak/talk 切换、speakoff/talkoff 清零）
    double speak_t_ms_ = 0.0;     // 说话动画相位累积（ms），喂入正弦包络用
    ThemeUpdater theme_updater_{};  // V15：主题包更新器（常驻，单例串行忙拒绝）
    // V20.5（REQ-25，design §19.2/19.4）：显示设备与自持画布。
    framework::App* app_ = nullptr;             // 入口（EnsureLoaded 取网络接口注入主题更新器）
    framework::DisplayDevice* disp_ = nullptr;  // 框架显示设备（Start 时取；nullptr = 降级）
    uint16_t* stage_ = nullptr;                 // 自持画布 360×360 RGB565（PSRAM 优先，8BIT 兜底）
    uint16_t* clip_buf_ = nullptr;              // 紧凑脏区缓冲（同 stage_ 策略；BlitStrip 源要求紧凑矩形，design §19.5）

    // V21（口型同步）：下行音频能量延迟线——把喂给 rig 的能量推迟 kMouthLatencyMs，使嘴在
    // 样本实际离开 DAC 时才开，消除 codec/I2S 缓冲造成的恒定提前量。环形缓冲存最近若干
    // (rms, dt)，回退约 kMouthLatencyMs 的那一帧再转发 rig_rule_feed_audio。
    static constexpr uint32_t kMouthLatencyMs = 60;   // 输出延迟补偿（板相关，真机按 I2S 缓冲调）
    static constexpr int kMouthDelayCap = 32;
    float mouth_delay_rms_[kMouthDelayCap] = {0};
    uint32_t mouth_delay_dt_[kMouthDelayCap] = {0};
    int mouth_delay_widx_ = 0;
    int mouth_delay_count_ = 0;
};

}  // namespace app

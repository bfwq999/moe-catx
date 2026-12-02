// MOE-CAT XD（DESKBOT V1.1）板内设备适配器声明
// （REQ-23：板级组件内每个设备一个 .cc）。
//
// 本头只做**声明**，供板级聚合 moe_board.cc 以具体类型持有各设备；
// 各适配器的**实现**落在各自的 .cc：
//   moe_touch.cc（D1 触摸：原生电容 TC1~TC3）/ moe_display.cc（D4 显示：GC9B72）/
//   moe_codec.cc（D5 音频：ES8311 + ES7210）/ moe_network.cc（D6 网络：Wi-Fi STA + 配网热点 +
//   扫描）/ moe_wake.cc（D11 唤醒）。
// 后续批次（IMU / RGB / 电源）在此追加声明与对应 .cc。
#ifndef MOE_DEVICES_H_
#define MOE_DEVICES_H_

#include <cstddef>
#include <cstdint>
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "device/codec.h"
#include "device/display.h"
#include "device/lamp.h"
#include "device/network.h"
#include "device/touch.h"
#include "device/wake.h"
#include "wake_word/wake_net.h"
#include "wake_word/wake_net.h"    // EspWakeWord（共享唤醒词检测器，板级复用，REQ-6）

#include "driver/i2c_master.h"
#include "driver/i2s_types.h"
#include "driver/touch_sens.h"  // 原生电容触摸（esp_driver_touch_sens，S3 touch V2）
#include "esp_codec_dev.h"
#include "esp_lcd_types.h"
#include "esp_netif_types.h"
#include "esp_network.h"   // EspNetwork（78/esp-ml307：WebSocket/TCP 传输栈，websocket2）
#include "esp_timer.h"     // esp_timer_handle_t（连接总超时）
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"  // TE 同步信号量（20261025_te-sync）
#include "freertos/task.h"    // 触摸检测自持任务（20261025_touch-wake）
#include "led_strip.h"    // WS2812 RMT 驱动（espressif/led_strip，原工程同款范式）

namespace board_moe {

// D1 触摸：原生电容触摸板 TC1~TC3（ESP32-S3 原生触摸传感器，GPIO9/10/11，
// 20261025_touch-wake / REQ-14）。
//
// 任一通道「按下→释放」= 一次**点击屏幕**手势；语义归一在板级（SetOnClick 注入出口，
// 板级广播 `Board::kVoiceListening`，与 BOOT 单击同向），本设备只报点击事实、不感知状态。
// 检测为**自持任务驱动**（触摸传感器活动/释放中断回调 → 任务通知），不经 Board::Poll
//（轮询入口在生产代码中无人驱动）。控制器/通道创建失败仅告警降级（无点击投递），
// 不阻断显示/音频/网络/唤醒既有通路。触摸板无坐标系，ReadTouch 恒 false（预期）。
class NativeTouchDevice : public framework::TouchDevice {
public:
    static constexpr int kChanCount = 3;       // TC1/TC2/TC3

    esp_err_t Init() override;
    void Poll() override {}  // 检测为自持任务驱动，轮询入口空实现
    bool ReadTouch(int* x, int* y) override {
        (void)x;
        (void)y;
        return false;  // 触摸板无坐标系（语义只取点击事实）
    }

    // 板级注入归一出口：每判定到一次点击回调一次（板级把点击归一为语义事件）。
    void SetOnClick(std::function<void()> cb) { on_click_ = std::move(cb); }

private:
    // 活动阈值 = 初始基准 × 该比率（IDF touch_sens 示例默认口径 1.5%）。
    static constexpr float kThreshBmRatio = 0.015f;
    // 初始 oneshot 扫描次数（初始化通道基准数据，示例口径）。
    static constexpr int kInitScanTimes = 3;
    // 三击判定窗口：相邻两次点击间隔须 < 该值（否则重新计数）；累计 3 次才触发（防误碰）。
    static constexpr int64_t kTripleClickWindowUs = 500000;  // 500ms

    // ISR 上下文回调：只做任务通知，不做任何业务/投递。
    static bool OnActiveCb(touch_sensor_handle_t sens, const touch_active_event_data_t* ev, void* ctx);
    static bool OnInactiveCb(touch_sensor_handle_t sens, const touch_inactive_event_data_t* ev, void* ctx);
    // 自持检测任务：活动通知 → （按压沿）登记一次点击 → 等释放通知后再武装（防连发）。
    static void TouchTask(void* arg);
    // 三击判定（20261025_touch-triple）：累计 3 次点击（窗口内）才调 on_click_ 广播。
    void RegisterClick();

    touch_sensor_handle_t sens_ = nullptr;
    touch_channel_handle_t chans_[kChanCount] = {};
    TaskHandle_t task_ = nullptr;
    std::function<void()> on_click_;
    // 当前是否被触摸（ISR 维护：活动事件置位 / 释放事件清零；任务仅读取以判定边沿）。
    // 不依赖事件类型严格交替，避免连续扫描下多 active / 漏 inactive 导致漏计或卡死。
    volatile bool pressed_ = false;
    // 任务侧上次触摸态快照：与 pressed_ 比较得出按压/释放边沿（去抖、防多事件错配）。
    bool prev_pressed_ = false;
    uint8_t click_count_ = 0;       // 三击计数（窗口内累计）
    int64_t last_click_us_ = 0;     // 上次点击时间戳（us，esp_timer）
};

// D4 显示：GC9B72 圆形 TFT 360×360，4-Wire SPI，RGB565，背光 GPIO2。
//
// 驱动形态：**裸 esp_lcd_panel_io 自绘面板** —— registry 无 GC9B72 面板驱动组件，
// 且本屏上电初始化表（61 条）来自已实机验证的原始工程，必须保序原样下发，
// 故不走 esp_lcd_panel_* 面板驱动，由本设备自行发命令 / 窗口 / 像素（见 design §3）。
class Gc9b72DisplayDevice : public framework::DisplayDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    int Width() const override { return width_; }
    int Height() const override { return height_; }
    void Clear() override;
    void DrawText(int x, int y, const char* text, uint32_t color = 0xFFFFFFFF) override;
    void DrawTextCentered(const char* text, uint32_t color = 0xFFFFFFFF) override;
    void DrawTextCenteredAt(const char* text, int y, uint32_t color = 0xFFFFFFFF) override;
    void Refresh() override;
    // 带状位块绘制（EAF / 数字人渲染输出 RGB565 → 帧缓冲同为 RGB565，直拷）+ 整帧送显。
    void BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) override;
    void FlushFrame() override;
    // FlushFrameRect **不覆写**（AC-24 形态纪律，20261108 撤销外部第二轮误引入的子矩形覆写）：
    // 本板单 GRAM 控制器无双缓冲，局部/分片送显会把 1~2 条撕裂缝放大为满屏密集横条；数字人脏区
    // 送显经框架基类默认退化整帧 FlushFrame()（一次 TE 对齐 + 连续写完），横条回到「极小且短」。
    void* GetFramebuffer() override;
    void Render(int view_id) override;
    void SetBacklight(bool on) override;
    // 百分比背光（AC-5b）：LEDC PWM 驱动 BOARD_PIN_LCD_BL(GPIO2)，真调 MOE 背光。
    void SetBrightness(int percent) override;
    // 本板为真实硬件背光（PWM），生效方式为「真实物理变化」。
    bool BrightnessIsReal() const override { return true; }

    // 送显在途（框架 digital-human 帧缓冲共享同步语义）：本板送显是**同步直写**，但
    // 「读帧缓冲 → 送显」与「写帧缓冲」必须互斥（否则撕裂 / panel_io 事务池竞态），
    // 故用锁占用标志表达「当前有人正在访问帧缓冲」——渲染方（数字人 / 时钟）在写帧缓冲前
    // 据此避让（与 1.75C 板同款纪律，20261101 补齐）。
    bool PushInFlight() const override { return send_locked_.load(std::memory_order_acquire); }

    bool BacklightOn() const { return backlight_on_; }

private:
    // 把 (x1,y1)-(x2,y2)（开区间端点）的 RGB565 像素推上面板：CASET/RASET 设窗口 + RAMWR 送像素。
    esp_err_t PushPixels(int x1, int y1, int x2, int y2, const uint16_t* rgb565);
    // 把文本以 (origin_x, origin_y) 为左上原点写进 RGB565 帧缓冲（只写像素、不送显）。
    void BlitText(int origin_x, int origin_y, const char* text, uint32_t color);
    // 整帧送显（唯一送显形态，AC-24）：帧缓冲（PSRAM）回写 + 内部 SRAM 中转 + 16 行分块；
    // kBlockRows 限制单笔传输字节数，避免驱动为超大传输分配内部 SRAM 私有 TX 缓冲失败（同 1.75C 板纪律）。
    void PushFrame();
    // 帧缓冲访问互斥（20261101，与 1.75C 板同款纪律）：本板 panel_io 走
    // esp_lcd_new_panel_io_spi，其**事务池无锁**（假定「一个 panel_io 一个使用者」）——
    // 时钟渲染任务与数字人渲染任务并发送显时会互相阻塞在 get_trans_result(portMAX_DELAY)
    // → 双方一起卡死（真机 175C 现场：接管日志齐全但首帧永不提交、时钟任务也不退出）。
    // 故把「写帧缓冲（Clear/BlitText/BlitStrip）」与「读帧缓冲送显（PushFrame）」串行化，
    // 并在占用期间对外暴露 PushInFlight=true，让渲染方主动避让。
    // 2026-12-01 真机复盘：portMAX_DELAY 会让 dhuman/clock 渲染任务在对方持锁（esp_lcd 事务
    // 挂死）时永久卡住，交还标记无人清理 → 钟表不恢复、wake 受理链被拖住。改为有界等待，
    // 超时由调用方跳过本帧；互斥保护仍然保留，绝不无锁裸写帧缓冲。
    static constexpr uint32_t kFrameLockWaitMs = 100;
    bool LockFrame(TickType_t wait_ticks = pdMS_TO_TICKS(kFrameLockWaitMs));
    void UnlockFrame();
    // 整帧送显中转缓冲（内部 SRAM，DMA 可直访）：Init 时一次性分配并常驻，避免每帧
    // heap_caps_aligned_alloc/free 11KB 内部 SRAM 造成碎片 / 偶发分配失败（GPDMA 无法直访
    // cacheable PSRAM，必须经内部 SRAM 中转，同 1.75C 板纪律）。
    uint16_t* refresh_block_ = nullptr;
    size_t refresh_block_cap_bytes_ = 0;

    // TE（Tearing Effect）帧同步（20261025_te-sync / AC-20）：面板每帧起始在 LCD_TE（GPIO8）
    // 输出边沿脉冲，ISR 释放二值信号量；PushFrame 送显前等待该信号，使整帧写入起点对齐
    // 扫描起始，消除动画内容下可见的横向撕裂条带。TE 缺失时带超时兜底降级为无同步送显。
    static void TeEdgeHandler(void* arg);
    SemaphoreHandle_t te_sem_ = nullptr;
    // TE 自适应降级 + 诊断（20261108）：连续 kTeMissingThreshold 次等待超时判 TE 缺失（PCB 未接
    // 或面板未输出），此后跳过 30ms 空等（降级无同步，AC-20 兜底口径）；命中/超时计数周期日志供真机确认。
    // 均在 PushFrame 持帧锁内访问，ISR 只 give 信号量不触碰这些字段，无竞态。
    bool te_missing_ = false;
    uint32_t te_ok_count_ = 0;
    uint32_t te_timeout_count_ = 0;
    uint32_t te_consecutive_timeouts_ = 0;
    uint32_t flush_count_ = 0;

    esp_lcd_panel_io_handle_t panel_io_ = nullptr;  // SPI 面板 IO（4-Wire）
    uint16_t* fb_ = nullptr;                        // RGB565 帧缓冲（PSRAM，32 字节对齐）
    size_t fb_bytes_aligned_ = 0;                   // 帧缓冲实际分配字节数（向上取整到 32 字节）
    int width_ = 0;
    int height_ = 0;
    bool usable_ = false;
    bool backlight_on_ = false;
    int current_brightness_ = 100;  // 当前亮度百分比（0–100），供 SetBacklight 复算占空比
    SemaphoreHandle_t send_mutex_ = nullptr;   // 帧缓冲访问互斥（递归，Init 时创建；nullptr = 退化无锁）
    std::atomic<bool> send_locked_{false};    // 当前是否有人正在访问帧缓冲（供 PushInFlight 避让）
};

// D5 音频：ES8311（扬声器 DAC）+ ES7210（麦克风 ADC）+ I2S + NS4150B 功放。
//
// 通路：I2C(SDA40/SCL39) 走控制面，I2S(MCLK38/BCLK47/WS21/DOUT42/DIN14) 走数据面；
// AMP_ENABLE(1) 高电平开功放，AUDIO_SELECT(44) 低电平选通 ESP 音频路由（见 design §4）。
class Es8311Es7210CodecDevice : public framework::CodecDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    void SetMicMuted(bool muted) override;
    void SetAudioMuted(bool muted) override;

    int InputSampleRate() const override { return input_rate_; }
    esp_err_t StartInput(framework::AudioFrameCallback cb, void* ctx) override;
    void StopInput() override;
    esp_err_t StartOutput(framework::AudioFrameCallback cb, void* ctx) override;
    void StopOutput() override;
    void ApplyVolume() override;  // 「调节声音」MCP 工具落点：把当前音量写入 ES8311
    int Read(int16_t* dest, int samples) override;
    int Write(const int16_t* data, int samples) override;

    // ── AEC 参考通道（F-18 / 20261114_full-duplex-voice · moe 板软件参考）──
    // moe 的 ES7210 两路 MIC1/MIC2 均为**真实麦克风**（原理图 MIC1/MIC2/MIC3 三麦阵列），
    // 无独立参考 ADC 通道（故 config.h 无 BOARD_AUDIO_INPUT_REFERENCE）。回声消除的参考
    // 信号改由**软件回环**提供：Write 把播放 PCM 存入环形缓冲，Read 按时延取对应样本作为
    // AFE 的参考通道（与 waveshare 板的硬件参考通道等价，AFE 侧 input_format 均为 "MR"）。
    bool input_reference() const override { return true; }
    int input_channels() const override { return 2; }

    // AC-165 对端（20261124_self-echo-loop / DEC-B3）：「最近批次 mic×参考归一化互相关
    // 峰值」查询——复用 CalibrateRefDelay 既有互相关计算，按校准批次滚动更新；应用层
    // barge-in 第六道闸据此判回声残留（回声与参考高度相关 0.31~0.76，真人语音不相关）。
    // 无参考信号 / 未播放 / 未校准过时返回 0（应用层语义＝放行）。
    float LastEchoCorrPeak() const { return last_echo_corr_peak_.load(std::memory_order_relaxed); }

private:
    // 16kHz × 20ms = 320 帧/次；与下行 TTS / 上行采集的既有节奏一致。
    static constexpr int kFrameSamples = 320;
    // I2S 实际为 16bit 立体声（L/R 两个 slot），而 CodecDevice 的 Read/Write 契约是**单声道**
    // （与 QEMU 板一致，上层 OPUS 编解码均按 mono 16k）。立体声↔单声道转换在本设备内完成。
    static constexpr int kI2sChannels = 2;
    // ES7210 普通 I2S 模式：SDOUT1 左声道 = MIC1、右声道 = MIC2。整机实装的是哪一路未确认，
    // 故两路都开，Read 时按近期能量自动选声道（初值左声道）。
    // AC-27（20261124_self-echo-loop）：统计窗 5s→30s——[MIC] 统计日志在 Read() 采集
    // 热路径内同步写 UART，5s 窗高频 INFO 打印被 task_wdt 实证拖死 audio_input
    // （moe_codec.cc Read 内阻塞 → 采集停摆 → 打断后上行静音从证之一）。
    static constexpr int kStatWindowSamples = 16000 * 30;  // 30s 统计窗
    // 采集数字增益：**1（不额外放大）**。2026-11-27 真机复盘撤销原「×4」设定——原调参前提
    // 是「37.5dB 模拟增益下近讲峰值仍仅 ~7000」，但当前硬件实测 MIC1 在**增益前**峰值即
    // 32768（int16 满量程削波），再 ×4 只会把削波样本原样钳位：不增加信息、只放大噪声，
    // 并把削波失真连同 AEC 残留一起喂给 WakeNet / 云端 ASR（服务端把唤醒词识别成
    // 「钓上五小时」「我要改改个电」一类乱码，并因 VAD 误判反复 abort 播报）。
    static constexpr int kDigitalGain = 1;
    // ── 模拟增益档位（ES7210 PGA，ADC 之前，采集链必需）──
    // 静默期档位：30dB（原 37.5dB 顶格）。顶格下当前硬件 MIC1 输出已打满 ADC 量程
    // （增益前峰值 32768），属模拟级削波，AEC 无法用线性滤波消除；降 7.5dB 后近讲峰值
    // 约 1.3 万（≈-8dBFS），兼顾 WakeNet 灵敏度与动态余量。
    // 播报期档位：24dB ducking（20261122_echo-clipping）——扬声器回声不再打满模拟级
    // （模拟削波 → AEC 非线性残留 → vadnet 误起音），保留既有行为。
    static constexpr float kMicAnalogGainDb = 30.0f;
    static constexpr float kMicAnalogGainDbDuck = 24.0f;
    // 削波判定阈值（|sample| ≥ 该值视为该样本已顶满量程；32767 留 1LSB 容差）。
    static constexpr int kClipLevel = 32767;
    // 声道切换的削波率门限（千分比 = 5%）：当前声道削波率越线、且另一路削波率不足其 1/4
    // 时才切换——避免"饱和 ⇒ 能量最大 ⇒ 被选中 ⇒ 继续饱和"的自锁。
    static constexpr int kMicClipSwitchPermille = 50;
    // 播报判据：最近一次 Write（真实下发播放 PCM）距今 < 该时长视为播报中；停止后保持
    // 该时长再恢复顶档（句间停顿 / 回声尾音期间不抖动档位）。
    static constexpr int64_t kMicDuckHoldUs = 500000;
    int mic_slot_ = 0;
    int64_t slot_energy_[2] = {0, 0};
    int slot_peak_[2] = {0, 0};
    // 每声道削波样本计数（统计窗内）：饱和通道不得凭「能量更高」被选为上行源——
    // 削波后能量恒为最大，旧判据会把失真的那一路永久锁死（2026-11-27 真机复盘）。
    int slot_clipped_[2] = {0, 0};
    int stat_samples_ = 0;
    float mic_gain_db_ = kMicAnalogGainDb;           // 当前生效模拟增益（仅档位变化才写寄存器）
    std::atomic<int64_t> last_write_us_{0};          // 最近播放写入时间戳（us，esp_timer；0 = 从未写）

    void EnablePa(bool on);

    // 采集通路被多方共享（唤醒检测 + 小智会话上行），按引用计数开合：
    // 任一方 StopInput 不得关掉另一方仍在用的输入（见 20261027 调试：会话结束时
    // StopChat 关输入，把刚由 SyncDetection 打开的唤醒采集一并关掉 ⇒ 之后唤醒永不触发）。
    std::mutex state_mutex_;
    int input_users_ = 0;
    bool output_open_ = false;
    std::mutex rx_mutex_;
    std::mutex tx_mutex_;
    std::vector<int16_t> rx_stereo_;  // Read 的立体声暂存（kI2sChannels × samples）
    std::vector<int16_t> tx_stereo_;  // Write 的立体声暂存

    // ── 软件参考通道（AEC 回声消除用，F-18 · moe 板）──
    // Write 时把播放 PCM 写入环形缓冲；Read 时按 ref_delay_samples_ 的时延取对应样本作为
    // 参考通道（mic 采集的回声对应「过去」写入 DAC 的 PCM，故取写指针之前的样本）。
    // 环形深度 kRefRingSamples 须 > kRefDelayMaxSamples + 单次 Read 帧长，否则取不到完整参考。
    static constexpr int kRefRingSamples = 16000 * 300 / 1000;   // 300ms 环形缓冲（16bit 单声道）
    // 参考时延（20261122_echo-clipping）：初值 80ms 为拍脑袋参数，时延不匹配会放大 AEC
    // 残留；播放期每 kRefCalIntervalUs 用 mic×参考互相关峰自动对齐（搜索范围见下）。
    static constexpr int kRefDelayInitSamples = 16000 * 80 / 1000;   // 校准前兜底初值 80ms
    static constexpr int kRefDelayMinSamples = 16000 * 10 / 1000;    // 校准搜索下限 10ms
    static constexpr int kRefDelayMaxSamples = 16000 * 150 / 1000;   // 校准搜索上限 150ms
    static constexpr int kRefCalWindowSamples = 16000 * 20 / 1000;   // 互相关窗口 20ms
    static constexpr int kRefCalStepSamples = 8;                     // 搜索步长 0.5ms
    static constexpr int64_t kRefCalIntervalUs = 2000000;            // 校准周期 2s
    // AC-25（20261124_self-echo-loop 修订，DEC-B1）：采纳阈值 0.30→0.50——真机实测弱相关
    // 震荡改写（0.31/0.54/0.55）把对齐反复扰动（1426→1682→1938→1682），0.30 挡不住噪声改写；
    // 回声混响实测相关区间 0.31~0.76，0.50 兼顾收敛与稳定（0.60 有真校准难收敛风险）。
    static constexpr float kRefCalAcceptCorr = 0.50f;                // 采纳阈值（归一化相关）
    // AC-25（20261123_bargein-echo-gate）改写策略收紧两常量：
    //   起播冷却窗——播放活跃起点后该时长内只观测不改写（起播初期 I2S 通路启停瞬态
    //   污染校准窗口，改写即重置 AEC 对齐 → 回声残留 → 应用侧误打断）；
    //   单次改写限幅——EMA 平滑后与现值差超限按 ±限幅步进钳位（防突发污染跳变）。
    static constexpr int64_t kRefCalStartupCooldownUs = 2000000;     // 起播冷却窗 2s
    static constexpr int kRefCalRewriteMaxSamples = 256;             // 单次改写限幅（≈16ms）
    std::vector<int16_t> ref_ring_;   // 单声道播放 PCM 环形缓冲
    size_t ref_write_ = 0;            // 累计写入样本数（环形索引用，只增不减）
    std::mutex ref_mutex_;
    int ref_delay_samples_ = kRefDelayInitSamples;   // 当前生效参考时延（校准动态更新）
    // 播放活跃起点（us，esp_timer）：Write 检测「静默（超 kMicDuckHoldUs 未写）→ 活跃」
    // 转换时刷新——校准改写冷却窗时间基准（输出任务写、采集任务读，atomic 防撕裂）。
    std::atomic<int64_t> playback_start_us_{0};
    std::vector<int16_t> mic_hist_;   // 原始 mic（增益前、选中声道）环形历史（校准用）
    static constexpr size_t kMicHistCap =
        static_cast<size_t>(kRefCalWindowSamples) * 2;   // mic 历史容量（40ms，> 相关窗口即可）
    size_t mic_hist_write_ = 0;       // mic 历史累计写入样本数（环形索引用）
    int64_t last_cal_us_ = 0;         // 上次校准时间戳（us，esp_timer；0 = 从未校准）
    // AC-165 对端：最近校准批次的归一化互相关峰值（0~1；输出任务写、应用层读，atomic 防撕裂）。
    std::atomic<float> last_echo_corr_peak_{0.0f};

    // 参考时延互相关校准（播放期触发，内部持 ref_mutex_）。
    void CalibrateRefDelay();

    i2c_master_bus_handle_t i2c_bus_ = nullptr;
    i2s_chan_handle_t tx_chan_ = nullptr;
    i2s_chan_handle_t rx_chan_ = nullptr;
    esp_codec_dev_handle_t out_dev_ = nullptr;  // ES8311（播放）
    esp_codec_dev_handle_t in_dev_ = nullptr;   // ES7210（采集）
    int input_rate_ = 0;
    bool mic_muted_ = false;
    bool audio_muted_ = false;
};

// D6 网络：Wi-Fi（与 1.75C 板同构，REQ-12 / F-7）。
//
// 配网入口能力：本设备**具备**开配置热点的能力，故 SupportsProvisioning() 返回 true 并实现
// AP 启停；以太网等直连设备不覆写（框架默认「不支持」）。
//
// 模式约束：Init() 只做无线栈底座（esp_netif / 事件循环 / esp_wifi_init），**不预先启用工作模式**；
// 配网时切 WIFI_MODE_APSTA（纯 AP 下 STA 接口未开、无法扫描）；退出时按需回落 STA / NULL。
class WifiNetworkDevice : public framework::NetworkDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    bool IsUp() override;

    bool SupportsProvisioning() const override { return true; }
    esp_err_t StartConfigAp() override;
    esp_err_t StopConfigAp() override;
    // —— 蓝牙（BluFi BLE）配网能力（20261103_moe-bluetooth / REQ-BT-1）——
    // 与 SoftAP 配网**并列**：手机经 BLE 下发 WiFi 凭据（广播名 Xiaozhi-Blufi）。凭据落地由
    // moe_bluetooth.cc 经 framework::Provision 保存 + ConnectWifi，与 SoftAP 配置页共用出口；
    // 仅本板覆写（框架基类默认「不支持」），保持框架板级无关。
    bool SupportsBleProvisioning() const override { return true; }
    esp_err_t StartBleProvisioning() override;
    esp_err_t StopBleProvisioning() override;
    std::string GetApSsid() const override { return ap_ssid_; }
    std::string GetApWebUrl() const override;

    // 扫描当前环境 WiFi 列表：配网态为 APSTA，阻塞扫描后回填结果；未启动/失败返回非 ESP_OK。
    esp_err_t ScanWifiAps(std::vector<framework::WifiApInfo>* out) override;

    // 凭据保存后由配网服务调用，起 STA 连接目标 AP。
    esp_err_t ConnectWifi() override;
    std::string GetLastConnectError() const override;

    // 当前 AP 信号强度（dBm）：未连接 / 读不到时返回 framework::kRssiUnknown（0）。
    // 供上层按链路质量分档放宽请求超时（弱网口径见 device/network_quality.h）。
    int GetRssi() const override;

    // 底层网络接口（websocket2）：经 EspNetwork 创建 WebSocket / TCP，解除 OTA / WS / 主题下载降级。
    ::NetworkInterface* GetNetworkInterface() override { return &network_; }

    void SetUp(bool up);

private:
    // 热点名：Xiaozhi- + MAC 末 2 字节大写十六进制（与参考工程同款，便于手机识别）。
    void BuildApSsid();

    // STA 主链路：按凭据起 STA；事件回调把 STA / IP 事件转换为链路事实并广播。
    void TryStartSta();
    static void WifiEventHandler(void* arg, esp_event_base_t base, int32_t id, void* data);

    // 连接总超时：超时未拿到 IP ⇒ 上报连接失败（分类 kTimeout）。
    static void ConnectTimeoutHandler(void* arg);
    void StartConnectTimeout();
    void StopConnectTimeout();

    // 关闭 WiFi 省电（Modem-sleep）：弱信号下省电会拉高收包时延（重传 + 唤醒延迟），
    // 表现为「已连上 WiFi 但请求频繁超时」。对齐老工程 embedded 的性能模式处置。
    void DisableWifiPowerSave();

    bool up_ = false;
    bool ap_up_ = false;                 // 配置热点是否已开启
    bool wifi_inited_ = false;           // 无线栈底座是否已初始化（Init 重入幂等守卫）
    bool wifi_started_ = false;          // esp_wifi_start 是否已调用（AP / STA 共用）
    bool sta_configured_ = false;        // STA 凭据是否已下发（APSTA 下 STA_START 的守卫）
    std::string ap_ssid_{};              // 热点名（Init 时生成，退出配网不清空）
    esp_netif_t* ap_netif_ = nullptr;    // AP netif（建一次后复用）
    esp_netif_t* sta_netif_ = nullptr;   // STA netif（先于首次 wifi start 创建）
    std::string last_error_;             // 最近一次连接失败原因
    esp_timer_handle_t connect_timer_ = nullptr;  // 连接总超时定时器

    EspNetwork network_;   // 底层网络接口（WebSocket/TCP 栈，websocket2）
};

// D11 唤醒检测：接本地语音唤醒（WakeNet）。模型从 assets 分区加载，命中经 EmitWakeWord()
// 上报硬件事实（REQ-1 / REQ-6）。无模型 / 无麦克风时优雅降级（IsAvailable=false、检测为空操作）。
//
// 采集由板级 codec 提供：StartDetection 打开 codec 输入并起采集任务，把单声道 16k PCM 喂入
// EspWakeWord；命中后回调 EmitWakeWord（只报事实，不触任何业务语义，REQ-2 / REQ-18）。
class MoeWakeDevice : public framework::WakeDevice {
public:
    esp_err_t Init() override;
    void Poll() override;

    bool IsAvailable() const override { return detector_.IsAvailable(); }
    esp_err_t StartDetection() override;
    esp_err_t StopDetection() override;

    // 唤醒词模型热装载（20261118_wakenet-switch，承 wake F-7 override）：目标在位 ⇒ 切换
    // 成功 ESP_OK（锚点日志）；本地缺失 ⇒ ESP_ERR_NOT_FOUND（保持/回退默认词，不崩）；
    // 非法名 ⇒ 拒绝。下载/校验编排归应用侧 WakeModelUpdate（wake api §6 真源）。
    esp_err_t SetWakeWordModel(const char* model_name, bool force_reload = false) override;

    // 由板级聚合注入 codec（采集事实来源，物理层内部使用，不跨越框架边界）。
    void SetCodec(framework::CodecDevice* codec) { codec_ = codec; }

private:
    static void CaptureTask(void* arg);  // 静态成员，可作为 FreeRTOS 任务入口并访问 RunCapture
    void RunCapture();

    static constexpr int kCaptureChunk = 320;  // 16k × 20ms
    // 统一模型根（20261118_wakenet-switch）：esp-sr MODEL_IN_SDCARD 目录模式；出厂仅默认词
    // 目录，下载的新模型由应用侧写入同根后经 SetModel（deinit→重扫）装载。
    static constexpr const char* kModelPath = "/assets/wake_word";

    static constexpr int kTaskStackBytes = 8192;  // WakeNet detect 栈开销大，4KB 有溢出风险

    EspWakeWord detector_;  // 唯一检测器（MultiNet 已移除，AC-33 零残留）
    framework::CodecDevice* codec_ = nullptr;
    std::vector<int16_t> stereo_buf_;  // Read 的交织帧暂存（[mic, ref] 交替，F-18）
    std::vector<int16_t> mono_buf_;    // 降混后的单声道（取 ch0 = mic，喂 WakeNet）
    TaskHandle_t task_ = nullptr;
    SemaphoreHandle_t task_exited_ = nullptr;  // 采集任务退出信号：StopDetection 等它再释放资源
    volatile bool running_ = false;
    // 启停互斥（AC-28）：StartDetection/StopDetection 同临界区，防播报期高频启停并发下
    // running_/task_ 撕裂、task_ 悬垂或被置空后 eTaskGetState 断言。
    SemaphoreHandle_t state_mutex_ = nullptr;
};

// D10 灯具（WS2812 灯链，RGB 颜色下发）：20261106_split-device-settings 批 B3（氛围灯硬件生效，
// DEC-4 定稿：覆写 framework::LampDevice::SetRgb，不另起新抽象）。
//
// 驱动范式复用原工程 led_strip（RMT）：GPIO = BOARD_PIN_RGB_DIN（43）、颜色顺序 GRB、
// max_leds = BOARD_RGB_LED_COUNT（本期默认 1，整机 BOM 确认后只改配置不改契约，CHK-4）。
// **只执行不决策**：颜色仲裁在应用侧氛围灯状态对象（共存单点，DEC-5），本设备仅 SetRgb 直通；
// Init 失败仅告警降级（SetRgb 返回 false＝不支持），不阻断启动；无轮询事实（Poll 空实现）。
class RgbLedDevice : public framework::LampDevice {
public:
    esp_err_t Init() override;
    void Poll() override {}                                    // 无轮询事实（直通致动器）
    bool SetRgb(int32_t r, int32_t g, int32_t b) override;     // 写 LED0 + refresh；返回真实成败

private:
    led_strip_handle_t strip_ = nullptr;
    bool ready_ = false;   // RMT 灯链就绪标记（Init 失败 ⇒ SetRgb 恒 false，可观察一次失败）
};

}  // namespace board_moe

#endif  // MOE_DEVICES_H_

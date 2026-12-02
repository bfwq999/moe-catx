// Waveshare ESP32-S3-Touch-AMOLED-1.75C 板内设备适配器声明
// （REQ-23：板级组件内每个设备一个 .cc）。
//
// 本头只做**声明**，供板级聚合 waveshare_amoled_175c_board.cc 以具体类型持有各设备；
// 各适配器的**实现**落在各自的 .cc：
//   waveshare_touch.cc（D1 触摸）/ waveshare_pmu.cc（D3 PMU）/ waveshare_display.cc（D4 显示）/
//   waveshare_codec.cc（D5 音频）/ waveshare_network.cc（D6 网络）。
#ifndef WAVESHARE_DEVICES_H_
#define WAVESHARE_DEVICES_H_

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "device/codec.h"
#include "device/display.h"
#include "device/network.h"
#include "device/pmu.h"
#include "device/touch.h"
#include "device/wake.h"
#include "wake_word/wake_net.h"    // EspWakeWord（共享唤醒词检测器，板级复用，REQ-6）
// 板级写死参数（BOARD_AUDIO_INPUT_REFERENCE 等）：本头内联覆写需引用其宏值。
#include "config.h"

#include "driver/i2c_master.h"
#include "driver/i2s_std.h"     // i2s_chan_handle_t（音频 codec 数据面）
#include "esp_codec_dev.h"       // esp_codec_dev_handle_t（ES8311/ES7210 codec 控制面）
#include "esp_lcd_touch.h"       // esp_lcd_touch_handle_t（CST9217 触摸，20261025_touch-wake）
#include "esp_lcd_types.h"
#include "esp_netif_types.h"
#include "esp_network.h"   // EspNetwork（78/esp-ml307：WebSocket/TCP 传输栈，REQ-18 websocket2）
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"  // 触摸检测自持任务（20261025_touch-wake）

namespace board_ws175c {

// ── 板级互动语义事件 id（moecat-home · 20261102 T21/T22）─────────────────────
// framework::Board::EventId 冻结（0..10，本期禁止改框架），互动语义 touch/picked/shaken
// 占用其后扩展位 11/12/13 —— **数值契约**与消费方 main/xiaozhi/include/device_report_policy.h
// 的 kBoardInteractTouch/Picked/Shaken 同值（注释互指，后续框架开放 EventId 扩展时应收编）。
// 本板硬件事实来源：仅触摸（CST9217 按压沿）可归一 touch；无 IMU / 姿态硬件，
// picked/shaken 无真实取数来源（由 QEMU 注入源等价验证，见 board_qemu）。
inline constexpr int32_t kWsInteractTouch = 11;   // 触摸（触摸按压沿归一）
inline constexpr int32_t kWsInteractPicked = 12;  // 拿起（本板无姿态硬件，不产出）
inline constexpr int32_t kWsInteractShaken = 13;  // 摇晃（本板无 IMU 硬件，不产出）


// D4 显示：CO5300 QSPI AMOLED 466x466，背光经面板 0x51 命令下发。
class Co5300DisplayDevice : public framework::DisplayDevice {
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
    // 带状位块绘制（EAF 引擎输出 RGB565 → 帧缓冲同为 RGB565，直拷）+ 整帧完成送显
    //（clock-theme REQ-14）。
    void BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) override;
    void FlushFrame() override;

    // 子矩形送显（20261101 真机修复「唤醒后数字人不显示」）：只推 [x1,y1)–[x2,y2) 区域。
    //
    // 背景：此前本板未覆写该入口 → 落到框架基类「退化为整屏 FlushFrame()」（display.h:63-66），
    // 于是数字人**每一帧增量脏区**都要整屏送显 434KB（cache 回写 + 30 块 QSPI 分块），
    // 单帧 50~150ms，远超其 40ms 帧预算；与时钟渲染任务并发时还会把 CO5300 panel_io 的
    // 事务池（无锁，假定「一个 panel_io 一个使用者」）打乱，两个任务一起卡死
    // → 真机表现：接管日志齐全（presenting=1 / play WRONGED）但**首帧永不提交**、屏幕无猫。
    void FlushFrameRect(int x1, int y1, int x2, int y2) override;

    // 送显在途（框架 digital-human 帧缓冲共享同步语义）：本板送显是**同步直写**，但
    // 「读帧缓冲 → 送显」与「写帧缓冲」必须互斥（否则撕裂 / 事务池竞态），故用锁占用标志
    // 表达「当前有人正在访问帧缓冲」——渲染方（数字人 / 时钟）在写帧缓冲前据此避让。
    bool PushInFlight() const override { return send_locked_.load(std::memory_order_acquire); }
    void Render(int view_id) override;
    void SetBacklight(bool on) override;
    // 百分比背光（AC-5a）：映射 0–100 → CO5300 0x51 寄存器（0–255），真调 AMOLED 背光。
    void SetBrightness(int percent) override;
    // 本板为真实硬件背光，生效方式为「真实物理变化」。
    bool BrightnessIsReal() const override { return true; }

    bool BacklightOn() const;

private:
    // 把文本以 (origin_x, origin_y) 为左上原点写进 RGB565 帧缓冲（只写像素、不送显）。
    void BlitText(int origin_x, int origin_y, const char* text, uint32_t color);
    // 背光经 CO5300 的 0x51 命令下发（无独立背光 GPIO，见 config.h BOARD_BACKLIGHT_VIA_PANEL）。
    esp_err_t SetBrightnessImpl(uint8_t brightness);

    // 送显子区域（开区间 [x0,x1)×[y0,y1)）：cache 回写 + 分块 QSPI 推送。
    // 调用方须已持有 send_mutex_（本函数内部自持，实现为「取锁→送显→放锁」的原子步）。
    bool SendRegion(int x0, int y0, int x1, int y1);
    // 帧缓冲访问互斥（20261101 真机修复）：CO5300 panel_io 的事务池无锁，假定「一个 panel_io
    // 一个使用者」；时钟渲染任务与数字人渲染任务并发送显时会互相阻塞在
    // get_trans_result(portMAX_DELAY) → 双方一起卡死（真机：唤醒后首帧永不提交）。
    // 故板级显式串行化「写帧缓冲（Clear/BlitStrip）」与「读帧缓冲送显（SendRegion）」。
    void LockFrame();
    void UnlockFrame();

    esp_lcd_panel_handle_t panel_ = nullptr;        // CO5300 面板句柄
    esp_lcd_panel_io_handle_t panel_io_ = nullptr;  // QSPI 面板 IO
    uint16_t* fb_ = nullptr;                        // RGB565 帧缓冲（置于 PSRAM，32 字节对齐）
    size_t fb_bytes_aligned_ = 0;                   // 帧缓冲实际分配/回写字节数（向上取整到 32 字节，供 esp_cache_msync）
    uint16_t* tx_buf_ = nullptr;                    // 送显中转缓冲（内部 SRAM + DMA，Init 时预分配一次并复用）
    int tx_rows_ = 0;                               // 每次 draw_bitmap 传输的行数（= tx_buf_ 能容纳的行数）
    int width_ = 0;
    int height_ = 0;
    bool usable_ = false;        // 面板 + 帧缓冲就绪
    bool backlight_on_ = true;
    SemaphoreHandle_t send_mutex_ = nullptr;  // 帧缓冲访问互斥（递归，Init 时创建；nullptr = 退化无锁）
    std::atomic<bool> send_locked_{false};   // 当前是否有人正在访问帧缓冲（供 PushInFlight 避让）
};

// D5 音频：ES8311（扬声器 DAC）+ ES7210（麦克风 ADC）+ I2S。
//
// 真实通路（与 MOE 板同芯片、同 I2C 地址）：ES8311(0x18) ← I2S DOUT8 /
// ES7210(0x40) → I2S DIN10；控制面 I2C(SDA15/SCL14)，数据面 I2S(MCLK16/BCLK9/WS45)，
// 16kHz / 16bit；AMP_ENABLE(GPIO46) 高电平开功放（本板无 AUDIO_SELECT 路由切换）。
class Es8311Es7210CodecDevice : public framework::CodecDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    void SetI2cBus(i2c_master_bus_handle_t bus) { i2c_bus_ = bus; }
    void SetMicMuted(bool muted) override;
    void SetAudioMuted(bool muted) override;
    void ApplyVolume() override;  // 「调节声音」MCP 工具落点：把当前音量写入 ES8311

    int InputSampleRate() const override { return input_rate_; }
    // F-18/T-22：本板 ES7210 采集 2 通道——通道 0 = 麦克风，通道 1 = 播放参考（回声消除用）。
    // 与老项目同款 1.75C 板（BoxAudioCodec + AUDIO_INPUT_REFERENCE=true）接法一致。
    // 无参考通道的板沿用框架默认（false / 1），维持半双工（AC-103）。
    bool input_reference() const override {
        return BOARD_AUDIO_INPUT_REFERENCE != 0;
    }
    int input_channels() const override {
        return input_reference() ? 2 : 1;
    }
    esp_err_t StartInput(framework::AudioFrameCallback cb, void* ctx) override;
    void StopInput() override;
    esp_err_t StartOutput(framework::AudioFrameCallback cb, void* ctx) override;
    void StopOutput() override;
    int Read(int16_t* dest, int samples) override;
    int Write(const int16_t* data, int samples) override;

    bool MicMuted() const { return mic_muted_; }
    bool AudioMuted() const { return audio_muted_; }

private:
    void EnablePa(bool on);

    i2c_master_bus_handle_t i2c_bus_ = nullptr;  // 共享 PMU 创建的 I2C 主总线
    i2s_chan_handle_t tx_chan_ = nullptr;
    i2s_chan_handle_t rx_chan_ = nullptr;
    esp_codec_dev_handle_t out_dev_ = nullptr;  // ES8311（播放）
    esp_codec_dev_handle_t in_dev_ = nullptr;   // ES7210（采集）
    int input_rate_ = 0;
    bool mic_muted_ = false;
    bool audio_muted_ = false;
};

// D3 PMU：AXP2101（充电状态 / SOC）。Init 建立 I2C 主总线并保存句柄，
// 经 I2cBus() 供同板触摸适配器共享（CST9217 与 PMU 同总线 SDA15/SCL14，
// 20261025_touch-wake；装配次序契约 PMU 先于触摸保证总线先建）。
//
// moecat-home（20261102 T21）：Poll() 实现周期采集——读 AXP2101 SOC / 充电态寄存器，
// 变化判定（SOC ≥1% 或充电翻转）后经 EmitBatt / EmitChargerIn / EmitChargerOut 投递
// 框架 PMU 事件（状态机投影 ctx_.soc / ctx_.charger，main 侧上报 device_state）。
// I2C 读失败保留上次有效值、留日志、不投递；SOC 越界钳制 [0,100]。
// 采集驱动：Init 内建**自持周期任务**（本工程 Board::Poll 无生产调度点——触摸 / 唤醒
// 同为自持任务先例）；Poll() 本身带节流闸（不足一个采样周期直接返回），任何调用方驱动皆安全。
class Axp2101PmuDevice : public framework::PmuDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    bool IsCharging() override;
    uint8_t GetSoc() override;

    void SetCharging(bool charging);
    void SetSoc(uint8_t soc);

    // 板级内共享 I2C 总线取用点（触摸挂入同一总线；不加锁——i2c_master 自带事务互斥）。
    i2c_master_bus_handle_t I2cBus() const { return i2c_bus_; }

private:
    // 自持采集任务：按 BOARD_PMU_POLL_PERIOD_MS 周期调用 Poll()。
    static void PollTask(void* arg);

    bool charging_ = false;
    uint8_t soc_ = 100;
    bool has_sample_ = false;     // 是否完成首次有效读取（首个有效值必投递，供 main 首报）
    int64_t last_poll_us_ = 0;    // 上次成功读取时刻（us，esp_timer；Poll() 节流闸基准）
    i2c_master_bus_handle_t i2c_bus_ = nullptr;  // I2C 主总线句柄（本板唯一，触摸共享）
    i2c_master_dev_handle_t axp_dev_ = nullptr;  // AXP2101 I2C 从设备句柄
    TaskHandle_t poll_task_ = nullptr;           // 自持采集任务句柄（Init 创建）
};

// D1 触摸：CST9217（I2C 0x5A，共享 PMU 的 I2C 主总线；20261025_touch-wake / REQ-10）。
//
// 20ms 自持任务轮询读取（参考工程同款），按压沿（无触→有触）= 一次**点击屏幕**手势；
// 语义归一在板级（SetOnClick 注入出口，板级广播 `Board::kVoiceListening`，与 BOOT 单击
// 同向），本设备不感知状态。检测不经 Board::Poll（轮询入口生产代码无人驱动）。
// 驱动创建失败仅告警降级（无点击投递、ReadTouch 恒 false），不阻断其它通路。
//
// moecat-home（20261102 T21/T22）：新增 SetOnPress 按压沿出口（硬件事实：用户触摸屏幕），
// 板级据此归一为互动语义事件 kBoardInteractTouch 供 main 上报 device_event；三击唤醒
// 路径（SetOnClick）不受影响。
class Cst9217TouchDevice : public framework::TouchDevice {
public:
    esp_err_t Init() override;
    void Poll() override {}  // 检测为自持任务驱动，轮询入口空实现
    bool ReadTouch(int* x, int* y) override;

    // 板级注入共享 I2C 总线（来自 PMU，装配次序契约保证 PMU 先于触摸初始化）。
    void SetI2cBus(i2c_master_bus_handle_t bus) { i2c_bus_ = bus; }
    // 板级注入归一出口：每判定到一次点击回调一次（板级把点击归一为语义事件）。
    void SetOnClick(std::function<void()> cb) { on_click_ = std::move(cb); }
    // 板级注入按压沿出口（moecat-home）：每次「无触→有触」回调一次（触摸互动硬件事实）。
    void SetOnPress(std::function<void()> cb) { on_press_ = std::move(cb); }

private:
    // 自持检测任务：轮询读触摸点，按压沿判定后回调归一出口。
    static void TouchTask(void* arg);
    // 三击判定（20261025_touch-triple）：累计 3 次点击（窗口内）才调 on_click_ 广播。
    void RegisterClick();

    static constexpr int64_t kTripleClickWindowUs = 500000;  // 500ms（防误碰三击窗口）

    i2c_master_bus_handle_t i2c_bus_ = nullptr;   // 共享 I2C 总线（板级注入，PMU 所有）
    esp_lcd_panel_io_handle_t tp_io_ = nullptr;   // 触摸 I2C panel IO
    esp_lcd_touch_handle_t touch_ = nullptr;      // CST9217 触摸设备句柄
    TaskHandle_t task_ = nullptr;
    std::function<void()> on_click_;
    std::function<void()> on_press_;  // 按压沿出口（moecat-home 互动事实，板级归一用）
    bool pressed_ = false;          // 按压沿状态（释放后再武装，防连发）
    uint8_t click_count_ = 0;       // 三击计数（窗口内累计）
    int64_t last_click_us_ = 0;     // 上次点击时间戳（us，esp_timer）
};

// D6 网络：WiFi（该板为 WifiBoard 派生）。
//
// 配网入口能力（wifi-provisioning REQ-2）：WiFi 设备**具备**开启配置热点的能力，
// 故 SupportsProvisioning() 返回 true 并实现 AP 启停；以太网等直连设备不覆写
// （框架默认「不支持」，进配网态也不做无效动作，REQ-7）。
//
// 模式约束：Init() 只做无线栈底座（esp_netif / 事件循环 / esp_wifi_init），**不启用工作模式**；
// 配网时切 WIFI_MODE_APSTA（而非纯 AP —— AP-only 下 STA 接口未开，无法扫描 WiFi 列表，
// 见 ScanWifiAps；REQ-13①）；退出时按需回落 WIFI_MODE_STA / WIFI_MODE_NULL。
class WifiNetworkDevice : public framework::NetworkDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    bool IsUp() override;

    bool SupportsProvisioning() const override { return true; }
    esp_err_t StartConfigAp() override;
    esp_err_t StopConfigAp() override;
    std::string GetApSsid() const override { return ap_ssid_; }
    std::string GetApWebUrl() const override;

    // 扫描当前环境 WiFi 列表（REQ-13①）：配网态为 APSTA，阻塞扫描后回填结果。
    // 无线栈未启动 / 扫描失败返回非 ESP_OK，配置页据此退化为纯手动输入（REQ-13③）。
    esp_err_t ScanWifiAps(std::vector<framework::WifiApInfo>* out) override;

    // 触发 WiFi 连接尝试（wifi-provisioning REQ-14）：凭据已保存后由配网服务调用，起 STA 连接目标 AP。
    esp_err_t ConnectWifi() override;
    // 最近一次连接失败原因（wifi-provisioning REQ-15）：由 STA_DISCONNECTED 的 reason 映射。
    std::string GetLastConnectError() const override;

    // 当前 AP 信号强度（dBm）：未连接 / 读不到时返回 framework::kRssiUnknown（0）。
    // 供上层按链路质量分档放宽请求超时（弱网口径见 device/network_quality.h）。
    int GetRssi() const override;

    // 返回底层网络接口（websocket2）：经 EspNetwork 创建 WebSocket / TCP，与 QEMU 板同构
    // （REQ-1/REQ-18）。此前未覆写时返回基类默认 nullptr，导致 OTA / WS 在 WiFi 板被跳过。
    ::NetworkInterface* GetNetworkInterface() override { return &network_; }

    void SetUp(bool up);

private:
    // 生成热点名：Xiaozhi- + MAC 末 2 字节大写十六进制（与参考工程 ssid_prefix 同款，便于手机识别）。
    void BuildApSsid();

    // STA 主链路（specs/board-waveshare-amoled-175c 批次）：按已配网凭据起 STA 联网，配网态
    // 不启；事件回调把 STA / IP 事件转换为链路事实（就绪 / 断开 / 失败）并退避重连。
    void TryStartSta();
    static void WifiEventHandler(void* arg, esp_event_base_t base, int32_t id, void* data);

    // 连接总超时（REQ-17）：超时未拿到 IP ⇒ 上报连接失败。
    static void ConnectTimeoutHandler(void* arg);
    void StartConnectTimeout();
    void StopConnectTimeout();

    // 关闭 WiFi 省电（Modem-sleep）：弱信号下省电会拉高收包时延（重传 + 唤醒延迟），
    // 表现为「已连上 WiFi 但请求频繁超时」。对齐老工程 embedded 的性能模式处置。
    void DisableWifiPowerSave();

    bool up_ = false;
    bool ap_up_ = false;                 // 配置热点是否已开启
    bool wifi_inited_ = false;           // 无线栈底座是否已初始化（Init 重入幂等守卫）
    bool wifi_started_ = false;          // esp_wifi_start 是否已调用（AP / STA 共用，避免重复 start）
    bool sta_configured_ = false;        // STA 凭据是否已下发（APSTA 下 WIFI_EVENT_STA_START 的守卫：
                                         // 配网态无凭据，不得因 STA_START 触发无效连接，REQ-13①）
    std::string ap_ssid_{};              // 热点名（Init 时生成，退出配网不清空）
    esp_netif_t* ap_netif_ = nullptr;    // AP netif（建一次后复用，不反复创建销毁）
    esp_netif_t* sta_netif_ = nullptr;   // STA netif（首次联网时创建）
    std::string last_error_;             // 最近一次连接失败原因（REQ-15）
    esp_timer_handle_t connect_timer_ = nullptr;  // 连接总超时定时器（REQ-17）

    EspNetwork network_;   // 底层网络接口（WebSocket/TCP 栈，REQ-1/REQ-18 websocket2）
};

// D11 唤醒检测：接本地语音唤醒（WakeNet）。模型从 assets 分区加载，命中经 EmitWakeWord()
// 上报硬件事实（REQ-1 / REQ-6）。无模型 / 无麦克风时优雅降级（IsAvailable=false、检测为空操作）。
//
// 采集由板级 codec 提供：StartDetection 打开 codec 输入并起采集任务，把单声道 PCM 喂入
// EspWakeWord；命中后回调 EmitWakeWord（只报事实，不触任何业务语义，REQ-2 / REQ-18）。
class WaveshareWakeDevice : public framework::WakeDevice {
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
    // 采集任务：从 codec 读立体声帧、取左声道降混为单声道后喂入检测器。
    static void CaptureTask(void* arg);  // 静态成员，可作为 FreeRTOS 任务入口并访问 RunCapture
    void RunCapture();

    static constexpr int kCaptureChunk = 320;  // 16k × 20ms
    // 统一模型根（20261118_wakenet-switch）：esp-sr MODEL_IN_SDCARD 目录模式；出厂仅默认词
    // 目录，下载的新模型由应用侧写入同根后经 SetModel（deinit→重扫）装载。
    static constexpr const char* kModelPath = "/assets/wake_word";

    EspWakeWord detector_;  // 唯一检测器（MultiNet 已移除，AC-33 零残留）
    framework::CodecDevice* codec_ = nullptr;
    std::vector<int16_t> stereo_buf_;
    std::vector<int16_t> mono_buf_;
    TaskHandle_t task_ = nullptr;
    bool running_ = false;
};

}  // namespace board_ws175c

#endif  // WAVESHARE_DEVICES_H_

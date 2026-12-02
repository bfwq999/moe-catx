// QEMU 虚拟板设备适配器声明（REQ-23：板级组件内每个设备一个 .cc）。
//
// 本头只做**声明**，供板级聚合 qemu_board.cc 以具体类型持有各设备；
// 各适配器的**实现**落在各自的 .cc：
//   qemu_display.cc（D4 显示）/ qemu_codec.cc（D5 音频）/ qemu_network.cc（D6 网络）。
#ifndef QEMU_DEVICES_H_
#define QEMU_DEVICES_H_

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "device/codec.h"
#include "device/display.h"
#include "device/network.h"
#include "device/pmu.h"   // framework::PmuDevice（moecat-home T24：QEMU 虚拟 PMU 基类）
#include "device/wake.h"
#include "wake_word/wake_net.h"   // EspWakeWord（共享唤醒词检测器，F-10）
#include "esp_eth.h"
#include "esp_network.h"   // EspNetwork（78/esp-ml307：WebSocket/TCP 传输栈，REQ-1 websocket2）
#include "esp_lcd_types.h"
#include "esp_netif.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

namespace board_qemu {

// ── 板级互动语义事件 id（moecat-home · 20261102 T24）─────────────────────────
// framework::Board::EventId 冻结（0..10，本期禁止改框架），互动语义 touch/picked/shaken
// 占用其后扩展位 11/12/13 —— **数值契约**与消费方 main/xiaozhi/include/device_report_policy.h
// 的 kBoardInteractTouch/Picked/Shaken 同值（注释互指，后续框架开放 EventId 扩展时应收编）。
// QEMU 无真实硬件：三类互动经 REPL `home` 命令等价注入（板内归一后投递，与真机同构）。
inline constexpr int32_t kQemuInteractTouch = 11;   // 触摸
inline constexpr int32_t kQemuInteractPicked = 12;  // 拿起
inline constexpr int32_t kQemuInteractShaken = 13;  // 摇晃


// D4 显示：QEMU 虚拟 RGB 面板（分辨率 / 位深取自板级配置，见 config.h 的 BOARD_DISPLAY_*）。
class QemuDisplayDevice : public framework::DisplayDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    int Width() const override { return width_; }
    int Height() const override { return height_; }
    void Clear() override;
    void DrawText(int x, int y, const char* text, uint32_t color = 0xFFFFFFFF) override;
    // 设备便捷接口：用本设备字形度量把文本居中绘制（居中布局由设备按自身度量计算，
    // 具体显示内容 text 仍由调用方传入）。
    void DrawTextCentered(const char* text, uint32_t color = 0xFFFFFFFF);
    void DrawTextCenteredAt(const char* text, int y, uint32_t color = 0xFFFFFFFF) override;
    void Refresh() override;
    // 带状位块绘制（EAF 引擎输出 RGB565 → 帧缓冲 XRGB8888）+ 整帧完成送显（clock-theme REQ-14）。
    void BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) override;
    void FlushFrame() override;
    // 仅送显子矩形（开区间端点）：数字人舞台尺寸小于面板，只推舞台区域即可，
    // 送显数据量约降 40%（design §19.4 优化）；其余场景仍推整屏。
    void FlushFrameRect(int x1, int y1, int x2, int y2) override;
    void SetBacklight(bool on) override;
    // 百分比背光（AC-5c）：QEMU 虚拟面板无真实背光硬件，SetBrightness 仅改变像素增益
    // （brightness_factor_），送显时按 factor 缩放帧缓冲，属「仿真」而非真实物理变化。
    void SetBrightness(int percent) override;

    // 帧缓冲直取通道（digital-human REQ-5）：返回面板线性帧缓冲（32bpp XRGB8888），
    // 显示通路未就绪（降级）返回 nullptr，调用方自行判空降级。
    void* GetFramebuffer() override { return fb_; }

    // 送显在途查询（digital-human 帧缓冲共享同步）：送显任务（RefreshTask）正忙等 QEMU 取帧
    // 期间为 true，此刻帧缓冲正被读取，直接写帧缓冲的渲染方（数字人）须避让，否则并发读写
    // 撕裂画面。同步直写的 GC9B72 面板无此语义。
    bool PushInFlight() const override { return refresh_running_; }

    bool BacklightOn() const;

    // ── test-only 观测（idf.py ut，design §19.4 送显优化）──────────────────────
    // 只读暴露内部送显状态，供 QEMU 目标 UT 断言「FlushFrameRect 记录的子矩形」与面板就绪；
    // 不参与运行逻辑、不改变行为。
    bool usable() const { return usable_; }
    // 送显任务**实际进入**面板驱动 draw_bitmap 的累计次数（test-only 观测）：
    // TriggerFlush / 信号量只代表「有帧待推」的请求，唯有本计数持续增长才代表送显任务
    // 真正抢到 CPU 把帧推给了面板。回归哨兵：送显任务被同核渲染任务饿死时它停止增长。
    uint32_t push_count() const { return push_count_.load(std::memory_order_relaxed); }
    // 最近一次送显交给面板驱动的**源缓冲指针**（= 帧缓冲内对应子区域，线性 stride = 面板宽）。
    // QEMU 虚拟面板设备现按面板 stride 读源（esp_rgb.c 已修复），整屏/子矩形统一直推帧缓冲
    // 子区域；供 UT 断言源确实指向帧缓冲对应偏移（而非错误地把面板 stride 当矩形宽传出）。
    const void* last_flush_src() const { return flush_src_; }
    int last_flush_x1() const { return flush_x1_; }
    int last_flush_y1() const { return flush_y1_; }
    int last_flush_x2() const { return flush_x2_; }
    int last_flush_y2() const { return flush_y2_; }
    // 亮度仿真增益观测（test-only，对应私有 brightness_factor_）：QEMU 无真实背光，
    // SetBrightness 仅改写该值并在送显时按它缩放帧缓冲；供 UT 断言百分比→增益映射与真调仿真路径。
    float brightness_factor() const { return brightness_factor_; }

    // 送显内容捕获（test-only）：SetCaptureSink 指定缓冲后，每次 TriggerFlush 在把源交给面板
    // **之前**同步把本次送显矩形（= 输入到设备的内容）紧凑化拷入；capture() 取回供 UT 分块比对。
    // 等价于在 display.h 送显出口拦截输送内容，不依赖 QEMU 内部。
    void SetCaptureSink(uint32_t* buf, size_t px) { cap_buf_ = buf; cap_px_ = px; cap_w_ = cap_h_ = 0; }
    const uint32_t* capture() const { return cap_buf_; }
    int capture_w() const { return cap_w_; }
    int capture_h() const { return cap_h_; }

private:
    // 送显：面板驱动的刷新内部会忙等 QEMU 取走内容，故放在**常驻任务**里执行
    //（Init 一次性创建，Refresh 只置脏 + 给信号量唤醒），避免「无图形后端时忙等不返回」
    // 卡死启动流程（REQ-37④），同时消除每帧 xTaskCreatePinnedToCore 失败刷屏（偏差 15 / AC-19）。
    void StartRefreshTask();
    // 置本次送显子矩形（开区间端点）并唤醒送显任务；full 屏时传 (0,0,width_,height_)。
    void TriggerFlush(int x1, int y1, int x2, int y2);
    static void RefreshTaskEntry(void* arg);
    void RefreshTask();

    // 把文本以 (origin_x, origin_y) 为左上原点写进帧缓冲（只写像素、不送显）。
    void BlitText(int origin_x, int origin_y, const char* text, uint32_t color);

    // QEMU 虚拟 RGB 面板及其线性帧缓冲；nullptr = 显示通路未就绪（降级，REQ-37④）。
    // 帧缓冲为 32bpp XRGB8888（见 qemu_display.cc 根因说明：QEMU 固定按 32bpp 渲染）。
    esp_lcd_panel_handle_t panel_ = nullptr;
    uint32_t* fb_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool usable_ = false;
    volatile bool refresh_running_ = false;  // 送显任务在跑（去重，避免任务堆积）
    // 送显任务实际推帧次数（test-only，见 push_count()）；仅统计语义，不影响行为。
    std::atomic<uint32_t> push_count_{0};
    // 有「尚未送显」的新绘制内容：送显任务收尾时据它再送一次，保证最后一次绘制必达面板
    // （否则上一帧未送完时新请求被丢弃，后画内容永远上不了屏；wifi-provisioning AC-11 修复）。
    volatile bool dirty_ = false;
    // 常驻送显任务的唤醒信号量与句柄（Init 一次性创建，见 StartRefreshTask / RefreshTask）。
    SemaphoreHandle_t refresh_sem_ = nullptr;
    TaskHandle_t refresh_task_ = nullptr;
    bool backlight_on_ = true;
    float brightness_factor_ = 1.0f;   // 亮度仿真增益（0..1），1=全亮
    uint32_t* scaled_buf_ = nullptr;   // 亮度缩放中转缓冲（懒分配，全帧 32bpp）
    // 最近一次送显交给驱动的源指针（test-only 观测：last_flush_src()）：= 帧缓冲内对应子区域
    // （线性 stride = 面板宽）。QEMU 设备现按面板 stride 读源，整屏/子矩形统一直推，无需紧凑缓冲。
    const void* flush_src_ = nullptr;
    // 送显内容捕获缓冲（test-only，由 SetCaptureSink 提供）：TriggerFlush 同步把送显源矩形
    // 紧凑化写入，供 UT 验证「输入到设备的内容」正确。
    uint32_t* cap_buf_ = nullptr;
    size_t cap_px_ = 0;
    int cap_w_ = 0, cap_h_ = 0;
    // 本次送显子矩形（开区间端点，像素坐标）；Refresh/FlushFrame 用整屏、FlushFrameRect 用舞台区域。
    int flush_x1_ = 0;
    int flush_y1_ = 0;
    int flush_x2_ = 0;
    int flush_y2_ = 0;
};

// D5 音频：QEMU 虚拟音频设备（MMIO 0x6000F000）。
class QemuCodecDevice : public framework::CodecDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    void SetMicMuted(bool muted) override;
    void SetAudioMuted(bool muted) override;

    bool MicMuted() const;
    bool AudioMuted() const;

    // D16：接入系统声音（MMIO 0x6000F000 虚拟音频设备，参考原 embedded QemuAudioCodec）。
    int InputSampleRate() const override { return 16000; }   // 16kHz / 16bit / mono
    esp_err_t StartInput(framework::AudioFrameCallback cb, void* ctx) override;
    void StopInput() override;
    esp_err_t StartOutput(framework::AudioFrameCallback cb, void* ctx) override;
    void StopOutput() override;
    void ApplyVolume() override;  // 「调节声音」MCP 工具落点：换算为写入样本缩放系数
    int Read(int16_t* dest, int samples) override;
    int Write(const int16_t* data, int samples) override;

    // AEC 参考通道（F-9 · 20261116_qemu-afe）：参考能力生效返回 true（QEMU CTRL b3
    // ref_en 写后读回一致），input_channels 相应返回 2（交织 [mic, ref] 帧，samples=
    // 总交织样本数、帧数=samples/2）；旧 QEMU/未生效退化为 false/1（mono 半双工）。
    // 语义与 moE/waveshare 板对齐（能力 = 设备属性，不随会话启停变化）。
    bool input_reference() const override;
    int input_channels() const override;

private:
    bool mic_muted_ = false;
    bool audio_muted_ = false;
    bool present_ = false;   // 探测到 0x6000F000 虚拟音频设备（patched QEMU）
    // QEMU 参考通道能力（CTRL b3 写后读回协商；旧 QEMU 二进制会掩掉 b3 ⇒ false）。
    bool ref_capable_ = false;
    // 惰性一次性探测（qemu-afe）：应用装配（步③）早于板级 Init（步④），音频任务可能
    // 抢在 codec Init 前调 input_reference()/input_channels() 装配 AFE——getter 内经
    // call_once 保证「先探测后取值」任意时序下都正确（探测含签名 + ref_en 协商）。
    void EnsureDetected() const;
    mutable std::once_flag detect_once_;
    // 音量缩放系数（0.0-1.0）：虚拟音频无硬件音量寄存器，写入样本时按此缩放使宿主侧可闻变化。
    float out_volume_scale_ = 1.0f;
};

// D6 网络：QEMU OpenEth 虚拟 NIC。
class QemuNetworkDevice : public framework::NetworkDevice {
public:
    esp_err_t Init() override;
    void Poll() override;
    bool IsUp() override;

    // 真实口径（REQ-45①）：读 NVS 有无 WiFi 凭据，无则启动自动进配网态、有则进运行态
    // （取代原「以太网直连 ⇒ false」；QEMU 作为配网链路验证载体时按真实设备行为）。
    bool RequiresProvisioning() const override;

    // 模拟配网（wifi-provisioning 增量 REQ-9）：QEMU 无真实无线，但须能跑通「配网模式」链路，
    // 故声明支持配网、AP 启停为空实现（不启动真实热点），由模拟热点名 / 配置页地址参与流程。
    bool SupportsProvisioning() const override { return true; }
    esp_err_t StartConfigAp() override;    // 空实现：只打印、返回 ESP_OK
    esp_err_t StopConfigAp() override;     // 空实现：只打印、返回 ESP_OK
    std::string GetApSsid() const override { return "Xiaozhi-QEMU"; }
    // QEMU 无真实无线热点：配置页 HTTP 服务跑在 guest 以太网（slirp，IP 10.0.2.15）的 80 端口，
    // 经启动参数 `-nic user,hostfwd=tcp::8088-:80` 转发到宿主机的 8088 端口；故此处返回宿主机
    // 回环可达的真实地址，而非真机 softAP 的 192.168.4.1（QEMU 下 guest 无此地址且 host 不可直连）。
    std::string GetApWebUrl() const override { return "http://127.0.0.1:8088"; }

    // 扫描 WiFi 列表（REQ-13①）：QEMU 无真实无线，返回固定模拟列表，使配置页「扫描 → 选取」
    // 交互在无 WiFi 环境下亦完整可验证；实现不涉及任何 esp_wifi。
    esp_err_t ScanWifiAps(std::vector<framework::WifiApInfo>* out) override;

    // 触发 WiFi 连接尝试（wifi-provisioning REQ-14）：QEMU 无真实无线，已配网则补投 kNetworkUp
    // 模拟「连接成功」（与 Init 重入策略一致），否则返回 ESP_FAIL。
    esp_err_t ConnectWifi() override;
    // 最近一次连接失败原因（wifi-provisioning REQ-15）：QEMU 无真实失败，返回空串。
    std::string GetLastConnectError() const override;

    // 返回 OpenEth netif 的当前 IPv4 地址（未连接返回空串）。
    std::string GetIp() const override;

    // 返回底层网络接口（websocket2）：经 EspNetwork 创建 WebSocket / TCP（REQ-1）。
    ::NetworkInterface* GetNetworkInterface() override { return &network_; }

    void SetUp(bool up);

private:
    // 默认事件循环（ETH/IP 事件所在）的回调：链路连接 / 拿到 IP。
    static void EthEventHandler(void* arg, esp_event_base_t base, int32_t id, void* data);
    static void GotIpEventHandler(void* arg, esp_event_base_t base, int32_t id, void* data);

    esp_netif_t* eth_netif_ = nullptr;   // OpenEth netif 句柄
    esp_eth_handle_t eth_handle_ = nullptr;
    bool up_ = false;
    EspNetwork network_;                 // 底层网络接口（WebSocket/TCP 栈，REQ-1 websocket2）
};

// D11 唤醒检测：QEMU 本地语音唤醒真检测（F-10 · 20261117_qemu-wake；20261118_wakenet-switch
// 改写为单 WakeNet 检测器 + 唤醒词热装载承载面）。
//
// 检测链路（AC-16~20 + AC-24）：Init() 从 assets 统一模型根 /assets/wake_word 加载出厂默认词
// 模型（wn9l_nihaoxiaozhi_tts3）；检测开启后经 QemuCodecDevice 采集（input_reference 分支：
// mono 直取 / ref_en 交织 DecodeMicCh0 取 ch0 降混）喂入检测器；命中 EmitWakeWord（检测器
// 词值随装载模型变化）走既有收敛入口（下游会话语义归 wake/xiaozhi-service，本设备只报硬件
// 事实，wake REQ-2 纪律）。SetWakeWordModel 热装载（承 wake F-7）：目标缺失 ⇒ ESP_ERR_NOT_FOUND
// 保持/回退默认词、非法名拒绝，不崩。REPL wake 语义命令共存。
// 〔MultiNet 称呼命令词检测（EspMultiNet + SetWakeCommand + mn6 资产 + PSRAM 门）随
// 20261118_wakenet-switch 整体移除，历史口径见 qemu F-10 变更记录与台账。〕
class QemuWakeDevice : public framework::WakeDevice {
public:
    esp_err_t Init() override;
    void Poll() override;

    bool IsAvailable() const override { return detector_.IsAvailable(); }
    esp_err_t StartDetection() override;
    esp_err_t StopDetection() override;

    // 唤醒词模型热装载（20261118_wakenet-switch AC-24，承 wake F-7 override）：目标在位
    // ⇒ 切换成功 ESP_OK（锚点日志）；本地缺失 ⇒ ESP_ERR_NOT_FOUND（保持/回退默认词，不崩）；
    // 非法名 ⇒ 拒绝。下载/校验编排归应用侧 WakeModelUpdate（wake api §6 真源）。
    esp_err_t SetWakeWordModel(const char* model_name, bool force_reload = false) override;

    // 由板级聚合注入 codec（采集事实来源，物理层内部使用，不跨越框架边界，同 moE/waveshare）。
    void SetCodec(framework::CodecDevice* codec) { codec_ = codec; }

    // test-only 只读 getter（UT 断言热装载后当前模型名，不改运行行为，L1-QEMU 约定）。
    const std::string& CurrentModelNameForTest() const { return detector_.CurrentModelName(); }

private:
    // 采集任务：从 codec 读样本（mono 直取 / 交织取 ch0 降混）后双喂两检测器。
    static void CaptureTask(void* arg);  // 静态成员，可作为 FreeRTOS 任务入口并访问 RunCapture
    void RunCapture();

    static constexpr int kCaptureChunk = 320;  // 16k × 20ms
    // 统一模型根（20261118_wakenet-switch）：esp-sr MODEL_IN_SDCARD 目录模式；出厂仅默认词
    // 目录，下载的新模型由应用侧写入同根后经 SetModel（deinit→重扫）装载。
    static constexpr const char* kModelPath = "/assets/wake_word";

    EspWakeWord detector_;  // 唯一检测器（MultiNet 已移除，AC-33 零残留）
    framework::CodecDevice* codec_ = nullptr;
    std::vector<int16_t> capture_buf_;  // Read 暂存（按交织容量分配，mono 模式够用）
    std::vector<int16_t> mono_buf_;     // 降混后的单声道（喂 WakeNet）
    TaskHandle_t task_ = nullptr;
    volatile bool running_ = false;
};

// D3 PMU：QEMU 虚拟电源管理（moecat-home · 20261102 T24 等价输入注入）。
//
// QEMU 无真实 AXP2101：SOC / 充电态由 REPL 命令注入（`pmu soc <n>` / `pmu charging <0|1>` /
// `pmu show`），经与真机板（board_waveshare_amoled_175c Axp2101PmuDevice）**同构**的
// 变化判定链路投递框架事件——首个有效样本必投、SOC ≥1% 或充电翻转才投
//（EmitBatt / EmitChargerIn / EmitChargerOut），供状态机投影 ctx_.soc / ctx_.charger
// 与 main 侧 device_state 上报（AC-29 / AC-30 的 QEMU 验证源）。
class QemuPmuDevice : public framework::PmuDevice {
public:
    esp_err_t Init() override { return ESP_OK; }  // 虚拟设备：无硬件初始化
    void Poll() override {}                       // 注入式设备：Set* 即时投递，无周期采样

    bool IsCharging() override { return charging_; }
    uint8_t GetSoc() override { return soc_; }

    // 测试设值接口（签名与真机板一致）：注入即按变化判定投递事件。
    void SetCharging(bool charging);
    void SetSoc(uint8_t soc);

    // REPL 命令入口（qemu_board 经 esp_console func_w_context 注入本设备）：
    // `pmu soc <0-100>` / `pmu charging <0|1>` / `pmu show`。返回值即 esp_console 退出码。
    int CmdPmu(int argc, char** argv);

private:
    bool charging_ = false;
    uint8_t soc_ = 100;
    bool has_sample_ = false;  // 是否完成首个有效注入（首样本必投递，供 main 首报）
};

}  // namespace board_qemu

#endif  // QEMU_DEVICES_H_

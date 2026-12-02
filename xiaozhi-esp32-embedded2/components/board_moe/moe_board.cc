// MOE-CAT XD（DESKBOT V1.1）板级聚合（REQ-2 / REQ-12 / REQ-23 / REQ-31）。
//
// 本文件属**板级组件** components/board_moe/（REQ-12：每板一独立组件），只落「板级聚合」：
// 设备适配器的实现按设备拆分到 moe_touch.cc（D1 触摸）/ moe_display.cc（D4 显示）/
// moe_codec.cc（D5 音频）/ moe_wake.cc（D11 唤醒）/ moe_rgb.cc（D10 灯具 WS2812，
// 20261106_split-device-settings 批 B3），本文件不承载任何设备实现。
//
// 输入职责（REQ-31）：板级自持输入源（GPIO 中断 / 按键任务 / 触摸 / IMU），在**板级实现内部**
// 完成「物理信号 → 语义事件」归一后直接广播；触摸点击（20261025_touch-wake）与后续按键 /
// IMU 批次在此接入归一出口。

#include "device/board.h"
#include "device/board_declare.h"

#include "config.h"
#include "moe_devices.h"

namespace framework {

// MOE-CAT XD 板（D0 根设备）：聚合 D1 触摸 / D4 显示 / D5 音频 / D6 网络 / D10 灯具 / D11 唤醒。
// 后续批次在此追加 D2 IMU / D3 电源 / D8 LED。
class MoeBoard : public Board {
public:
    const char* GetBoardType() const override { return BOARD_TYPE_NAME; }

    esp_err_t Init() override {
        // 显示先于音频：屏幕上电初始化含 120ms 复位等待与背光开启，先点亮可尽早给出可见反馈。
        display_.Init();
        codec_.Init();
        wake_.SetCodec(&codec_);  // 注入采集来源，供唤醒检测取帧
        wake_.Init();             // D11 唤醒检测（无模型时降级：IsAvailable=false）
        // D6 网络：建无线栈底座，按凭据起 STA（配网态不主动联网）。失败仅降级、不阻断开机。
        network_.Init();
        // D10 灯具（WS2812，20261106_split-device-settings 批 B3）：建 RMT 灯链；
        // 失败仅降级（SetRgb 返回不支持）、不阻断开机（AC-5②③）。
        rgb_.Init();
        // D1 触摸（20261025_touch-wake）：点击屏幕手势在板内归一为唤起聆听
        //（与 BOOT 单击同向），方向判定归主工程状态机；创建失败仅降级不阻断。
        touch_.SetOnClick([this]() { EmitInput(Board::kVoiceListening); });
        touch_.Init();
        return ESP_OK;
    }

    void Poll() override {
        display_.Poll();
        codec_.Poll();
        wake_.Poll();
        network_.Poll();
        touch_.Poll();  // 空实现：触摸检测为自持任务驱动（保聚合结构一致）
        rgb_.Poll();    // 空实现：直通致动器无轮询事实（保聚合结构一致）
    }

    TouchDevice* GetTouch() override { return &touch_; }
    DisplayDevice* GetDisplay() override { return &display_; }
    CodecDevice* GetCodec() override { return &codec_; }
    WakeDevice* GetWake() override { return &wake_; }
    NetworkDevice* GetNetwork() override { return &network_; }
    LampDevice* GetLamp() override { return &rgb_; }  // D10 灯具（WS2812 颜色下发，批 B3）

private:
    board_moe::NativeTouchDevice touch_;
    board_moe::Gc9b72DisplayDevice display_;
    board_moe::Es8311Es7210CodecDevice codec_;
    board_moe::MoeWakeDevice wake_;
    board_moe::WifiNetworkDevice network_;
    board_moe::RgbLedDevice rgb_;  // D10 灯具（WS2812 led_strip RMT 封装，批 B3）
};

}  // namespace framework

// 导出唯一的 framework::CreateBoard() 强定义（链接期单例，REQ-9 / REQ-12）。
FRAMEWORK_DECLARE_BOARD(framework::MoeBoard);

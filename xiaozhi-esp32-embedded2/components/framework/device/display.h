#ifndef FRAMEWORK_DEVICE_DISPLAY_H_
#define FRAMEWORK_DEVICE_DISPLAY_H_

#include "device/device_base.h"

namespace framework {

// D4 显示 / LCD-OLED（含背光）（device-state-machine.md §13）。
// 渲染消费者：消费 A 状态渲染视图，**不产主线事件**（显示就绪 / 熄屏完成仅内部确认）。
//
// 设备只提供**显示绘制实现**，不持有任何业务文案：具体显示什么内容由应用（主程序）在
// 调用时经 DrawText 传入。Clear / DrawText / Refresh 为绘制原语，Render(view_id) 为框架
// 渲染钩子（默认空实现，供后续「视图」语义扩展；内容须由应用先写入帧缓冲）。
class DisplayDevice : public Device {
public:
    // 清屏（铺设备默认底色）。
    virtual void Clear() {}

    // 画布尺寸（像素）：供调用方做多行 / 多块布局（如钟表的时间行 + 日期行）。
    // 设备仍**不持有**任何业务文案：尺寸只是绘制能力的度量；未就绪时返回 0，调用方须自行降级。
    virtual int Width() const { return 0; }
    virtual int Height() const { return 0; }

    // 在像素坐标 (x, y)（左上原点）绘制文本；字形 / 字体由设备实现提供。
    // 具体显示内容（text）由调用方传入 —— 设备只负责把它画出来。
    virtual void DrawText(int x, int y, const char* text, uint32_t color = 0xFFFFFFFF) {
        (void)x; (void)y; (void)text; (void)color;
    }

    // 居中绘制文本：居中布局由设备按自身字形度量计算；具体显示内容 text 仍由调用方传入。
    // 基类默认退化为左上角绘制，设备可按需覆写为真正居中。
    virtual void DrawTextCentered(const char* text, uint32_t color = 0xFFFFFFFF) {
        DrawText(0, 0, text, color);
    }

    // 水平居中、垂直位置由调用方给定（y = 文本左上角的像素行）：供多行布局（如钟表的时间行
    // + 日期行）使用 —— 水平居中仍由设备按自身字形度量计算，调用方不必知道字形尺度。
    // 基类默认退化为「左上角在 (0, y) 的普通绘制」，设备可按需覆写为真正水平居中。
    virtual void DrawTextCenteredAt(const char* text, int y, uint32_t color = 0xFFFFFFFF) {
        DrawText(0, y, text, color);
    }

    // 把已绘制（DrawText）的帧缓冲推送上面板（送显）。可重复调用。
    virtual void Refresh() {}

    // ── 带状位块绘制通道（EAF 渲染引擎输出，clock-theme REQ-14 / D-clock-eaf）──
    // 把一条 RGB565 像素带写入帧缓冲的 (x1,y1)–(x2,y2) 矩形（x2 / y2 为**开区间**端点，
    // 与 esp_lcd_panel_draw_bitmap 同口径）；只写像素、**不送显**（送显由 FlushFrame 触发）。
    // 基类默认空实现 = 设备不具备该能力，调用方须静默降级（与 Refresh 同纪律）。
    // 设备仍只做像素搬运：不解释内容、不持有资源（同 DrawText 的"不持有业务文案"纪律）。
    virtual void BlitStrip(int x1, int y1, int x2, int y2, const uint16_t* rgb565) {
        (void)x1; (void)y1; (void)x2; (void)y2; (void)rgb565;
    }

    // 整帧完成通知（由渲染引擎在 ONE_FRAME_DONE 时调用）：板级据此送显（复用既有送显机制）。
    // 默认实现退化为整屏 Refresh()。
    virtual void FlushFrame() { Refresh(); }

    // 仅送显 [x1,y1)–(x2,y2) 子矩形（开区间端点，与 esp_lcd_panel_draw_bitmap 同口径）。
    // 数字人优化（design §19.4 优化）：画布固定居中且尺寸小于面板，只推舞台子矩形即可，
    // 送显数据量约降 40%，直接缩短 QEMU 总线忙等（rgb_qemu_draw_bitmap 自旋等待）时长。
    // 默认实现退化为整屏 FlushFrame()（不自带子矩形能力的板保持既有行为）。
    virtual void FlushFrameRect(int x1, int y1, int x2, int y2) {
        (void)x1; (void)y1; (void)x2; (void)y2;
        FlushFrame();
    }

    // 帧缓冲直取通道（digital-human REQ-5）：返回设备线性帧缓冲裸指针（像素格式随设备实现，
    // QEMU 虚拟面板为 32bpp XRGB8888）。不具备像素直写能力的设备返回 nullptr，调用方须
    // 静默降级。设备只承载「取缓冲」能力、不解释内容（同 BlitStrip 的设备纪律）。
    virtual void* GetFramebuffer() { return nullptr; }

    // 送显在途查询（digital-human 帧缓冲共享同步，2026-10-09）：设备若把送显放在**独立任务**
    // 里异步执行，则在「正在读帧缓冲送显」期间返回 true；同步直写设备恒返回 false。直接写
    // 帧缓冲的渲染方（数字人）须在每次写入前查此标志并避让，否则与在途送显并发读写同一帧
    // 缓冲会造成画面撕裂 / 花屏（QEMU 后端踩坑实录见 dh_display_qemu.cc）。
    virtual bool PushInFlight() const { return false; }

    // 框架渲染钩子（view_id 预留给后续视图语义）；默认空实现。内容由应用经 DrawText 提供，
    // 调用方在写入内容后应以 Refresh() 送显。
    virtual void Render(int view_id) { (void)view_id; }

    virtual void SetBacklight(bool on) { (void)on; }

    // ── 百分比背光（20261108 screen-brightness 升级条件 AC-5）：以 0–100 设置面板亮度 ──
    // 基类默认退化为开关量（>0 即亮），无百分比能力的板保持此默认；提供真实百分比的板
    // （AMOLED 0x51 寄存器 / 带 PWM 的背光 GPIO）须覆写为真实渐变。percent 已被 screen_brightness
    // 模块夹紧至 [0,100]，此处不重复校验。
    virtual void SetBrightness(int percent) { SetBacklight(percent > 0); }

    // 该设备的亮度调节是否为「真实硬件变化」（供上层回执诚实标注）：
    // true=物理背光被改变（AMOLED/PWM）；false=虚拟板仅像素增益仿真（无真实背光硬件）。
    // 基类默认 false；提供真实背光的板须覆写为 true。
    virtual bool BrightnessIsReal() const { return false; }
};

}  // namespace framework

#endif  // FRAMEWORK_DEVICE_DISPLAY_H_

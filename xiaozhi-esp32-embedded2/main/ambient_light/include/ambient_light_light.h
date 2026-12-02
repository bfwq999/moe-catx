#ifndef MAIN_AMBIENT_LIGHT_INCLUDE_AMBIENT_LIGHT_LIGHT_H_
#define MAIN_AMBIENT_LIGHT_INCLUDE_AMBIENT_LIGHT_LIGHT_H_

#include <cstdint>

#include "ambient_light.h"  // ambient_light::Rgb（三元组）
#include "main_state.h"     // framework::MainState（纯头，host 可编译）

// 氛围灯硬件下发亮灯触发仲裁（20261106_split-device-settings 批 B3 / DEC-5 定稿；
// 20261122_user-brightness-two-dimensions 改写：亮灭与亮度是两个独立维度——
//   维度一「亮/灭 + 颜色」：由 chat 是否激活决定（会话中表情色亮灯、切出灭灯，口径不变）；
//   维度二「亮度」：氛围灯写入只更新亮度幅值系数，不参与亮灭、不触发点灯；
// 会话中表情色正亮着时调亮度 ⇒ 按新亮度重发当前表情色（只改亮度不改颜色）；
// 灯未点亮时调亮度 ⇒ 仅系数落盘，零下发（回执 not-lit）。旧「会话态让位 held:session」废止）。
// 仲裁单点唯一：决策只在本对象（板级驱动只执行不决策，framework::LampDevice::SetRgb 执行缝）。
// 零 ESP / FreeRTOS 依赖：host 单测与生产装配（main/xiaozhi）复用同一份代码。
// 线程模型：本类自身非线程安全；生产装配由 XiaozhiApp 以互斥串行化全部入口
// （单写入者保证，integration-test.md IP-2 断言⑥），host 单测单线程驱动。

namespace ambient_light {

// 下发结果四态（20261122 收敛：原 kHeldForStatus 会话态暂缓废止，新增 kNotLit）——
// 均**不判写入失败**——数值与持久化成功为准，回执按此标注。
enum class LightOutcome {
    kApplied = 0,    // 已生效：下发成功
    kNotLit,         // 未下发·灯未点亮：仅亮度系数更新（亮灭由 chat 决定，不触发点灯）
    kNoLamp,         // 未生效·无灯板：无灯硬件 / 板级未提供，数值照常读写
    kFailed,         // 未生效·驱动失败：下发调用返回失败，可观察一次失败、不重试
};

// 回执标注文本（批 1 字符串三元组形态追加标注字段，DEC-6）。
const char* ToString(LightOutcome o);

// 会话态判定（纯函数，AC-5①）：会话态表情联动色立即下发；非会话态缓存待进会话补发。
// 占用集合仅 app::kAiChatting（聆听/说话）。
bool SessionOccupied(framework::MainState state);

// 下发缝：host 注入下发桩（记录调用序列）/ 生产包装 framework::LampDevice。
// 返回**执行侧事实**三态：无灯板（kNoLamp）/ 驱动失败（kFailed）/ 成功（kApplied）。
class AmbientLightSink {
public:
    virtual ~AmbientLightSink() = default;
    virtual LightOutcome SetRgb(int32_t r, int32_t g, int32_t b) = 0;
};

// 亮灯触发仲裁器（唯一决策点）：订阅主轴状态切换 + 承接写入后的下发请求。
class AmbientLightController {
public:
    explicit AmbientLightController(AmbientLightSink* sink) : sink_(sink) {}

    // 氛围灯写入（亮度维度）：只更新亮度幅值（三分量最大值），不参与亮灭——
    // 会话态且表情色活跃 ⇒ 按新亮度重发当前表情色（改亮度不改颜色）；
    // 灯未点亮 ⇒ 零下发，回执 kNotLit。回执四态标注（DEC-6）。
    LightOutcome OnAmbientWritten(const Rgb& v);

    // 主轴状态切换（kMainStateChanged）：切出会话态 ⇒ 灭 (0,0,0) 恰一次（不残留表情色、
    // 不回落用户色）；进会话态且有缓存表情色 ⇒ 按用户亮度缩放后补发表情色；
    // 非会话态间切换零下发。
    void OnStateChanged(framework::MainState to);

    // 启动恢复完成：只恢复数值与亮度幅值，不主动亮灯（上电板级驱动已 clear 为灭）。
    // 恢复值＝开机整组读键结果（缺失取默认 (0,0,0)＝灭，亮度幅值回落满幅 255）。
    void OnRestored(const Rgb& restored_value);

    // F-17 表情色通道：会话态按用户亮度幅值缩放下发；空闲态缓存原色（待进会话缩放补发）。
    // 表情只定"颜色"，"亮度"永远跟随用户设定——表情联动不再顶回原幅值。
    void PushEmotion(const Rgb& v);

    // 观测（装配 / 测试用）。
    framework::MainState state() const { return state_; }
    int32_t brightness() const { return brightness_; }
    Rgb value() const { return value_; }

private:
    LightOutcome TryPush(const Rgb& v);
    // 表情色按亮度幅值等比缩放（峰值对齐 brightness_；黑色表情 / 满幅原样返回）。
    Rgb ScaleToBrightness(const Rgb& v) const;

    AmbientLightSink* sink_;   // 借用；可为 nullptr（无灯板 ⇒ 恒 kNoLamp）
    framework::MainState state_ = framework::MainState::kRunning;  // 首个状态事件前视为可显示
    Rgb value_{};              // 最近一次已知氛围色（持久化数值）
    int32_t brightness_ = 255; // 用户设定亮度幅值（三分量最大值；未写入前默认满幅）
    Rgb emotion_value_{};      // 最近一次已知表情色（F-17，原色缓存）
    bool has_emotion_ = false; // 表情色活跃标记（F-17；切出会话态清除）
};

}  // namespace ambient_light

#endif  // MAIN_AMBIENT_LIGHT_INCLUDE_AMBIENT_LIGHT_LIGHT_H_

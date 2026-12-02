#ifndef APP_XIAOZHI_DEVICE_REPORT_POLICY_H_
#define APP_XIAOZHI_DEVICE_REPORT_POLICY_H_

// device_report_policy.h — 设备事实上报的节流 / 去重 / 载荷构造纯逻辑
// （moecat-home · 20261102 · xiaozhi-esp32-embedded2-api.md §1.3~§1.5，任务 T22）。
//
// 可测性设计优先（AGENTS 单元测试规范）：本单元**零 IDF 依赖**（仅 C++ 标准库），
// host 单测自动判定（test/device_state/），xiaozhi_app 只做装配与发送、不承载判定逻辑。
//
// 契约口径（embedded2-api.md）：
//   - device_state 触发：① 首次取得有效 SOC/充电值；② SOC 变化 ≥1% 或充电翻转（即时）。
//     固件不再周期轮询（2026-11-08 回流：服务端在设备 WS 上线 / device_state 上报时经缓存补发）。
//   - device_event：每事件一帧，120ms 合并窗口内同 action 只发一次。
//   - 链路未连接 → 不上报、不缓存（最新值覆盖语义；恢复后由链路恢复后的下一次 PMU 采样
//     或服务端上线钩子补发，2026-11-08 回流移除固件 60s 兜底）——
//     「是否可发」由调用方（XiaozhiApp，云端就绪判定）把关；本单元只负责「该不该发」判定。
//   - **「心情值」字段禁止出现**（INV-6）：两类载荷构造不得携带心情字面量（host 单测对构造产物与其源码做双重断言）。

#include <cstdint>
#include <string>

namespace app {

// ── 上报节流常量（§1.5：不散落魔数，单点定义）─────────────────────────────────
inline constexpr int kSocReportThresholdPercent = 1;         // SOC 变化 ≥1% 即发
inline constexpr uint64_t kEventDedupWindowMs = 120;         // 互动同类去重窗口（120ms）

// 20261106_dh-expr-pack-ui（AC-93）：主题包下载进度上报节流（embedded2-api §1.3.x：
// 10% 步进或 ≥1s 一条，以先到者为准；终态（100/失败）不受节流限制）。
inline constexpr int kThemeProgressStepPercent = 10;           // 进度步进 ≥10% 即发
inline constexpr uint64_t kThemeProgressMinIntervalMs = 1000;  // 或距上次 ≥1s 即发

// ── 板级互动语义事件 id 契约（kBoardEventBase 上的板级扩展位）─────────────────
// framework::Board::EventId 冻结（0..10，本期禁止改框架），互动语义 touch/picked/shaken
// 占用其后扩展位 11/12/13 —— **数值契约**由两侧对齐（同一数值、注释互指）：
//   - 生产方（板级）：components/board_waveshare_amoled_175c/include/waveshare_devices.h
//                     components/board_qemu/include/qemu_devices.h
//   - 消费方（main）：本文件。
// 后续若框架开放 EventId 扩展，应把这三个 id 收编进框架枚举（遗留改进项）。
inline constexpr int32_t kBoardInteractTouch = 11;   // 触摸（板内由触摸按压沿归一）
inline constexpr int32_t kBoardInteractPicked = 12;  // 拿起（本工程各板无姿态硬件，仅注入源）
inline constexpr int32_t kBoardInteractShaken = 13;  // 摇晃（本工程各板无 IMU 硬件，仅注入源）

// 互动语义事件 id → action 名（device_event 载荷取值）；非互动语义 id 返回 nullptr
//（板级事件域还有唤醒 / 熄屏 / 跳过等既有语义，本应用不得误消费）。
inline const char* BoardInteractionAction(int32_t id) {
    if (id == kBoardInteractTouch) return "touch";
    if (id == kBoardInteractPicked) return "picked";
    if (id == kBoardInteractShaken) return "shaken";
    return nullptr;
}

// ── 载荷构造（ SendTyped 类型清册的单点；payload 精确形状，IP-5 三端同构）─────────

// device_state 载荷：{"battery":<0-100 int>,"charging":<bool>}。
// battery 越界时钳制 [0,100]（§1.1 失败语义的发送侧单点）。
std::string BuildDeviceStatePayload(int battery, bool charging);

// device_event 载荷：{"action":"touch"|"picked"|"shaken"}；非法 action 返回空串
//（调用方据此不出帧，§1.4 失败语义）。
std::string BuildDeviceEventPayload(const char* action);

// 主题包下载进度载荷（20261106_dh-expr-pack-ui · AC-93，与 server 受理 / index 登记同构）：
//   进行中：{"theme_id":"<id>","progress":<0-100 int>}
//   失败终态：{"theme_id":"<id>","progress":0,"status":"failed"}
// progress 越界钳制 [0,100]；theme_id 为空/NULL 返回空串（调用方据此不出帧）。
std::string BuildThemeProgressPayload(const char* theme_id, int progress, bool failed);

// 下载 URL → 主题标识（AC-93 载荷 theme_id 来源单点）：取 basename 并剥 ".bin" 后缀
// （服务端下发 url = download/<theme_id>.bin，见 server-api §1.6 清单 url 构造）。
// 无 basename / 非 .bin 结尾 → 空串（调用方据此不出进度帧）。buf 不足时返回空串。
const char* ThemeIdFromUrl(const char* url, char* buf, unsigned buf_len);

// ── device_state 上报节流判定（§1.3，纯逻辑）──────────────────────────────────
class DeviceReportPolicy {
public:
    struct StateDecision {
        bool send = false;   // true = 此刻应发一条 device_state（载荷取本决策的 battery/charging）
        int battery = 0;     // 应发送的电量值（0-100；调用方经载荷构造单点再次钳制）
        bool charging = false;
    };

    // 电量样本进入（kBatt 载荷归一）：记录最新值并判定是否应发。
    // 规则：① 首个样本 → 发；② 与上次已发样本比 SOC 变化 ≥1% 或充电态翻转 → 发。否则不发。
    //       （周期兜底 60s 已移除，2026-11-08 回流；服务端在设备上线 / 上报时经缓存补发。）
    StateDecision OnSample(int battery, bool charging, uint64_t now_ms);

    // 充电翻转事件归一（kChargerIn / kChargerOut 无载荷）：以最近样本电量 + 新充电态重判。
    // 尚未取得电量样本（has_sample_==false）时只记录充电态、不判定（无有效电量可发）。
    StateDecision OnChargerFlip(bool charging, uint64_t now_ms);

private:
    // 判定内核：has_sample_ 时以 (battery, charging, now_ms) 判定并在命中时登记为已发。
    StateDecision Evaluate(int battery, bool charging, uint64_t now_ms);

    bool has_sample_ = false;      // 是否已取得首个有效电量样本
    int battery_ = 0;              // 最近样本电量（供充电翻转 / 兜底 tick 复用）
    bool charging_ = false;        // 最近样本充电态
    bool sent_once_ = false;       // 是否已发过至少一条（首个有效样本即发）
    int last_sent_battery_ = 0;    // 上次已发电量（变化阈值比较基准）
    bool last_sent_charging_ = false;
    uint64_t last_sent_ms_ = 0;    // 上次发送时刻（60s 兜底计时基准）
};

// ── device_event 同类去重（§1.4：120ms 合并窗口内同 action 只发一次）────────────
class InteractionDedup {
public:
    // 返回 true = 本条应发（同 action 距上次已发 ≥120ms）；false = 窗口内同类丢弃。
    // 去重键 = action：三类 action 各持独立窗口（交错到达互不挤占），未知 action 拒绝
    //（载荷构造清册外取值本就不出帧）。窗口边界：恰好 120ms 视为已出窗（放行）。
    bool Allow(const char* action, uint64_t now_ms);

private:
    // 每类 action 的上次放行时刻（固定清册三类，槽位一一对应）。
    struct Slot {
        const char* name;
        bool has = false;
        uint64_t last_ms = 0;
    };
    Slot slots_[3] = {{"touch", false, 0}, {"picked", false, 0}, {"shaken", false, 0}};
};

// ── 主题包下载进度节流（20261106_dh-expr-pack-ui · §1.3.x，纯逻辑）──────────────
class ThemeProgressThrottle {
public:
    // 返回 true = 本条应发。规则：① 首条（尚未发过）→ 发；② 与上次已发进度比
    // 步进 ≥10% → 发；③ 距上次发送 ≥1s → 发（先到者为准）；④ percent==100（终态）
    // 恒发。调用方以本次**实际**发送与否决定是否登记（发送失败不清节流状态，下条重判）。
    bool Allow(int percent, uint64_t now_ms) {
        if (percent < 0) percent = 0;
        if (percent > 100) percent = 100;
        if (percent == 100) {  // 终态恒发（成功补发不受节流限制）
            Register(percent, now_ms);
            return true;
        }
        if (!sent_once_) {
            Register(percent, now_ms);
            return true;
        }
        if (percent - last_percent_ >= kThemeProgressStepPercent ||
            now_ms - last_ms_ >= kThemeProgressMinIntervalMs) {
            Register(percent, now_ms);
            return true;
        }
        return false;
    }

private:
    void Register(int percent, uint64_t now_ms) {
        last_percent_ = percent;
        last_ms_ = now_ms;
        sent_once_ = true;
    }
    bool sent_once_ = false;
    int last_percent_ = 0;
    uint64_t last_ms_ = 0;
};

}  // namespace app

#endif  // APP_XIAOZHI_DEVICE_REPORT_POLICY_H_

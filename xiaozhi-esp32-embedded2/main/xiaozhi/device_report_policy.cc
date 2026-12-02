// device_report_policy.cc — 设备事实上报节流 / 去重 / 载荷构造的纯逻辑实现
// （moecat-home · 任务 T22；声明见 include/device_report_policy.h，零 IDF 依赖、host 可测）。

#include "device_report_policy.h"

#include <cstdio>
#include <cstring>

namespace app {

namespace {

// device_event 合法 action 清册（§1.4：非法 action 不出帧）。
bool IsValidAction(const char* action) {
    if (action == nullptr) return false;
    return std::strcmp(action, "touch") == 0 || std::strcmp(action, "picked") == 0 ||
           std::strcmp(action, "shaken") == 0;
}

}  // namespace

std::string BuildDeviceStatePayload(int battery, bool charging) {
    // 钳制 [0,100]（§1.1 发送侧单点；payload 精确形状 {"battery":N,"charging":bool}，
    // 布尔小写字面量，整数无引号 —— 与 server 份受理 / mobile 登记逐字一致，IP-5）。
    if (battery < 0) battery = 0;
    if (battery > 100) battery = 100;
    char buf[48];
    std::snprintf(buf, sizeof(buf), "{\"battery\":%d,\"charging\":%s}",
                  battery, charging ? "true" : "false");
    return std::string(buf);
}

std::string BuildDeviceEventPayload(const char* action) {
    if (!IsValidAction(action)) {
        return std::string();  // 非法 action：不出帧（§1.4 失败语义）
    }
    // action 取值来自固定清册（无转义需求）；payload 精确形状 {"action":"<action>"}。
    std::string out = "{\"action\":\"";
    out += action;
    out += "\"}";
    return out;
}

// ── device_state 上报节流判定 ────────────────────────────────────────────────

DeviceReportPolicy::StateDecision DeviceReportPolicy::OnSample(int battery, bool charging,
                                                               uint64_t now_ms) {
    return Evaluate(battery, charging, now_ms);
}

DeviceReportPolicy::StateDecision DeviceReportPolicy::OnChargerFlip(bool charging,
                                                                    uint64_t now_ms) {
    // 尚无有效电量样本：只记录充电态（首个样本自带 charging，届时一并判定），不发。
    if (!has_sample_) {
        charging_ = charging;
        return StateDecision{};
    }
    return Evaluate(battery_, charging, now_ms);
}

DeviceReportPolicy::StateDecision DeviceReportPolicy::Evaluate(int battery, bool charging,
                                                               uint64_t now_ms) {
    StateDecision d;
    d.battery = battery;
    d.charging = charging;
    if (!has_sample_) {
        // 首个有效样本：即发（§1.3 触发①「首次取得有效 SOC/充电值」）。
        has_sample_ = true;
    }
    battery_ = battery;
    charging_ = charging;

    bool should_send = false;
    if (!sent_once_) {
        should_send = true;  // 首报
    } else {
        // 变化判定（§1.3 触发②）：SOC 变化 ≥1% 或充电态翻转（与上次**已发**样本比）。
        const int delta = battery - last_sent_battery_;
        const bool soc_changed =
            (delta >= kSocReportThresholdPercent) || (delta <= -kSocReportThresholdPercent);
        const bool charging_flipped = (charging != last_sent_charging_);
        should_send = soc_changed || charging_flipped;
    }

    if (should_send) {
        // 命中即登记（链路未连接时该帧由调用方丢弃：最新值覆盖语义；恢复后由链路恢复
        // 后的下一次 PMU 采样或服务端上线钩子补发，2026-11-08 回流移除固件 60s 兜底）。
        sent_once_ = true;
        last_sent_battery_ = battery;
        last_sent_charging_ = charging;
        last_sent_ms_ = now_ms;
        d.send = true;
    }
    return d;
}

// ── device_event 同类去重 ────────────────────────────────────────────────────

bool InteractionDedup::Allow(const char* action, uint64_t now_ms) {
    if (action == nullptr) return false;
    // 去重键 = action：定位该 action 的独立窗口槽（未知 action 拒绝）。
    Slot* slot = nullptr;
    for (Slot& s : slots_) {
        if (std::strcmp(s.name, action) == 0) {
            slot = &s;
            break;
        }
    }
    if (slot == nullptr) return false;
    if (slot->has && (now_ms >= slot->last_ms) &&
        (now_ms - slot->last_ms < kEventDedupWindowMs)) {
        return false;  // 同 action 在 120ms 窗口内：丢弃（§1.4 合并去重）
    }
    // 放行并登记该 action 的最新放行时刻（各类独立，互不挤占）。
    slot->has = true;
    slot->last_ms = now_ms;
    return true;
}

// ── 主题包下载进度载荷构造（20261106_dh-expr-pack-ui · AC-93）──────────────────

std::string BuildThemeProgressPayload(const char* theme_id, int progress, bool failed) {
    if (theme_id == nullptr || theme_id[0] == '\0') return std::string();
    if (progress < 0) progress = 0;
    if (progress > 100) progress = 100;
    char buf[128];
    if (failed) {
        // 失败终态载荷：status=failed（progress 无意义，置 0 占位；server 侧按终态清空）
        (void)snprintf(buf, sizeof(buf),
                       R"({"theme_id":"%s","progress":0,"status":"failed"})", theme_id);
    } else {
        (void)snprintf(buf, sizeof(buf),
                       R"({"theme_id":"%s","progress":%d})", theme_id, progress);
    }
    return std::string(buf);
}

const char* ThemeIdFromUrl(const char* url, char* buf, unsigned buf_len) {
    if (url == nullptr || buf == nullptr || buf_len == 0) return buf ? (buf[0] = '\0', buf) : nullptr;
    buf[0] = '\0';
    const char* base = url;
    for (const char* p = url; *p != '\0'; ++p) {
        if (*p == '/') base = p + 1;  // 取最后一段 basename
    }
    const unsigned blen = static_cast<unsigned>(std::strlen(base));
    if (blen == 0 || blen <= 4) return buf;              // 至少 "<1>.bin"
    if (std::strcmp(base + blen - 4, ".bin") != 0) return buf;  // 非 .bin 结尾不出帧
    if (blen - 4 >= buf_len) return buf;                 // 缓冲不足：不出帧（安全降级）
    std::memcpy(buf, base, blen - 4);
    buf[blen - 4] = '\0';
    return buf;
}

}  // namespace app

#pragma once
//
// 唤醒词「上报文本」归一（2026-11-27 真机复盘）。
//
// 背景：esp-sr 的 `get_word_name()` 返回的是模型内部的拼音词名（本工程 wn9 出厂模型为
// `Ni3Hao3Xiao3Zhi4`），并非中文展示词。设备把该串原样随 `listen.detect` 上报后，
// 服务端 `listenMessageHandler` 用 `filtered_text in wakeup_words`（配置为「你好小智」）
// 判定唤醒 —— 必然不匹配，于是走 else 分支把唤醒词当用户话语交给大模型（真机日志：
// 大模型回「嗯？」/「我怎么又听到这句了，你是在喊我小智吗？」）。
//
// 故在唤醒入口（app::App::EmitWakeRequest）做一次映射：已知词名 → 可读中文；
// 未知词名原样返回（不臆造，便于新模型热更新时上游继续按原名匹配/排查）。
//
// header-only 纯逻辑、零 ESP 依赖，便于 host 单测直接覆盖。

#include <string>

namespace app {

// 默认词上报文本（出厂预置模型 wn9l_nihaoxiaozhi_tts3 对应词文本，与服务端
// wakenet.json 清单默认词 text 一致——识别匹配集合真源在服务端 core/wake_words.py）。
inline const char* DefaultWakeWordText() { return "你好小智"; }

// 唤醒词上报文本 NVS 键（20261203_wakeword-match-source / AC-34）：装载成功出口
// 写入、唤醒上报读取；两端共用本常量（单一真源）。
constexpr char kWakeWordTextNvsKey[] = "wake_word_text";

// 唤醒上报文本解析（20261203_wakeword-match-source / AC-34）：持久化值优先，
// 缺省（NVS 缺失/为空）回退默认词文本。persisted 为服务端下发词文本（OTA
// wake_word_text / WS wake_word 帧 text）在装载成功后持久化的 NVS 值——与服务端
// 识别匹配集合（wakenet.json 词表派生）恒同源；esp-sr/等效输入源的原始词值
// （raw）仅日志展示用途（WakeWordDisplayText），不参与上报判定。
inline std::string ResolveWakeReportText(const std::string& persisted) {
    return persisted.empty() ? std::string(DefaultWakeWordText()) : persisted;
}

// 词名 → 上报/展示文本。仅覆盖确定已知的出厂词；未命中返回原串。
inline std::string WakeWordDisplayText(const std::string& raw) {
    struct Entry {
        const char* raw;    // esp-sr get_word_name() 返回值
        const char* text;   // 上报服务端的可读文本（需与服务端 wakeup_words 一致）
    };
    // 表项按「模型 + 声调位数变体」罗列：同一模型不同 esp-sr 版本可能省略末尾声调数字。
    static const Entry kTable[] = {
        {"Ni3Hao3Xiao3Zhi4", "你好小智"},
        {"Ni3Hao3Xiao3Zhi", "你好小智"},
        {"nihaoxiaozhi", "你好小智"},
        {"你好小智", "你好小智"},   // 已是中文：幂等
    };
    for (const auto& e : kTable) {
        if (raw == e.raw) {
            return std::string(e.text);
        }
    }
    return raw;
}

}  // namespace app

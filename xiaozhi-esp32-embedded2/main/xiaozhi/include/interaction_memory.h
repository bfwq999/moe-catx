#pragma once
/* interaction_memory.h — 交互记忆（F-12 / embedded2-api §1.23 / data-model.md §1.2·§1.3）。
 *
 * 记忆在设备、判断在云端（design §3.2）：唤醒受理读旧值随 `listen.detect` 上报，
 * 大模型对本轮对话**成功返回后**才写本次时刻（DEC-1：网络不可达 / 未收到成功响应不写）；
 * 心情键仅本机留档、值变化才写、不进任何上行载荷（守 moecat-home INV-6）。
 *
 * 分层（embedded2-api §1.23 处理逻辑）：纯逻辑（上报片段构造 / 写入口径）零依赖 inline，
 * 供 host ctest（test/xiaozhi/test_interaction_memory.cc）锁死「读旧 / 上报 / 成功后才写」
 * 次序与边界；存储读写走统一存储门面 Storage::nvs()（REQ-38），实际写入安排在片内栈
 * 任务上下文执行（写 flash 会关 cache，栈不得放 PSRAM，见 embedded2 AGENTS.md）。
 */

#include <cstdint>
#include <cstdio>
#include <string>

namespace app::xiaozhi::interaction_memory {

// NVS 键名（data-model §1.2/§1.3 单点真源）。NVS 键长硬约束 ≤15 字符（超限真机静默失败），
// 编译期 static_assert 锁死（embedded2-api §1.23 键长约束）。
inline constexpr const char* kKeyLastAct = "last_act";    // 8 字符（DM-2）
inline constexpr const char* kKeyLastMood = "last_mood";  // 9 字符（DM-3）
static_assert(__builtin_strlen(kKeyLastAct) <= 15, "NVS key length must be <= 15");
static_assert(__builtin_strlen(kKeyLastMood) <= 15, "NVS key length must be <= 15");

// 可校准门槛（秒级 Unix 时间下限）：低于此值视为未校时，不写、不上报（§1.23 失败语义；
// 与 clock_viewport.h kMinValidTime 同口径——过滤未同步的近零时钟）。
inline constexpr int64_t kMinValidEpochSec = 100000;

/* 旧值是否可上报（AC-60/AC-61 边界）：存在且 ≥ 门槛（防历史坏时间戳被上报）。纯函数。 */
inline bool IsReportableValue(int64_t last_act) {
    return last_act >= kMinValidEpochSec;
}

/* ① 唤醒上报片段（AC-60：上报值 = 唤醒前旧值；无有效值 ⇒ 字段不出现，DM-2 缺失语义）。
 * 有可上报旧值时返回 `,"last_interaction":<sec>`（追加进 listen.detect 载荷），
 * 否则返回空串（既有报文形态不变，AC-63 兼容）。纯函数。 */
inline std::string BuildReportFragment(bool has_value, int64_t last_act) {
    if (!has_value || !IsReportableValue(last_act)) {
        return std::string();
    }
    char buf[48] = {0};
    (void)snprintf(buf, sizeof(buf), ",\"last_interaction\":%lld",
                   static_cast<long long>(last_act));
    return std::string(buf);
}

/* ② 成功返回后的写入口径（AC-61：仅成功返回 + 已校时才写；now 无效 ⇒ 不写）。纯函数。 */
inline bool ShouldRecordOnSuccess(int64_t now_sec) {
    return now_sec >= kMinValidEpochSec;
}

/* ③ 心情写入口径（AC-59/AC-62）：空值不写；与当前值相同不写（写频与磨损控制）；变化才写。
 * incoming / current 为服务端下发情绪名（原样）。纯函数。 */
inline bool ShouldWriteMood(const char* incoming, const char* current) {
    if (incoming == nullptr || incoming[0] == '\0') {
        return false;
    }
    if (current != nullptr && current[0] != '\0' && __builtin_strcmp(incoming, current) == 0) {
        return false;
    }
    return true;
}

/* 唤醒入口读回快照：has_act = last_act 键存在且可上报（≥ 门槛）；last_mood 无值为空串。
 * 读失败 / 无值时 has_act=false、last_mood 空，调用方按「首次使用」跳过上报字段，
 * 不中断唤醒（§1.23 失败语义）。设备端调用（走统一门面）。 */
struct Snapshot {
    bool has_act = false;
    int64_t last_act = 0;
    std::string last_mood;
};
Snapshot Load();

/* 大模型成功返回后写本次时刻（写入恰好一次由调用方的会话内 one-shot 标志保证，AC-62）。
 * 内部不再判门槛——调用方先过 ShouldRecordOnSuccess。写入失败仅告警不致命（§1.23）。 */
void RecordSuccess(int64_t now_sec);

/* 心情写入（调用方先过 ShouldWriteMood）。写入失败仅告警不致命。 */
void RecordMood(const std::string& mood);

}  // namespace app::xiaozhi::interaction_memory

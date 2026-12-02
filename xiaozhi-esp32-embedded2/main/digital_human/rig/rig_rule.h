// rig_rule.h — 运行时：参数栈、表情/动作、驱动器与命令（design §18.5）。
//
// 求值顺序每帧固定：表情补间 → 动作叠加 → pulse 取较大值 → sequence/audio 覆盖 →
// 手动值覆盖 → 限幅 → 派生参数。与参考实现 rig.ts 逐条对齐。
//
// 不含 ESP 头：host 测试可直接驱动整条求值链路并对参数值断言。

#pragma once
#include <stdbool.h>
#include <stddef.h>

#include "rig_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RigRule RigRule;

/** 行为覆盖：表情期间可临时替换某个驱动器的配置（主题未声明则传 0/NULL）。 */
typedef struct {
    const void* override;   // 预留：当前版本不支持按表情改写驱动器配置，须为 NULL
} RigRuleOverrides;

RigRule* rig_rule_new(const RigTheme* theme);
void rig_rule_free(RigRule* r);

/** 推进 dt 毫秒，返回当前参数快照（长度 = param_count + derived_count，调用方只读）。 */
const double* rig_rule_update(RigRule* r, double dt_ms);
int rig_rule_value_count(const RigRule* r);
double rig_rule_get(const RigRule* r, const char* name);
double rig_rule_get_index(const RigRule* r, int index);

/** 播放表情：level 为 NULL 时取最强档（最后一档）。 */
bool rig_rule_play(RigRule* r, const char* expression, const char* level);
/** 回中性：out_ms 为 0 时立即。 */
void rig_rule_reset(RigRule* r, double out_ms);
/** 设备事件命令：返回是否被处理（未知命令返回 false，不静默忽略）。 */
bool rig_rule_command(RigRule* r, const char* cmd);
int rig_rule_command_count(const RigRule* r);

void rig_rule_set_manual(RigRule* r, const char* name, double v);
void rig_rule_clear_manual(RigRule* r, const char* name);
void rig_rule_clear_all_manual(RigRule* r);

bool rig_rule_start_behavior(RigRule* r, const char* id);
void rig_rule_stop_behavior(RigRule* r, const char* id);
void rig_rule_trigger(RigRule* r, const char* id);
void rig_rule_set_enabled(RigRule* r, const char* id, bool on);
bool rig_rule_is_active(const RigRule* r, const char* id);

/** 音频能量（RMS）输入，驱动 audio 类驱动器。 */
void rig_rule_feed_audio(RigRule* r, double rms, double dt_ms);

/** 当前正在播放的表情信息（UI/日志用）。 */
typedef struct {
    const char* name;
    const char* level;
    bool returning;   // 处于 out 阶段
} RigActiveExpr;
RigActiveExpr rig_rule_active(const RigRule* r);
double rig_rule_now(const RigRule* r);

#ifdef __cplusplus
}
#endif

// dh_listen_params.c — 上行聆听反应的参数集与施加逻辑（纯逻辑实现，host 可编译）。
//
// 只依赖引擎的手动值覆盖接口 set/clear manual；主题未声明的参数按名查找失败即被忽略，
// 因此换主题后若无同名参数，整体降级为"无聆听反应"（AC-67 已定义该降级）。

#include "dh_listen_params.h"

const char* const dh_listen_param_names[] = {
    "EyeArt_listen",   // 眼形与眼白切聆听态
    "IrisArt_listen",  // 瞳孔与眼球位置
    "BrowArt_listen",  // 眉毛形态
};

const int dh_listen_param_count =
    (int)(sizeof(dh_listen_param_names) / sizeof(dh_listen_param_names[0]));

void dh_listen_apply(RigRule* rule, int speaking) {
    if (rule == NULL) return;
    for (int i = 0; i < dh_listen_param_count; ++i) {
        const char* name = dh_listen_param_names[i];
        if (speaking) {
            rig_rule_set_manual(rule, name, 1.0);
        } else {
            rig_rule_clear_manual(rule, name);
        }
    }
}

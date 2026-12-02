// dh_listen_params.h — 上行聆听反应的参数集与施加逻辑（纯逻辑，零 ESP 依赖，host 可编译）。
//
// 20261020_listen-on-uplink：上行语音活动（用户说话）不再驱动嘴，改为叠加主题声明的
// "聆听形态"参数（眼形 / 瞳孔 / 眉毛）——AI 在听，不是换心情、也不是复读用户。
// 参数名是主题语义名，集中在本模块一处（不进引擎 rig/，保 AC-49 引擎零角色常量）；
// 主题未声明的参数按名查找失败即静默无效 ⇒ 整体降级为无聆听反应（不报错，AC-67）。
//
// 求值顺序上手动值覆盖位于表情补间与驱动器之后，故本叠加不会改写当前情绪表情。
//
// 注：本头与实现同目录（不进 include/）——`#include "rig/rig_rule.h"` 依赖引号包含
// 的"当前文件目录优先"规则，放 include/ 下在固件构建时找不到 rig 头。

#ifndef DH_LISTEN_PARAMS_H
#define DH_LISTEN_PARAMS_H

#include "rig/rig_rule.h"

#ifdef __cplusplus
extern "C" {
#endif

// 聆听形态参数名集合（顺序无关）。
extern const char* const dh_listen_param_names[];
extern const int dh_listen_param_count;

// 施加/清除聆听叠加：speaking≠0 ⇒ 各参数置 1.0；否则清除手动值回归当前表情基准。
// rule 为空直接返回；参数不存在时逐项静默无效（降级无反应）。
void dh_listen_apply(RigRule* rule, int speaking);

#ifdef __cplusplus
}
#endif

#endif  // DH_LISTEN_PARAMS_H

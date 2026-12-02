#pragma once
/* dh_takeover_owner.h — 数字人「接管归属（owner）」决策纯逻辑
 * （specs/digital-human REQ-20 / design §14.8，2026-10-18 V19）。
 *
 * 背景（缺口）：会话期数字人由 ShowEmote → PushServerEmotion 激活上屏，但该函数此前
 * 无条件起固定时长（3s）一次性交还定时器，播报中段就把画面撤下 ⇒ RenderTask 退回空转、
 * 不再 tick/commit ⇒ 播报口型事件无人消费，表现为「口型不动」。口型驱动链路本身无缺陷，
 * 缺口只在「接管存活期」。
 *
 * 方案：把接管归属显式化，固定时长交还只对**非会话态的临时呈现**生效；会话期激活的
 * 接管由**会话结束**归还；手动 `human on` 优先于一切（交还只由 `human off` 驱动）。
 *
 * 约束：零 ESP / RTOS 依赖，header-only static inline，C 与 C++ 均可直接 include，
 * host 单元测试（test/digital_human/test_dh_takeover_owner.cc）可直接编译断言。
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    DH_OWNER_NONE = 0,    /* 未接管（画面归前台应用） */
    DH_OWNER_MANUAL = 1,  /* REPL `human on` / `human <表情>` 手动接管：交还只由 `human off` 驱动 */
    DH_OWNER_TEMP = 2,    /* 非会话态服务端表情临时接管：固定时长定时器到点交还 */
    DH_OWNER_SESSION = 3, /* 会话态激活：数字人是会话的呈现载体，会话结束才交还 */
} dh_owner_t;

/* 表情激活（ShowEmote / PushServerEmotion 路径）：
 *   cur          当前接管归属
 *   in_session   是否处于语音会话中（非 0 = 会话中）
 *   arm_return_timer  可为 NULL；输出「是否应起固定时长交还定时器」
 * 返回接管后的新归属。决策表见 design §14.8。 */
static inline dh_owner_t dh_takeover_on_activate(dh_owner_t cur, int in_session,
                                                 int* arm_return_timer) {
    dh_owner_t next = cur;
    int arm = 0;
    if (cur == DH_OWNER_MANUAL) {
        /* 手动接管不被服务端表情改写，也不起定时器（human off 才交还）。 */
        next = DH_OWNER_MANUAL;
    } else if (in_session) {
        /* 会话期：全程在屏。归属升为 SESSION，并（由调用方）取消在途定时器。 */
        next = DH_OWNER_SESSION;
    } else {
        /* 非会话态（桌面 / 钟表）：维持「临时接管 + 固定时长交还」。 */
        next = DH_OWNER_TEMP;
        arm = 1;
    }
    if (arm_return_timer != 0) {
        *arm_return_timer = arm;
    }
    return next;
}

/* 固定时长交还定时器到点：是否真的交还（仅 TEMP 归还）。
 * 会话期归属为 SESSION，即便残留定时器到点也不撤画面（防播报中段被撤下）。 */
static inline int dh_takeover_on_return_timer(dh_owner_t cur) {
    return (cur == DH_OWNER_TEMP) ? 1 : 0;
}

/* 离开会话态：是否交还画面（仅 SESSION 归还；MANUAL 保持接管）。 */
static inline int dh_takeover_on_session_end(dh_owner_t cur) {
    return (cur == DH_OWNER_SESSION) ? 1 : 0;
}

/* REPL `human on` / `human <表情>`：归属置 MANUAL。 */
static inline dh_owner_t dh_takeover_on_manual_on(void) {
    return DH_OWNER_MANUAL;
}

/* REPL `human off`：归属归零（调用方据此执行交还动作）。 */
static inline dh_owner_t dh_takeover_on_manual_off(void) {
    return DH_OWNER_NONE;
}

#ifdef __cplusplus
}  /* extern "C" */
#endif

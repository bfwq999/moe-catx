#ifndef APP_STATE_STATE_CHANGE_H_
#define APP_STATE_STATE_CHANGE_H_

#include <cstdint>

#include "esp_event_base.h"
#include "main_state.h"

namespace framework {

// 状态变化事件域（REQ-25①）。
//
// 与设备域 base（event/event_bases.h）分离：设备域表达**硬件事实**，本域表达
// **框架状态的实际变化**——业务因此可以按「状态」而非「事件」组织行为
// （进入 / 离开某状态时的一次性动作，即状态机的 entry / exit action）。
//
// 消费方式与设备事件**完全同构**：同一条总线、同一套 (base, id) 过滤、同一个
// Subscriber 接口，不另造第二套通知机制。
//
// 硬约束（REQ-25④）：**状态机自身不得订阅本 base** —— 否则状态变化被重新投入
// 状态机，形成自激 / 递归。框架侧由 SmSubscriber 的防御性早返回保证（双保险）。
//
// 归属：状态域自有 base，故声明在本层（谁能定义语义谁发牌），不进 event/ —
// 以保持 event/ 为「总线机制 + 设备域」，且不引入状态类型到 device/ 与 event/。
ESP_EVENT_DECLARE_BASE(kStateEventBase);

// 状态变化事件 id（kStateEventBase 内从 0 起）。
// 不设「无变化」哨兵：是否变化由迁移前后的**实际比较**判定（REQ-25②）。
enum StateChangeId {
    kMainStateChanged = 0,  // 主轴（设备级 MainState）发生实际变化
};

// 主轴状态变化载荷（REQ-25③）：变化前后 + 一级 / 二级两侧取值一次给全，
// 使「只关心一级状态」与「只关心二级状态」的订阅方都不会漏事件。
//   一级（primary_*）= PrimaryStateOf(...)：8 个设备级状态；
//   二级（from / to）  = ctx->main 本身（>= kUserStateBase 时为 kRunning 的二级状态）。
struct MainStateChange {
    MainState from;          // 变化前的主状态
    MainState to;            // 变化后的主状态
    MainState primary_from;  // PrimaryStateOf(from)
    MainState primary_to;    // PrimaryStateOf(to)
};

const char* ToString(StateChangeId id);

}  // namespace framework

#endif  // APP_STATE_STATE_CHANGE_H_

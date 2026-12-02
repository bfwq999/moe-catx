#ifndef APP_STATE_APP_DEVICE_CONTEXT_H_
#define APP_STATE_APP_DEVICE_CONTEXT_H_

#include "device_context.h"   // framework::DeviceCtx（设备信息字段）
#include "app_net_state.h"    // app::NetCtx（云端会话轴上下文，REQ-24）
#include "app_states.h"       // app::kIdle

namespace app {

// 应用设备上下文（REQ-22③ / REQ-24 / REQ-35）：派生框架通用 `framework::DeviceCtx`，追加业务字段与网络轴上下文。
// 类型名与框架基类**同名**，分处 `app` / `framework` 两个命名空间（与 `app::App : framework::App` 同例，REQ-35）。
// 派生指针可**隐式**传给框架状态机 API（形参为 framework::DeviceCtx*），
// 依赖方向 `main → board_<x> → framework` 不变。
struct DeviceCtx : framework::DeviceCtx {
    uint8_t chat_phase = 0;                   // A4 内部阶段 0=聆听 1=思考 2=播报（业务）
    framework::MainState main_saved = kIdle;   // 闹钟(A14)抢占前状态，结束后恢复（业务）
    NetCtx net;                                // 网络轴上下文：C 轴真源 + 派生辅助（REQ-24）
};

}  // namespace app

#endif  // APP_STATE_APP_DEVICE_CONTEXT_H_

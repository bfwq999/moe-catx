#ifndef APP_STATE_APP_STATE_MACHINE_H_
#define APP_STATE_APP_STATE_MACHINE_H_

#include "device/board.h"     // framework::Board::EventId（板级输入语义事件，REQ-31）
#include "state_machine.h"    // framework::StateMachine（状态机机制 / EventView / DeviceCtx）

namespace app {

// 应用主轴状态机（REQ-27①；独立成文件按 REQ-33①）：继承框架状态机，只扩展应用语义。
//
// 框架基类（framework::StateMachine::NextState）负责「设备域事实 → 设备级信息」投影
// （充电 / 链路 / 电量 / 故障）与「未匹配保持当前态」兜底；本类处理**板级输入语义事件**
// （REQ-31：板级已在自己的实现内完成「物理信号 → 语义事件」的归一并直接广播）与应用服务
// 语义（OTA / 配网 / 音乐 / 闹钟 …，后续在此扩展），末行把其余事件交回基类。
//
// REQ-31③：**与状态相关的方向判定在这里** —— 板级不感知状态，故「熄屏态下的唤起键应亮屏
// 回 idle 而非进入 AI 聊天」这类方向由本方法读当前主状态判定。
//
// 启动域分支（无凭据 → 配网 / 有凭据未绑定 → 绑定 / 均已 → 运行）已上收框架
// （framework::StateMachine::NextState 据 framework::Provision 事实判定，REQ-40）；
// 本类只经覆写 RunningEntryState() 把「已开通」入口态从框架默认的 kRunning
// 替换为二级业务态 kIdle（框架不感知该业务态语义）。
//
// 落位（REQ-26 / REQ-33）：应用侧状态声明头统一在 `main/state/include/`（裸名引用），
// 实现就近聚合在 `main/state/app_state_machine.cc`。
class AppStateMachine : public framework::StateMachine {
public:
    using framework::StateMachine::StateMachine;   // 复用 explicit StateMachine(DeviceCtx&)

protected:
    framework::MainState NextState(const framework::EventView& ev) override;
    // 状态名解析（诊断日志，REQ-25）：覆写框架默认，改用 app::ToString 给出详细业务态名
    //   （Idle / AiChatting / Clock …），避免 Running 二级态被统一渲染为 "RunningSubState"。
    const char* StateName(framework::MainState s) const override;
    // 已开通时的运行入口态（REQ-40③）：覆写框架默认 kRunning，进入 kRunning 的二级业务态 kIdle。
    framework::MainState RunningEntryState() const override;
    // 启动分支查询点（REQ-45①）：覆写框架默认 NVS 口径，改查网络设备的 RequiresProvisioning()，
    // 使以太网直连设备启动直接进 running，真实 WiFi 设备无凭据/连接失败则进 A2。
    bool NeedsProvisioning() const override;
};

}  // namespace app

#endif  // APP_STATE_APP_STATE_MACHINE_H_

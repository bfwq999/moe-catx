#include "state_machine.h"

#include "esp_log.h"

#include "device/board.h"
#include "device/network.h"
#include "device/pmu.h"
#include "provision.h"       // framework::Provision（设备开通事实，REQ-40）
#include "system_event.h"    // framework::kSystemEventBase / SystemEventId（启动域事件）

namespace framework {

esp_err_t StateMachine::Init() {
    ctx_.main = MainState::kBooting;       // 硬件复位后由启动流程驱动后续迁移
    // 注：业务字段（chat_phase / main_saved）与网络轴（云端会话）上下文属应用派生上下文
    //     （app::DeviceCtx），由应用侧默认初始化，框架的 DeviceCtx 不承载。
    ctx_.charger = ChargerState::kChargerAbsent;
    ctx_.soc = 100;
    ctx_.wifi = WifiState::kWifiDown;      // W 轴（设备事实）后续由网络模组事件驱动
    ctx_.music = MusicState::kMusicIdle;
    ctx_.state_enter_ms = 0;

    // 自订阅（REQ-30④）：通配 base + 通配 id ⇒ 设备域与应用域**全部** base 一次注册。
    // 框架因此无需枚举各设备 base，也无需知道应用 base 符号（kAppEventBase 属应用域）。
    return EventBus::Instance().Subscribe(kAnyEventBase, kAnyEventId, this);
}

MainState StateMachine::NextState(const EventView& ev) {
    // 框架级默认迁移（REQ-27③）：只做「设备域事实 → 设备级信息」投影，不改主状态。
    // 应用语义（含二级业务状态）由子类覆写；此处**不含任何应用事件语义**。
    // 启动域（REQ-40①）：板级与全部子设备加载完成（EV_SELFTEST_OK 等价）⇒ 据设备开通事实
    // 分支退出 kBooting（device-lifecycle-sequence.md 阶段 2：kBootComplete 恒发，判定在 SM 内）。
    if (ev.base == kSystemEventBase) {
        if (ev.id == static_cast<int32_t>(SystemEventId::kBootComplete)) {
            // 绑定判定已归应用且改到云端就绪之后（REQ-42③）：框架只据**配网凭据**二分，
            // 不再据绑定标记进 kDeviceBindingMode —— 云端连通前谈「绑没绑定」没有依据。
            if (NeedsProvisioning()) return MainState::kProvisioning;  // A2 配网模式
            return RunningEntryState();  // 已配网 ⇒ 运行入口态（默认 kRunning，应用可覆写）
        }
        return ctx_.main;  // 未识别的启动域事件：保持当前态
    }
    if (ev.base == kPmuEventBase) {
        switch (ev.id) {
            case PmuDevice::kChargerIn:
                if (ctx_.charger != ChargerState::kChargerPresent) {
                    // 诊断埋点：充电状态变化打印（仅打印，不改行为）。
                    ESP_LOGI("state", "充电状态 %s -> ChargerPresent", ToString(ctx_.charger));
                    ctx_.charger = ChargerState::kChargerPresent;
                }
                break;
            case PmuDevice::kChargerOut:
                if (ctx_.charger != ChargerState::kChargerAbsent) {
                    ESP_LOGI("state", "充电状态 %s -> ChargerAbsent", ToString(ctx_.charger));
                    ctx_.charger = ChargerState::kChargerAbsent;
                }
                break;
            case PmuDevice::kBatt: {
                const auto* info = PayloadAs<PmuDevice::BatteryInfo>(ev.payload);
                if (info != nullptr && ctx_.soc != info->soc) {
                    ESP_LOGI("state", "电量 %u%% -> %u%%", ctx_.soc, info->soc);
                    ctx_.soc = info->soc;
                }
                break;
            }
            default:
                break;
        }
    } else if (ev.base == kNetworkEventBase) {
        switch (ev.id) {
            case NetworkDevice::kNetworkUp:
                if (ctx_.wifi != WifiState::kWifiUp) {
                    ESP_LOGI("state", "网络状态 %s -> WifiUp", ToString(ctx_.wifi));
                    ctx_.wifi = WifiState::kWifiUp;
                }
                break;
            case NetworkDevice::kNetworkDown:
                if (ctx_.wifi != WifiState::kWifiDown) {
                    ESP_LOGI("state", "网络状态 %s -> WifiDown", ToString(ctx_.wifi));
                    ctx_.wifi = WifiState::kWifiDown;
                }
                break;
            case NetworkDevice::kNetworkConnecting:
                if (ctx_.wifi != WifiState::kWifiConnecting) {
                    ESP_LOGI("state", "网络状态 %s -> WifiConnecting", ToString(ctx_.wifi));
                    ctx_.wifi = WifiState::kWifiConnecting;
                }
                break;
            default:
                break;
        }
    } else if (ev.base == kBoardEventBase && ev.id == Board::kFault) {
        return MainState::kFault;
    }
    return ctx_.main;   // 未匹配 → 保持当前态（兜底）
}

esp_err_t StateMachine::PostEvent(const EventView& ev) {
    const MainState before = ctx_.main;
    ctx_.main = NextState(ev);
    // REQ-25②⑤：仅在实际变化时广播；触发点唯一（本处是 ctx_.main 的唯一写回点）。
    // 广播经**全局唯一总线**（REQ-30），不再依赖注入的总线成员。
    if (ctx_.main != before) {
        const MainStateChange payload{before, ctx_.main, PrimaryStateOf(before), PrimaryStateOf(ctx_.main)};
        // 诊断埋点：打印主状态实际迁移（仅打印，不改行为/契约）。
        // 经虚函数 StateName() 调用：应用覆写后给出详细业务态名（如 Clock / AiChatting），
        // 框架默认回落 framework::ToString（扩展区子态统一为 "RunningSubState"）。
        ESP_LOGI("state", "主轴状态变化 %s -> %s（一级 %s -> %s）",
                 StateName(before), StateName(ctx_.main),
                 StateName(payload.primary_from), StateName(payload.primary_to));
        PostPayload(EventBus::Instance(), kStateEventBase, static_cast<int32_t>(kMainStateChanged), payload);
    }
    return ESP_OK;
}

void StateMachine::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    // REQ-25④：状态变化事件**不得回灌状态机** —— 否则状态机消费自己产生的输出，
    // 形成自激 / 递归。本类经**通配订阅**（REQ-30④）会收到自己产生的事件，
    // 故此处早返回是本条要求的**机制性保证**（不再是装配侧的订阅回避）。
    if (base == kStateEventBase) return;
    PostEvent(EventView{base, id, payload});
}

// 一级（设备级）状态名（REQ-23：二级业务态名由应用侧 app::ToString 覆盖并回落至此）。
const char* ToString(MainState s) {
    switch (s) {
        case MainState::kPowerOff: return "PowerOff";
        case MainState::kBooting: return "Booting";
        case MainState::kRunning: return "Running";
        case MainState::kProvisioning: return "Provisioning";
        case MainState::kScreenOff: return "ScreenOff";
        case MainState::kDeviceBindingMode: return "DeviceBindingMode";
        case MainState::kLowPower: return "LowPower";
        case MainState::kFault: return "Fault";
        // 扩展区（>= kUserStateBase）= 应用定义的 kRunning 二级业务态：框架不感知其具体语义
        // （REQ-23），只按层级回落为「Running 的二级态」，避免日志出现无意义的 "Unknown"。
        default: return IsRunningSubState(s) ? "RunningSubState" : "Unknown";
    }
}

bool StateMachine::NeedsProvisioning() const {
    // 框架默认口径（REQ-45①）：无 WiFi 凭据则需进配网；应用侧覆写为查网络设备。
    return !Provision::HasWifiCredential();
}

const char* StateMachine::StateName(MainState s) const {
    // 框架默认：回落 framework::ToString（扩展区 Running 二级子态统一渲染为 "RunningSubState"）。
    return ToString(s);
}

}  // namespace framework

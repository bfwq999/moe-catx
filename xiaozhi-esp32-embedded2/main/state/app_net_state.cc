#include "app_net_state.h"

#include "app_device_context.h"   // app::DeviceCtx（含 NetCtx net）
#include "app_events.h"           // kAppEventBase / AppEventId（云端会话事件，REQ-42④）
#include "event_bases.h"          // framework::kNetworkEventBase

namespace app {

const char* ToString(CloudState s) {
    switch (s) {
        case CloudState::kCloudDown: return "CloudDown";
        case CloudState::kCloudConnecting: return "CloudConnecting";
        case CloudState::kCloudUp: return "CloudUp";
        default: return "Unknown";
    }
}

const char* ToString(NetState s) {
    switch (s) {
        case NetState::kNetDisconnected: return "NetDisconnected";
        case NetState::kNetConnecting: return "NetConnecting";
        case NetState::kNetConnected: return "NetConnected";
        case NetState::kNetOffline: return "NetOffline";
        default: return "Unknown";
    }
}

NetState NetStateMachine::GetState() const {
    // §2.3.2 派生优先级（命中即返回，互不重叠）：
    //   N1(W1||C1) > N2(W2&&C2) > N3(W2&&!C2) > N0(其余)
    const bool w1 = (ctx_.wifi == framework::WifiState::kWifiConnecting);
    const bool w2 = (ctx_.wifi == framework::WifiState::kWifiUp);
    const bool c1 = (ctx_.net.cloud == CloudState::kCloudConnecting);
    const bool c2 = (ctx_.net.cloud == CloudState::kCloudUp);
    if (w1 || c1) return NetState::kNetConnecting;
    if (w2 && c2) return NetState::kNetConnected;
    if (w2 && !c2) return NetState::kNetOffline;
    return NetState::kNetDisconnected;
}

esp_err_t NetStateMachine::PostEvent(const framework::EventView& ev) {
    // C 轴真源与网络轴内部量由迁移表（NextState）维护；派生态由 GetState() 实时计算。
    NextState(ev);
    return ESP_OK;
}

void NetStateMachine::OnEvent(esp_event_base_t base, int32_t id, const void* payload) {
    // 只消费两条与本轴相关的事件：网络模组基（W 轴设备事实）与应用域云端会话事件
    // （C 轴服务事实，REQ-42④）；其余 base 由框架主轴状态机与其它订阅者各自处理。
    if (base != framework::kNetworkEventBase && base != kAppEventBase) return;
    PostEvent(framework::EventView{base, id, payload});
}

void NetStateMachine::NextState(const framework::EventView& ev) {
    // C 轴真源由云端会话服务事件维护（REQ-42④）：云端就绪 ⇒ C2，断开 ⇒ C0。
    // W 轴真源不在此维护（设备事实，见 framework::DeviceCtx.wifi，REQ-24）。
    if (ev.base != kAppEventBase) return;
    switch (static_cast<AppEventId>(ev.id)) {
        case AppEventId::kCloudUp:
            ctx_.net.cloud = CloudState::kCloudUp;
            break;
        case AppEventId::kCloudDown:
            ctx_.net.cloud = CloudState::kCloudDown;
            break;
        case AppEventId::kCloudConnecting:
            ctx_.net.cloud = CloudState::kCloudConnecting;
            break;
        default: break;   // 其余应用事件与本轴无关：保持当前 C 轴真源
    }
}

}  // namespace app

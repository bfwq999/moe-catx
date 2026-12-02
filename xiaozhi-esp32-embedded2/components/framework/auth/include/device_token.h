#ifndef FRAMEWORK_AUTH_DEVICE_TOKEN_H_
#define FRAMEWORK_AUTH_DEVICE_TOKEN_H_

#include <string>

namespace framework {
namespace auth {

// 设备凭证单点（F-11 · 20261109_device-http-auth）：OTA 下发的设备访问令牌
// （websocket.token，服务端 AuthManager HMAC-SHA256 签发）在全工程的唯一来源。
// HTTP（AuthHttp 自动注入）与 WS（ws_service 同源读取）都从这里取值，零第二份 token 状态。
//
// 持久化：经 Backend 抽象写穿透 NVS（生产装配 = NvsTokenBackend，data-model.md §12
// 键面单点真源：门面固定 namespace、键 ws_token）；host 测试注入内存桩。
// 核心语义 header-only、零 IDF 依赖（与 clock_lifecycle.h / touch_gesture.h 同款
// 「设备侧与 host 测试共用同一份」口径），保证 AC-91/92/93 的 host 判定不被平台桩稀释。
//
// 空值语义（CHK-3）：SetToken 收到空串不覆盖既有值（OTA 空令牌/解析失败保留旧值）；
// 无任何凭证时 GetToken() 返回空串，调用方按「无凭证 → 不携带鉴权头」处理，不伪造空 Bearer。
class DeviceToken {
public:
    DeviceToken() = delete;

    // 持久化后端抽象：生产装配 NvsTokenBackend；host 测试注入内存桩。
    // Write/Read 返回 false 表示持久化不可用（调用方保留内存值，不视为失败）。
    class Backend {
    public:
        virtual ~Backend() = default;
        virtual bool Write(const std::string& token) = 0;
        virtual bool Read(std::string* out) = 0;
    };

    // 装配点调用一次（应用装配处，Storage::Init 之后）；未装配 = 仅内存语义（host 默认）。
    static void SetBackend(Backend* backend);

    // OTA 解析成功路径调用（生产唯一写入方）；token 为空不覆盖既有值（AC-91）。
    // 写穿透持久化后端；写失败仅保留内存值（缓存为本进程权威，重启靠 NVS 直载）。
    static void SetToken(const std::string& token);

    // 读凭证：进程内缓存为本进程权威；首次调用尝试从后端直载上次持久化值
    // （AC-91 重启场景：OTA 未完成前可读旧值）。无凭证返回空串。
    static std::string GetToken();

    // 仅供测试与诊断，生产链路零调用（api C-1 §10）。
    static void Clear();

private:
    static void EnsureLoaded();

    static Backend* backend_;
    static std::string token_;
    static bool loaded_;
};

// 令牌同源解析（F-11 · AC-93）：凭证单点优先，单点为空回落配置传入值；
// 两者皆空返回空串（调用方按「无凭证 → 不携带鉴权头」处理）。
// WS 建连与 host 用例共用这一份回落语义，杜绝第二份 token 状态源。
inline std::string ResolveTokenWithFallback(const std::string& configured) {
    std::string token = DeviceToken::GetToken();
    if (token.empty()) {
        token = configured;
    }
    return token;
}

}  // namespace auth
}  // namespace framework

#endif  // FRAMEWORK_AUTH_DEVICE_TOKEN_H_

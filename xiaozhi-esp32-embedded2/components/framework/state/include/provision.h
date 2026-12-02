#ifndef APP_STATE_PROVISION_H_
#define APP_STATE_PROVISION_H_

namespace framework {

// 设备开通事实（REQ-40；**REQ-42 后收窄**）：框架只承载「是否已配网」这一**设备侧**事实
// （配网凭据写在设备本地），决定启动完成后进入 kProvisioning 还是运行入口态。
//
// 「是否已绑定」不是设备侧事实（它是设备 ↔ 云端账号的关系、真相源在云端），已归应用
// （`main/state/include/binding.h` 的 `app::Binding`，REQ-42②），且其判定**时机**在云端
// 会话就绪之后（REQ-42③），不在启动分支。
//
// 读取经统一存储门面 framework::storage::Storage::nvs()（namespace 固定 "nvs"，REQ-38），
// 故本类不感知分区 / 挂载细节；键常量公开，供后续配网写入侧复用
// （避免键名在框架与应用各写一份而漂移）。
//
// 本类只表达**事实**（凭据是否存在），不含状态类型、不含业务流程
// （配网 / 绑定的交互流程属应用服务，后续增量）。
class Provision {
public:
    Provision() = delete;

    // NVS 键（与配网写入侧约定，见 device-lifecycle-sequence.md）：
    //   - kWifiCredKey：存在即表示已写入 WiFi 凭据（EV_PROVISION_OK 写入）。
    // 绑定键已随绑定事实归应用（`app::Binding::kBoundKey`，REQ-42②），框架不再持有。
    static constexpr const char* kWifiCredKey = "wifi_cred";

    // 是否已配网：NVS 中存在 kWifiCredKey 即视为已写入凭据。
    static bool HasWifiCredential();

    // WiFi 凭据**明细**键（wifi-provisioning REQ-4）：与 kWifiCredKey 同属框架单点持有，
    // 供配网写入侧与后续 STA 读取侧复用（本轮只写不读）。
    static constexpr const char* kWifiSsidKey = "wifi_ssid";
    static constexpr const char* kWifiPassKey = "wifi_pass";

    // 写入配网凭据：写 wifi_cred=1 + wifi_ssid + wifi_pass，三者全部成功才返回 true。
    // 注：HasWifiCredential() 的判定口径不变（仍只判 wifi_cred 是否存在），故写入
    // wifi_cred 即让启动分支改判为运行态；明细两键为后续 STA 主链路预留。
    static bool SaveWifiCredential(const char* ssid, const char* password);

    // 清除凭据（恢复出厂复用；本轮不接调用点）。
    static bool ClearWifiCredential();
};

}  // namespace framework

#endif  // APP_STATE_PROVISION_H_

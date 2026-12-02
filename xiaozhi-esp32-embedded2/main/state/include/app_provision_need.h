#pragma once
/* app_provision_need.h — 启动分支「是否进配网态」纯判定（specs/wifi-provisioning
 * REQ-24 / AC-38，20261025_skip-provision-unsupported）。
 *
 * 从 main/state/app_state_machine.cc 的 NeedsProvisioning() 抽出（与 digital_human_gate.h
 * 同范式）：判定零依赖（不引 IDF / RTOS / 框架头），host 可直接编译进 Unity 单元测试。
 *
 * 口径（两问有序，顺序即语义）：
 *   ① 能否配网：网络设备存在（has_network）&& 支持配网（supports_provision）；
 *   ② 是否需要配网：requires_provision（设备口径 RequiresProvisioning()）。
 *   ① 为假 ⇒ 直接不进配网态（即便本地凭据缺失），并给出跳过原因供日志观测。
 *
 * 为什么必须问 ①：配网态是「等用户提交凭据」的停留态，出口只有成功出口（连接就绪事实）/
 * 板级跳过输入 / 失败重配；而 ProvisionService::Enter() 对「设备为空或不支持配网」按既有
 * 口径只打印「设备不支持配网，跳过配网入口」即 return、不投任何出口事件 ⇒ 无输入源的设备
 * 会**永久停留** Provisioning（moe 真机实测：状态停在 Provisioning、画面停在 boot screen）。
 * 该服务分支保持不变，修复落在启动判定：配不了就不进。
 */

namespace app {

// 跳过配网态的原因（可观测日志用）；kNone = 不跳过，按常规口径判定。
enum class ProvisionSkip {
    kNone,         // 设备具备配网能力：按 requires_provision 判定
    kNoNetwork,    // 无网络设备（未接入 / 板级未覆写 GetNetwork）
    kUnsupported,  // 有网络设备但明确不支持配网（以太网 / 4G 等直连设备）
};

struct ProvisionBranch {
    bool need;          // 是否进入配网态
    ProvisionSkip skip; // 跳过原因
};

inline ProvisionBranch provision_branch(bool has_network, bool supports_provision,
                                        bool requires_provision) {
    if (!has_network) {
        return {false, ProvisionSkip::kNoNetwork};      // 无网络设备：配网态无法闭合
    }
    if (!supports_provision) {
        return {false, ProvisionSkip::kUnsupported};    // 直连设备：配网态无法闭合
    }
    return {requires_provision, ProvisionSkip::kNone};  // 具备能力：按设备口径
}

}  // namespace app

#ifndef APP_STATE_BINDING_H_
#define APP_STATE_BINDING_H_

namespace app {

// 设备绑定事实（REQ-42②）：「设备是否已绑定」是**设备 ↔ 云端账号**的关系，
// 其真相源在**云端**（服务端返回激活 / 绑定状态），本地 NVS 标记只是缓存。
// 因此本事实与判定**不归框架**（框架只留配网凭据这一设备侧事实，REQ-42①），
// 而归应用——与云端会话 C 轴同域（REQ-24）。
//
// 判定**时机**：云端会话就绪（应用域事件 `kCloudUp`）之后（REQ-42③）——
// 云端连通之前不判定、不进入绑定态。真机接入云端后，`IsBound()` 的取值可改为
// 「云端响应 + 本地缓存」，状态机侧契约不变。
//
// 读取经统一存储门面 `framework::storage::Storage::nvs()`（REQ-38），本类不感知分区 / 挂载。
// 落位（REQ-26）：声明在 `main/state/include/`（裸名引用），实现就近聚合在 `main/state/binding.cc`。
class Binding {
public:
    Binding() = delete;

    // NVS 键：沿用框架时期的键名（`bound_flag`），避免既有设备的已绑定数据失效；
    // 存在且非 0 即视为已绑定。
    static constexpr const char* kBoundKey = "bound_flag";

    // 是否已绑定：NVS 中存在 kBoundKey 且非 0（未写入 / 读取失败 ⇒ 未绑定）。
    static bool IsBound();

    // 绑定事实缓存刷新（REQ-30 / D20）：云端权威绑定状态（OTA 下发 `binding.bound`）
    // 写入 NVS（true=1 / false=0），供绑定前置判定（唤醒入口 / 会话入口 / kCloudUp 兜底）读取。
    static void SetBound(bool bound);
};

}  // namespace app

#endif  // APP_STATE_BINDING_H_

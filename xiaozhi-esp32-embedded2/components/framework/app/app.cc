#include "app.h"

#include <cstdio>

#include "event_bus.h"    // framework::EventBus（广播「自检完成」事件，REQ-24/27）
#include "storage.h"      // framework::storage::Storage（REQ-38，NVS 读取凭据/绑定）
#include "system_event.h" // framework::kSystemEventBase / SystemEventId（启动域事件）
#include "task_mon.h" // 统一任务栈水位监控启动（F-9/AC-77，框架启动早期）

namespace framework {

App::~App() { ReleaseOwned(); }

void App::ReleaseOwned() {
    // 只释放「本类创建的默认实例」；借用实例（子类自持）与板级实例（板级工厂归属）不动。
    if (owned_sm_) {
        delete main_sm_;
        main_sm_ = nullptr;
        owned_sm_ = false;
    }
    if (owned_ctx_) {
        delete ctx_;
        ctx_ = nullptr;
        owned_ctx_ = false;
    }
}

// 默认实现返回 nullptr ⇒ 由 Init() 回落到框架通用实例（语义见 app.h 的归属说明）。
DeviceCtx* App::CreateContext() { return nullptr; }

StateMachine* App::CreateMainStateMachine(DeviceCtx& ctx) {
    (void)ctx;   // 默认实现不使用形参：Init() 会以同一上下文构造框架通用状态机
    return nullptr;
}

void App::SetupEventListeners() {}

// ⑤ 板级就绪扩展点（REQ-48）默认实现：什么都不做 —— 框架不持有任何显示文案，需要呈现启动态
//    内容的派生类（如 app::App）覆写本方法并经板级 display 接口自行上屏。
void App::OnBoardReady() {}

Board* App::CreateBoardInstance() { return CreateBoard(); }

esp_err_t App::Listen(esp_event_base_t base, Subscriber* sub) {
    // 总线为进程内唯一单例（REQ-30），此处是全框架唯一的应用侧订阅取用点。
    return EventBus::Instance().Subscribe(base, kAnyEventId, sub);
}

esp_err_t App::Init() {
    if (ctx_ != nullptr || main_sm_ != nullptr || board_ != nullptr) {
        return ESP_ERR_INVALID_STATE;   // 只应调用一次（避免状态机二次自订阅）
    }

    // 0 统一存储层（NVS + littlefs）初始化（REQ-38）。失败仅降级（挂载失败不阻断启动），
    //    幂等，可安全多次进入；板级与应用组件后续可直接取用 storage::Storage::nvs()/file()。
    const esp_err_t storage_err = storage::Storage::Init();
    if (storage_err != ESP_OK) {
        printf("[framework] storage init degraded: %s\n", esp_err_to_name(storage_err));
    }

    // 0.5 统一任务栈水位监控启动（F-9 / AC-77）：框架启动早期启用，覆盖后续全部经门面创建的任务；
    //     含第三方 78__esp-ml307 六任务总账登记（RegisterExternalTasks）。监控缺席不阻断启动。
    framework::task::StartTaskMonitor();

    // ① 唯一上下文：扩展则借用（子类自持），默认则由本类创建并持有。
    ctx_ = CreateContext();
    if (ctx_ == nullptr) {
        ctx_ = new DeviceCtx();
        owned_ctx_ = true;
    }

    // ② 主轴状态机（同样二选一）：其 Init() 初始化通用字段并**自订阅**
    //    （通配 (kAnyEventBase, kAnyEventId) 一次覆盖设备域与应用域，REQ-30④）。
    main_sm_ = CreateMainStateMachine(*ctx_);
    if (main_sm_ == nullptr) {
        main_sm_ = new StateMachine(*ctx_);
        owned_sm_ = true;
    }
    const esp_err_t err = main_sm_->Init();
    if (err != ESP_OK) {
        return err;
    }

    // ③（新增，REQ-47）框架级配网服务：默认装配即启用。
    //    必须**先于**应用侧监听启动：其订阅须早于第④步末尾的 kBootComplete 广播，
    //    否则会漏掉「无凭据启动 → 直接进配网态」这一次迁移；也先于子类订阅，保证
    //    「进入配网 → 服务开启入口」先于应用侧对同一状态变化的处理。
    const esp_err_t provision_err = provision_svc_.Start(this);
    if (provision_err != ESP_OK) {
        printf("[framework] provision service start failed: %s\n",
               esp_err_to_name(provision_err));
    }

    // ③ 应用侧事件监听（默认空；主轴状态机已在上一步完成自订阅）。
    SetupEventListeners();

    // ④ 板级装配：板级自持输入源（真机 GPIO / QEMU 控制台 REPL），板内归一后广播语义事件
    //    （REQ-31）；上层只负责触发板级初始化。板级 Init() 内部依次初始化 D1–D10 子设备。
    board_ = CreateBoardInstance();
    if (board_ == nullptr) {
        printf("[framework] no board selected (CreateBoard() == nullptr)\n");
        return ESP_ERR_NOT_FOUND;
    }
    const esp_err_t board_err = board_->Init();
    if (board_err != ESP_OK) {
        return board_err;
    }

    // ④续前：板级就绪后向主轴状态机注入板级指针（状态机先于板级构造，故经注入而非构造参数，
    //   供 NeedsProvisioning() 查询网络设备，REQ-45①）。
    main_sm_->SetBoard(board_);

    // ④续（REQ-48）：板级与全部子设备已就绪、板级指针已注入状态机 ⇒ 给应用一次「板级就绪」
    //   呈现时机（默认空实现，不覆写则与既有完全一致）。此刻尚未广播 kBootComplete
    //   （主轴仍处 kBooting），覆写方可把启动态内容（如开机文案）先上屏；随后才由
    //   kBootComplete 驱动进入运行 / 配网分支，既有的「进入运行态渲染」时机不变。
    OnBoardReady();

    // ④续：板级与全部子设备加载完成 ⇒ 广播「自检完成」（等价 device-lifecycle-sequence.md
    //   的 EV_SELFTEST_OK）。framework::StateMachine::NextState 据 framework::Provision 的
    //   设备开通事实（WiFi 凭据 / 绑定标记）分支到 kRunning / kDeviceBindingMode /
    //   kProvisioning（判定在 framework 内，REQ-40）；应用只经 RunningEntryState() 覆写
    //   「已开通」时的运行入口态（如 app::kIdle）。Storage 已在上一步初始化，可直接取用。
    const esp_err_t post_err = Bus().Post(
        kSystemEventBase, static_cast<int32_t>(SystemEventId::kBootComplete), nullptr, 0);
    if (post_err != ESP_OK) {
        printf("[framework] post kBootComplete failed: %s\n", esp_err_to_name(post_err));
    }
    return ESP_OK;
}

}  // namespace framework

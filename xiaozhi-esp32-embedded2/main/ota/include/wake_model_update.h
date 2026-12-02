#pragma once

// 唤醒词模型热更新编排器（20261118_wakenet-switch，wake F-7 / AC-32；符号真源 wake api §6；
// 2026-11-22 改双槽翻槽设计，对齐数字人 xiaozhi/0|1 模式）。
//
// 职责：OTA（wake_word/wake_word_text/wake_model_url 三键）与 WS 帧（type=wake_word）两路
// 下发的「所选唤醒词」汇入本管理器 → 共享 worker 后台完成【名称门控 → 拉 manifest →
// 双槽 _MODEL_INFO_ sha256 对账（命中零下载）→ 未命中则覆盖下载进备槽（活动槽不动，
// 逐文件 sha256 校验 + .part 原子落盘，_MODEL_INFO_ 最后写）→ 按备槽名热装载 → 成功后
// 降级旧活动槽（翻槽）】；任一步失败 ⇒ 日志降级、保持当前词（活动槽未被触碰），不崩。
// 活动指针 = 槽内 _MODEL_INFO_ 是否在位（flash 自描述，免 NVS），详见 wake_net.h 槽
// 常量注释与 .cc 头注释。
// 纪律：worker 任务写 littlefs ⇒ 栈片内（AGENTS 内存红线，对齐 sleep_theme_download 同款
// 任务形态）；WS 接收任务同步链只入队、不下载不写盘（禁读 flash 红线）。
// 单例口径：对齐 SleepThemeDownloader 先例（SetNetworkInterface 由受理入口现取注入，幂等）。

#include <atomic>
#include <string>

#include "wake_model_gate.h"  // WakeModelNameValid / ParseWakeModelManifest（纯函数判定层）

#include <network_interface.h>  // ::NetworkInterface（下载客户端出口，esp-ml307）

namespace framework {
class Board;
}
class NetworkInterface;

namespace app {

class WakeModelUpdate {
public:
    static WakeModelUpdate& GetInstance();

    // 板级网络接口注入（受理入口现取：OTA 任务 / WS 下行受理处各自注入，幂等无害）。
    void SetNetworkInterface(::NetworkInterface* net_if) { net_if_ = net_if; }
    // 板级聚合注入（装载出口：worker 经 board->GetWake()->SetWakeWordModel 切换）。
    void SetBoard(framework::Board* board) { board_ = board; }
    // OTA 通道写入下载根（wake_model_url 键，恒携带，形如 http://host:port/xiaozhi/wake-model/）；
    // WS 帧不带 URL，复用本值。空值 ⇒ 只装载本地在位模型、不发起下载。
    void SetModelBase(const std::string& url) { model_base_ = url; }

    // OTA/WS 两通道汇入（入队即返回；model 为清单内模型名，text 为词文本仅日志用）。
    // 作业投递到共享下载 worker（app::SharedDownloadService）——本模块不再自建常驻任务：
    // 原 20KB 片内栈常驻 worker 已合并进单一共享 worker（省内存、消除碎片）。
    // 忙时丢弃本次请求并告警（对齐 SleepThemeDownloader 不排队口径，下一轮 OTA/WS 兜底）。
    void ApplyWakeWord(const std::string& model, const std::string& text);

private:
    static void JobThunk(void* arg);  // 共享 worker 作业入口：转调 RunOnce
    void RunOnce();
    // 槽内 _MODEL_INFO_ 的 sha256（hex）；缺失/读失败 ⇒ false（槽无效 = 非活动槽，
    // 双槽口径的活动指针）。
    bool SlotInfoSha256(int slot, char hex[65]);
    // manifest 文件表中取指定文件名的 sha256；未列出 ⇒ nullptr。
    static const char* FindFileSha(const WakeModelManifest& m, const char* name);
    // manifest 获取 + 严格解析 + 模型名对账（失败 ⇒ *m 不保证有效）。
    bool FetchManifest(const std::string& model, WakeModelManifest* m);
    // 覆盖下载整个模型进指定槽（一致性顺序：删 _MODEL_INFO_ → 数据文件 → 信息文件最后写）。
    bool DownloadIntoSlot(const std::string& model, int slot, const WakeModelManifest& m);
    // 单文件下载 + 原子落槽（.part 半成品 → sha256/size 对账 → rename 覆盖）。
    bool DownloadSlotFile(const std::string& model, int slot, const WakeModelFile& f);
    bool DownloadFile(const std::string& url, const std::string& part_path, uint32_t expect_size,
                      const char* expect_sha256);
    // 装载出口：按槽名装载（board->GetWake()->SetWakeWordModel(槽名)）；返回是否成功
    //（调用方据结果翻槽/降级旧活动槽，锚点日志随串口留证）。
    bool SwitchTo(const char* slot_name);
    void RemoveFile(const std::string& path);

    ::NetworkInterface* net_if_ = nullptr;
    framework::Board* board_ = nullptr;
    std::string model_base_;
    std::string pending_model_;
    std::string pending_text_;
    std::atomic<bool> busy_{false};
};

}  // namespace app

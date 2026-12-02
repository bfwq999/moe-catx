// dh_theme_state_report.h — 设备当前主题 WS 上行上报（20261116_standard-emotion-set · T38-12）。
//
// 契约（server-api §1.12 / DEC-5，AC-107/110 服务端判定输入）：服务端渲染提示词与解析下发
// 均需知道设备**实际装载**的主题，设备经既有 WS 上行通道在三个时机上报当前主题标识——
//   ① 主题装载成功（含开机预装载，DigitalHuman::EnsureLoaded 成功点）；
//   ② 热替换/翻槽提交成功（DigitalHuman::ReloadTheme 成功点）；
//   ③ WS 会话建立（hello 完成，XiaozhiApp 注册的 OnSessionOpened 接线）。
// 上报值 = 主题 meta.theme_id（theme.json 自描述，rig_pack 解析入 RigTheme.theme_id，
// 经 theme_loader 的 theme_loaded_id() 取用）；未装载（NULL/空）不上报。
//
// 报文形态（与 server textMessageProcessor 拍平合并后的受理视图**逐字同构**）：
//   {"type":"xiaozhi_theme_state","theme_id":"<id>"}
// 载荷内含 type 键（信封 type 与其同值，服务端拍平合并 payload 优先，二者一致无歧义）；
// 实际出帧经装配点注入的发送出口走框架消息通道既有信封机制（轻量消息：不新增通道字段、
// 不影响既有会话链路）。发送失败仅告警不断链——本模块返回 false，调用方（装载/热替换/
// hello 接线）忽略返回值，流程零依赖。
//
// 实现纪律（沿 dh_expr_resolver.c 先例）：纯 C、零 heap 分配、零 IDF 依赖——host 可直链
// 单测（test/digital_human/test_theme_state_report.cc）；日志告警在固件侧发送出口完成
// （host 测试以捕获出口替代，不依赖日志）。

#pragma once
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// theme_id 合法长度上限：超出判非法拒发（不产出截断假 id 供服务端误采纳；既有主题
// "paopao"/"robot" 远低于此限）。载荷缓冲按上限加模板余量给出建议容量。
#define DH_THEME_STATE_ID_MAX 96u
#define DH_THEME_STATE_JSON_CAP 160u

// 发送出口 seam：dh_send_theme_state 构造好上行 JSON 后交其发送，返回 true=通道受理。
// 生产侧在装配点（XiaozhiApp::Init，与 ThemeUpdater::SetProgressSink 接线同构）绑定
// 框架消息通道；未注册时 dh_send_theme_state 安全早退（零上报，观测出口可缺省）。
typedef bool (*dh_theme_state_sink_fn)(const char* payload_json, void* user_data);

void dh_theme_state_set_sink(dh_theme_state_sink_fn sink, void* user_data);

// 载荷构造（纯函数，host 可测）：恰好 {"type":"xiaozhi_theme_state","theme_id":"<id>"}
// 写入 buf（含 NUL）。返回写入长度（>0）；theme_id 非法（NULL/空串/超 DH_THEME_STATE_ID_MAX）
// 或缓冲不足 → 返回 0（调用方据此不出帧，不产出截断帧）。
size_t dh_theme_state_build_payload(const char* theme_id, char* buf, size_t buf_cap);

// 上报当前主题状态（轻量、非阻塞、可任意任务上下文调用）：三时机调用同一入口，实参统一
// 取 theme_loaded_id()（NULL/空 = 未装载）。返回 true=已交发送出口且出口受理；
// false=未装载/载荷非法/出口未装配/出口失败（仅出口侧告警，不影响调用方装载/会话流程）。
bool dh_send_theme_state(const char* theme_id);

#ifdef __cplusplus
}
#endif

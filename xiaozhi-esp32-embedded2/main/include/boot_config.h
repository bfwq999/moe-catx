#ifndef APP_BOOT_CONFIG_H_
#define APP_BOOT_CONFIG_H_

// 开机入口界面的硬编码默认（REQ-26 第二轮修订 / D17）：开机进入钟表态（kClock）待机，
// 小智会话由用户唤醒（语音 / 按键 / REPL wake）触发，不作为开机入口。
//
// 说明：原先经 main/Kconfig.projbuild 的 choice BOOT_ENTRY_MODE（CONFIG_BOOT_ENTRY_*）可配置，
// 后按 REQ-26 第一轮改为硬编码 true（开机即会话）；现按用户再次纠正改回硬编码 false ——
// 会话态无专属 UI，开机即会话会让屏幕停留在已删除的演示桩上。其余代码只读
// app::kBootEntryAiChat 常量，保持唯一映射点；使用方以普通 if 读取，使两条分支
// 路径始终参与编译（一次构建即覆盖语法检查）。

namespace app {

constexpr bool kBootEntryAiChat = false;   // 开机入口 = 钟表待机（会话由唤醒触发）

}  // namespace app

#endif  // APP_BOOT_CONFIG_H_

#pragma once
/* dh_display_gate.h — 数字人显示通路可用性纯判定（specs/digital-human F-10 / AC-68，
 * REQ-26，20261024_dh-realhw-render）。
 *
 * 从 digital_human.cc 的 DigitalHuman::Start 抽出门禁判定（与 digital_human_gate.h 同范式）：
 * 判定逻辑零依赖（不引任何 IDF / RTOS / 框架头），host 可直接编译进 Unity 单元测试。
 *
 * 口径（V20.5 起，design §19）：数字人渲染落**自持画布**（360×360 RGB565，PSRAM），落屏只经
 * 框架 DisplayDevice 既有原语（Clear / BlitStrip / FlushFrameRect），**不直取面板帧缓冲**——
 * 旧直写后端（dh_display_qemu 等）已随 V20.5 删除。故「帧缓冲直取通道是否暴露」不参与可用性
 * 判定：按板级契约合理不暴露直取的板（如 board-moe AC-12：帧缓冲为 RGB565，历史 32bpp 直写
 * 口径暴露即越界踩内存，故恒不暴露）同样激活数字人。
 *
 * 旧口径（V20.5 之前，dh_display_qemu 直写后端时代）曾要求 GetFramebuffer() != nullptr，
 * 随直写后端删除而失效；本纯函数的存在即固化新口径，host 用例防其漂移回旧口径。
 */

namespace app {

/* 显示通路可用性判定：只要框架提供了显示设备即视为可用。
 * 入参 has_device = 框架显示设备指针非空（Start 内经 Board::GetDisplay() 取用后传入）。
 * 设备不具备带状位块绘制能力时，按框架既有降级契约静默不落屏（display.h 基类空实现），
 * 不影响本判定——那是绘制能力降级，不是显示通路缺失。 */
inline bool dh_display_available(bool has_device) {
    return has_device;
}

}  // namespace app

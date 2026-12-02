// music_routes.h — 音乐播放组件的路由值常量（music-playback T-7，embedded2-api §1 / C-2）。
//
// 本组件自持路由值（不污染框架通道层，与 main/sleep/include/sleep_audio.h 的
// kAudioRouteSleepMusic = 2 同款写法、同款纪律）：聊天态音乐走 route-3 v3 帧
// （服务端音乐泵 xiaozhi-esp32-server，帧封装 type|route|payload_size(2,BE)|payload），
// 与睡眠音乐（route-2）、对话下行（route-0）取值互不命中——通道层按路由多播，
// 本组件只订阅 route-3，其余路由帧不经本管线（AC-2 路由隔离的设备侧数值契约）。

#ifndef APP_MUSIC_PLAYBACK_MUSIC_ROUTES_H_
#define APP_MUSIC_PLAYBACK_MUSIC_ROUTES_H_

#include <cstdint>

namespace app {

// 聊天态音乐音频路由 id（music-playback / embedded2-api C-2）：与服务端泵的路由值 3
// 对齐（跨仓共享数值契约，data-model.md §1 音频帧行）。常量按用户拍板置于本模块，
// 与睡眠音乐路由常量（kAudioRouteSleepMusic = 2）并存、互不冲突。
constexpr uint8_t kAudioRouteChatMusic = 3;

}  // namespace app

#endif  // APP_MUSIC_PLAYBACK_MUSIC_ROUTES_H_

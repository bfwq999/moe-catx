// dh_theme_state_report.c — 设备当前主题 WS 上行上报的实现（AC-107/110 / T38-12）。
//
// 契约与三时机见 include/dh_theme_state_report.h 头注。实现纪律：
//   - 零 heap 分配：载荷构造全栈上缓冲写出，无 malloc/静态增长；
//   - 零 IDF 依赖：纯 C，host 可直链单测（告警在固件侧发送出口完成）；
//   - 出口缺省安全：未装配发送出口时零上报（与 ThemeUpdater SetProgressSink 同口径），
//     发送失败只透传返回值，不重试不缓存（服务端幂等采纳，无需去重）。

#include "dh_theme_state_report.h"

#include <stdio.h>
#include <string.h>

static dh_theme_state_sink_fn s_sink = NULL;
static void* s_sink_ud = NULL;

void dh_theme_state_set_sink(dh_theme_state_sink_fn sink, void* user_data) {
    s_sink = sink;
    s_sink_ud = user_data;
}

size_t dh_theme_state_build_payload(const char* theme_id, char* buf, size_t buf_cap) {
    if (buf == NULL || buf_cap == 0) return 0;
    buf[0] = '\0';
    if (theme_id == NULL || theme_id[0] == '\0') return 0;   // 未装载/空 id：不出帧
    if (strlen(theme_id) > DH_THEME_STATE_ID_MAX) return 0;  // 超容拒发（不产出截断假 id）
    const int n = snprintf(buf, buf_cap,
                           "{\"type\":\"xiaozhi_theme_state\",\"theme_id\":\"%s\"}",
                           theme_id);
    if (n <= 0 || (size_t)n >= buf_cap) {   // 缓冲不足/编码失败：拒发（宁可不发不发截断帧）
        buf[0] = '\0';
        return 0;
    }
    return (size_t)n;
}

bool dh_send_theme_state(const char* theme_id) {
    char json[DH_THEME_STATE_JSON_CAP];
    if (dh_theme_state_build_payload(theme_id, json, sizeof(json)) == 0) return false;
    if (s_sink == NULL) return false;   // 出口未装配：零上报（观测出口可缺省）
    return s_sink(json, s_sink_ud);     // 发送失败由出口侧告警；本函数只透传结果
}

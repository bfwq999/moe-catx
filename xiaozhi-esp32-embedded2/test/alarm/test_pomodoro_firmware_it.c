// test_pomodoro_firmware_it.c — IT-11 PomodoroFirmwareIT【QEMU 档】（moecat-remind 第 5 轮 /
// F-7 / AC-44~46 / AC-21 / IP-11）。
//
// 执行口径（integration-test.md IP-11 / IT-11）：QEMU 跑**真实固件**（-DBUILD_TESTS=1 Unity
// 注入，与交付同源构建）：真实 littlefs/NVS（统一存储门面）+ 真实 MCP Server（user_only
// 三工具 self.pomodoro.config/start/stop）+ 真实阶段状态机（pomodoro_core.h 判据）+ 真实
// AppStateMachine（kPomodoroEnter/Exit 抢占迁移、main_saved 存取）+ 真实全屏重绘（共享
// QEMU 面板设备直绘）。服务端下发链以 **MCP 消息桩**直连（OnMessage 注入 tools/call，
// 发送出口捕获回包）；evt-pomodoro 上行帧经 PomodoroApp::SetSender 捕获——sim/桩只替换
// 服务端网络层，不桩固件任何一层。时间注入仅 settimeofday（RTC 虚拟时钟）；1s 节拍的
// 物理等待经 ForceTickForTest 走**真实生产 OnTick**（阶段切换 / 提醒 / 重绘 / 上行帧）收口。
//
// 呈现替身边界：屏显走真实面板设备（shim 板级装配适配 + test_dh_render_preview_qemu.cc
// 的共享 QemuDisplayDevice）；表情转发与会话网络层经 shim 的 app::App 最小派生桩（唯一
// 替身，记数观察）。节拍定时器由 AppManager 生命周期驱动的路径在 IT 无 AppManager，
// 全部经 ForceTickForTest 走同一 OnTick 生产函数。
//
// 6 条断言对应 integration-test.md IP-11 断言①..⑥；跑法见 test/boot/run_pomodoro_it11.sh。
// 本文件为 C 测试体；生产 C++ 对象经 main/test/test_alarm_it_shim.cc 的 extern "C" 桥接入。

#include "cJSON.h"
#include "unity.h"

#include <esp_heap_caps.h>

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ── shim（extern "C"，实现见 main/test/test_alarm_it_shim.cc）────────────────
extern int alarm_it_call(const char* jsonrpc);
extern int alarm_it_wait_reply(const char* id_token, int timeout_ms, char* out, int cap);
extern void alarm_it_wall_set_ms(long long epoch_ms);
extern long long alarm_it_wall_get_ms(void);
extern int alarm_it_state(void);
extern int alarm_it_saved_state(void);

extern int pomodoro_it_env_ready(void);
extern void pomodoro_it_set_sender(int bound);
extern void pomodoro_it_last_uplink(char* out, int cap);
extern int pomodoro_it_phase(void);
extern int pomodoro_it_round(void);
extern int pomodoro_it_remaining_sec(void);
extern int pomodoro_it_frames(void);
extern int pomodoro_it_phase_alerts(void);
extern int pomodoro_it_uplinks(void);
extern int pomodoro_it_drops(void);
extern int pomodoro_it_emotions(void);
extern void pomodoro_it_screen_text(char* out, int cap);
extern int pomodoro_it_config(int* focus, int* rest, int* rounds);
extern long long pomodoro_it_last_sync_ms(void);
extern void pomodoro_it_tick(void);
extern void pomodoro_it_app_start(void);
extern void pomodoro_it_app_pause(void);
extern void pomodoro_it_set_online(int online);
extern int pomodoro_it_notify_sends(void);
extern int pomodoro_it_ticks(void);
extern int pomodoro_it_transitions(void);
extern void* alarm_it_display_fb(void);
extern void* alarm_it_display_dev(void);
extern int alarm_it_pomo_frames(void);
extern int alarm_it_begin_draw_probe(void);
extern int alarm_it_display_w(void);
extern int alarm_it_display_h(void);

// tools/list 回包含全部已注册 user_only 工具（alarm+reminder+pomodoro），缓冲放宽到 16KB。
// 大缓冲**落 PSRAM**（惰性分配）：同二进制的睡眠 T7 用例要 32KB 片内栈分配，静态 .bss 会
// 挤占片内 RAM（IT-10 实测回归，与 reminder 测试体同口径）。
#define REPLY_CAP 16384
#define TEXT_CAP 2048
#define ARGS_CAP 512
#define UPLINK_CAP 512
#define STATE_WAIT_MS 30000  // 状态迁移等待上限（QEMU 事件循环分发可能被重负载测试推迟）
static char* s_reply = NULL;
static char* s_text = NULL;
static char* s_args = NULL;
static char* s_uplink = NULL;
static int s_next_id = 500;  // 工具调用 id 顺序编址（与 IT-9/IT-10 段错开，防回包错配）

// 大缓冲惰性分配（PSRAM；全 IT 复用，不释放）。
static int ensure_bufs(void) {
    if (s_reply != NULL) {
        return 0;
    }
    s_reply = heap_caps_malloc(REPLY_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_text = heap_caps_malloc(TEXT_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_args = heap_caps_malloc(ARGS_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_uplink = heap_caps_malloc(UPLINK_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_reply == NULL || s_text == NULL || s_args == NULL || s_uplink == NULL) {
        return -1;
    }
    s_reply[0] = '\0';
    s_text[0] = '\0';
    s_args[0] = '\0';
    s_uplink[0] = '\0';
    return 0;
}

// ── 状态原始值（app_states.h 扩展区；C 侧以常量承载，与设备侧同一编码）────────
static const int kItStatePomodoro = 0x108;  // app::kPomodoro（kUserStateBase+8）
static const int kItStateClock = 0x106;     // app::kClock（kUserStateBase+6）

// 阶段枚举（pomodoro_core.h Phase）。
static const int kItPhaseIdle = 0;
static const int kItPhaseFocus = 1;
static const int kItPhaseRest = 2;

// ── 辅助 ─────────────────────────────────────────────────────────────────────

// 从 tools/call 回包提取 result.content[0].text（工具返回文本）。
static int extract_text(const char* reply, char* out, int cap) {
    cJSON* root = cJSON_Parse(reply);
    if (root == NULL) {
        return -1;
    }
    const cJSON* result = cJSON_GetObjectItem(root, "result");
    const cJSON* content = (result != NULL) ? cJSON_GetObjectItem(result, "content") : NULL;
    const cJSON* item = (content != NULL) ? cJSON_GetArrayItem(content, 0) : NULL;
    const cJSON* text = (item != NULL) ? cJSON_GetObjectItem(item, "text") : NULL;
    int rc = -1;
    if (cJSON_IsString(text) && text->valuestring != NULL) {
        snprintf(out, (size_t)cap, "%s", text->valuestring);
        rc = 0;
    }
    cJSON_Delete(root);
    return rc;
}

// 调一个工具并等待回包文本（id 自增编址避免回包错配；worker 执行策略为异步）。
static int call_tool(const char* name, const char* args, char* text_out, int cap) {
    char msg[768];
    const int id = s_next_id++;
    snprintf(msg, sizeof(msg),
             "{\"jsonrpc\":\"2.0\",\"id\":%d,\"method\":\"tools/call\",\"params\":"
             "{\"name\":\"%s\",\"arguments\":%s}}",
             id, name, args);
    alarm_it_call(msg);
    char token[32];
    snprintf(token, sizeof(token), "\"id\":%d", id);
    if (alarm_it_wait_reply(token, 8000, s_reply, REPLY_CAP) < 0) {
        return -1;
    }
    return extract_text(s_reply, text_out, cap);
}

// 轮询等待主状态迁移到位（EspEventBus 分发为异步，QEMU 下可能被重负载推迟）。
static int wait_state(int target, int timeout_ms) {
    for (int i = 0; i < timeout_ms / 20; ++i) {
        if (alarm_it_state() == target) {
            return 1;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return alarm_it_state() == target;
}

// 下发配置并等待回包 {ok}（同时校正墙钟到 server_now）。
static void config_pomodoro(int focus, int rest, int rounds, long long server_now_ms) {
    snprintf(s_args, ARGS_CAP,
             "{\"focus_minutes\":%d,\"rest_minutes\":%d,\"rounds\":%d,"
             "\"server_now_epoch_ms\":%lld}",
             focus, rest, rounds, server_now_ms);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.config", s_args, s_text, TEXT_CAP) == 0,
                             "self.pomodoro.config 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"ok\":true") != NULL, "config 回包未携带 ok");
}

// ── 断言①：三工具已注册 + config 落盘回包 {ok}（AC-44）───────────────────────


// 20261114 缺陷修复适配：PhaseAlert/SendUplink 已任务化（esp_timer 回调浅栈禁重载），
// tick 后计数异步收敛——同步断言改为有界轮询（≤8s；竞态即失败，不放宽断言目标值）。
static int wait_int_at_least(int (*get)(void), int target, int timeout_ms) {
    for (int i = 0; i * 100 < timeout_ms && get() < target; ++i) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    return get();
}

void pomodoro_it_tools_registered_config_ok(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    TEST_ASSERT_EQUAL_MESSAGE(0, pomodoro_it_env_ready(),
                              "IT 环境就绪失败（Storage / AppStateMachine / PomodoroApp）");

    // 工具注册（tools/list withUserTools=true 口径；user_only 工具默认不上报、显式索取可见）。
    alarm_it_call("{\"jsonrpc\":\"2.0\",\"id\":501,\"method\":\"tools/list\","
                  "\"params\":{\"withUserTools\":true}}");
    TEST_ASSERT_TRUE_MESSAGE(alarm_it_wait_reply("\"id\":501", 8000, s_reply, REPLY_CAP) >= 0,
                             "tools/list 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_reply, "self.pomodoro.config") != NULL &&
                                 strstr(s_reply, "self.pomodoro.start") != NULL &&
                                 strstr(s_reply, "self.pomodoro.stop") != NULL,
                             "三个 self.pomodoro.* 工具未全部注册");

    // config 落盘回包 {ok}（真实 littlefs /pomodoro/config.json + NVS pomo.sync_ms）。
    config_pomodoro(15, 5, 4, alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "番茄钟配置已更新") != NULL, "config 回包缺更新确认");

    // 本体落盘（真实 littlefs，DM-7.2：/pomodoro/config.json 单条幂等覆盖）。
    FILE* f = fopen("/assets/pomodoro/config.json", "r");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "番茄钟配置未落盘（littlefs /pomodoro/config.json 缺失）");
    char body[256] = {0};
    size_t n = fread(body, 1, sizeof(body) - 1, f);
    fclose(f);
    TEST_ASSERT_TRUE(n > 0);
    cJSON* doc = cJSON_Parse(body);
    TEST_ASSERT_NOT_NULL_MESSAGE(doc, "落盘配置不是合法 JSON");
    TEST_ASSERT_EQUAL_INT(15, cJSON_GetObjectItem(doc, "focus_minutes")->valueint);
    TEST_ASSERT_EQUAL_INT(5, cJSON_GetObjectItem(doc, "rest_minutes")->valueint);
    TEST_ASSERT_EQUAL_INT(4, cJSON_GetObjectItem(doc, "rounds")->valueint);
    cJSON_Delete(doc);
}

// ── 断言②：config 参数正确写入本地配置副本（DM-7.2）─────────────────────────

void pomodoro_it_config_written_to_store(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 45/10/3 档位组合写入 → store_for_test().config() 与下发一致（DM-7.2）。
    time_t t = (time_t)(alarm_it_wall_get_ms() / 1000);
    struct tm tmv;
    localtime_r(&t, &tmv);
    const long long tod =
        ((long long)tmv.tm_hour * 3600 + tmv.tm_min * 60 + tmv.tm_sec) * 1000;
    const long long daystart = alarm_it_wall_get_ms() - tod;
    const long long server_now = daystart + 9LL * 3600 * 1000;  // 当日 09:00:00
    config_pomodoro(45, 10, 3, server_now);
    int focus = -1, rest = -1, rounds = -1;
    TEST_ASSERT_EQUAL_INT(0, pomodoro_it_config(&focus, &rest, &rounds));
    TEST_ASSERT_EQUAL_INT(45, focus);
    TEST_ASSERT_EQUAL_INT(10, rest);
    TEST_ASSERT_EQUAL_INT(3, rounds);
    TEST_ASSERT_TRUE_MESSAGE(pomodoro_it_last_sync_ms() == server_now,
                             "last_sync_ms 未记录本次 config 的 server_now_epoch_ms");

    // 非法档位（focus=20 不在 {15,25,45}）：回错误、配置副本不变（AC-44）。
    snprintf(s_args, ARGS_CAP,
             "{\"focus_minutes\":20,\"rest_minutes\":5,\"rounds\":4,\"server_now_epoch_ms\":%lld}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.config", s_args, s_text, TEXT_CAP) == 0,
                             "非法 config 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "非法") != NULL, "非法档位未回错误");
    TEST_ASSERT_EQUAL_INT(0, pomodoro_it_config(&focus, &rest, &rounds));
    TEST_ASSERT_EQUAL_INT(45, focus);
    TEST_ASSERT_EQUAL_INT(10, rest);
    TEST_ASSERT_EQUAL_INT(3, rounds);
}

// ── 断言③：start 驱动进入 kPomodoro 运行态 + 屏显倒计时/阶段/轮次（DEC-12d / AC-45）

void pomodoro_it_start_enters_pomodoro_and_screen(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 配置 15/5/4 并校正墙钟（阶段终点基准），随后 start。
    config_pomodoro(15, 5, 4, alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.start", "{}", s_text, TEXT_CAP) == 0,
                             "self.pomodoro.start 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"ok\":true") != NULL, "start 回包未携带 ok");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStatePomodoro, STATE_WAIT_MS),
                             "start 后未进入 kPomodoro（真实 AppStateMachine 未迁移）");
    TEST_ASSERT_EQUAL_INT(kItStateClock, alarm_it_saved_state());  // 抢占前状态已保存（A14 口径）
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());
    TEST_ASSERT_EQUAL_INT(1, pomodoro_it_round());

    // 幂等 start（运行中重复 start 不重启）走真实重绘路径 → 屏显倒计时/阶段/轮次。
    const int frames0 = pomodoro_it_frames();
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.start", "{}", s_text, TEXT_CAP) == 0,
                             "幂等 start 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"ok\":true") != NULL, "幂等 start 回包异常");
    TEST_ASSERT_EQUAL_INT(frames0 + 1, pomodoro_it_frames());
    char screen[128] = {0};
    pomodoro_it_screen_text(screen, sizeof(screen));
    TEST_ASSERT_TRUE_MESSAGE(strstr(screen, "专注") != NULL, "屏显未含阶段「专注」（DEC-12d）");
    TEST_ASSERT_TRUE_MESSAGE(strstr(screen, "1/4") != NULL, "屏显未含轮次「1/4」（DEC-12d）");
}

// ── 断言④：阶段切换本地推算正确 + 阶段结束设备提醒 + 上行帧（AC-45 / AC-46）──

void pomodoro_it_phase_switch_alert_and_uplink(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 前置：③ 留下 15/5/4 运行态（专注第 1 轮，phase_end ≈ 注入时刻 + 15min）。
    TEST_ASSERT_EQUAL_INT(kItStatePomodoro, alarm_it_state());
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());

    // ── 在线路径（DEC-13）：专注结束 → 触发小智语音提醒（SendUserText 模板文案成功）
    // → 不再本地嘀嘀嘀/表情；上行帧 phase/round/remaining 保持（AC-46）。
    const long long focus_end = alarm_it_wall_get_ms() + 15LL * 60 * 1000;
    const int alerts0 = pomodoro_it_phase_alerts();
    const int notify0 = pomodoro_it_notify_sends();
    alarm_it_wall_set_ms(focus_end + 3000);
    pomodoro_it_tick();
    TEST_ASSERT_EQUAL_INT(kItPhaseRest, pomodoro_it_phase());
    TEST_ASSERT_EQUAL_INT(1, pomodoro_it_round());  // 休息与专注同轮
    // 提醒/上行已任务化（esp_timer 回调浅栈禁重载）：计数异步收敛，有界轮询等待。
    TEST_ASSERT_EQUAL_INT(alerts0 + 1, wait_int_at_least(pomodoro_it_phase_alerts, alerts0 + 1, 8000));
    TEST_ASSERT_EQUAL_INT(notify0 + 1, wait_int_at_least(pomodoro_it_notify_sends, notify0 + 1, 8000));
    pomodoro_it_last_uplink(s_uplink, UPLINK_CAP);
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_uplink, "notifications/evt-pomodoro") != NULL,
                             "上行帧不是 notifications/evt-pomodoro（AC-46）");
    cJSON* fr = cJSON_Parse(s_uplink);
    TEST_ASSERT_NOT_NULL_MESSAGE(fr, "上行帧不是合法 JSON");
    const cJSON* params = cJSON_GetObjectItem(fr, "params");
    TEST_ASSERT_NOT_NULL(params);
    const cJSON* phase = cJSON_GetObjectItem(params, "phase");
    const cJSON* round = cJSON_GetObjectItem(params, "round");
    const cJSON* remaining = cJSON_GetObjectItem(params, "remaining");
    TEST_ASSERT_TRUE_MESSAGE(cJSON_IsString(phase) && cJSON_IsNumber(round) && cJSON_IsNumber(remaining),
                             "上行帧缺 phase/round/remaining 字段（AC-46）");
    TEST_ASSERT_EQUAL_STRING("rest", phase->valuestring);
    TEST_ASSERT_EQUAL_INT(1, round->valueint);
    TEST_ASSERT_TRUE(remaining->valueint > 280 && remaining->valueint <= 300);
    cJSON_Delete(fr);

    // ── 离线路径（DEC-13）：stub 切离线 → 休息结束 → 本地嘀嘀嘀 + 表情（在线语音回退）。
    pomodoro_it_set_online(0);
    const int alerts1 = pomodoro_it_phase_alerts();
    const int notify1 = pomodoro_it_notify_sends();
    const int emotions0 = pomodoro_it_emotions();
    alarm_it_wall_set_ms(focus_end + 3000 + 5LL * 60 * 1000 + 3000);
    pomodoro_it_tick();
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());
    {
        char dbg[320] = {0};
        snprintf(dbg, sizeof(dbg),
                 "离线段现场：phase=%d round=%d alerts=%d notify=%d emotions=%d "
                 "ticks=%d trans=%d (期望 round=2 alerts=%d notify=%d emotions>%d)",
                 pomodoro_it_phase(), pomodoro_it_round(), pomodoro_it_phase_alerts(),
                 pomodoro_it_notify_sends(), pomodoro_it_emotions(), pomodoro_it_ticks(),
                 pomodoro_it_transitions(), alerts1 + 1, notify1, emotions0);
        TEST_ASSERT_EQUAL_MESSAGE(2, pomodoro_it_round(), dbg);
        TEST_ASSERT_EQUAL_INT(alerts1 + 1, wait_int_at_least(pomodoro_it_phase_alerts, alerts1 + 1, 8000));
        TEST_ASSERT_TRUE_MESSAGE(wait_int_at_least(pomodoro_it_emotions, emotions0 + 1, 8000) > emotions0,
                                 "离线阶段结束未发表情提醒（DEC-13 离线回退）");
        snprintf(dbg, sizeof(dbg),
                 "离线段等待后现场：phase=%d round=%d alerts=%d notify=%d emotions=%d "
                 "ticks=%d trans=%d（期望 alerts=%d notify=%d——超出即有额外 AlertRun/tick）",
                 pomodoro_it_phase(), pomodoro_it_round(), pomodoro_it_phase_alerts(),
                 pomodoro_it_notify_sends(), pomodoro_it_emotions(), pomodoro_it_ticks(),
                 pomodoro_it_transitions(), alerts1 + 1, notify1);
        TEST_ASSERT_EQUAL_MESSAGE(notify1, pomodoro_it_notify_sends(), dbg);  // 离线不再语音上行
    }
    pomodoro_it_set_online(1);  // 现场恢复在线
}

// ── 断言⑤：stop 终止运行态并恢复抢占前状态（DEC-12c）────────────────────────

void pomodoro_it_stop_exits_and_restores(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 前置：④ 留下运行态（kPomodoro，专注第 2 轮）。
    TEST_ASSERT_EQUAL_INT(kItStatePomodoro, alarm_it_state());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP) == 0,
                             "self.pomodoro.stop 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"ok\":true") != NULL, "stop 回包未携带 ok");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS),
                             "stop 后未迁出 kPomodoro（未恢复抢占前状态）");
    TEST_ASSERT_EQUAL_INT(kItStateClock, alarm_it_saved_state());
    TEST_ASSERT_EQUAL_INT(kItPhaseIdle, pomodoro_it_phase());

    // 空闲态重复 stop：幂等（无迁移、保持恢复后状态）。
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP) == 0,
                             "空闲态 stop 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"ok\":true") != NULL, "空闲态 stop 回包异常");
    TEST_ASSERT_EQUAL_INT(kItStateClock, alarm_it_state());
    TEST_ASSERT_EQUAL_INT(kItPhaseIdle, pomodoro_it_phase());
}

// ── 断言⑥：上行帧经 sender 捕获；出口未绑定（drops）不影响本地运行（AC-46）──

void pomodoro_it_uplink_capture_and_drop_path(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 重新起一轮（⑤ 已回 kClock/kIdle；start 从 kIdle 进入专注第 1 轮）。
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.start", "{}", s_text, TEXT_CAP) == 0,
                             "⑥ start 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"ok\":true") != NULL, "⑥ start 回包未携带 ok");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStatePomodoro, STATE_WAIT_MS),
                             "⑥ start 后未进入 kPomodoro");
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());
    TEST_ASSERT_EQUAL_INT(1, pomodoro_it_round());

    // sender 已绑定：专注结束 → 上行帧成功计数 +1（帧内容字段齐，AC-46）。
    const long long focus_end = alarm_it_wall_get_ms() + 15LL * 60 * 1000;
    const int uplinks0 = pomodoro_it_uplinks();
    alarm_it_wall_set_ms(focus_end + 3000);
    pomodoro_it_tick();
    TEST_ASSERT_EQUAL_INT(kItPhaseRest, pomodoro_it_phase());
    TEST_ASSERT_EQUAL_INT(uplinks0 + 1, wait_int_at_least(pomodoro_it_uplinks, uplinks0 + 1, 8000));
    pomodoro_it_last_uplink(s_uplink, UPLINK_CAP);
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_uplink, "\"phase\":\"rest\"") != NULL &&
                                 strstr(s_uplink, "\"round\":1") != NULL &&
                                 strstr(s_uplink, "\"remaining\":") != NULL,
                             "上行帧缺 phase/round/remaining（AC-46）");

    // sender 解绑（会话未建 / 出口不可达替身）：休息结束 → 帧丢弃计数 +1，
    // 本地运行态照常推进到下一轮专注（上行失败不影响本地运行，AC-46）。
    pomodoro_it_set_sender(0);
    const int drops0 = pomodoro_it_drops();
    const int uplinks1 = pomodoro_it_uplinks();
    const int alerts0 = pomodoro_it_phase_alerts();
    alarm_it_wall_set_ms(focus_end + 3000 + 5LL * 60 * 1000 + 3000);
    pomodoro_it_tick();
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());
    TEST_ASSERT_EQUAL_INT(2, pomodoro_it_round());
    TEST_ASSERT_EQUAL_INT(alerts0 + 1, wait_int_at_least(pomodoro_it_phase_alerts, alerts0 + 1, 8000));
    TEST_ASSERT_EQUAL_INT(drops0 + 1, wait_int_at_least(pomodoro_it_drops, drops0 + 1, 8000));
    // uplinks 保持不变（sender 解绑段只增 drops）：等 drops 收敛后即稳定，直接断言。
    TEST_ASSERT_EQUAL_INT(uplinks1, pomodoro_it_uplinks());

    // 收尾：stop 迁出 kPomodoro（避免污染同二进制后续用例的运行态现场）。
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP) == 0,
                             "⑥ 收尾 stop 无回包");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS), "⑥ 收尾 stop 未迁出");
    pomodoro_it_set_sender(1);  // 恢复出口绑定（现场卫生）
}

// ── 缺陷驱动补测（20261114_remind-timer-callback-fix）：真实 1s 周期 esp_timer 回调路径
//（不走 pomodoro_it_tick / ForceTickForTest）────────────────────────────────────────
// 旧实现在 OnTick（esp_timer 周期回调，~4KB 浅栈）里同步跑 PhaseAlert（表情装载链读
// littlefs + 铃声 codec 阻塞写循环）与 SendUplink——真机阶段切换即栈溢出；Force seam 从
// Unity 主任务直调测不到本路径。修复后回调内仅 Tick/RenderFrame/Launch，重活在 8KB alert
// 任务内。本用例经 pomodoro_it_app_start（生产 Start()，仿真 AppManager 进入态调用）拉起
// 真实周期节拍，注入墙钟越过专注终点后真实等待 esp_timer 到期，断言阶段切换/提醒计数/上行帧。
void pomodoro_it_real_timer_alert(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    TEST_ASSERT_EQUAL_MESSAGE(0, pomodoro_it_env_ready(), "IT 环境就绪失败");
    // 清现场：stop + 停周期节拍 + 等前序 alert 任务收敛（DEC-13 离线嘀嘀嘀 1.44s 播报 +
    // codec 写）。前序任务若仍在执行，其延迟上行的 evt:pomodoro 会混入本用例的 uplinks
    // 基线，造成「期望 +1、实际 +N」；这是装配卫生，不放宽任何断言。
    call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP);
    pomodoro_it_app_pause();
    vTaskDelay(pdMS_TO_TICKS(2000));
    pomodoro_it_set_sender(1);

    // 15 分钟专注 + start（真实状态机 Clock→kPomodoro）→ 拉起真实 1s 周期节拍。
    config_pomodoro(15, 5, 4, alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.start", "{}", s_text, TEXT_CAP) == 0,
                             "真实回调用例 start 无回包");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStatePomodoro, STATE_WAIT_MS),
                             "start 未迁移 kPomodoro");
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());
    pomodoro_it_app_start();

    // 墙钟注入到专注终点前 0.8s：下一次真实 1s 周期 tick（esp_timer 回调上下文）即越过终点
    // → OnTick 仅 Tick/重绘/Launch，阶段切换与提醒/上行在 alert 任务内完成。
    const long long focus_end = alarm_it_wall_get_ms() + 15LL * 60 * 1000;
    alarm_it_wall_set_ms(focus_end - 800);
    const int alerts0 = pomodoro_it_phase_alerts();
    const int uplinks0 = pomodoro_it_uplinks();
    const int ticks0 = pomodoro_it_ticks();
    // 按「真实周期回调 OnTick 计数」而非异步 alerts 轮询：alerts 在 8KB alert 任务内才 +1，
    // 等待期间 1s 节拍会跑数拍并累积额外阶段切换/上行，使「恰好 +1」断言失真。
    for (int i = 0; i < 60 && pomodoro_it_ticks() == ticks0; ++i) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    TEST_ASSERT_TRUE_MESSAGE(pomodoro_it_ticks() > ticks0,
                             "真实 esp_timer 周期回调未触发（3s 轮询超时——"
                             "回调链路断裂或回调上下文崩溃）");
    // 第一拍到达即停节拍（生产 Pause()，运行态保留），保证本用例只发生一次阶段切换；
    // 后续 alert 任务继续收敛，阶段/uplinks 断言仍严格为 +1，不放宽标准。
    pomodoro_it_app_pause();
    TEST_ASSERT_EQUAL_INT(alerts0 + 1,
                          wait_int_at_least(pomodoro_it_phase_alerts, alerts0 + 1, 8000));
    TEST_ASSERT_EQUAL_INT(kItPhaseRest, pomodoro_it_phase());
    // alert 任务内先播报（铃声数秒）后上行帧：uplink 同步异步收敛，有界轮询。
    {
        char dbg[320] = {0};
        snprintf(dbg, sizeof(dbg),
                 "真实回调等待后现场：phase=%d round=%d alerts=%d uplinks=%d notify=%d "
                 "ticks=%d trans=%d（期望 uplinks=%d）",
                 pomodoro_it_phase(), pomodoro_it_round(), pomodoro_it_phase_alerts(),
                 pomodoro_it_uplinks(), pomodoro_it_notify_sends(), pomodoro_it_ticks(),
                 pomodoro_it_transitions(), uplinks0 + 1);
        TEST_ASSERT_EQUAL_MESSAGE(uplinks0 + 1, wait_int_at_least(pomodoro_it_uplinks, uplinks0 + 1, 10000), dbg);
    }
    pomodoro_it_last_uplink(s_uplink, UPLINK_CAP);
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_uplink, "\"phase\":\"rest\"") != NULL,
                             "真实回调路径上行帧 phase 不是 rest");

    // 收尾：stop 迁出 kPomodoro（现场卫生；周期节拍在 idle 态 Tick() 直接返回，无副作用）。
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP) == 0,
                             "收尾 stop 无回包");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS), "收尾 stop 未迁出");
}

// ── 缺陷驱动补测（20261114_remind-screen-fix）：番茄钟全屏像素级回归锁 ──────────
// 用户真机（QEMU 全启动链）报告样式错乱（文字截断 + 底部噪声条纹）且倒计时不走。
// 本用例直读帧缓冲断言 RenderFrame 的整帧像素产物：
//   ① 整帧像素全部落在「底色 kBackdrop(0xFF281810) ↔ 白色文字(0xFFFFFFFF)」的逐通道
//      区间内（lvgl 抗锯齿混合合法）——任何区间外像素即噪声/残留（样式错乱回归锁）；
//   ② 顶带（专注/轮次）与中带（倒计时）各有文字像素（布局未截断丢失）；
//   ③ 节拍推进后中带字形变化（倒计时递减、重绘管线活着）。
void pomodoro_it_screen_pixels(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    TEST_ASSERT_EQUAL_MESSAGE(0, pomodoro_it_env_ready(), "IT 环境就绪失败");
    call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP);
    vTaskDelay(pdMS_TO_TICKS(180));
    pomodoro_it_set_sender(1);
    config_pomodoro(25, 5, 4, alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.start", "{}", s_text, TEXT_CAP) == 0,
                             "像素探针 start 无回包");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStatePomodoro, STATE_WAIT_MS), "未迁移 kPomodoro");
    TEST_ASSERT_EQUAL_INT(kItPhaseFocus, pomodoro_it_phase());
    pomodoro_it_app_start();  // 生产 Start()：首帧 RenderFrame + 1s 周期节拍
    vTaskDelay(pdMS_TO_TICKS(300));

    uint32_t* fb = (uint32_t*)alarm_it_display_fb();
    const int w = alarm_it_display_w();
    const int h = alarm_it_display_h();
    TEST_ASSERT_TRUE_MESSAGE(fb != nullptr && w > 0 && h > 0, "显示帧缓冲不可读");

    // ① 整帧像素纯度：每通道 ∈ [kBackdrop 通道, 0xFF]（白色文字与深底色的抗锯齿混合带）。
    long unknown = 0, white = 0, top_text = 0, mid_text = 0;
    const int top_band_end = h / 4;
    const int mid_band_start = h * 2 / 5;
    const int mid_band_end = h * 3 / 5;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint32_t v = fb[y * w + x];
            const int r = (int)((v >> 16) & 0xFF);
            const int g = (int)((v >> 8) & 0xFF);
            const int b = (int)(v & 0xFF);
            const bool in_mix = r >= 0x28 && g >= 0x18 && b >= 0x10;
            if (!in_mix) {
                ++unknown;
                continue;
            }
            if (r >= 0xF0 && g >= 0xF0 && b >= 0xF0) {
                ++white;
                if (y < top_band_end) {
                    ++top_text;
                }
                if (y >= mid_band_start && y < mid_band_end) {
                    ++mid_text;
                }
            }
        }
    }
    // 诊断进断言消息（定位噪声来源）：区间外像素计数 + 首 2 个样本（坐标/取值）+ 全帧通道极值。
    char dbg[512] = {0};
    if (unknown > 0) {
        int mn_r = 255, mn_g = 255, mn_b = 255, mx_r = 0, mx_g = 0, mx_b = 0;
        int sx = -1, sy = -1;
        uint32_t sv = 0;
        int dumped = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const uint32_t v = fb[y * w + x];
                const int r = (int)((v >> 16) & 0xFF);
                const int g = (int)((v >> 8) & 0xFF);
                const int b = (int)(v & 0xFF);
                if (r < mn_r) mn_r = r;
                if (g < mn_g) mn_g = g;
                if (b < mn_b) mn_b = b;
                if (r > mx_r) mx_r = r;
                if (g > mx_g) mx_g = g;
                if (b > mx_b) mx_b = b;
                if (dumped < 2 && !(r >= 0x28 && g >= 0x18 && b >= 0x10)) {
                    if (dumped == 0) {
                        sx = x;
                        sy = y;
                        sv = v;
                    }
                    ++dumped;
                }
            }
        }
        const uint32_t p00 = fb[0];
        const uint32_t p01 = fb[1];
        const uint32_t plast = fb[(size_t)w * h - 1];
        snprintf(dbg, sizeof(dbg),
                 "帧缓冲噪声：unknown=%ld 首样本(%d,%d)=0x%08lx w=%d h=%d frames=%d bd=%d "
                 "dev=%p fb=%p",
                 unknown, sx, sy, (unsigned long)sv, w, h, alarm_it_pomo_frames(),
                 alarm_it_begin_draw_probe(), (void*)alarm_it_display_dev(),
                 (void*)fb);
        // 逐行分段直方图（定位 Clear 覆盖边界）：行首+行中像素判行类，报告连续行段。
        int seg_start = 0;
        int seg_kind = (fb[0] != 0 || fb[w / 2] != 0) ? 1 : 0;
        for (int y = 1; y <= h; ++y) {
            const int kind =
                (y < h) ? ((fb[(size_t)y * w] != 0 || fb[(size_t)y * w + w / 2] != 0) ? 1 : 0) : -1;
            if (kind != seg_kind) {
                const size_t room = sizeof(dbg) - strlen(dbg);
                snprintf(dbg + strlen(dbg), room, " rows[%d..%d)%s", seg_start, y,
                         seg_kind == 0 ? "=zero" : "=data");
                seg_start = y;
                seg_kind = kind;
            }
        }
        (void)p00; (void)p01; (void)plast;
    }
    TEST_ASSERT_TRUE_MESSAGE(unknown == 0, dbg[0] != '\0' ? dbg
                             : "帧缓冲存在底色/文字混合带之外的像素（噪声/残留——样式错乱回归锁）");
    TEST_ASSERT_TRUE_MESSAGE(top_text > 0, "顶带无文字像素（专注/轮次未绘制或被截断）");
    TEST_ASSERT_TRUE_MESSAGE(mid_text > 0, "中带无文字像素（倒计时未绘制）");

    // ③ 倒计时递减：等 2.2s（≥2 次周期 RenderFrame），中带字形分布应变化（重绘管线活着）。
    // 快照缓冲走 PSRAM 动态分配（中带 ≈ h/5 行 × w 列 × 4B，静态 .bss 会挤占片内 RAM——
    // IT-10 教训：静态大缓冲致 dram0.bss 溢出/挤占同二进制片内栈分配，大缓冲一律 PSRAM）。
    const size_t mid_px = (size_t)w * (size_t)(mid_band_end - mid_band_start);
    uint32_t* mid0 = (uint32_t*)heap_caps_malloc(mid_px * sizeof(uint32_t),
                                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    TEST_ASSERT_NOT_NULL_MESSAGE(mid0, "中带快照 PSRAM 分配失败");
    size_t n0 = 0;
    for (int y = mid_band_start; y < mid_band_end; ++y) {
        for (int x = 0; x < w; ++x) {
            mid0[n0++] = fb[y * w + x];
        }
    }
    vTaskDelay(pdMS_TO_TICKS(2200));
    long diff = 0;
    size_t n = 0;
    for (int y = mid_band_start; y < mid_band_end; ++y) {
        for (int x = 0; x < w; ++x, ++n) {
            if (fb[y * w + x] != mid0[n]) {
                ++diff;
            }
        }
    }
    heap_caps_free(mid0);
    TEST_ASSERT_TRUE_MESSAGE(diff > 0,
                             "2.2s 后中带字形无变化——倒计时不走（重绘/节拍管线断裂，"
                             "用户报告的症状回归锁）");

    // 收尾：先停周期节拍（幂等，防泄漏到后续用例的墙钟注入），再 stop 迁出。
    pomodoro_it_app_pause();
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.pomodoro.stop", "{}", s_text, TEXT_CAP) == 0,
                             "像素探针收尾 stop 无回包");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS), "像素探针收尾未迁出");
}

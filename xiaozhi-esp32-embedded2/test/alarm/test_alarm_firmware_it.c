// test_alarm_firmware_it.c — IT-9 AlarmFirmwareIT【QEMU 档】（moecat-remind F-7 / T21 / IP-9）。
//
// 执行口径（integration-test.md IP-9 / IT-9）：QEMU 跑**真实固件**（-DBUILD_TESTS=1 Unity
// 注入，与交付同源构建）：真实 littlefs/NVS（统一存储门面）+ 真实 MCP Server（user_only
// 四工具）+ 真实 AppStateMachine（kAlarmRinging 抢占迁移）+ 真实 AlarmApp 排程与响铃。
// 服务端下发链以 **MCP 消息桩**直连（OnMessage 注入 tools/call，发送出口捕获回包）——
// sim/桩只替换服务端网络层，不桩固件任何一层。时间注入仅作用于 RTC 虚拟时钟
//（server_now_epoch_ms 工具参数 + settimeofday），不改固件墙钟逻辑；到点与 episode 的
// 物理等待经 ForceTriggerForTest / ForceEpisodeTimeoutForTest 走**真实生产路径**收口。
//
// 断网口径（IP-9⑦）：整个 IT 无任何网络栈（QEMU 不起 wifi/WS）；每轮响铃的触发全部由
// 本地副本 + 虚拟 RTC 驱动，round 之间零 MCP 交互——即 AC-39 的离线一致性。
//
// 墙钟相对匹配：QEMU 下 µs 时基与 FreeRTOS tick 比例失配、且宿主时钟可能回灌，故各响铃
// 轮次先**读当前墙钟**同步一条「当前分钟」的闹钟（repeat=127）再立即强制触发——匹配判据
// 与触发读的是同一份本地墙钟，与宿主时钟行为解耦；墙钟校正本身（server_now → settimeofday
// → get）由断言③的往返漂移检查独立验证。
//
// 8 条断言对应 integration-test.md IP-9 断言①..⑧；跑法见 test/boot/run_alarm_it9.sh。
// 本文件为 C 测试体；生产 C++ 对象经 main/test/test_alarm_it_shim.cc 的 extern "C" 桥接入。

#include "cJSON.h"
#include "unity.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// ── shim（extern "C"，实现见 main/test/test_alarm_it_shim.cc）────────────────
extern int alarm_it_env_ready(void);
extern int alarm_it_call(const char* jsonrpc);
extern int alarm_it_wait_reply(const char* id_token, int timeout_ms, char* out, int cap);
extern int alarm_it_copy_count(void);
extern int alarm_it_entry(int idx, int* slot, int* hour, int* minute, int* repeat, int* enabled,
                          char* label, int label_cap);
extern void alarm_it_wall_set_ms(long long epoch_ms);
extern long long alarm_it_wall_get_ms(void);
extern int alarm_it_state(void);
extern int alarm_it_saved_state(void);
extern void alarm_it_fire(void);
extern void alarm_it_episode_timeout(void);
extern void alarm_it_post_touch(void);
extern int alarm_it_ringing(void);
extern int alarm_it_ring_slot(void);
extern int alarm_it_tone_kind(void);
extern int alarm_it_tone_renders(void);
extern int alarm_it_copy_ver(void);
extern long long alarm_it_last_sync_ms(void);
extern int alarm_it_meta_reload(int* ver, long long* ms);

// ── 状态原始值（app_states.h 扩展区；C 侧以常量承载，与设备侧同一编码）────────
static const int kItStateAlarmRinging = 0x104;  // app::kAlarmRinging（kUserStateBase+4）
static const int kItStateClock = 0x106;         // app::kClock（kUserStateBase+6）

// 墙钟锚点：2026-11-13（周五）UTC 00:00 = 1762992000s；server_now = 当日 08:59:00
//（断言③以其校正墙钟并做往返漂移检查）。
static const long long kDayStartMs = 1762992000LL * 1000;
static const long long kServerNowMs = kDayStartMs + (8LL * 3600 + 59 * 60) * 1000;

// 铃声枚举（alarm_ring.h：kToneBeep=2，DEC-13 统一到点提示音）。
static const int kItToneBeep = 2;  // alarm_ring.h kToneBeep（DEC-13 统一到点提示音；
                                   //  kToneMeow=0/kToneBird=1 为 sound 扩展位枚举，本期不驱动）

#define REPLY_CAP 2048
#define TEXT_CAP 512
#define STATE_WAIT_MS 30000  // 状态迁移等待上限（QEMU 事件循环分发可能被重负载测试推迟）
static char s_reply[REPLY_CAP];
static char s_text[TEXT_CAP];
static int s_next_id = 100;  // 工具调用 id 顺序编址（回包按 id 记号匹配）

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

// 调一个工具并等待回包文本（id 自增编址避免回包错配）。
static int call_tool(const char* name, const char* args, char* text_out, int cap) {
    char msg[1536];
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

// 轮询等待响铃会话开启（SessionBegin 在 ForceTrigger 内同步置位，几乎立即返回）。
static int wait_ringing(int timeout_ms) {
    for (int i = 0; i < timeout_ms / 20; ++i) {
        if (alarm_it_ringing()) {
            return 1;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return alarm_it_ringing();
}

// 轮询等待铃声真实渲染至少一次（响铃呈现的行为结果，非日志存在性）。
static int wait_tone_renders(int timeout_ms) {
    for (int i = 0; i < timeout_ms / 20; ++i) {
        if (alarm_it_tone_renders() >= 1) {
            return 1;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return alarm_it_tone_renders() >= 1;
}

// 当前墙钟的 HH:MM（含 offset_sec 偏移；与 OnTrigger 的匹配读同一份本地墙钟）。
static void wall_hhmm_at_offset(int offset_sec, int* hh, int* mm) {
    const long long wall = alarm_it_wall_get_ms() + (long long)offset_sec * 1000;
    struct tm tmv;
    time_t t = (time_t)(wall / 1000);
    localtime_r(&t, &tmv);
    if (hh != NULL) *hh = tmv.tm_hour;
    if (mm != NULL) *mm = tmv.tm_min;
}

// 起一轮响铃：以**当前墙钟分钟**全量同步一条 repeat=127 闹钟到 slot，再立即强制触发
//（匹配判据与触发读同一份墙钟；分钟翻转未命中时按新分钟重试）。
static void begin_ring_round(int slot) {
    for (int attempt = 0; attempt < 4; ++attempt) {
        int hh = 0, mm = 0;
        wall_hhmm_at_offset(0, &hh, &mm);
        char args[256];
        snprintf(args, sizeof(args),
                 "{\"server_now_epoch_ms\":%lld,\"alarms\":[{\"slot\":%d,\"hour\":%d,"
                 "\"minute\":%d,\"repeat\":127,\"enabled\":true,\"label\":\"晨间\"}]}",
                 alarm_it_wall_get_ms(), slot, hh, mm);
        TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.sync", args, s_text, TEXT_CAP) == 0,
                                 "响铃轮次 setup sync 无回包");
        alarm_it_fire();
        if (wait_ringing(3000)) {
            return;  // 会话已开启（SessionBegin 同步判据）
        }
        // 分钟翻转导致未命中：循环按新的当前分钟重同步再试。
    }
    TEST_FAIL_MESSAGE("连续 4 轮未起响铃会话（本地墙钟匹配未命中）");
}

// 收尾：若处于响铃会话，经触摸语义事件关闭并等恢复（避免污染下一用例）。
static void ensure_idle(void) {
    if (!alarm_it_ringing()) {
        return;
    }
    alarm_it_post_touch();
    for (int i = 0; i < 5000 / 20; ++i) {
        if (!alarm_it_ringing()) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(50));  // 给 kAlarmExit 的状态迁移留一拍
}

// ── 断言①：四工具已注册 + add 落盘回包携带合法 slot（真实 littlefs 本体）──────

void alarm_it_tools_registered_add_reply_slot(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, alarm_it_env_ready(),
                              "IT 环境就绪失败（Storage / AppStateMachine / AlarmApp）");

    // 工具注册（tools/list withUserTools=true 口径；user_only 工具默认不上报、显式索取可见）。
    alarm_it_call("{\"jsonrpc\":\"2.0\",\"id\":101,\"method\":\"tools/list\","
                  "\"params\":{\"withUserTools\":true}}");
    TEST_ASSERT_TRUE_MESSAGE(alarm_it_wait_reply("\"id\":101", 8000, s_reply, REPLY_CAP) >= 0,
                             "tools/list 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_reply, "self.alarm.add") != NULL &&
                                 strstr(s_reply, "self.alarm.update") != NULL &&
                                 strstr(s_reply, "self.alarm.delete") != NULL &&
                                 strstr(s_reply, "self.alarm.sync") != NULL,
                             "四个 self.alarm.* 工具未全部注册");

    // add：参数与 C-8 一致（server_now_epoch_ms 供墙钟校正）→ 回包携带本地槽位。
    char args[256];
    snprintf(args, sizeof(args),
             "{\"hour\":7,\"minute\":30,\"repeat\":31,\"enabled\":true,\"label\":\"起床\","
             "\"server_now_epoch_ms\":%lld}",
             kServerNowMs);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.add", args, s_text, TEXT_CAP) == 0,
                             "self.alarm.add 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"slot\":") != NULL,
                             "add 成功回包未携带本地槽位 slot");
    cJSON* slot_obj = cJSON_Parse(s_text);
    TEST_ASSERT_NOT_NULL_MESSAGE(slot_obj, "add 回包文本不是合法 JSON");
    const cJSON* slot = cJSON_GetObjectItem(slot_obj, "slot");
    TEST_ASSERT_TRUE(cJSON_IsNumber(slot));
    TEST_ASSERT_TRUE(slot->valueint >= 0 && slot->valueint <= 9);  // DM-7 槽位 0–9
    cJSON_Delete(slot_obj);

    // 本体落盘（真实 littlefs，DM-7：/alarm/alarms.json ≤10 条 JSON）。
    FILE* f = fopen("/assets/alarm/alarms.json", "r");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "本地闹钟副本未落盘（littlefs /alarm/alarms.json 缺失）");
    char body[1024] = {0};
    size_t n = fread(body, 1, sizeof(body) - 1, f);
    fclose(f);
    TEST_ASSERT_TRUE(n > 0);
    cJSON* doc = cJSON_Parse(body);
    TEST_ASSERT_NOT_NULL_MESSAGE(doc, "落盘本体不是合法 JSON");
    const cJSON* alarms = cJSON_GetObjectItem(doc, "alarms");
    TEST_ASSERT_TRUE(cJSON_IsArray(alarms));
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(alarms));
    const cJSON* e0 = cJSON_GetArrayItem(alarms, 0);
    TEST_ASSERT_EQUAL_INT(7, cJSON_GetObjectItem(e0, "hour")->valueint);
    TEST_ASSERT_EQUAL_INT(30, cJSON_GetObjectItem(e0, "minute")->valueint);
    TEST_ASSERT_EQUAL_INT(31, cJSON_GetObjectItem(e0, "repeat")->valueint);
    cJSON_Delete(doc);
}

// ── 断言②：update/delete 按槽位生效；非法参数回错误且本地副本不变（AC-35）─────

void alarm_it_update_delete_and_invalid_params(void) {
    // 第二条 → 槽位 1。
    char args[256];
    snprintf(args, sizeof(args),
             "{\"hour\":8,\"minute\":45,\"repeat\":0,\"enabled\":true,\"label\":\"\","
             "\"server_now_epoch_ms\":%lld}",
             kServerNowMs + 60000);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.add", args, s_text, TEXT_CAP) == 0,
                             "第二条 add 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":1") != NULL);

    // update 按槽位生效（可选字段以字串透传；未给出的字段保持不变）。
    snprintf(args, sizeof(args),
             "{\"slot\":1,\"hour\":\"9\",\"minute\":\"15\",\"enabled\":\"false\","
             "\"server_now_epoch_ms\":%lld}",
             kServerNowMs + 60000);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.update", args, s_text, TEXT_CAP) == 0,
                             "update 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":1") != NULL);
    int slot = -1, hour = -1, minute = -1, repeat = -1, enabled = -1;
    char label[32] = {0};
    TEST_ASSERT_EQUAL_INT(0, alarm_it_entry(1, &slot, &hour, &minute, &repeat, &enabled, label,
                                            sizeof(label)));
    TEST_ASSERT_EQUAL_INT(1, slot);
    TEST_ASSERT_EQUAL_INT(9, hour);
    TEST_ASSERT_EQUAL_INT(15, minute);
    TEST_ASSERT_EQUAL_INT(0, enabled);
    TEST_ASSERT_EQUAL_INT(0, repeat);  // 未声明字段保持原值（repeat=0）

    // 非法参数（越界时间）：回错误、本地副本不变（AC-35）。
    snprintf(args, sizeof(args),
             "{\"slot\":1,\"hour\":\"99\",\"server_now_epoch_ms\":%lld}", kServerNowMs + 60000);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.update", args, s_text, TEXT_CAP) == 0,
                             "非法 update 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "非法") != NULL && strstr(s_text, "\"slot\":") == NULL,
                             "非法参数未回错误");
    int hour2 = -1, minute2 = -1;
    TEST_ASSERT_EQUAL_INT(0, alarm_it_entry(1, &slot, &hour2, &minute2, &repeat, &enabled, label,
                                            sizeof(label)));
    TEST_ASSERT_EQUAL_INT(9, hour2);   // 副本未被非法调用改写
    TEST_ASSERT_EQUAL_INT(15, minute2);

    // 非法 add（越界时间）：错误 + 条数不变。
    snprintf(args, sizeof(args),
             "{\"hour\":25,\"minute\":0,\"repeat\":31,\"enabled\":true,"
             "\"server_now_epoch_ms\":%lld}",
             kServerNowMs + 60000);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.add", args, s_text, TEXT_CAP) == 0,
                             "非法 add 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "非法") != NULL);
    TEST_ASSERT_EQUAL_INT(2, alarm_it_copy_count());

    // delete 按槽位移除；不存在槽位回错误。
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.delete", "{\"slot\":0}", s_text, TEXT_CAP) == 0,
                             "delete 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":0") != NULL);
    TEST_ASSERT_EQUAL_INT(1, alarm_it_copy_count());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.delete", "{\"slot\":7}", s_text, TEXT_CAP) == 0,
                             "删除不存在槽位无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "失败") != NULL || strstr(s_text, "不存在") != NULL);
    TEST_ASSERT_EQUAL_INT(1, alarm_it_copy_count());
}

// ── 断言③：sync 全量覆盖 + 墙钟按 server_now_epoch_ms 校正（AC-36 / DM-7 元数据）──

void alarm_it_sync_overwrites_and_wall_clock(void) {
    char args[512];
    snprintf(args, sizeof(args),
             "{\"server_now_epoch_ms\":%lld,\"alarms\":[{\"slot\":2,\"hour\":9,\"minute\":0,"
             "\"repeat\":127,\"enabled\":true,\"label\":\"晨间\"}]}",
             kServerNowMs);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.sync", args, s_text, TEXT_CAP) == 0,
                             "self.alarm.sync 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "已同步 1 条") != NULL, "sync 回包未携带同步条数");

    // 本地副本与服务端下发列表一致（服务端为配置真相，slot 采用下发值）。
    TEST_ASSERT_EQUAL_INT(1, alarm_it_copy_count());
    int slot = -1, hour = -1, minute = -1, repeat = -1, enabled = -1;
    char label[32] = {0};
    TEST_ASSERT_EQUAL_INT(0, alarm_it_entry(0, &slot, &hour, &minute, &repeat, &enabled, label,
                                            sizeof(label)));
    TEST_ASSERT_EQUAL_INT(2, slot);
    TEST_ASSERT_EQUAL_INT(9, hour);
    TEST_ASSERT_EQUAL_INT(0, minute);
    TEST_ASSERT_EQUAL_INT(127, repeat);
    TEST_ASSERT_EQUAL_INT(1, enabled);
    TEST_ASSERT_EQUAL_STRING("晨间", label);

    // 墙钟按 server_now_epoch_ms 校正：set → get 往返一致（容 QEMU 时钟粒度 ±5s；
    // int64 断言本环境 Unity 未编 64 位支持，以长整差值人工判定）。
    const long long wall = alarm_it_wall_get_ms();
    const long long drift = wall > kServerNowMs ? wall - kServerNowMs : kServerNowMs - wall;
    TEST_ASSERT_TRUE_MESSAGE(drift <= 5000, "墙钟未按 server_now_epoch_ms 校正（set→get 漂移超限）");

    // DM-7 元数据：最后一次全量同步的 server_now_epoch_ms 已记录（live 缓存）。
    TEST_ASSERT_TRUE_MESSAGE(alarm_it_last_sync_ms() == kServerNowMs,
                             "last_sync_ms 未记录本次 sync 的 server_now_epoch_ms");
}

// ── 断言④：到点进入 kAlarmRinging，铃声选择与配置一致（AC-37；含⑦的离线路径）──

void alarm_it_ring_on_fire_tone_and_state(void) {
    ensure_idle();
    // 断网口径：③ 之后除 setup sync 外无任何 MCP 交互——触发完全由本地副本 + 本地墙钟驱动。
    begin_ring_round(2);  // 同步「当前分钟」闹钟到 slot 2 并强制触发（真实 OnTrigger 路径）

    TEST_ASSERT_TRUE_MESSAGE(wait_ringing(3000), "到点未开启响铃会话（本地墙钟匹配未命中）");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateAlarmRinging, STATE_WAIT_MS),
                             "到点未进入 kAlarmRinging（真实 AppStateMachine 未迁移）");
    TEST_ASSERT_EQUAL_INT(2, alarm_it_ring_slot());  // 命中的是 setup 同步的槽位 2

    // 到点提示音（DEC-13）：统一嘀嘀嘀 kToneBeep（sound 字段转扩展位、不驱动设备铃声）。
    TEST_ASSERT_EQUAL_INT(kItToneBeep, alarm_it_tone_kind());
    TEST_ASSERT_TRUE_MESSAGE(wait_tone_renders(5000), "铃声未真实渲染（内置铃声未发声）");

    // 抢占前状态被保存（A14 口径，供 AC-38 恢复）。
    TEST_ASSERT_EQUAL_INT(kItStateClock, alarm_it_saved_state());
}

// ── 断言⑤：触摸关闭 → 结束响铃并恢复抢占前状态（AC-38）──────────────────────

void alarm_it_touch_close_restores(void) {
    TEST_ASSERT_TRUE_MESSAGE(alarm_it_ringing(), "前置：上一用例应处于响铃态");
    // 板级触摸语义事件（moe 板触摸点击归一为 kVoiceListening；此处经同一事件通路注入）。
    alarm_it_post_touch();
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS),
                             "触摸关闭后未恢复抢占前状态");
    TEST_ASSERT_FALSE_MESSAGE(alarm_it_ringing(), "关闭后响铃会话未结束");
    TEST_ASSERT_EQUAL_INT(kItStateClock, alarm_it_saved_state());
}

// ── 断言⑥：不触摸 5 分钟重响一次（贪睡恰 1 次），再未关闭本轮结束（AC-38）────

void alarm_it_snooze_once_then_round_ends(void) {
    ensure_idle();
    // 重开一轮：以当前墙钟分钟同步 slot 2 闹钟并触发（贪睡判定走真实 OnEpisodeTimeout）。
    begin_ring_round(2);
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateAlarmRinging, STATE_WAIT_MS),
                             "重开一轮未进入响铃态");
    TEST_ASSERT_TRUE(alarm_it_ringing());

    // 第一次 episode 到点：贪睡重响（恰 1 次；真实 OnEpisodeTimeout 路径）。
    alarm_it_episode_timeout();
    TEST_ASSERT_TRUE_MESSAGE(alarm_it_ringing(), "贪睡后未重响");
    vTaskDelay(pdMS_TO_TICKS(50));
    TEST_ASSERT_TRUE(alarm_it_state() == kItStateAlarmRinging);  // 贪睡不迁移状态

    // 第二次 episode 到点：本轮结束 → 恢复抢占前状态。
    alarm_it_episode_timeout();
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS),
                             "贪睡耗尽后未恢复抢占前状态");
    TEST_ASSERT_FALSE(alarm_it_ringing());
}

// ── 断言⑦：断网期间（除 setup 外零服务端交互）本地副本照常排程与响铃（AC-39）──

void alarm_it_offline_fire_without_server(void) {
    ensure_idle();
    // 全 IT 无网络栈；本轮 setup 之外零 MCP 交互——触发完全由本地副本 + 本地墙钟驱动，
    // 行为与联网一致（CHK-22）。换新槽位证明这是独立的一轮本地执行。
    begin_ring_round(3);
    TEST_ASSERT_TRUE_MESSAGE(wait_ringing(3000), "断网到点未响铃（AC-39 离线一致性）");
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateAlarmRinging, STATE_WAIT_MS),
                             "断网到点未进入 kAlarmRinging（AC-39）");
    TEST_ASSERT_EQUAL_INT(3, alarm_it_ring_slot());
    // 关闭收尾（交还状态，避免影响⑧及后续用例）。
    alarm_it_post_touch();
    TEST_ASSERT_TRUE_MESSAGE(wait_state(kItStateClock, STATE_WAIT_MS), "收尾关闭失败");
    TEST_ASSERT_FALSE(alarm_it_ringing());
}

// ── 断言⑧：工具落盘后 NVS 元数据（副本版本 / 最后同步时间）随之更新（DM-7）────

void alarm_it_nvs_meta_updated(void) {
    ensure_idle();
    const int ver0 = alarm_it_copy_ver();

    // 一次 update 落盘 → 副本版本号 +1（DM-7：每次工具落盘 +1）。
    char args[192];
    snprintf(args, sizeof(args),
             "{\"slot\":3,\"minute\":\"40\",\"server_now_epoch_ms\":%lld}", alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.update", args, s_text, TEXT_CAP) == 0,
                             "⑧ update 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":3") != NULL);
    TEST_ASSERT_EQUAL_INT(ver0 + 1, alarm_it_copy_ver());

    // 一次 sync 落盘 → 版本再 +1，且 last_sync_ms 记录本次 server_now（真实 NVS 重载读回，
    // 等价重启恢复路径）。
    const long long t2 = alarm_it_wall_get_ms();
    snprintf(args, sizeof(args),
             "{\"server_now_epoch_ms\":%lld,\"alarms\":[{\"slot\":4,\"hour\":10,\"minute\":30,"
             "\"repeat\":127,\"enabled\":true,\"label\":\"夜间\"}]}",
             t2);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.alarm.sync", args, s_text, TEXT_CAP) == 0,
                             "⑧ sync 无回包");
    int ver = -1;
    long long ms = -1;
    TEST_ASSERT_EQUAL_MESSAGE(1, alarm_it_meta_reload(&ver, &ms),
                              "重启装载副本条数与服务端最后列表不一致");
    TEST_ASSERT_EQUAL_INT(ver0 + 2, ver);
    TEST_ASSERT_TRUE_MESSAGE(ms == t2,
                             "last_sync_ms 未记录最后一次全量同步的 server_now_epoch_ms");
}

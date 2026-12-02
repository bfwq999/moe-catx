// test_reminder_firmware_it.c — IT-10 ReminderFirmwareIT【QEMU 档】（moecat-remind 第 5 轮 /
// F-7 / AC-41~43 / AC-27 / IP-10）。
//
// 执行口径（integration-test.md IP-10 / IT-10）：QEMU 跑**真实固件**（-DBUILD_TESTS=1 Unity
// 注入，与交付同源构建）：真实 littlefs/NVS（统一存储门面）+ 真实 MCP Server（user_only
// 四工具 self.reminder.add/update/delete/sync）+ 真实 ReminderApp 排程与播报。服务端下发链
// 以 **MCP 消息桩**直连（OnMessage 注入 tools/call，发送出口捕获回包）——sim/桩只替换服务端
// 网络层，不桩固件任何一层。时间注入仅作用于 RTC 虚拟时钟（server_now_epoch_ms 工具参数 +
// settimeofday），不改固件墙钟逻辑；到点的物理等待经 ForceTriggerForTest 走**真实生产路径**
//（真实 OnTrigger：网格匹配 → 在线上行 / 离线播报）收口。
//
// 在线/离线双路径口径（DEC-12a）：IT 全程无网络栈（QEMU 不起 wifi/WS）——离线为缺省姿态
//（SetApp(nullptr)：本地铃声 + 表情替身 + 屏显文字，零网络依赖）；在线路径由**唯一替身**
//（shim 的 app::App 最小派生桩，SendUserText 记数并返回 true = 会话通道就绪）承接——替身的
// 是会话网络层，不是生产逻辑（AC-27 在线经小智会话上行）。
//
// 断网口径（IP-10⑦）：触发完全由本地副本 + 虚拟 RTC 驱动，触发轮次之间零 MCP 交互——
// 即 AC-42 的断网照常触发。
//
// 8 条断言对应 integration-test.md IP-10 断言①..⑧；跑法见 test/boot/run_reminder_it10.sh。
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

extern int reminder_it_env_ready(void);
extern int reminder_it_set_online(int online);
extern int reminder_it_online_sends(void);
extern void reminder_it_fire(void);
extern int reminder_it_count(void);
extern int reminder_it_entry(int idx, int* slot, int* interval, int* sh, int* sm, int* eh, int* em,
                             int* days, int* enabled, char* title, int title_cap, char* content,
                             int content_cap);
extern int reminder_it_notify_sends(void);
extern int reminder_it_tone_renders(void);
extern void reminder_it_screen_text(char* out, int cap);
extern int reminder_it_copy_ver(void);
extern long long reminder_it_last_sync_ms(void);
extern int reminder_it_meta_reload(int* ver, long long* ms);

// tools/list 回包含全部已注册 user_only 工具（alarm+reminder+pomodoro），缓冲从 IT-9 的
// 2KB 放宽到 16KB（回包按 id 记号匹配，截断会导致 JSON 解析失败）。大缓冲**落 PSRAM**：
// 同二进制的睡眠 T7 用例要 32KB 片内栈分配，静态 .bss 会挤占片内 RAM（IT-10 实测回归）。
#define REPLY_CAP 16384
#define TEXT_CAP 2048
#define ARGS_CAP 2048
static char* s_reply = NULL;
static char* s_text = NULL;
static char* s_args = NULL;
static int s_next_id = 300;  // 工具调用 id 顺序编址（与 IT-9 的 100 段错开，防回包错配）

// 大缓冲惰性分配（PSRAM；全 IT 复用，不释放）。
static int ensure_bufs(void) {
    if (s_reply != NULL) {
        return 0;
    }
    s_reply = heap_caps_malloc(REPLY_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_text = heap_caps_malloc(TEXT_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_args = heap_caps_malloc(ARGS_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_reply == NULL || s_text == NULL || s_args == NULL) {
        return -1;
    }
    s_reply[0] = '\0';
    s_text[0] = '\0';
    s_args[0] = '\0';
    return 0;
}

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
    char msg[ARGS_CAP + 256];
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

// 当前墙钟快照：当日零点 ms 与 tm_wday（与生产 WallNowNow 同一 localtime 口径——
// 匹配判据读的是同一份本地墙钟，与宿主时钟行为解耦）。
static void wall_anchor(long long wall_ms, long long* daystart, int* wday) {
    time_t t = (time_t)(wall_ms / 1000);
    struct tm tmv;
    localtime_r(&t, &tmv);
    const long long tod = ((long long)tmv.tm_hour * 3600 + tmv.tm_min * 60 + tmv.tm_sec) * 1000 +
                          wall_ms % 1000;
    if (daystart != NULL) {
        *daystart = wall_ms - tod;
    }
    if (wday != NULL) {
        *wday = tmv.tm_wday;
    }
}

// DM-6 周位掩码位（alarm_core.h WeekdayBit）：tm_wday 0=周日→bit6、1=周一→bit0 …。
static int weekday_bit(int wday) {
    static const int kBit[7] = {1 << 6, 1 << 0, 1 << 1, 1 << 2, 1 << 3, 1 << 4, 1 << 5};
    if (wday < 0 || wday > 6) {
        return 0;
    }
    return kBit[wday];
}

// 间隔网格推算（与 reminder_core.h NextTriggerMs 同判据的测试侧投影）：
// 当日零点 + start + k*interval 中第一个 > now 的点。
static long long next_grid_ms(long long now_ms, long long daystart, int start_h, int start_m,
                              int interval_min) {
    long long t = daystart + ((long long)start_h * 3600 + (long long)start_m * 60) * 1000;
    const long long step = (long long)interval_min * 60000;
    while (t <= now_ms) {
        t += step;
    }
    return t;
}

// 等待离线铃声真实渲染至少一次（播报任务为异步，铃声渲染是其行为结果）。
static int wait_tone_at_least(int baseline, int timeout_ms) {
    for (int i = 0; i < timeout_ms / 20; ++i) {
        if (reminder_it_tone_renders() > baseline) {
            return 1;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return reminder_it_tone_renders() > baseline;
}

// ── 断言①：四工具已注册 + add 落盘回包携带合法 slot（真实 littlefs 本体）──────

void reminder_it_tools_registered_add_reply_slot(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    TEST_ASSERT_EQUAL_MESSAGE(0, reminder_it_env_ready(),
                              "IT 环境就绪失败（Storage / ReminderApp）");

    // 工具注册（tools/list withUserTools=true 口径；user_only 工具默认不上报、显式索取可见）。
    alarm_it_call("{\"jsonrpc\":\"2.0\",\"id\":301,\"method\":\"tools/list\","
                  "\"params\":{\"withUserTools\":true}}");
    TEST_ASSERT_TRUE_MESSAGE(alarm_it_wait_reply("\"id\":301", 8000, s_reply, REPLY_CAP) >= 0,
                             "tools/list 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_reply, "self.reminder.add") != NULL &&
                                 strstr(s_reply, "self.reminder.update") != NULL &&
                                 strstr(s_reply, "self.reminder.delete") != NULL &&
                                 strstr(s_reply, "self.reminder.sync") != NULL,
                             "四个 self.reminder.* 工具未全部注册");

    // add：参数与 C-9 一致（server_now_epoch_ms 供墙钟校正）→ 回包携带本地槽位。
    snprintf(s_args, ARGS_CAP,
             "{\"content\":\"喝水\",\"interval_minutes\":60,\"start_time\":\"08:00\","
             "\"end_time\":\"20:00\",\"days\":0,\"enabled\":true,\"title\":\"提醒\","
             "\"server_now_epoch_ms\":%lld}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.add", s_args, s_text, TEXT_CAP) == 0,
                             "self.reminder.add 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"slot\":") != NULL,
                             "add 成功回包未携带本地槽位 slot");
    cJSON* slot_obj = cJSON_Parse(s_text);
    TEST_ASSERT_NOT_NULL_MESSAGE(slot_obj, "add 回包文本不是合法 JSON");
    const cJSON* slot = cJSON_GetObjectItem(slot_obj, "slot");
    TEST_ASSERT_TRUE(cJSON_IsNumber(slot));
    TEST_ASSERT_TRUE(slot->valueint >= 0 && slot->valueint <= 9);  // DM-7.1 槽位 0–9
    cJSON_Delete(slot_obj);

    // 本体落盘（真实 littlefs，DM-7.1：/reminder/reminders.json ≤10 条 JSON）。
    FILE* f = fopen("/assets/reminder/reminders.json", "r");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, "本地提醒副本未落盘（littlefs /reminder/reminders.json 缺失）");
    char body[1024] = {0};
    size_t n = fread(body, 1, sizeof(body) - 1, f);
    fclose(f);
    TEST_ASSERT_TRUE(n > 0);
    cJSON* doc = cJSON_Parse(body);
    TEST_ASSERT_NOT_NULL_MESSAGE(doc, "落盘本体不是合法 JSON");
    const cJSON* reminders = cJSON_GetObjectItem(doc, "reminders");
    TEST_ASSERT_TRUE(cJSON_IsArray(reminders));
    TEST_ASSERT_EQUAL_INT(1, cJSON_GetArraySize(reminders));
    const cJSON* e0 = cJSON_GetArrayItem(reminders, 0);
    TEST_ASSERT_EQUAL_INT(60, cJSON_GetObjectItem(e0, "interval_minutes")->valueint);
    TEST_ASSERT_EQUAL_STRING("08:00", cJSON_GetObjectItem(e0, "start_time")->valuestring);
    TEST_ASSERT_EQUAL_STRING("喝水", cJSON_GetObjectItem(e0, "content")->valuestring);
    cJSON_Delete(doc);
}

// ── 断言②：update/delete 按槽位生效；非法参数回错误且本地副本不变（AC-41）─────

void reminder_it_update_delete_invalid_params(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 前置：① 留下 slot 0 一条；update 按槽位生效（可选字段以字串透传，未给出的保持）。
    snprintf(s_args, ARGS_CAP,
             "{\"slot\":0,\"interval_minutes\":\"90\",\"server_now_epoch_ms\":%lld}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.update", s_args, s_text, TEXT_CAP) == 0,
                             "update 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":0") != NULL);
    int slot = -1, interval = -1, sh = -1, sm = -1, eh = -1, em = -1, days = -1, enabled = -1;
    char title[40] = {0}, content[120] = {0};
    TEST_ASSERT_EQUAL_INT(0, reminder_it_entry(0, &slot, &interval, &sh, &sm, &eh, &em, &days,
                                               &enabled, title, sizeof(title), content,
                                               sizeof(content)));
    TEST_ASSERT_EQUAL_INT(0, slot);
    TEST_ASSERT_EQUAL_INT(90, interval);  // 已更新
    TEST_ASSERT_EQUAL_INT(8, sh);         // 未声明字段保持原值
    TEST_ASSERT_EQUAL_INT(0, sm);
    TEST_ASSERT_EQUAL_INT(20, eh);
    TEST_ASSERT_EQUAL_INT(0, em);
    TEST_ASSERT_EQUAL_INT(0, days);
    TEST_ASSERT_EQUAL_INT(1, enabled);
    TEST_ASSERT_EQUAL_STRING("喝水", content);

    // 非法参数（interval 0 / 1441、days 128、start>=end）：回错误、本地副本不变（AC-41）。
    const char* cases[] = {
        "{\"slot\":0,\"interval_minutes\":\"0\",\"server_now_epoch_ms\":%lld}",
        "{\"slot\":0,\"interval_minutes\":\"1441\",\"server_now_epoch_ms\":%lld}",
        "{\"slot\":0,\"days\":\"128\",\"server_now_epoch_ms\":%lld}",
        "{\"slot\":0,\"start_time\":\"20:00\",\"end_time\":\"08:00\",\"server_now_epoch_ms\":%lld}",
    };
    for (int i = 0; i < 4; ++i) {
        snprintf(s_args, ARGS_CAP, cases[i], alarm_it_wall_get_ms());
        TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.update", s_args, s_text, TEXT_CAP) == 0,
                                 "非法 update 无回包");
        TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "失败") != NULL || strstr(s_text, "非法") != NULL,
                                 "非法参数未回错误");
        int iv2 = -1;
        TEST_ASSERT_EQUAL_INT(0, reminder_it_entry(0, &slot, &iv2, &sh, &sm, &eh, &em, &days,
                                                   &enabled, title, sizeof(title), content,
                                                   sizeof(content)));
        TEST_ASSERT_EQUAL_INT(90, iv2);  // 副本未被非法调用改写
        TEST_ASSERT_EQUAL_INT(1, reminder_it_count());
    }

    // delete 按槽位移除；不存在槽位回错误。
    snprintf(s_args, ARGS_CAP,
             "{\"content\":\"暂存\",\"interval_minutes\":30,\"start_time\":\"09:00\","
             "\"end_time\":\"18:00\",\"days\":0,\"server_now_epoch_ms\":%lld}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.add", s_args, s_text, TEXT_CAP) == 0,
                             "第二条 add 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":1") != NULL);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.delete", "{\"slot\":1}", s_text, TEXT_CAP) == 0,
                             "delete 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":1") != NULL);
    TEST_ASSERT_EQUAL_INT(1, reminder_it_count());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.delete", "{\"slot\":7}", s_text, TEXT_CAP) == 0,
                             "删除不存在槽位无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "失败") != NULL || strstr(s_text, "不存在") != NULL);
    TEST_ASSERT_EQUAL_INT(1, reminder_it_count());
}

// ── 断言③：sync 全量覆盖 + 墙钟按 server_now_epoch_ms 校正（AC-42 / DM-7.1）──

void reminder_it_sync_overwrites_and_wall_clock(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 墙钟锚点：当日 10:00:00（sync 校正基准）。
    long long daystart = 0;
    int wday = 0;
    wall_anchor(alarm_it_wall_get_ms(), &daystart, &wday);
    const long long kServerNowMs = daystart + 10LL * 3600 * 1000;

    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":["
             "{\"slot\":3,\"enabled\":true,\"interval_minutes\":45,\"start_time\":\"07:30\","
             "\"end_time\":\"21:30\",\"days\":127,\"title\":\"甲\",\"content\":\"内容甲\"},"
             "{\"slot\":5,\"enabled\":true,\"interval_minutes\":90,\"start_time\":\"06:00\","
             "\"end_time\":\"22:00\",\"days\":31,\"title\":\"乙\",\"content\":\"内容乙\"}]}",
             kServerNowMs);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "self.reminder.sync 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "已同步 2 条") != NULL, "sync 回包未携带同步条数");

    // 本地副本与服务端下发列表一致（服务端为配置真相，slot 采用下发值）。
    TEST_ASSERT_EQUAL_INT(2, reminder_it_count());
    int slot = -1, interval = -1, sh = -1, sm = -1, eh = -1, em = -1, days = -1, enabled = -1;
    char title[40] = {0}, content[120] = {0};
    TEST_ASSERT_EQUAL_INT(0, reminder_it_entry(0, &slot, &interval, &sh, &sm, &eh, &em, &days,
                                               &enabled, title, sizeof(title), content,
                                               sizeof(content)));
    TEST_ASSERT_EQUAL_INT(3, slot);
    TEST_ASSERT_EQUAL_INT(45, interval);
    TEST_ASSERT_EQUAL_INT(7, sh);
    TEST_ASSERT_EQUAL_INT(30, sm);
    TEST_ASSERT_EQUAL_INT(21, eh);
    TEST_ASSERT_EQUAL_INT(30, em);
    TEST_ASSERT_EQUAL_INT(127, days);
    TEST_ASSERT_EQUAL_INT(1, enabled);
    TEST_ASSERT_EQUAL_STRING("甲", title);
    TEST_ASSERT_EQUAL_STRING("内容甲", content);
    TEST_ASSERT_EQUAL_INT(0, reminder_it_entry(1, &slot, &interval, &sh, &sm, &eh, &em, &days,
                                               &enabled, title, sizeof(title), content,
                                               sizeof(content)));
    TEST_ASSERT_EQUAL_INT(5, slot);
    TEST_ASSERT_EQUAL_INT(90, interval);
    TEST_ASSERT_EQUAL_INT(31, days);
    TEST_ASSERT_EQUAL_STRING("内容乙", content);

    // 墙钟按 server_now_epoch_ms 校正：set → get 往返一致（容 QEMU 时钟粒度 ±5s）。
    const long long wall = alarm_it_wall_get_ms();
    const long long drift = wall > kServerNowMs ? wall - kServerNowMs : kServerNowMs - wall;
    TEST_ASSERT_TRUE_MESSAGE(drift <= 5000, "墙钟未按 server_now_epoch_ms 校正（漂移超限）");

    // DM-7.1 元数据：最后一次全量同步的 server_now_epoch_ms 已记录（live 缓存）。
    TEST_ASSERT_TRUE_MESSAGE(reminder_it_last_sync_ms() == kServerNowMs,
                             "last_sync_ms 未记录本次 sync 的 server_now_epoch_ms");
}

// ── 断言④：超 ≤10 条上限拒绝并回错误（DEC-12b）─────────────────────────────

void reminder_it_eleventh_add_rejected(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 先以 sync 全量铺满 10 条（槽位 0–9），再第 11 条 add → 拒绝、副本不变。
    s_args[0] = '\0';
    int off = snprintf(s_args, ARGS_CAP, "{\"server_now_epoch_ms\":%lld,\"reminders\":[",
                       alarm_it_wall_get_ms());
    for (int i = 0; i < 10 && off < (int)ARGS_CAP; ++i) {
        off += snprintf(s_args + off, ARGS_CAP - off,
                        "%s{\"slot\":%d,\"enabled\":true,\"interval_minutes\":60,"
                        "\"start_time\":\"08:00\",\"end_time\":\"20:00\",\"days\":0,"
                        "\"title\":\"满\",\"content\":\"满员%d\"}",
                        (i > 0) ? "," : "", i, i);
    }
    off += snprintf(s_args + off, ARGS_CAP - off, "]}");
    TEST_ASSERT_TRUE_MESSAGE(off < (int)ARGS_CAP, "10 条 sync 参数超缓冲");
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "铺满 10 条的 sync 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "已同步 10 条") != NULL, "sync 未铺满 10 条");

    // 第 11 条 add：拒绝（≤10 上限）且副本仍 10 条（DEC-12b）。
    snprintf(s_args, ARGS_CAP,
             "{\"content\":\"超额\",\"interval_minutes\":60,\"start_time\":\"08:00\","
             "\"end_time\":\"20:00\",\"days\":0,\"server_now_epoch_ms\":%lld}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.add", s_args, s_text, TEXT_CAP) == 0,
                             "第 11 条 add 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "上限") != NULL || strstr(s_text, "失败") != NULL,
                             "第 11 条 add 未回上限错误");
    TEST_ASSERT_EQUAL_INT(10, reminder_it_count());
}

// ── 断言⑤：本地按墙钟 + interval + 生效时间段 + 重复日推算的触发正确（AC-42）──

void reminder_it_grid_trigger_next_match(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    long long daystart = 0;
    int wday = 0;
    wall_anchor(alarm_it_wall_get_ms(), &daystart, &wday);
    const long long base = daystart + 9LL * 3600 * 1000;  // 当日 09:00:00（10 分钟网格点）

    // 10 分钟间隔、08:00-20:00 全周条目（网格锚 08:00、步长 10 分钟）。
    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":[{\"slot\":2,\"enabled\":true,"
             "\"interval_minutes\":10,\"start_time\":\"08:00\",\"end_time\":\"20:00\",\"days\":0,"
             "\"title\":\"网格\",\"content\":\"到点\"}]}",
             base);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "⑤ setup sync 无回包");
    const int tone0 = reminder_it_tone_renders();

    // 负例 1：网格中点（09:05，距最近网格点 300s > 容差 30s）→ 不触发。
    alarm_it_wall_set_ms(base + 5LL * 60 * 1000);
    reminder_it_fire();
    vTaskDelay(pdMS_TO_TICKS(150));
    TEST_ASSERT_EQUAL_INT(tone0, reminder_it_tone_renders());

    // 正例：下一网格点（09:10:00 整）→ 真实 OnTrigger 命中 → 离线铃声渲染 +1。
    const long long grid = next_grid_ms(base + 60 * 1000, daystart, 8, 0, 10);
    TEST_ASSERT_TRUE_MESSAGE(grid == base + 10LL * 60 * 1000, "网格推算与判据口径不一致");
    alarm_it_wall_set_ms(grid);
    reminder_it_fire();
    TEST_ASSERT_TRUE_MESSAGE(wait_tone_at_least(tone0, 5000),
                             "注入到下一网格点后未触发（AC-42 间隔网格匹配）");

    // 负例 2：生效时间段之外（20:00:45，超出 end+30s 容差带）→ 不触发。
    alarm_it_wall_set_ms(daystart + 20LL * 3600 * 1000 + 45 * 1000);
    reminder_it_fire();
    vTaskDelay(pdMS_TO_TICKS(150));
    TEST_ASSERT_EQUAL_INT_MESSAGE(tone0 + 1, reminder_it_tone_renders(),
                                  "生效时间段之外不应触发（end 闭区间 + 容差带）");

    // 负例 3：重复日不匹配（days = 仅明日位）→ 当日网格点不触发（DM-6 days 语义）。
    const int tomorrow_bit = weekday_bit((wday + 1) % 7);
    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":[{\"slot\":4,\"enabled\":true,"
             "\"interval_minutes\":10,\"start_time\":\"08:00\",\"end_time\":\"20:00\",\"days\":%d,"
             "\"title\":\"明日\",\"content\":\"明日提醒\"}]}",
             alarm_it_wall_get_ms(), tomorrow_bit);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "days 负例 setup sync 无回包");
    alarm_it_wall_set_ms(daystart + 9LL * 3600 * 1000);  // 当日网格点
    reminder_it_fire();
    vTaskDelay(pdMS_TO_TICKS(150));
    TEST_ASSERT_EQUAL_INT_MESSAGE(tone0 + 1, reminder_it_tone_renders(),
                                  "重复日不匹配当日不应触发（DM-6 days 掩码）");
}

// ── 断言⑥：在线触发走 SendUserText 上行；离线触发走本地铃声+表情+屏显（DEC-12a）─

void reminder_it_online_offline_paths(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    long long daystart = 0;
    int wday = 0;
    wall_anchor(alarm_it_wall_get_ms(), &daystart, &wday);

    // 1 分钟间隔、全时段条目：窗口内任意时刻都落在网格容差带内（60s 网格 × ±30s 容差），
    // ForceTrigger 必命中——隔离「路径形态」这一断言维度。
    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":[{\"slot\":5,\"enabled\":true,"
             "\"interval_minutes\":1,\"start_time\":\"00:00\",\"end_time\":\"23:59\",\"days\":0,"
             "\"title\":\"路径\",\"content\":\"在线离线\"}]}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "⑥ setup sync 无回包");

    // 离线路径（缺省姿态 SetApp(nullptr)）：本地铃声 + 表情替身 + 屏显文字（零网络依赖）。
    TEST_ASSERT_EQUAL_INT(0, reminder_it_set_online(0));
    const int tone0 = reminder_it_tone_renders();
    const int notify0 = reminder_it_notify_sends();
    const int online0 = reminder_it_online_sends();
    alarm_it_wall_set_ms(daystart + 12LL * 3600 * 1000);
    reminder_it_fire();
    TEST_ASSERT_TRUE_MESSAGE(wait_tone_at_least(tone0, 5000),
                             "离线触发未渲染本地铃声（DEC-12a 离线路径）");
    char screen[128] = {0};
    reminder_it_screen_text(screen, sizeof(screen));
    TEST_ASSERT_TRUE_MESSAGE(screen[0] != '\0', "离线触发未记录屏显提醒文字");
    TEST_ASSERT_TRUE_MESSAGE(strstr(screen, "在线离线") != NULL, "屏显文字与提醒 content 不一致");
    TEST_ASSERT_EQUAL_INT(notify0, reminder_it_notify_sends());
    TEST_ASSERT_EQUAL_INT(online0, reminder_it_online_sends());

    // 在线路径（唯一替身：会话网络层桩 SendUserText 记数返回 true）：走会话上行，
    // 不再离线播报（AC-27 / DEC-12a）。
    TEST_ASSERT_EQUAL_INT(0, reminder_it_set_online(1));
    const int tone1 = reminder_it_tone_renders();
    const int notify1 = reminder_it_notify_sends();
    const int online1 = reminder_it_online_sends();
    alarm_it_wall_set_ms(daystart + 12LL * 3600 * 1000 + 60 * 1000);
    reminder_it_fire();
    for (int i = 0; i < 2000 / 20; ++i) {
        if (reminder_it_notify_sends() > notify1) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    TEST_ASSERT_TRUE_MESSAGE(reminder_it_notify_sends() > notify1,
                             "在线触发未走 SendUserText 上行（AC-27 在线路径）");
    TEST_ASSERT_EQUAL_INT(online1 + 1, reminder_it_online_sends());
    vTaskDelay(pdMS_TO_TICKS(300));  // 留观察窗：在线路径不得再起离线播报任务
    TEST_ASSERT_EQUAL_INT_MESSAGE(tone1, reminder_it_tone_renders(),
                                  "在线触发不应再走本地铃声（DEC-12a 路径互斥）");

    // 收尾回离线姿态（⑦ 断网口径）。
    TEST_ASSERT_EQUAL_INT(0, reminder_it_set_online(0));
}

// ── 断言⑦：断网期间（零服务端交互）本地副本照常触发（AC-42）──────────────────

void reminder_it_offline_fire_without_server(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    // 本用例从「⑥ 的 sync」之后零 MCP 交互：触发完全由本地副本 + 本地墙钟驱动，
    // 行为与联网一致（CHK-22 断网照常触发）。1 分钟间隔条目（slot 5）仍在副本内，
    // 网格自然滚动到下一分钟。
    long long daystart = 0;
    int wday = 0;
    wall_anchor(alarm_it_wall_get_ms(), &daystart, &wday);
    const int tone0 = reminder_it_tone_renders();
    alarm_it_wall_set_ms(daystart + 13LL * 3600 * 1000 + 30 * 1000);
    reminder_it_fire();
    TEST_ASSERT_TRUE_MESSAGE(wait_tone_at_least(tone0, 5000),
                             "断网（零 MCP 交互）到点未触发（AC-42 离线一致性）");
}

// ── 断言⑧：工具落盘后 NVS 元数据（副本版本 / 最后同步时间）随之更新（DM-7.1）──

void reminder_it_nvs_meta_updated(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    const int ver0 = reminder_it_copy_ver();

    // 一次 update 落盘 → 副本版本号 +1（DM-7.1：每次工具落盘 +1）。
    snprintf(s_args, ARGS_CAP,
             "{\"slot\":5,\"interval_minutes\":\"2\",\"server_now_epoch_ms\":%lld}",
             alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.update", s_args, s_text, TEXT_CAP) == 0,
                             "⑧ update 无回包");
    TEST_ASSERT_TRUE(strstr(s_text, "\"slot\":5") != NULL);
    TEST_ASSERT_EQUAL_INT(ver0 + 1, reminder_it_copy_ver());

    // 一次 sync 落盘 → 版本再 +1，且 last_sync_ms 记录本次 server_now（真实 NVS 重载读回，
    // 等价重启恢复路径）。
    const long long t2 = alarm_it_wall_get_ms();
    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":[{\"slot\":6,\"enabled\":true,"
             "\"interval_minutes\":5,\"start_time\":\"08:00\",\"end_time\":\"20:00\",\"days\":0,"
             "\"title\":\"夜\",\"content\":\"夜间\"}]}",
             t2);
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "⑧ sync 无回包");
    int ver = -1;
    long long ms = -1;
    TEST_ASSERT_EQUAL_MESSAGE(1, reminder_it_meta_reload(&ver, &ms),
                              "重启装载副本条数与服务端最后列表不一致");
    TEST_ASSERT_EQUAL_INT(ver0 + 2, ver);
    TEST_ASSERT_TRUE_MESSAGE(ms == t2,
                             "last_sync_ms 未记录最后一次全量同步的 server_now_epoch_ms");
}

// ── 缺陷驱动补测（20261114_remind-timer-callback-fix）：真实一次性 esp_timer 到期路径
//（不走 reminder_it_fire / ForceTriggerForTest）──────────────────────────────────────
// 旧实现在 OnTrigger（esp_timer 回调，~4KB 浅栈）里同步跑 SendUserText→StartChat（16KB/24KB
// 级调用链）——真机在线到点即栈溢出重启（用户报「到点无响应」）；Force seam 从 Unity 主任务
// 直调测不到本路径。修复后回调内仅匹配/重排/Launch，在线判定与离线播报在 16KB 分发任务内。
// 本用例注入墙钟至下一分钟网格前 ~1.2s → 真实等待 esp_timer 到期 → 轮询离线播报计数递增。
void reminder_it_real_timer_callback(void) {
    TEST_ASSERT_EQUAL_MESSAGE(0, ensure_bufs(), "IT 大缓冲 PSRAM 分配失败");
    TEST_ASSERT_EQUAL_MESSAGE(0, reminder_it_env_ready(), "IT 环境就绪失败");
    reminder_it_set_online(0);  // 离线桩：确定性走本地播报（tone_renders / screen_text 可观察）

    // 清现场：sync 空列表全量覆盖 → 空副本（上一用例的条目不影响网格推算）。
    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":[]}", alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "清场 sync 无回包");

    // 墙钟置于某分钟边界的 58.8s 处：interval=1min、00:00-23:59 全时段、days=0（每天）→
    // 下一网格点 = 下一分钟边界（距当前墙钟 1.2s）；add 内 ApplyWallClock + RescheduleLocked
    // 按 NextTriggerMs 排程该点（真实一次性 esp_timer）。
    const long long minute = 60LL * 1000;
    const long long next_minute = (alarm_it_wall_get_ms() / minute + 1) * minute;
    alarm_it_wall_set_ms(next_minute - 1200);
    snprintf(s_args, ARGS_CAP,
             "{\"content\":\"真实回调用例\",\"interval_minutes\":1,\"start_time\":\"00:00\","
             "\"end_time\":\"23:59\",\"days\":0,\"enabled\":true,\"title\":\"rt\","
             "\"server_now_epoch_ms\":%lld}", alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.add", s_args, s_text, TEXT_CAP) == 0,
                             "真实回调用例 add 无回包");
    TEST_ASSERT_TRUE_MESSAGE(strstr(s_text, "\"slot\":") != NULL, "add 未回槽位");

    // 真实等待 esp_timer 一次性到期（~1.2s + 调度裕量；轮询 ≤10s，不调 ForceTriggerForTest）。
    const int tone0 = reminder_it_tone_renders();
    for (int i = 0; i < 50 && reminder_it_tone_renders() == tone0; ++i) {
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    TEST_ASSERT_TRUE_MESSAGE(reminder_it_tone_renders() > tone0,
                             "真实 esp_timer 到期未触发离线播报（10s 轮询超时——"
                             "回调/分发任务链路断裂或回调上下文崩溃）");
    char text[256] = {0};
    reminder_it_screen_text(text, sizeof(text));
    TEST_ASSERT_TRUE_MESSAGE(strlen(text) > 0, "分发任务未产出屏显提醒文字");

    // 清场：sync 空列表（空副本交给后续用例）。
    snprintf(s_args, ARGS_CAP,
             "{\"server_now_epoch_ms\":%lld,\"reminders\":[]}", alarm_it_wall_get_ms());
    TEST_ASSERT_TRUE_MESSAGE(call_tool("self.reminder.sync", s_args, s_text, TEXT_CAP) == 0,
                             "收尾 sync 无回包");
}

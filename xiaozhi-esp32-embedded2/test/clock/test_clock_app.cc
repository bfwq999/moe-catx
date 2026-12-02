// 钟表应用生命周期 host 集成测试（T-24）
//   ClockAppTest：UT-32 / UT-33 / UT-34 / UT-42 / UT-45（AC-14 / AC-15 / AC-4 / AC-18）
//
// 为什么这样测：`clock_app.cc` 依赖 IDF（FreeRTOS 任务、heap_caps、显示原语），host 侧
// 无法直接编译。而 AC-14 / AC-15 / AC-4 / AC-18 的全部**判定**都在 `clock_lifecycle.h`
// 这个零依赖头文件里，设备侧实现与本测试调用的是**同一份判据**（不是另写一份）。
//
// 下面的 Harness 只做三件「替身」工作：把大块资源折算成块计数、把渲染任务折算成任务计数、
// 把送显折算成写屏计数；**是否装载 / 是否回落默认 / 是否交还 / 是否重解码**一律由内核裁决。
// 目标环境（真实 PSRAM 占用与画面观测）部分按 `integration-test.md` §5 转人工验收。

#include <string.h>

#include "clock_lifecycle.h"
#include "unity.h"

using app::clock::DecideLoad;
using app::clock::EnterPlan;
using app::clock::LoadAction;
using app::clock::PlanEnterAfterRelease;
using app::clock::ShouldFallBackToDefault;
using app::clock::ShouldReleaseAfterPause;

namespace {

// 按 embedded2-api.md §1.2~§1.4 的控制流编排判据内核的应用生命周期替身
struct Harness {
    bool theme_valid = false;   // theme_.valid()
    bool using_default = false; // theme_.using_default()
    bool tried = false;         // 「已尝试装载」
    int day = -1;               // 「当日已解码」（>=0 = 底图已解码）
    int blocks = 0;             // 存活的大块资源数（画布 + 底图 = 2）
    int tasks = 0;              // 渲染任务数
    int writes = 0;             // 写屏次数
    int warns = 0;              // 告警次数
    bool foreground = false;
    bool running = false;

    void AllocCanvas() {
        if (blocks == 0) {
            blocks = 2;   // fb_ + base_，均取自外部扩展内存
        }
    }

    bool EnsureLoaded(bool external_ok, bool default_ok = true) {
        const LoadAction action = DecideLoad(theme_valid, tried);
        if (action == LoadAction::kSkipValid) {
            return true;
        }
        if (action == LoadAction::kSkipTried) {
            return false;
        }
        tried = true;
        if (external_ok) {
            theme_valid = true;
            using_default = false;
        } else if (ShouldFallBackToDefault(theme_valid) && default_ok) {
            if (warns == 0) {
                ++warns;   // 告警至多一次，不刷屏
            }
            theme_valid = true;
            using_default = true;
        }
        if (!theme_valid) {
            return false;
        }
        AllocCanvas();
        return blocks > 0;
    }

    bool EnsureDay() {
        if (!theme_valid || blocks == 0) {
            return false;
        }
        if (day >= 0) {
            return true;   // 单张固定底板：不重复解码
        }
        day = 0;
        return true;
    }

    void Start(bool external_ok = true, bool default_ok = true) {
        if (foreground) {
            return;   // 幂等
        }
        foreground = true;
        if (!EnsureLoaded(external_ok, default_ok) || !EnsureDay()) {
            return;
        }
        running = true;
        if (tasks == 0) {
            ++tasks;
        }
    }

    void Pause(bool task_exits = true) {
        running = false;
        foreground = false;
        if (task_exits) {
            tasks = 0;   // 渲染任务退出前自清句柄
        }
        if (ShouldReleaseAfterPause(tasks == 0)) {
            ReleaseHeavy();
        } else {
            ++warns;   // 宁可本轮不交还，也不带着在写的画布释放
        }
    }

    void ReleaseHeavy() {
        blocks = 0;
        theme_valid = false;
        tried = false;
        day = -1;
    }

    // 送显：非前台期间不得再产生来自钟表的写入
    bool Present() {
        if (!foreground || !running) {
            return false;
        }
        ++writes;
        return true;
    }
};

}  // namespace

// UT-32（AC-14）：已进入前台时重复进入 ⇒ 任务数与画布数不增长（幂等）
void ut32StartIdempotent(void) {
    Harness h;
    h.Start();
    TEST_ASSERT_EQUAL_INT(1, h.tasks);
    TEST_ASSERT_EQUAL_INT(2, h.blocks);

    h.Start();   // 重复进入
    TEST_ASSERT_EQUAL_INT(1, h.tasks);
    TEST_ASSERT_EQUAL_INT(2, h.blocks);
    TEST_ASSERT_TRUE(h.theme_valid);
}

// UT-33（AC-14）：已离开前台 ⇒ 再送显不再产生写入（零写屏）
void ut33NoWriteAfterPause(void) {
    Harness h;
    h.Start();
    TEST_ASSERT_TRUE(h.Present());
    const int writes_before = h.writes;

    h.Pause();
    TEST_ASSERT_FALSE(h.Present());
    TEST_ASSERT_FALSE(h.Present());
    TEST_ASSERT_EQUAL_INT(writes_before, h.writes);
    TEST_ASSERT_EQUAL_INT(0, h.blocks);   // 大块资源已就地交还
}

// UT-34（AC-15）：已因离开前台而交还资源 ⇒ 再进入必须重新装载并重新解码当日底图
void ut34ReloadAfterRelease(void) {
    Harness h;
    h.Start();
    h.Pause();
    TEST_ASSERT_FALSE(h.theme_valid);
    TEST_ASSERT_TRUE(h.day < 0);   // 「当日已解码」已复位，不得复用空底图

    const EnterPlan plan = PlanEnterAfterRelease(h.theme_valid, h.day);
    TEST_ASSERT_TRUE(plan.reload);
    TEST_ASSERT_TRUE(plan.redecode);

    h.Start();
    TEST_ASSERT_TRUE(h.theme_valid);
    TEST_ASSERT_TRUE(h.day >= 0);   // 重新解码当日底图
    TEST_ASSERT_EQUAL_INT(2, h.blocks);
}

// UT-42（AC-4 / AC-18）：外部主题缺失 ⇒ 改用内置默认主题呈现完整钟面，不崩溃、告警至多一次
void ut42DefaultThemeFallback(void) {
    Harness h;
    h.Start(/*external_ok=*/false);
    TEST_ASSERT_TRUE(h.theme_valid);      // 内置默认主题装载成功
    TEST_ASSERT_TRUE(h.using_default);    // 来源确为内置默认主题
    TEST_ASSERT_TRUE(h.day >= 0);         // 底板 + 动态 + 文本齐全（完整钟面）
    TEST_ASSERT_EQUAL_INT(2, h.blocks);
    TEST_ASSERT_EQUAL_INT(1, h.warns);

    // 重复进入不得刷屏
    h.Pause();
    h.Start(false);
    TEST_ASSERT_EQUAL_INT(1, h.warns);
}

// UT-45（AC-14）：Pause ⇒ 任务退出后就地交还大块资源；再调交还为空操作（幂等）
void ut45PauseReleasesHeavy(void) {
    Harness h;
    h.Start();
    TEST_ASSERT_TRUE(h.theme_valid);
    TEST_ASSERT_TRUE(h.day >= 0);

    h.Pause();
    TEST_ASSERT_EQUAL_INT(0, h.tasks);    // 渲染任务已退出
    TEST_ASSERT_EQUAL_INT(0, h.blocks);   // 画布与底图均已释放
    TEST_ASSERT_FALSE(h.tried);           // 「已尝试装载」已复位
    TEST_ASSERT_TRUE(h.day < 0);          // 「当日已解码」已复位

    // 画面接管者对已暂停前台的幂等补调：为空操作
    h.ReleaseHeavy();
    TEST_ASSERT_EQUAL_INT(0, h.blocks);
    TEST_ASSERT_FALSE(h.tried);
    TEST_ASSERT_TRUE(h.day < 0);
}

// UT-45b（AC-14）：渲染任务在窗口内未退出 ⇒ 保留资源不释放（禁止带着在写的画布释放）
void ut45bPauseKeepsWhenTaskAlive(void) {
    Harness h;
    h.Start();
    h.Pause(/*task_exits=*/false);
    TEST_ASSERT_FALSE(ShouldReleaseAfterPause(false));
    TEST_ASSERT_EQUAL_INT(2, h.blocks);   // 本轮保留大块资源
    TEST_ASSERT_EQUAL_INT(1, h.warns);    // 记一次告警
}

void setUp(void) {}
void tearDown(void) {}

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(ut32StartIdempotent);
    RUN_TEST(ut33NoWriteAfterPause);
    RUN_TEST(ut34ReloadAfterRelease);
    RUN_TEST(ut42DefaultThemeFallback);
    RUN_TEST(ut45PauseReleasesHeavy);
    RUN_TEST(ut45bPauseKeepsWhenTaskAlive);
    return UNITY_END();
}

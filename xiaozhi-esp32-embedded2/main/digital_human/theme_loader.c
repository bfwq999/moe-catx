// theme_loader.c — 资源包加载：littlefs 文件 → 逐素材像素缓冲 → rig 解析 → 持有主题容器。
//
// V20（design §18.3）：包格式为 XZRG v2 单文件资源包；解析全权交给 rig/rig_pack.c，
// 本文件只负责 IO、缓冲归属与当前主题的挂载/卸载，避免两处各实现一遍包格式。
//
// 像素归属（20261026 起）：包**不再整包驻留**——解析器按段读取、逐素材单独分配像素缓冲
// （RGB565+A8 紧凑 3B/px），故不再有「整包常驻 PSRAM」的零拷贝约束，也不需要接管模式。

#include "theme_loader.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "storage_file_lock.h"  // littlefs 全局文件互斥（C 接口）

#include "rig/rig_pack.h"
#include "rig/rig_types.h"

static const char* kTag = "dhuman.theme";

static RigTheme* s_theme = NULL;
static char s_last_error[160] = {0};

static void* psram_alloc(size_t n) {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM);
    if (p == NULL) p = heap_caps_malloc(n, MALLOC_CAP_8BIT);  // 片内兜底
    return p;
}

static void psram_free(void* p) {
    heap_caps_free(p);
}

static void set_last_error(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_last_error, sizeof(s_last_error), fmt, ap);
    va_end(ap);
}

const char* theme_last_error(void) { return s_last_error; }

void theme_unload(void) {
    if (s_theme != NULL) {
        rig_theme_free(s_theme);
        s_theme = NULL;
    }
}

const RigTheme* theme_current(void) { return s_theme; }

const char* theme_loaded_id(void) {
    return (s_theme != NULL && s_theme->theme_id != NULL) ? s_theme->theme_id : NULL;
}

esp_err_t theme_load_from(const uint8_t* base, size_t size) {
    if (base == NULL || size == 0) {
        set_last_error("空缓冲");
        return ESP_ERR_INVALID_ARG;
    }
    // 内存来源由调用方持有：解析时走拷贝模式（不接管），故入参可在返回后释放。
    RigTheme* t = NULL;
    char err[160] = {0};
    const RigErr e = rig_pack_load(base, size, &t, err, sizeof(err));
    if (e != RIG_OK) {
        set_last_error("%s：%s", rig_err_str(e), err);
        ESP_LOGE(kTag, "load fail %s: %s", rig_err_str(e), err);
        return ESP_ERR_INVALID_ARG;
    }
    theme_unload();
    s_theme = t;
    s_last_error[0] = '\0';
    return ESP_OK;
}

// 段读取适配（AC-70）：littlefs 上的包经 POSIX VFS **按 offset 随机读**，解析过程因此不再
// 需要「整包一次性驻留 PSRAM」。这是本次加载改造的关键接缝——解析器只认 offset/长度，
// 不关心背后是内存还是文件。
typedef struct {
    FILE* f;
    size_t bytes_since_yield;
} ThemeFileSrc;

static size_t file_read_at(void* ctx, size_t offset, uint8_t* dst, size_t len) {
    ThemeFileSrc* src = (ThemeFileSrc*)ctx;
    FILE* f = src->f;
    if (fseek(f, (long)offset, SEEK_SET) != 0) return 0;
    // 分块读 + 定期让出（20261101 175C 真机修复）：整段一次性 fread 会长时间独占 CPU
    // （拉链时看门狗喂狗超时 / 同核任务被饿死）。每累计 32KB 让出 1 tick。
    size_t total = 0;
    while (total < len) {
        size_t chunk = len - total;
        if (chunk > 4096) chunk = 4096;
        const size_t n = fread(dst + total, 1, chunk, f);
        total += n;
        src->bytes_since_yield += n;
        if (src->bytes_since_yield >= 32768) {
            src->bytes_since_yield = 0;
            vTaskDelay(1);
        }
        if (n < chunk) break;
    }
    return total;
}

esp_err_t theme_load_file(const char* path) {
    if (path == NULL) {
        set_last_error("路径为空");
        return ESP_ERR_INVALID_ARG;
    }
    // littlefs 单实例无内置锁：fopen..fclose 全区间持全局文件互斥，避免与
    // FileHandle（SleepDial::ReadAsset 等）/ 其他裸 stdio 路径并发撕裂 lfs 内部
    // 状态（2026-10-25「睡眠播放 → lfs_mlist_remove LoadProhibited 重启」根因）。
    // 重 CPU 的 rig 解析在锁外进行（见 cleanup 之后）。
    framework_storage_file_lock();
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        framework_storage_file_unlock();
        set_last_error("打不开 %s", path);
        return ESP_ERR_NOT_FOUND;
    }
    esp_err_t ret = ESP_OK;
    if (fseek(f, 0, SEEK_END) != 0) {
        ret = ESP_ERR_INVALID_SIZE;
        set_last_error("定位失败 %s", path);
        goto io_done;
    }
    const long size_l = ftell(f);
    if (size_l <= 0) {
        ret = ESP_ERR_INVALID_SIZE;
        set_last_error("文件为空 %s", path);
        goto io_done;
    }
    rewind(f);
    const size_t size = (size_t)size_l;

    // 分段流式装载（20261026 / AC-70）：不再把整包读进一块连续 PSRAM —— 包已达 5MiB 级，
    // 8MiB PSRAM 常给不出这么大的连续块（实测差 319KiB 即失败），而是由解析器按段读取、
    // 像素**逐素材单独分配**，任何单次请求都不超过单个素材字节数。
    rig_mem_set(psram_alloc, psram_free);
    ThemeFileSrc src = { f, 0 };
    RigTheme* t = NULL;
    char err[160] = {0};
    const RigErr e = rig_pack_load_streamed(file_read_at, &src, size, &t, err, sizeof(err));
    if (e != RIG_OK) {
        set_last_error("%s：%s", rig_err_str(e), err);
        // 诊断保留（长期哨兵）：加载失败时把 PSRAM 余量与包体积一并打出，便于区分
        // 「总量不足」与「单素材都放不下」——整连续块问题已由分段装载消除。
        ESP_LOGE(kTag, "load fail %s(%s): %s", path, rig_err_str(e), err);
        ESP_LOGE(kTag, "装载失败时 PSRAM 空闲=%u 最大连续块=%u（包 %u.%02u MB）",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM),
                 (unsigned)(size / 1048576u),
                 (unsigned)((size % 1048576u) * 100u / 1048576u));
        ret = (e == RIG_ERR_NOMEM)      ? ESP_ERR_NO_MEM :
              (e == RIG_ERR_TRUNCATED)  ? ESP_ERR_INVALID_SIZE : ESP_ERR_INVALID_ARG;
        goto io_done;
    }
    theme_unload();
    s_theme = t;
    s_last_error[0] = '\0';
    // 注意：ESP-IDF 的日志不支持 %f（会原样打印），体积用「整数 MB + 两位小数」拼。
    const unsigned mb = (unsigned)(size / 1048576u);
    const unsigned frac = (unsigned)((size % 1048576u) * 100u / 1048576u);
    // cards=表情卡数（20261116_standard-emotion-set / AC-105）：卡名即形象别名
    // （查询原语 rig_theme_find_card，卡数据本身即别名映射，不另建第二份索引）。
    ESP_LOGI(kTag, "loaded %s (%u.%02u MB, id=%s, cards=%d)", path, mb, frac,
             s_theme->theme_id ? s_theme->theme_id : "?", s_theme->card_count);
io_done:
    // fopen..fclose 全区间持全局文件互斥（见函数头注释）：所有路径统一在此收尾，
    // 既有 2026-10-28「goto io_done 无标签」编译破损，也是流式重构漏掉的解锁。
    fclose(f);
    framework_storage_file_unlock();
    return ret;
}

bool theme_verify(const uint8_t* base, size_t size) {
    if (base == NULL || size == 0) return false;
    char err[160] = {0};
    const RigErr e = rig_pack_check(base, size, err, sizeof(err));
    if (e != RIG_OK) {
        set_last_error("%s：%s", rig_err_str(e), err);
        ESP_LOGW(kTag, "verify fail %s: %s", rig_err_str(e), err);
        return false;
    }
    return true;
}

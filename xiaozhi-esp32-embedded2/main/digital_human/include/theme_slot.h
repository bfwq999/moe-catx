#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* 数字人主题包 A/B 双槽纯逻辑（V15，specs/digital-human REQ-12~15，design §15.2）。
 *
 * 布局（assets 分区 littlefs，挂载点 /assets）：
 *   /assets/xiaozhi/<slot>/emote.bin      slot ∈ {0,1}，同一时刻至多一个活动槽
 * 活动槽身份持久化于框架 NVS（namespace "nvs"）key "xiaozhi_slot"（int32），
 * 无记录/非法值归一为 0（出厂默认）。IO 侧（NVS 读写/下载/翻槽）见 theme_updater.cc。
 *
 * 本头为零 ESP 依赖的纯逻辑（槽值判定/归一/备份槽/路径生成/更新状态机），
 * host 单元测试直接覆盖（test/digital_human/test_theme_slot.cc，AC-26）。 */

/* NVS key：活动槽索引（int32，0/1）。namespace 固定为框架 storage 的 "nvs"。 */
#define DH_SLOT_NVS_KEY "xiaozhi_slot"

/* littlefs 挂载点下的主题槽根目录与文件名（design §15.2）。 */
#define XIAOZHI_DIR   "/assets/xiaozhi"
#define XIAOZHI_FILE  "emote.bin"

/* 槽索引合法值（活动/备份）。 */
enum { DH_SLOT_A = 0, DH_SLOT_B = 1 };

/* 更新管线状态（design §15.4）：idle → downloading → verifying → committing → done；
 * 任一步失败 → failed（终态，活动槽不变）。 */
typedef enum {
    DH_UPD_IDLE = 0,       /* 空闲 */
    DH_UPD_DOWNLOADING,    /* 正在下载到备份槽临时文件 */
    DH_UPD_VERIFYING,      /* 正在整包校验 */
    DH_UPD_COMMITTING,     /* 正在原子替换 + 翻槽持久化 */
    DH_UPD_DONE,           /* 成功（终态）：备份槽已就位、活动槽已翻转 */
    DH_UPD_FAILED,         /* 失败（终态）：已清理、活动槽未动 */
} DhUpdateState;

/* 更新事件（驱动 DhUpdateState 迁移）。 */
typedef enum {
    DH_UPD_EV_START = 0,   /* 开始（受理 update 命令） */
    DH_UPD_EV_DOWNLOADED,  /* 下载完成 */
    DH_UPD_EV_VERIFIED,    /* 校验通过 */
    DH_UPD_EV_COMMITTED,   /* 翻槽持久化完成 */
    DH_UPD_EV_FAIL,        /* 任一步失败 */
} DhUpdateEvent;

/* 槽索引是否合法（∈ {0,1}）。 */
static inline bool dh_slot_valid(int v) {
    return v == DH_SLOT_A || v == DH_SLOT_B;
}

/* 槽索引归一：非法值（NVS 被踩/旧值）→ 出厂默认槽 0。 */
static inline int dh_slot_normalize(int v) {
    return dh_slot_valid(v) ? v : DH_SLOT_A;
}

/* 备份槽：与活动槽互为另一槽（0↔1）。 */
static inline int dh_slot_standby(int active) {
    return dh_slot_normalize(active) ^ 1;
}

/* 生成指定槽的主题包路径（out 缓冲区不足时安全截断，永不忘终止符）。 */
static inline void dh_slot_path(int slot, char *out, size_t n) {
    if (out == NULL || n == 0) return;
    (void)snprintf(out, n, "%s/%d/%s", XIAOZHI_DIR, dh_slot_normalize(slot), XIAOZHI_FILE);
}

/* 更新状态机迁移（纯函数）：返回迁移后状态；终态（done/failed）忽略后续事件。
 * 非法迁移（如 idle 态直接 verified）保持原状态（调用方应保证事件顺序）。 */
static inline DhUpdateState dh_update_next_state(DhUpdateState s, DhUpdateEvent ev) {
    if (s == DH_UPD_DONE || s == DH_UPD_FAILED) return s;  /* 终态 */
    switch (ev) {
        case DH_UPD_EV_START:
            return (s == DH_UPD_IDLE) ? DH_UPD_DOWNLOADING : s;
        case DH_UPD_EV_DOWNLOADED:
            return (s == DH_UPD_DOWNLOADING) ? DH_UPD_VERIFYING : s;
        case DH_UPD_EV_VERIFIED:
            return (s == DH_UPD_VERIFYING) ? DH_UPD_COMMITTING : s;
        case DH_UPD_EV_COMMITTED:
            return (s == DH_UPD_COMMITTING) ? DH_UPD_DONE : s;
        case DH_UPD_EV_FAIL:
            return DH_UPD_FAILED;
        default:
            return s;
    }
}

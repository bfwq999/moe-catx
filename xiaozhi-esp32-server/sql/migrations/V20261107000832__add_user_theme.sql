-- ============================================================================
-- V20261107000832__add_user_theme
-- 用户当前应用数字人主题表（20261106_dh-expr-pack-ui · CHK-1 裁决）
-- 规格来源：specs/specs/digital-human/specify/data-model.md §5
--           （F-16 / AC-92 用户当前应用主题持久化 + AC-93 下载进度落库）
--
-- 一次建一张表；前向-only（无 down，回退 = 写新迁移）。
-- 方言：SQLite。命名规范：表名 t_ 前缀；字段避开 MySQL 保留字。
-- ============================================================================

-- ---------------------------------------------------------------------------
-- t_user_theme：用户当前应用数字人主题（user_id 唯一键，一用户一条）
--   theme_id：当前应用主题标识（= data/xiaozhi/index.json 登记项 id）
--   download_progress：设备下载进度 0~100；NULL = 当前无进行中的下载（终态清空）
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_user_theme (
    id                INTEGER      PRIMARY KEY AUTOINCREMENT,
    user_id           INTEGER      NOT NULL UNIQUE,        -- 一用户一条（AC-92）
    theme_id          VARCHAR(64)  NOT NULL,               -- 当前应用主题标识
    download_progress INTEGER      NULL,                   -- 0~100；NULL=无进行中的下载
    updated_at        DATETIME     DEFAULT CURRENT_TIMESTAMP
);

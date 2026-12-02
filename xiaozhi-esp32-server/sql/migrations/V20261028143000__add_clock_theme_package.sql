-- ============================================================================
-- V20261028143000__add_clock_theme_package
-- 时钟主题（E1）与主题包（E3）的数据契约落地
-- 规格来源：specs/specs/clock-theme/specify/data-model.md §5 / §6.1
--           （20261028_clock-theme-package-datamodel）
--
-- 一次建三张表 + t_devices 新增一列；前向-only（无 down，回退 = 写新迁移）。
-- 方言：SQLite（切换 MySQL 时需按方言调整 BOOLEAN / AUTOINCREMENT）。
-- 命名规范：表名 t_ 前缀；字段避开 MySQL 保留字，不依赖反引号转义。
-- ============================================================================

-- ---------------------------------------------------------------------------
-- t_clock_themes：单个时钟主题（E1）的元数据
--   id 与容器目录 data/clock/<id>/ 同名，即下载 / 预览路由中的 {clock_id}
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_clock_themes (
    id          VARCHAR(64)  PRIMARY KEY,          -- 主题标识（= 包体目录名）
    name        VARCHAR(128) NOT NULL,             -- 展示名（App 列表文案）
    cover       VARCHAR(255) NULL,                 -- 封面相对路径（拼 /xiaozhi/clock/asset/{id}/{cover}）
    bin_path    VARCHAR(255) NOT NULL,             -- 容器文件相对 data/ 的路径，默认 clock/<id>/clock.bin
    size_bytes  INTEGER      NULL,                 -- 容器字节数（1 MiB 预算校验 / 下载进度总长）
    enabled     BOOLEAN      NOT NULL DEFAULT 1,   -- 停用后不出现在清单、不参与今日解析
    created_at  DATETIME     DEFAULT CURRENT_TIMESTAMP,
    updated_at  DATETIME     DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_clock_themes_enabled ON t_clock_themes (id, enabled);

-- ---------------------------------------------------------------------------
-- t_clock_packages：主题包（E3）——用户的选择单位
--   包不是文件，只是库表中的一组槽位映射；包体仍是各自独立的 clock.bin
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_clock_packages (
    id               VARCHAR(64)  PRIMARY KEY,     -- 包标识（App 选择单位）
    name             VARCHAR(128) NOT NULL,        -- 包名
    cover            VARCHAR(255) NULL,            -- 包封面相对路径
    default_theme_id VARCHAR(64)  NOT NULL,        -- 兜底主题（三级优先级最低一级）
    enabled          BOOLEAN      NOT NULL DEFAULT 1,
    created_at       DATETIME     DEFAULT CURRENT_TIMESTAMP,
    updated_at       DATETIME     DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_clock_packages_enabled ON t_clock_packages (id, enabled);

-- ---------------------------------------------------------------------------
-- t_clock_package_themes：包内主题与槽位映射
--   默认主题不落本表（落在包表 default_theme_id），避免"每包必有一行默认槽"的冗余
--   weekday：1..7（1=周一 … 7=周日，与 t_alarms.repeat_mask bit0=周一 同序）
--   month_day：节假日月日，格式 MM-DD；holiday_year 为 NULL 表示每年重复
-- ---------------------------------------------------------------------------
CREATE TABLE IF NOT EXISTS t_clock_package_themes (
    id           INTEGER      PRIMARY KEY AUTOINCREMENT,
    package_id   VARCHAR(64)  NOT NULL,            -- 所属包
    theme_id     VARCHAR(64)  NOT NULL,            -- 被引用的时钟主题
    slot_type    VARCHAR(16)  NOT NULL,            -- weekday / holiday
    weekday      INTEGER      NULL,                -- slot_type='weekday' 时必填，否则须为 NULL
    month_day    VARCHAR(5)   NULL,                -- slot_type='holiday' 时必填（MM-DD）
    holiday_year INTEGER      NULL,                -- NULL = 每年重复；有值 = 仅该年生效
    sort_order   INTEGER      NOT NULL DEFAULT 0,  -- 同日多条命中时的裁决序（升序取首）
    created_at   DATETIME     DEFAULT CURRENT_TIMESTAMP
);
CREATE INDEX IF NOT EXISTS ix_pkg_themes_package ON t_clock_package_themes (package_id);
CREATE INDEX IF NOT EXISTS ix_pkg_themes_theme   ON t_clock_package_themes (theme_id);
-- 每包每个星期至多一个主题；holiday 行 weekday 恒 NULL，而 NULL 在唯一索引中互不冲突，
-- 故同一包可有多条节假日行
CREATE UNIQUE INDEX IF NOT EXISTS uq_pkg_slot_weekday
    ON t_clock_package_themes (package_id, slot_type, weekday);

-- ---------------------------------------------------------------------------
-- t_devices：新增「当前绑定的主题包」列（可空、无需回填）
--   既有列 current_clock_id 语义收窄为「最近一次实际下发成功的主题 id」，
--   仅用于 /xiaozhi/clock/list 的 is_default 标记与置顶
-- ---------------------------------------------------------------------------
ALTER TABLE t_devices ADD COLUMN current_clock_package_id VARCHAR(64) NULL;
CREATE INDEX IF NOT EXISTS ix_devices_clock_package ON t_devices (current_clock_package_id);

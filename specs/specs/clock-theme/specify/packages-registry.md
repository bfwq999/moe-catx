# 时钟主题包登记表与切换行为（clock-theme, 20261030）

产物侧本周已把七张新设计表盘打成 CLKP（见 `make_clock_assets` 侧记录），本文件登记
**由这些主题组成的两个主题包**，以及为让「移动端看到包列表 + 按星期自动切换」所补齐的
服务端行为契约。

数据与行为的全局契约仍以 [`data-model.md`](./data-model.md) §5 为唯一真源，本文件只登记
**实例数据与本次补齐项**。

> 〔20261108 裁定 · `DM-CHA-01`〕**`data/clock/index.json` 即运行期唯一真源**；主题包类型（`package_type`）承载于本文件登记的 `packages[]`（见下方字段契约），**不引入 `t_clock_package_themes` 表、不迁入库表**。

---

## 1. 目标（AC）

| # | 验收点 |
|---|---|
| AC-1 | `GET /xiaozhi/clock/list` 返回**主题包清单**（`type="package"`），而非单个主题清单 |
| AC-2 | 7 天包的包条目携带 `items`，覆盖 ISO 星期 1..7，逐项给出 `theme_id` |
| AC-3 | 存在**仅含单个默认主题**的包：任一日期都解析到周三主题 |
| AC-4 | 设备绑定某包后，`resolve_today_theme` 按日期返回对应主题：7 天包周一→周一主题…周日→周日主题；单主题包恒为周三 |
| AC-5 | App 以包 id 下发成功后回写 `t_devices.current_clock_package_id` |
| AC-6 | 重复执行导入不报错（槽位幂等） |

---

## 2. 登记数据（`data/clock/index.json`）

七主题与美术产物的对应关系固定为：**day1=周一 … day7=周日**（由 `index.html`
的 `todayIdx=(getDay()+6)%7` 与週一优先的字形序推得，并经 `art/clean/dayN.png`
与预览底图的像素比对确认）。

```json
{
  "packages": [
    {
      "id": "cat-week-7d",
      "name": "猫娘七天（自动切换）",
      "package_type": "week",
      "cover": "cover.jpg",
      "default_theme_id": "monday",
      "weekdays": {
        "1": "monday", "2": "tuesday", "3": "wednesday", "4": "thursday",
        "5": "friday", "6": "saturday", "7": "sunday"
      }
    },
    {
      "id": "cat-wednesday-only",
      "name": "周三单主题（切换测试）",
      "package_type": "normal",
      "cover": "cover.jpg",
      "default_theme_id": "wednesday"
    }
  ]
}
```

槽位口径：
- `cat-week-7d` —— 7 行 `weekday` 槽位，`default_theme_id` 仅作兜底（本包必命中星期）。
- `cat-wednesday-only` —— **无 `weekday` 槽位**（§5.3.3：默认主题不落槽位结构，
  落在包条目的 `default_theme_id`）。该形态是「只有一个默认主题」的规范表达。

封面：`data/clock/<id>/cover.jpg`。7 天包封面为七天缩略图拼图，单主题包封面用周三底图；
包资源目录与包 id 同名。

---

## 3. 行为契约

### 3.1 清单（§5.5）
库内有包即以**包**为单位返回，字段：

```jsonc
{
  "id": "cat-week-7d",
  "name": "猫娘七天（自动切换）",
  "cover": "cover.jpg",
  "type": "package",
  "url": ".../xiaozhi/clock/download/cat-week-7d",
  "is_default": false,
  "default_theme_id": "monday",
  "items": [{ "weekday": 1, "theme_id": "monday", "name": "星期一", "cover": "cover.jpg" }, ...]
}
```

库内无包时退回旧口径（`type="theme"`），为迁移期兜底 DEV-8。

### 3.2 今日解析（§5.6）
`resolve_today_theme(session, package_id, date)` 自上而下命中即止：
**节假日 → 星期（ISO，周一=1）→ 默认**。两包的预期结果见 AC-4。

### 3.3 绑定回写（§5.3.4）
`t_devices.current_clock_package_id` 是今日解析的**唯一输入**。
`handle_update` 走包口径下发成功后必须回写该字段；否则 `/clock/today` 恒为 `NO_PACKAGE`。

---

## 4. 代码落点

| 落点 | 改动 |
|---|---|
| `core/utils/clock_import.py` | 槽位导入幂等（按 `package_id` 先删后插）；新增 `ensure_index_imported()` |
| `core/user/database.py` | 新增 `_import_clock_index()`，于迁移后执行初始导入（失败不阻断启动） |
| `core/user/device.py` | 新增 `set_current_clock_package()` |
| `core/api/clock_handler.py` | `_package_items()` 补 `default_theme_id` 与 `items`；`handle_update` 回写包绑定；`handle_asset` 支持以包 id 取包封面；`handle_download` 支持包 id（先解析今日主题） |
| `xiaozhi-esp32-mobile/src/services/api.ts` | `ClockItem` 增 `type` / `default_theme_id` / `items`；新增 `ClockPackageItem` |
| `xiaozhi-esp32-mobile/src/screens/ClockScreen.tsx` | 列表项标注「包 · N天自动切换」/「包 · 单默认主题」 |

---

## 5. 遗留项（不在本次范围）

1. `tests/test_clock_containers.py` 的 AC-28a 仍按旧 `esp_mmap_assets` 校验产物；现产物已
   统一为 CLKP，该测试口径需随设备端迁移一并切换（原 `data/clock` 产物本就是 REQ-18/19
   遗留、连旧校验也不通过）。
2. 节假日槽位本次未登记（`holidays` 支持已具备，属运营数据）。

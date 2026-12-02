# 原始需求：时钟主题下载路由返回容器（真机下发必失败缺陷修复）

- 需求 ID：`20261102_clock-download-clkp`
- 提出日期：2026-11-02
- 提出者：用户（以真机/QEMU 运行日志形式提出）
- 受影响组件：`clock-theme`（主）
- 受影响子工程：`xiaozhi-esp32-server`（实现修复 + 测试回补）、`xiaozhi-esp32-embedded2`（缺陷暴露侧，本轮**不改**）

## 用户原话

用户贴出设备运行日志（无文字提问，意图为「为什么主题没更新成功」）：

```
D (22538) FW-WS: recv(257): {"type": "mcp", "payload": {"jsonrpc": "2.0", "id": 2,
  "method": "tools/call", "params": {"name": "self.clock.update_and_reload",
  "arguments": {"url": "http://192.168.1.3:8003/xiaozhi/clock/download/monday",
                "task_id": "e0711c1cf1ab42e78d90d91c6db3ea8e"}}}}
D (4654) HttpClient: HTTP request headers:
GET /xiaozhi/clock/download/monday HTTP/1.1
D HttpClient: HTTP status code: 200
D HttpClient: HTTP response body received: 566/566 bytes
D FW-WS: send: ... "notifications/clock-download-progress" ...
      {"status":"downloading","progress":0,"received":0,"total":0}
D FW-WS: send: ... {"status":"downloading","progress":-1,"received":566,"total":0}
W (4681) clock_updater: 整包校验失败，保持当前主题
W (4695) clock_updater: 主题更新未完成，当前主题保持不变
D FW-WS: send: ... {"status":"failed","progress":-1,"received":566,"total":0}
```

随后经方案征询，用户裁定：

> 修复范围＝**按 data-model.md §5.5 全量修**（服务端下载路由返回 CLKP 容器 + `handle_update` 旧清单分支与 `/list` 的 url 一并改指容器 + 回写过时的契约文本 + 登记台账 + 补 pytest）；
> 设备侧加固＝**暂不加**（`clock_updater` 的「校验失败保持当前主题」即为正确行为，不为本次契约错配增设细分日志）。

## 缺陷事实（诊断留档，均已核对）

1. 设备（embedded2）收到的 566 字节**不是**时钟容器，而是 `data/clock/default/manifest.json`（实测 566 字节；`index.json` 里 `monday → path: "default"`）。真正该下发的容器 `data/clock/default/clock.bin` 为 52512 字节，与库表 `t_clock_themes`（id=`monday`）的 `bin_path` / `size_bytes` 一致。
2. 服务端 `core/api/clock_handler.py::handle_download` 在 **URL 无 `filename` 段**时返回该主题目录的 `manifest.json`；而下发给设备的 `download_url` 恰为无 `filename` 段的 `…/download/{theme_id}`（`handle_update` ①包口径分支、`handle_today` 同形）。
3. 设备侧 `main/clock/clock_updater.cc::VerifyDownloadedFile` → `clock_container.h::ParseHeader` 要求 magic == `CLKP`；JSON 文本必然在 magic 处失败 → 打「整包校验失败」并删除临时文件（AC-12 行为正确）。`main/clock/` 全量检索**无** manifest/bundle 解析链路。
4. 契约冲突源：`specs/specs/clock-theme/specify/xiaozhi-server-api.md` §1.3 写「`download/{clock_id}[/{filename}]` —— 返回 `manifest.json`（设备端解析 bundle 映射）」，与同组 `data-model.md` §5.5 路由表（该文件为路由 id 语义的**唯一定义处**，§5.7 另立「包的任何结构都不进入设备」）相矛盾。实现跟了过时的那句；该句属**老固件 `xiaozhi-esp32-embedded`**（组2，已废弃只读）的 manifest→bundle 链路（见 `xiaozhi-esp32-embedded/components/clock_ui/clock_ui.cc::clock_ui_apply_style_url`）。
5. 连带缺口（同一根因）：① `handle_update` ②旧清单分支显式下发 `…/{clock_id}/manifest.json`，对 embedded2 同样必失败（库内无包的旧部署下重构固件永远下不动）；② `/list`（`_package_items` / `_legacy_items`）的 `url` 字段指向同一 manifest 路由，移动端拿去直连下载亦失败。
6. 既有测试为何没拦住：IP-5 / IT-11 只断言「解析出的 `bin_path` **磁盘文件**存在且 magic=`CLKP`」，从未断言「GET 那个下发 URL **拿到的响应字节**就是该容器」——地址与响应之间的那一跳无人核验，属假绿。
7. 已实测 7 个 `data/clock/*/clock.bin` 全部为合法 CLKP（magic/版本/头 CRC/声明长度==文件长度/整包 CRC 均通过），故只要 URL 指对，本次下发即可成功。

## 需求要点（逐条可验）

1. `GET /xiaozhi/clock/download/{clock_id}`（无 `filename` 段，`clock_id` = **主题 id**，亦接受**包 id** 兜底解析）返回体**必须**是该主题的 CLKP 容器字节：前 4 字节 `CLKP`，总长与库表 `size_bytes` 一致。
2. 容器定位真源为 `t_clock_themes.bin_path`；库表不可用（无库/无行/异常）时回退文件口径：`index.json` 定位主题目录 + 该目录 `manifest.json` 的 `bg.path`（缺省 `clock.bin`）。
3. 容器缺失时返回 404 并写明原因，**绝不回退返回 manifest**（回退即复现本缺陷：设备只报「整包校验失败」，运维无处查因）。
4. `GET /xiaozhi/clock/download/{clock_id}/{filename}` 语义不变（返回包目录内具体文件、防穿越不变），使老固件仍可经显式 `…/manifest.json` 取 manifest。
5. `handle_update` ②旧清单分支下发的 `download_url` 必须指向容器（不再以 `/manifest.json` 结尾）；`/list` 每项 `url` 与 `handle_today` 的 `url` 均须满足要点 1。
6. 补一条能**精确复现本缺陷**的自动化测试：旧实现下必 FAIL（拿到 566 字节 JSON），新实现下 PASS；断言落在响应指向的文件字节上（magic + 长度），不以「日志出现某行」当证据。
7. 回写 `xiaozhi-server-api.md` §1.3 的过时路由口径，指向 `data-model.md` §5.5，不双写字段。

## 验收口径

- 设备侧：真机/QEMU 下发一次主题，日志应出现「主题更新完成并已生效」而非「整包校验失败」；
- 服务端：`pytest tests/test_clock_package_resolve.py -v` 全绿，且新增用例覆盖要点 1~5 的每个分支；
- 文档：`clock-theme` 组件的 `specify/spec.md` 变更记录、`specify/xiaozhi-server-api.md`、`specify/data-model.md`、`specify/integration-test.md`、`tasks/tasks.md` 与本台账自洽。

## 范围外（本轮不做）

- 不改 `xiaozhi-esp32-embedded2` 任何代码（用户明确「暂不加」设备侧细分诊断日志）；AC-11/AC-12 语义不变。
- 不为老固件（组2，只读）适配新口径，仅保留其显式 `manifest.json` 取用通路。
- 不动 `t_clock_themes` 表结构与迁移链（无 schema 变更）。

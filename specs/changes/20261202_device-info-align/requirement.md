# 需求规格：我的设备界面按原型补齐信息展示

## 0. 需求元信息
- 变更来源：用户 2026-12-02「移动端『我的设备』界面按 file://wsl.localhost/Ubuntu/home/leiyf/esp/moe-catx-20261019/moecat-app/preview/index.html 中原型做，当前已实现的界面不对，缺信息」；方案预览后用户回「1」选方案 X（先补齐原型全部信息展示 + 接上已有能力交互，无契约部分登记依赖底座能力/后续需求）。
- 类型：修改已有（关联 `20261107_device_manage` / `20261117_device-switch-page` / `20261119_inline-edit` / `20261121_ai-settings-relocate`）
- 关联需求：20261107_device_manage 等（同上）
- 影响的聚合根 specs 清单：`specs/specs/moecat-device`（修改）
- 状态：进行中
- 分支/变更：需求分支 `xiaozhi-esp32-device-info`（worktree `/home/leiyf/esp/xiaozhi-esp32-device-info`）

## 1. 原始需求
- 用户原话：「移动端『我的设备』界面按 file://wsl.localhost/Ubuntu/home/leiyf/esp/moe-catx-20261019/moecat-app/preview/index.html 中原型做，当前已实现的界面不对，缺信息」。
- 原型定位：内嵌屏 `DeviceInfo.dc.html`（`<title>我的设备</title>`），含四块 —— 设备卡（头像 + 名称 + 在线徽标 + 电量进度条/百分比 + 充电文本）、OTA 卡（版本/更新说明/进度/立即升级）、信息卡（设备名称 / 蓝牙名称 / Wi-Fi 网络+更换 / 设备型号 / 固件版本 / 设备 ID / 开发者模式）、底部按钮（恢复出厂设置 / 解绑设备）。
- 用户裁定：方案 X —— 本期补齐原型全部信息展示（含电量/充电/OTA 版本状态），接上已有能力交互（解绑、切换）；OTA 升级执行、恢复出厂、Wi-Fi 更换、开发者模式等无现成 App 侧契约的部分登记为依赖底座能力/后续需求。

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| moecat-device | 设备详情屏（`DeviceDetail`） | 功能改造 | 中 | 信息展示按原型补齐；既有名称编辑 / 解绑 / 切换入口不得回退 |
| moecat-app | assets 注册表、i18n 键集/译文 | 旁路登记 | 低 | 头像资源登记、新增文案键（zh/en）；机制层代码零修改 |
| xiaozhi-esp32-server | 无 | 零改动 | 无 | OTA 版本检查/恢复出厂无现成 App 接口，本期不做、只登记升级条件 |

## 3. 未知项与假设
- U-1 原型设备 ID 行写「[连接后读取 MAC]」；假设本期保留台账 ID 展示、MAC 沿用既有硬件行；验证方式：CHK-1 裁定 + 渲染断言。
- U-2 原型「蓝牙名称」「Wi-Fi 网络」为演示写死值（Moe-Cat X / Home_2.4G），机制层无数据源；假设本期展示行 + 未知态、不写死演示值；验证方式：CHK-3 裁定 + 未知态断言。
- U-3 原型「立即升级」「恢复出厂」无 App 侧接口（服务端 `/xiaozhi/ota/` 为设备端固件下载接口）；假设本期不渲染、登记升级条件；验证方式：CHK-4 裁定 + 渲染树节点数断言。
- U-4 原型头像 `assets/ai-hero.jpg` 未登记于移动端资源表；假设复制资源并新增 `device.info.avatar` 登记；验证方式：DEC-2 裁定 + 资源键断言。

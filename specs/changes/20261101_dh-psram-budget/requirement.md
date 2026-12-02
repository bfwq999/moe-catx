# 20261101_dh-psram-budget — 数字人主题运行时 PSRAM 预算（紧凑像素常驻 + 解析期内存归还）

> 原始需求留档：一次性落盘，不随 loop 改写。实现与偏差见同目录报告
> `20261101_dh-psram-budget_report.md`；组件现状见 `specs/specs/digital-human/specify/`。

## 背景（真机现场）

Waveshare ESP32-S3-Touch-AMOLED-1.75C（8MB PSRAM）真机日志：

```
E dhuman.theme: load fail /assets/xiaozhi/0/emote.bin(内存不足):
  内存不足（素材「assets/face/eye_r_iris_happy.png」57536 字节）
E dhuman.theme: 装载失败时 PSRAM 空闲=5131640 最大连续块=5111796（包 1.16 MB）
W dhuman: DH XIAOZHI active slot 0 unavailable(ESP_ERR_NO_MEM), fallback 1
E dhuman: DH XIAOZHI both slots unavailable, degraded (ESP_ERR_NOT_FOUND / 打不开 /assets/xiaozhi/1/emote.bin)
W dhuman: 接管失败：数字人资源加载失败（降级为无渲染）
```

现象：接管数字人时主题加载失败 → 双槽皆败 → 降级为无渲染（画面不出猫）。
失败点是一次仅 57,536 字节的素材分配，而此刻 PSRAM 空闲 5.13MB、最大连续块 5.11MB
——**总量并未耗尽，是「运行时占用结构」把余量吃掉了**。

## 量化（按真实出厂包 `main/assets/xiaozhi/0/emote.bin` 解析统计）

| 项 | 改前 | 改后 | 说明 |
| --- | --- | --- | --- |
| 包体积（littlefs） | 1.16MB | 1.16MB | 不变（XZRG v3，zlib 压缩） |
| 像素常驻 | 4.87MiB（106 素材，RGBA8888 4B/px） | 3.66MiB（RGB565+A8 3B/px） | 解压后**不再二次放大** |
| cJSON 树常驻 | ≈0.6MiB（9,368 节点、上万小块） | 0（解析完成即释放） | 结构解析完成后不再引用 |
| 主题结构（parts/bindings/exprs 等） | ≈0.3MiB | ≈0.3MiB | 不变 |
| 画布 + 脏区 | 0.52MiB | 0.52MiB | 不变（2×259,200B） |
| 系统基线（LVGL/帧缓冲/WiFi/字体等） | ≈2.9MiB | ≈2.9MiB | 不变（由日志反推） |

改前合计 ≈9.2MiB > 8MiB ⇒ 必然在加载中途失败；改后 ≈7.4MiB（余量 ≈0.6MiB）。

## REQ

- **REQ-1**：主题像素的**常驻**形态必须是资源包内的紧凑形态（RGB565+A8，3B/px），
  不得在解压后再展开成 RGBA8888（4B/px）——紧凑存储的意义正在于此，展开即抵消。
- **REQ-2**：合成时把紧凑像素解码成 888 分量的公式，必须与旧「展开成 888 再采样」
  的公式**完全一致**（量化可逆），渲染输出逐像素不变，不得出现视觉回归。
- **REQ-3**：主题描述的 cJSON 树只服务于解析，**结构解析完成即释放**，不得常驻；
  释放时机须在「结构已出、像素未展开」之间，以压低加载峰值。
- **REQ-4**：加载全程单次分配不得超过最大单素材像素字节数（延续 AC-70 口径），
  且累计申请量有可回归的上限。
- **REQ-5**：上述预算须有**自动化回归锁**（host 用例），防止后续改回 4B/px 或让 JSON 树回驻。

## 边界

- 不改包格式（XZRG v3 不变）、不改打包器、不改设备侧更新/双槽/热替换语义。
- 不改渲染语义（REQ-2 保证像素等价），不改画布与送显路径。
- 不做画质取舍（不降素材分辨率）；若仍不足，另行立项。

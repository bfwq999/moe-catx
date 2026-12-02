# 出厂默认外部主题（clock.bin）

`/assets/clock/clock.bin` **出厂即内置**，由内置默认主题字节派生
（`gen_default_clock_bin.py` 从 `main/clock/clock_default_theme.cc` 的
`kDefaultThemeBytes` 提取、校验 CLKP 容器后写出），与内置默认主题视觉一致。

作用：
- `ClockApp` 启动即走「外部主题」路径，不再打印
  "外部主题不可用，改用内置默认主题呈现" 的告警后 fallback；
- 该外部主题可被服务端后续下发的今日主题覆盖（`KEEP.md` 旧版描述的更新机制）。

重新生成（内置默认主题更新后需同步）：
```
python3 ../xiaozhi-esp32-scripts/make_clock_assets/gen_default_clock_bin.py \
    main/clock/clock_default_theme.cc main/assets/clock/clock.bin
```

保留本目录的原因：资源分区是只读 littlefs，**运行期不得新建目录**；更新写入
`clock.bin` 依赖该目录在镜像里已存在，故本目录（含 `clock.bin` 与说明）确保
镜像生成器收录它。

> 注：构建期 `main/assets` 的**全部内容**会被烤进 `assets` littlefs 分区
> （见 `main/assets/README.md`），`clock.bin` 随之固化到设备 `/assets/clock/clock.bin`。

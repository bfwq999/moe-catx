/**
 * Watch 屏文案键登记处（owner 20261102_moecat-expr-watch，Watch 屏并入 clock-theme）。
 * watch.* 域键清单的唯一真源：schema.ts 由本联合推导 MoeCatTextKey，
 * locales/zh.ts 与 locales/en.ts 必须逐键提供取值（Record 全量必填，缺键编译期暴露）。
 * 键名规范：点分小写英文 `<域>.<语义>`（DEC-12）。
 * 本文件零用户可见文案字面量（取值只落在 locales 文件，S-1 / S-8）。
 */
export const WATCH_TEXT_KEYS = [
  // header title（原型 Watch.dc.html 屏题；统一外壳承担后屏内不再自绘标题，AC-25）
  'watch.title',
  // 今日表盘区（today 解析结果预览）
  'watch.today',
  // 主题包清单区
  'watch.packages',
  'watch.empty',
  // 包类型文案（package_type → 展示文案）
  'watch.type.week',
  'watch.type.normal',
  // 应用按钮（应用到小泡泡）
  'watch.apply',
  // 清单加载失败
  'watch.error.load',
  // —— 20261112_watch-align-themes 增量（Watch 屏契约对齐重写，AC-25~AC-29）——
  // 「按星期自动切换」开关标签（只读指示：绑定选中包类型，不独立改变语义）
  'watch.auto.week',
  // 「24 小时制」开关标签（仅 App 预览层，切换零上行请求，AC-29）
  'watch.hour24',
  // 「应用到小泡泡」按钮（对选中包下发 + 按钮内进度，AC-28）
  'watch.apply.device',
  // is_default=true 的「当前」角标（AC-25）
  'watch.badge.current',
  // 选中项勾选标记（AC-25）
  'watch.check',
  // 进度文案：progress=-1 无总量时按 40% 占位 + received/1MB（AC-28）
  'watch.progress.mb1',
  // 下发超时 banner：连续 120s 无字节进展（AC-28）
  'watch.error.progress_timeout',
  // 下发成功 / 失败终态 banner（AC-28，统一顶部 inline banner 不弹窗）
  'watch.banner.success',
  'watch.banner.failed',
  // 圆形设备屏预览区：上/下午标识、日期、星期名（AC-25/AC-29）
  'watch.time.am',
  'watch.time.pm',
  'watch.date',
  'watch.weekday.mon',
  'watch.weekday.tue',
  'watch.weekday.wed',
  'watch.weekday.thu',
  'watch.weekday.fri',
  'watch.weekday.sat',
  'watch.weekday.sun',
  // —— 20261113_watch-prototype-align 增量（开关卡片副标题随态切换，AC-31/DEC-4）——
  'watch.auto.on',
  'watch.auto.off',
  'watch.hour24.hint',
  // —— 20261126_clock-device-config 增量 ——
  // 清单加载失败后的重试按钮（loadFailed 分支不再吞整页，保留重试入口）
  'watch.error.retry',
] as const;

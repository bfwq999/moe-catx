/**
 * 主题令牌键集（机制契约）：只声明键名与类型，**零取值字面量**（AC-10/AC-12）。
 * 具体取值唯一出处：`theme/values.ts`（DEC-4 定稿：就地改值、单一主题源）。
 */
export type ColorValue = string;
/** 渐变取值形态：两端色 stops（供 react-native-svg LinearGradient 消费） */
export type GradientValue = [ColorValue, ColorValue];

export interface MoeCatTokenSchema {
  // 语义色 10 键（hint 为扩展键，不参与 AC-10 计数）
  bg: ColorValue;
  panel: ColorValue;
  card: ColorValue;
  line: ColorValue;
  text: ColorValue;
  subText: ColorValue;
  hint: ColorValue;
  accent: ColorValue;
  ok: ColorValue;
  warn: ColorValue;
  err: ColorValue;
  // 渐变 2 键
  gradientNav: GradientValue; // 导航选中指示条
  gradientPrimary: GradientValue; // 主强调面
  // 字体族 2 键（DEC-3 定稿：fontDisplay = 本地化 Fredoka；fontBody = 平台系统字体栈）
  fontDisplay: string;
  fontBody: string;
  // 圆角 4 档
  radius: { sm: number; md: number; lg: number; pill: number };
  // 间距 5 档
  space: { xs: number; sm: number; md: number; lg: number; xl: number };
  // 字号 5 档（header 为统一外壳标题补充档，对齐原型二级页 19px）
  fontSize: { caption: number; body: number; label: number; title: number; hero: number; header: number };
  // 导航域组（20261102_moecat-shell 2026-11-07 用户纠偏「底部导航不要背景透明」）
  // bg 为不透明实色，仅导航容器取用；共享 panel 键保持半透明供其它卡片使用
  nav: {
    bg: ColorValue;
  };
  // 统一外壳返回按钮（20261111 二级页返回按钮视觉对齐原型 Lang/Privacy/About.dc.html）
  backBtn: {
    /** 按钮边长（44×44 圆形） */
    size: number;
    /** 圆角（22 = 圆形） */
    radius: number;
    /** 箭头图标尺寸（20×20） */
    icon: number;
    /** 按钮底色（取值唯一出处 values.ts backBtn.bg；schema 只定义键集不落色值，AC-10/AC-12） */
    bg: ColorValue;
    /** 按钮描边（取值唯一出处 values.ts backBtn.border；schema 只定义键集不落色值，AC-10/AC-12） */
    border: ColorValue;
  };
  // 登录屏取值组（20261103_moecat-auth UI §3.1.1：视觉真源 = Login.dc.html；
  // 取值唯一出处 values.ts，界面零色值字面量 AC-10/S-2）
  login: {
    /** 背景径向渐变（顶部中心）：内圈亮紫 → 外圈深底 */
    bgInner: ColorValue;
    bgOuter: ColorValue;
    /** Logo 描边与发光 */
    logoBorder: ColorValue;
    logoShadow: ColorValue;
    title: ColorValue;
    subtitle: ColorValue;
    /** 字段标签 / 输入容器 / 区号 */
    fieldLabel: ColorValue;
    fieldBg: ColorValue;
    fieldBorder: ColorValue;
    dialCode: ColorValue;
    dialDivider: ColorValue;
    inputPlaceholder: ColorValue;
    /** 发送按钮双态 */
    sendBg: ColorValue;
    sendBorder: ColorValue;
    sendText: ColorValue;
    sendCooldownBorder: ColorValue;
    sendCooldownText: ColorValue;
    /** 协议行 / 勾选框 */
    agreeText: ColorValue;
    checkbox: ColorValue;
    /** 登录按钮：就绪渐变 + 阴影 / 未就绪底色（仍可点，AC-2） */
    submitGradient: [ColorValue, ColorValue, ColorValue];
    submitShadow: ColorValue;
    submitIdleBg: ColorValue;
    /** 行内提示 */
    hint: ColorValue;
    /** 分隔行 */
    divider: ColorValue;
    otherText: ColorValue;
    /** 第三方按钮与图标 */
    thirdBg: ColorValue;
    thirdBorder: ColorValue;
    iconWechat: ColorValue;
    iconApple: ColorValue;
    iconOnekey: ColorValue;
  };
  // 首页取值组（20261102_moecat-home UI §3：视觉真源 = 原型 Main.dc.html / Offline.dc.html，
  // 2026-11-07 用户纠偏按原型重做；取值唯一出处 values.ts，界面零色值字面量 AC-12）
  home: {
    /** 屏幕底色与 hero 渐隐（透明 → 底色） */
    bg: ColorValue;
    heroFade: GradientValue;
    /** 品牌区：标题白 / X 三色渐变 / 爪印 */
    titleText: ColorValue;
    titleXGradient: [ColorValue, ColorValue, ColorValue];
    paw: ColorValue;
    /** 状态胶囊：底 / 描边 / 电池描边与渐变填充 / 竖分隔 */
    pillBg: ColorValue;
    pillBorder: ColorValue;
    batteryStroke: ColorValue;
    batteryFill: GradientValue;
    pillDivider: ColorValue;
    /** 互动提示 chip：底 / 描边 */
    chipBg: ColorValue;
    chipBorder: ColorValue;
    /** 问候区：爱心 / 渐隐下划线 */
    heart: ColorValue;
    underline: GradientValue;
    /** 通用卡：竖向渐变 / 描边 / 心情卡爱心 / 淡紫提示 / 竖分隔 */
    cardGradient: GradientValue;
    cardBorder: ColorValue;
    cardHeart: ColorValue;
    cardHint: ColorValue;
    cardDivider: ColorValue;
    /** 添加设备大卡：横向渐变 / 虚线描边 / 圆形图标渐变 / 副文案 */
    addCardGradient: GradientValue;
    addCardBorder: ColorValue;
    addIconGradient: GradientValue;
    addCardSub: ColorValue;
    /** 入口卡：竖向渐变（尾部更深） */
    entryGradient: GradientValue;
    /** 事件条：底 / 描边 / 发光绿点与光晕 / 文案 / 时间 */
    eventBg: ColorValue;
    eventBorder: ColorValue;
    eventDot: ColorValue;
    eventGlow: ColorValue;
    eventText: ColorValue;
    eventTime: ColorValue;
    /** 心情五档渐变（原型 moodTier 档位配色，135deg 双 stop） */
    moodHappy: GradientValue;
    moodGood: GradientValue;
    moodCalm: GradientValue;
    moodLow: GradientValue;
    moodMiss: GradientValue;
    /** 离线卡：渐变 / 图标圆底与描边 / 检查面板 / 重新配网 / 重新连接 */
    offlineCardGradient: GradientValue;
    offlineIconBg: ColorValue;
    offlineIconStroke: ColorValue;
    checkPanelBg: ColorValue;
    checkTitle: ColorValue;
    checkText: ColorValue;
    checkNumber: ColorValue;
    repairBtnBorder: ColorValue;
    repairBtnText: ColorValue;
    reconnectGradient: GradientValue;
    /** 低电量警示卡：渐变 / 描边 / 图标 / 电量值 / 描述 / 电池填充 */
    lowCardGradient: GradientValue;
    lowCardBorder: ColorValue;
    lowIconBg: ColorValue;
    lowIconStroke: ColorValue;
    lowValueText: ColorValue;
    lowDescText: ColorValue;
    lowBatteryFill: ColorValue;
    /** 原型字号（像素级对齐 Main/Offline.dc.html；机制 5 档字号外的补充档） */
    font: {
      /** 34 品牌标题 */
      brand: number;
      /** 24 问候名 */
      greetingName: number;
      /** 21 问候副句 */
      greetingSub: number;
      /** 44 心情大数字 */
      moodNumber: number;
      /** 16 心情档位标签 / 添加卡标题 */
      moodLabel: number;
      /** 15 「当前心情」/ 离线卡按钮 */
      cardTitle: number;
      /** 20 离线标题 / 低电量数值 */
      offlineTitle: number;
      /** 18 入口卡标题 */
      entryTitle: number;
      /** 13 正文（状态胶囊 / 检查面板 / 入口副标题 / 事件条） */
      sub: number;
      /** 12 小字（互动 chip / 时间 / 添加卡副文案） */
      small: number;
    };
  };
  // AI 设置屏取值组（20261102_moecat-ai：视觉真源 = 原型 AI.dc.html；取值唯一出处 values.ts，界面零色值字面量 AC-10/S-2）
  ai: {
    /** 设置卡纵向渐变 + 描边 */
    cardGradient: GradientValue;
    cardBorder: ColorValue;
    /** 卡内图标圆底 / 图标描边 */
    iconCircle: ColorValue;
    iconStroke: ColorValue;
    /** 滑块：轨道 / 填充渐变（3 stops）/ thumb 发光 */
    track: ColorValue;
    sliderGradient: [ColorValue, ColorValue, ColorValue];
    thumbGlow: ColorValue;
    /** 方言卡：常态 / 选中态 */
    dialectCardBg: ColorValue;
    dialectCardBorder: ColorValue;
    dialectSelectedBg: ColorValue;
    dialectSelectedGlow: ColorValue;
    /** 卡头说明图标（装饰） */
    infoIcon: ColorValue;
    /** 非中文提示卡：底 / 虚线描边 / 地球图标 */
    cnOnlyBg: ColorValue;
    cnOnlyBorder: ColorValue;
    cnOnlyIcon: ColorValue;
    /** thumb 径向渐变（原型白 → 淡紫，UI-CHA-08） */
    thumbGradient: GradientValue;
    /** 原型几何尺寸（UI-CHA-08 §3.7-A；数字取值唯一出处 values.ts） */
    layout: {
      cardHeight: number;
      cardRadius: number;
      cardPadX: number;
      cardGap: number;
      rowGap: number;
      iconCircle: number;
      titleWidth: number;
      valueWidth: number;
      trackArea: number;
      trackHeight: number;
      thumbSize: number;
      thumbShadow: number;
      contentInset: number;
      contentOverlap: number;
      heroFade: number;
      heroAspect: number;
      dialectCardPadV: number;
      dialectCardPadX: number;
      dialectCardGap: number;
      dialectGridGap: number;
      /** 语言卡固定宽度（不随屏宽均分；卡组横向滚动承接条目增多） */
      languageItemWidth: number;
      dialectItemHeight: number;
      dialectItemRadius: number;
      dialectImageW: number;
      dialectImageH: number;
      cnOnlyPadV: number;
      cnOnlyPadX: number;
      /** 只读态整卡透明度（0–1；视觉只读、零状态文案） */
      readonlyOpacity: number;
    };
    /** 原型字号（UI-CHA-08 §3.7-A） */
    font: {
      title: number;
      subtitle: number;
      value: number;
      scale: number;
      dialectHeader: number;
      dialectSub: number;
      dialectItem: number;
      cnOnlyTitle: number;
      cnOnlySub: number;
      cnOnlyLink: number;
    };
  };
  // 提醒设置屏取值组（20261102_moecat-remind：视觉真源 = 原型 Remind.dc.html，DM-5 全键值；
  // 取值唯一出处 values.ts，界面零色值字面量 S-2/AC-4）
  remind: {
    /** 列表卡底与描边 */
    cardGradient: ColorValue;
    cardBorder: ColorValue;
    /** 切换条底 / 边 / 选中渐变 */
    tabBar: ColorValue;
    tabBorder: ColorValue;
    tabActiveGradient: GradientValue;
    /** 开关两态：开启渐变 / 关闭底 / 旋钮 */
    switchOnGradient: GradientValue;
    switchOffBg: ColorValue;
    switchKnob: ColorValue;
    /** 番茄钟环形进度：底 / 进 / 阶段文案 */
    pomoTrack: ColorValue;
    pomoProgress: ColorValue;
    pomoPhase: ColorValue;
    /** 主按钮渐变与阴影 / 虚线添加按钮描边与文字 */
    primaryGradient: GradientValue;
    primaryShadow: ColorValue;
    addBorder: ColorValue;
    addText: ColorValue;
    /** 两枚自定义提醒图标（水滴 / 久坐）描边与圆底 */
    iconWater: ColorValue;
    iconSedentary: ColorValue;
    iconWaterBg: ColorValue;
    iconSedentaryBg: ColorValue;
    /** 原型几何常量（DM-5 九项：tab 46 / contentTop 176 / inset 16 / cardRadius 20 /
     * alarmRow 80 / reminderRow 76 / switch 52×32 / ring 210） */
    layout: {
      tabHeight: number;
      contentTop: number;
      inset: number;
      cardRadius: number;
      alarmRow: number;
      reminderRow: number;
      switchWidth: number;
      switchHeight: number;
      ring: number;
    };
  };
  // Watch 屏取值组（20261113_watch-prototype-align API-CHA-03：视觉真源 = 原型 Watch.dc.html
  // 逐元素对齐、内容清单驱动不硬编码款式；取值唯一出处 values.ts，界面零色值字面量 AC-12）
  watch: {
    /** 预览圆盘（通用样式，不随包切换款式，AC-30/DEC-5）：外发光 / 渐变底（描边取语义键 accent） */
    dialGlow: ColorValue;
    dialBg: GradientValue;
    /** 两行开关卡片容器：底 / 描边 / 圆角 / 标题文字色 / 副标题文字色（随开关态切换） */
    switchCardBg: ColorValue;
    switchCardBorder: ColorValue;
    switchCardRadius: number;
    switchTitle: ColorValue;
    switchSubOn: ColorValue;
    switchSubOff: ColorValue;
    /** 自绘 52×32 开关：开启渐变 / 关闭底 / 滑块（弃 RN Switch，AC-31/DEC-4） */
    switchOn: GradientValue;
    switchOff: ColorValue;
    switchKnob: ColorValue;
    /** week 星期网格卡：底 / 描边（七张卡统一样式、不区分今天） */
    weekCardBg: ColorValue;
    weekCardBorder: ColorValue;
    /** normal 包网格卡：常态 / 选中态（描边 + 发光，选中态由清单驱动） */
    pkgCardBg: ColorValue;
    pkgCardBorder: ColorValue;
    pkgCardSelectedBg: ColorValue;
    pkgCardSelectedBorder: ColorValue;
    pkgCardSelectedGlow: ColorValue;
    /** 应用按钮：三色渐变 / 圆角 28 / 高 56 / 阴影（AC-33） */
    applyGradient: [ColorValue, ColorValue, ColorValue];
    applyRadius: number;
    applyHeight: number;
    applyShadow: ColorValue;
    /** 原型几何尺寸（Watch.dc.html；数字取值唯一出处 values.ts） */
    layout: {
      dialSize: number;
      dialBorder: number;
      switchWidth: number;
      switchHeight: number;
      weekThumb: number;
      pkgThumb: number;
      gridColumns: number;
    };
  };
}

export type MoeCatTokenKey = keyof MoeCatTokenSchema;

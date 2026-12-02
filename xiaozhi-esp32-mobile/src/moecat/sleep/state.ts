/**
 * sleep 分区登记模块（owner 20261102_moecat-sleep，tasks.md T4；INV-3 / DEC-2 / DEC-4 单点真源）。
 * 职责三合一（design.md 并入节）：
 *  1. sleep 分区注册与唯一写入口——交互写入 / 回填写入 / tick 递减三路同点（INV-3；页面零写入，AC-19）；
 *  2. `sleep` 推送事件帧搬运（本文件为登记模块，允许感知 PushFrame；页面零帧感知，INV-2）；
 *  3. 登记模块单一定时器（挂载启动 / 卸载停止，页面零定时器，AC-19）。
 * 另承载五类语义请求单点（data-model.md §7.5：路径只在本模块一处，真实端点为依赖缺口登记值，
 * sim 装配本地回环应答；原型演示命令名（sleep_timer 等）不进代码，S-3 机判）。
 */
import { store, registerSlice } from '../store/store';
import { comm } from '../comm/comm';
import type { MoeCatComm, MoeCatResponse, PushFrame } from '../comm/types';
import { nextTickRemain } from './countdown';

/** 分区 id（S-4 owner/slice 机判口径） */
export const SLEEP_SLICE_ID = 'sleep';
/** 本需求 ID（全部登记行 owner） */
export const SLEEP_OWNER = '20261102_moecat-sleep';

/**
 * 白噪音合法集（AC-11，`20261202_sleep-six-scenes` 开放六档）：档位 id 直接用服务端真实场景 id，
 * 与服务端清单一一对应（`20261117_sleep-converge-real` 曾收敛两档；本轮 PAOPAO SleepOS
 * 场景包音源提取入库后 six 档全部具备真实音源，恢复六档）。
 */
export const SLEEP_NOISE_IDS = ['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr'] as const;
export type SleepNoiseId = (typeof SLEEP_NOISE_IDS)[number];

/** 服务端清单中各有真实 manifest.json 的场景（AC-11 / 用户 CHK-3；即 UI 档位合法集） */
export const SLEEP_REAL_SCENE_IDS = ['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr'] as const;
export type SleepRealSceneId = (typeof SLEEP_REAL_SCENE_IDS)[number];

/**
 * 睡眠主题合法集（AC-7 / AC-28，`20261202_sleep-six-scenes` 开放六档）：设备端「主题包 ≡ 场景包」，
 * 主题档位 id 直接用真实场景 id（名实一致，与服务端清单六档一一对应）。
 */
export const SLEEP_THEME_IDS = ['rain', 'fireplace', 'cafe', 'forest', 'ocean', 'purr'] as const;
export type SleepThemeId = (typeof SLEEP_THEME_IDS)[number];

/** sleep 分区状态形状（data-model.md §7.1） */
export interface SleepSliceState {
  /** 睡眠定时档位（分钟）；0 = 持续播放。合法集 {0,15,30,45,60,90} */
  minutes: number;
  /** 当前白噪音标识 */
  noise: SleepNoiseId;
  /** 睡眠主题标识（CHK-2） */
  theme: SleepThemeId;
  /** 播放态：true = 播放中 */
  playing: boolean;
  /** 剩余秒数（具体分钟档语义；持续播放档不消费该字段） */
  remain: number;
}

/** 分区初始值（CHK-4 推荐 A + 20261117 收敛：60 分钟 / 雨声 / 雨夜 / 未播放 / 剩余 = 档位总秒数） */
export const SLEEP_INITIAL: SleepSliceState = {
  minutes: 60,
  noise: 'rain',
  theme: 'rain',
  playing: false,
  remain: 3600,
};

/** 注册 sleep 分区。重复注册抛错（机制层 fail-fast；装配入口负责幂等），persist 'none' 本期不落盘。 */
export function registerSleepSlice(): void {
  registerSlice<SleepSliceState>({
    id: SLEEP_SLICE_ID,
    initial: SLEEP_INITIAL,
    persist: 'none',
    owner: SLEEP_OWNER,
  });
}

/** 读当前睡眠状态（分区未注册时抛机制领域错误——装配保证先注册） */
function readSleep(): SleepSliceState {
  return store.read<SleepSliceState>(SLEEP_SLICE_ID);
}

/** 唯一分区写入口（INV-3：三路写入同点；S-3 机判页面文件 store.write('sleep' 命中 0） */
function writeSleep(patch: Partial<SleepSliceState>): void {
  store.write<SleepSliceState>(SLEEP_SLICE_ID, patch);
}

// —— AC-27 快照与失败回滚（owner 20261110_sleep-playback-controls） ——

/** 点击前分区快照（登记模块读；页面不经此改写，只作回滚基准） */
export function snapshotSleep(): SleepSliceState {
  return { ...readSleep() };
}

/**
 * 语义请求统一包装（AC-27，F-2/F-4/F-5 错误口径改为「不弹窗、屏内提示、状态回滚」）：
 * 失败态响应体（ok=false）或通道异常时，把整分区写回点击前快照（经唯一写入口，
 * 页面零分区直写），并 resolve `true`（失败，供页面置屏内提示）；成功态不再额外
 * 写分区——以服务端 sleep 推帧回填为准，resolve `false`。永不 reject。
 */
export async function dispatchSleepAction(
  snapshot: SleepSliceState,
  action: () => Promise<MoeCatResponse>,
): Promise<boolean> {
  let resp: MoeCatResponse;
  try {
    resp = await action();
  } catch {
    // 统一请求封装契约永不 reject；此处兜底通道层意外异常，同按失败回滚
    resp = { ok: false, code: 'UNKNOWN', message: 'request channel error' };
  }
  if (resp.ok) {
    return false;
  }
  writeSleep({
    minutes: snapshot.minutes,
    noise: snapshot.noise,
    theme: snapshot.theme,
    playing: snapshot.playing,
    remain: snapshot.remain,
  });
  return true;
}

// —— 交互写入（页面事件处理器调用；只写分区，上行请求由页面同一点击内另行调用语义请求） ——

/** 点定时档：档位切换 + 剩余重置为该档总秒数（AC-4 / AC-6） */
export function setSleepTimer(minutes: number): void {
  writeSleep({ minutes, remain: minutes * 60 });
}

/** 点噪音：噪音切换 + 播放态转播放中（AC-11；剩余不动，同原型口径） */
/**
 * 白噪档位选中（F-4/AC-11）：20261202_sleep-ui-merge-scene 主题卡随 UI 合并删除，
 * 白噪音档即场景档（噪音+主题单维度）——noise 与 theme 双字段同步同写（分区形状不变、
 * 兼容设备 sleep 推送帧 theme 字段回填与既有协议）；主题下发由服务端既有链路自动完成
 * （播放中重发起播随调下发主题包、未播放记录绑定起播时随调下发，pack≡scene）。
 */
export function setSleepNoise(noise: SleepNoiseId): void {
  writeSleep({ noise, theme: noise, playing: true });
}

/** 离线降级：仅切选中噪音（AC-22，owner 20261109_sleep-offline-play-guard——明确离线时可点但不触发播放，不置播放态）；theme 同步同写（20261202_sleep-ui-merge-scene） */
export function selectSleepNoise(noise: SleepNoiseId): void {
  writeSleep({ noise, theme: noise });
}

/** 点主题：主题切换（AC-8） */
export function setSleepTheme(theme: SleepThemeId): void {
  writeSleep({ theme });
}

/** 播放 / 暂停翻转（AC-14） */
export function toggleSleepPlaying(): void {
  writeSleep({ playing: !readSleep().playing });
}

/** 停止：播放态终止 + 剩余重置为当前档总秒数（AC-14 / AC-26 终止口径） */
export function stopSleep(): void {
  writeSleep({ playing: false, remain: readSleep().minutes * 60 });
}

// —— 回填写入（sleep 推送事件 → 分区增量；AC-17 增量语义） ——

/**
 * `sleep` 事件载荷增量回填（data-model.md §7.4：`{noise?, playing?, remain?, theme?}` 均可选）。
 * 只接受合法字段：非法取值 / 未知字段整体忽略（不崩溃、不写入，F-6）；未带字段保持原值（AC-17）。
 * `20261117_sleep-converge-real`：档位 id 即真实场景 id，回填同名直写、不再做 `fireplace→fire` 归一。
 */
export function applySleepEvent(d?: Record<string, unknown>): void {
  if (!d || typeof d !== 'object') {
    return;
  }
  const patch: Partial<SleepSliceState> = {};
  if (SLEEP_NOISE_IDS.includes(d.noise as SleepNoiseId)) {
    patch.noise = d.noise as SleepNoiseId;
  }
  if (SLEEP_THEME_IDS.includes(d.theme as SleepThemeId)) {
    patch.theme = d.theme as SleepThemeId;
  }
  if (typeof d.playing === 'boolean') {
    patch.playing = d.playing;
  }
  if (typeof d.remain === 'number' && Number.isFinite(d.remain)) {
    patch.remain = d.remain;
  }
  if (Object.keys(patch).length > 0) {
    writeSleep(patch);
  }
}

/** 帧搬运：订阅机制层派发的合法业务帧，仅 `sleep` 帧进入分区（其余事件由归属模块处理，AC-17） */
export function startSleepFrameCollector(commPort: MoeCatComm): () => void {
  return commPort.subscribe((frame: PushFrame) => {
    if (frame.n !== 'sleep') {
      return;
    }
    applySleepEvent(frame.d);
  });
}

// —— 登记模块单一定时器（DEC-4：页面零定时器；tick 随屏挂载启动 / 卸载停止） ——

/**
 * 秒级 tick：播放中且具体分钟档且剩余 > 0 时每秒减 1（AC-18）；减至 0 播放态转停止（F-6）；
 * 持续播放档（minutes=0）不减。返回停止函数（屏卸载时清理，AC-19 页面零定时器口径）。
 */
export function startSleepTicker(): () => void {
  const timer = setInterval(() => {
    // 容错（AC-31 精神）：分区未注册（如屏被无 sleep 域装配的宿主挂载）时不崩溃、不递减
    let state: SleepSliceState;
    try {
      state = readSleep();
    } catch {
      return;
    }
    if (!state.playing || state.minutes <= 0 || state.remain <= 0) {
      return;
    }
    const next = nextTickRemain(state.remain);
    writeSleep(next === 0 ? { remain: 0, playing: false } : { remain: next });
  }, 1000);
  return () => {
    clearInterval(timer);
  };
}

// —— 语义请求单点（data-model.md §7.5：路径只在本模块一处；经统一请求封装，永不 reject） ——

/** 五类语义请求的路径登记值（依赖缺口①：真实端点由服务端增量定稿后此处同名替换，页面零改动） */
const SLEEP_API_PATHS = {
  timer: '/xiaozhi/app/sleep/timer',
  noise: '/xiaozhi/app/sleep/noise',
  theme: '/xiaozhi/app/sleep/theme',
  play: '/xiaozhi/app/sleep/play',
  stop: '/xiaozhi/app/sleep/stop',
} as const;

/** 设睡眠定时（F-2）：`POST /xiaozhi/app/sleep/timer {minutes}` */
export function requestSleepTimer(minutes: number): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: SLEEP_API_PATHS.timer, body: { minutes } });
}

/** 播放白噪音（F-4）：档位 id 即真实场景 id，请求体直发（AC-11，20261117 收敛后无映射） */
export function requestSleepNoise(noise: SleepNoiseId): Promise<MoeCatResponse> {
  return comm.request({
    method: 'POST',
    path: SLEEP_API_PATHS.noise,
    body: { noise },
  });
}

/** 设睡眠主题（F-3）：`POST /xiaozhi/app/sleep/theme {theme}`——档位 id 即真实场景 id，请求体直发（F-8/AC-28，20261117 收敛后无映射） */
export function requestSleepTheme(theme: SleepThemeId): Promise<MoeCatResponse> {
  return comm.request({
    method: 'POST',
    path: SLEEP_API_PATHS.theme,
    body: { theme },
  });
}

/** 恢复 / 暂停（F-5）：`POST /xiaozhi/app/sleep/play {playing}` */
export function requestSleepPlay(playing: boolean): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: SLEEP_API_PATHS.play, body: { playing } });
}

/** 停止播放（F-5）：`POST /xiaozhi/app/sleep/stop {}` */
export function requestSleepStop(): Promise<MoeCatResponse> {
  return comm.request({ method: 'POST', path: SLEEP_API_PATHS.stop, body: {} });
}

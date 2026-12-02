/**
 * sleep 域装配登记入口（owner 20261102_moecat-sleep，tasks.md T10 / design.md 并入节；注册点②，DEC-1）。
 * 顺序固定、幂等：sleep 分区注册（缺则注册）→ `sleep` 推送事件登记（缺则登记）→ 3 项资源真实
 * ESM 登记（CHK-6 A；20261117_sleep-converge-real 收敛为头图 + 两真实场景封面）→ 回填帧搬运挂接
 * （先解挂旧订阅再挂当前通信端口，测试复位后重装口径同 home 装配）。
 * 生产装配 = 模块加载执行一次（经 SleepScreen 导入本模块触发，App 启动即完成注册）。
 */
import { getComm } from '../comm/comm';
import { isEventRegistered, registerEvent } from '../comm/registry';
import { registerAsset } from '../assets/registry';
// 资源真实登记（CHK-6 推荐 A：ESM import，来源 = 原型配套图片，落 src/assets/images/sleep/；
// 20261117_sleep-converge-real：退役 wave/forest/cafe/purr 封面物理删除，fireplace 复用原壁炉图 noise-4.jpg；
// 20261202_sleep-six-scenes：cafe/forest/ocean/purr 封面取自 PAOPAO SleepOS 场景底图（240×240），恢复六档登记）
import heroImage from '../../assets/images/sleep/sleep-hero.jpg';
import noiseRainImage from '../../assets/images/sleep/noise-1.jpg';
import noiseFireplaceImage from '../../assets/images/sleep/noise-4.jpg';
import noiseCafeImage from '../../assets/images/sleep/noise-cafe.jpg';
import noiseForestImage from '../../assets/images/sleep/noise-forest.jpg';
import noiseOceanImage from '../../assets/images/sleep/noise-ocean.jpg';
import noisePurrImage from '../../assets/images/sleep/noise-purr.jpg';
import { registerSleepSlice, startSleepFrameCollector, SLEEP_OWNER } from './state';

export { SLEEP_OWNER, SLEEP_SLICE_ID } from './state';

/** `sleep` 推送事件开发期载荷描述（data-model.md §7.4：字段均可选，增量回填） */
const SLEEP_EVENT_PARAMS: Record<string, unknown> = {
  sleep: { noise: 'string?', playing: 'boolean?', remain: 'number seconds?', theme: 'string?' },
};

let stopCollector: (() => void) | null = null;

/** 装配 sleep 域（幂等；测试复位registries后重调即可重装） */
export function assembleSleep(): void {
  // 1) 分区：缺则注册。registerSlice 重复注册 fail fast，此处 try/catch 为本装配入口的幂等层
  try {
    registerSleepSlice();
  } catch {
    // 已注册（生产热重载或测试重复装配）——容忍
  }
  // 2) 事件登记：复位后重登记（同 home 装配口径；生产链路由本模块加载时登记）
  if (!isEventRegistered('sleep')) {
    registerEvent({ name: 'sleep', params: SLEEP_EVENT_PARAMS.sleep, owner: SLEEP_OWNER });
  }
  // 3) 资源登记 ×7（头图 1 + 六真实场景封面；重复登记由机制覆盖 + warn 口径承接）
  registerAsset({ id: 'sleep.hero', source: heroImage, owner: SLEEP_OWNER });
  registerAsset({ id: 'sleep.noise.rain', source: noiseRainImage, owner: SLEEP_OWNER });
  registerAsset({ id: 'sleep.noise.fireplace', source: noiseFireplaceImage, owner: SLEEP_OWNER });
  registerAsset({ id: 'sleep.noise.cafe', source: noiseCafeImage, owner: SLEEP_OWNER });
  registerAsset({ id: 'sleep.noise.forest', source: noiseForestImage, owner: SLEEP_OWNER });
  registerAsset({ id: 'sleep.noise.ocean', source: noiseOceanImage, owner: SLEEP_OWNER });
  registerAsset({ id: 'sleep.noise.purr', source: noisePurrImage, owner: SLEEP_OWNER });
  // 4) 回填搬运：先解挂旧订阅，再挂当前通信端口（防重复派发）
  if (stopCollector) {
    stopCollector();
    stopCollector = null;
  }
  stopCollector = startSleepFrameCollector(getComm());
}

// 生产装配：模块加载恰好执行一次
assembleSleep();

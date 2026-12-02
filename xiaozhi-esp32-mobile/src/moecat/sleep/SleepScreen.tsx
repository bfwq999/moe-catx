/**
 * Sleep 屏装配（owner 20261102_moecat-sleep，tasks.md T10 / mobile-ui.md §1 六区块布局 / design.md 并入节）。
 * 区块：头图标题 / 当前播放条 / 睡眠定时 / 睡眠主题 / 白噪音（播放条 2026-11-07 经用户拍板由底部上移至定时卡之上；
 * 底部导航由机制层 MoeCatTabBar 承接；「屏幕主题」入口与 SleepTheme 子屏随 20261117_sleep-converge-real 删除）。
 * 设备离线提示与起播封锁（AC-22，owner 20261108_sleep-offline-hint / 20261109_sleep-offline-play-guard）：
 * device 分区 online === false 时在播放条下方常驻一行提示，未知态不显示；同态下播放/暂停与停止钮禁用
 * （请求不发出）、播放态自动转停止、白噪音仅切选中噪音不起播；未知态全部交互照旧。
 * 状态只读分区（容忍未注册装配态）；写入与请求只经登记模块（INV-3 / INV-2）；
 * tick 挂载启动 / 卸载停止（页面零定时器，AC-19）；本模块导入即触发域装配（注册点②，幂等）。
 */
import './index';
import React, { useCallback, useEffect, useRef, useState, useSyncExternalStore } from 'react';
import { ScrollView, StyleSheet, Text, View } from 'react-native';
import { useSafeAreaInsets } from 'react-native-safe-area-context';
import { useStoreApi } from '../store/MoeCatStoreProvider';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import type { MoeCatResponse } from '../comm/types';
import { SleepHeader } from './SleepHeader';
import { SleepTimerCard } from './SleepTimerCard';
import { SleepNoiseCard } from './SleepNoiseCard';
import { SleepNowPlayingBar } from './SleepNowPlayingBar';
import {
  SLEEP_INITIAL,
  SLEEP_SLICE_ID,
  dispatchSleepAction,
  requestSleepNoise,
  requestSleepPlay,
  requestSleepStop,
  requestSleepTimer,
  selectSleepNoise,
  setSleepNoise,
  setSleepTimer,
  snapshotSleep,
  startSleepTicker,
  stopSleep,
  toggleSleepPlaying,
  type SleepNoiseId,
  type SleepSliceState,
} from './state';

/** 分区缺失态的稳定快照（useSyncExternalStore 引用稳定要求；机制层零注册启动不白屏） */
const FALLBACK_SLEEP: SleepSliceState = SLEEP_INITIAL;
/** device 分区缺失态的稳定快照（AC-22 离线提示判据；同 home 屏先例） */
const FALLBACK_DEVICE: Record<string, unknown> = {};

/** 容忍分区读：未注册装配态回落初始值（机制 AC-31 精神，同 home 屏先例） */
function useTolerantSlice<T>(sliceId: string, fallback: T): T {
  const storeApi = useStoreApi();
  const subscribe = useCallback(
    (onStoreChange: () => void) => {
      try {
        return storeApi.subscribe(sliceId, onStoreChange);
      } catch {
        return () => {};
      }
    },
    [storeApi, sliceId],
  );
  const getSnapshot = useCallback(() => {
    try {
      return (storeApi.read<T>(sliceId) as T) ?? fallback;
    } catch {
      return fallback;
    }
  }, [storeApi, sliceId, fallback]);
  return useSyncExternalStore(subscribe, getSnapshot, getSnapshot);
}

export function SleepScreen(): React.ReactElement {
  const insets = useSafeAreaInsets();
  const t = useText();
  const sleep = useTolerantSlice(SLEEP_SLICE_ID, FALLBACK_SLEEP);
  const deviceRaw = useTolerantSlice('device', FALLBACK_DEVICE);
  // AC-22：仅明确离线态显示提示；未知态（未上报 online / 分区缺失）不显示——与 home 屏 offline 判定同口径
  const deviceOffline = deviceRaw.online === false;

  // 登记模块单一定时器：挂载启动 / 卸载停止（DEC-4；页面内无定时器调用，AC-19）
  useEffect(() => startSleepTicker(), []);

  // AC-22③（20261109）：离线发生时播放态自动转停止（经登记模块既有写入口，与手动停止同口径；状态响应 effect、非定时器）
  useEffect(() => {
    if (deviceOffline) {
      stopSleep();
    }
  }, [deviceOffline]);

  // AC-27（20261110_sleep-playback-controls）：语义请求失败 → 快照回滚分区 + 屏内一行提示
  // （sleep.error.requestFailed；离线提示优先，两者不同时出现）。仅最近一次点击的请求
  // 结果决定提示（序号最新者胜，防早前在途请求晚到回写）。
  const [requestFailed, setRequestFailed] = useState(false);
  const dispatchSeq = useRef(0);
  const runSleepAction = useCallback(
    (mutate: () => void, action: () => Promise<MoeCatResponse>) => {
      const snapshot = snapshotSleep();
      mutate(); // 乐观本地写入（登记模块唯一写入口）
      const seq = ++dispatchSeq.current;
      // dispatchSleepAction 契约永不 reject（内部已兜底通道异常），.then 内只更新提示
      dispatchSleepAction(snapshot, action).then((failed) => {
        if (seq === dispatchSeq.current) {
          setRequestFailed(failed);
        }
      });
    },
    [],
  );

  // 交互 = 常规点击事件处理器：快照 → 分区写入（登记模块唯一写入口）→ 同一点击触发语义请求，
  // 失败态由 dispatchSleepAction 回滚并以屏内提示呈现（AC-27；不弹窗、不阻塞后续点击）
  const onPickTimer = useCallback(
    (minutes: number) => {
      runSleepAction(() => setSleepTimer(minutes), () => requestSleepTimer(minutes));
    },
    [runSleepAction],
  );
  // AC-22④：明确离线时白噪音仅切选中噪音（登记模块降级写入口），不置播放态、不发请求；在线路径不变
  // 20261202_sleep-ui-merge-scene：主题卡随 UI 合并删除——白噪音档即场景档（噪音+主题单维度），
  // 主题下发由服务端既有链路自动完成（播放中重发起播随调下发主题包、未播放记录绑定起播时随调下发）
  const onPickNoise = useCallback(
    (noise: SleepNoiseId) => {
      if (deviceOffline) {
        selectSleepNoise(noise);
        return;
      }
      runSleepAction(() => setSleepNoise(noise), () => requestSleepNoise(noise));
    },
    [deviceOffline, runSleepAction],
  );
  // AC-22②：明确离线时播放/暂停与停止钮禁用（按钮已 disabled，此处 no-op 双保险——请求不发出）
  const onTogglePlay = useCallback(() => {
    if (deviceOffline) {
      return;
    }
    const next = !sleep.playing;
    runSleepAction(() => toggleSleepPlaying(), () => requestSleepPlay(next));
  }, [sleep.playing, deviceOffline, runSleepAction]);
  const onStop = useCallback(() => {
    if (deviceOffline) {
      return;
    }
    runSleepAction(() => stopSleep(), () => requestSleepStop());
  }, [deviceOffline, runSleepAction]);

  return (
    <View style={styles.container}>
      <ScrollView contentContainerStyle={[styles.content, { paddingTop: insets.top }]}>
        <SleepHeader />
        <View style={styles.zones}>
          <SleepNowPlayingBar
            noise={sleep.noise}
            minutes={sleep.minutes}
            remain={sleep.remain}
            playing={sleep.playing}
            onToggle={onTogglePlay}
            onStop={onStop}
            controlsDisabled={deviceOffline}
          />
          {deviceOffline ? (
            <Text style={styles.offlineHint} testID="sleep-offline-hint">
              {t('sleep.now.offlineHint')}
            </Text>
          ) : requestFailed ? (
            // AC-27：语义请求失败一行常驻式提示（非弹窗；离线提示优先，二者不同时出现）
            <Text style={styles.requestFailedHint} testID="sleep-error-hint">
              {t('sleep.error.requestFailed')}
            </Text>
          ) : null}
          <SleepTimerCard minutes={sleep.minutes} onPick={onPickTimer} />
          <SleepNoiseCard noise={sleep.noise} onPick={onPickNoise} />
        </View>
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  container: { flex: 1, backgroundColor: tokens.bg },
  content: {
    paddingBottom: 100, // 让出底部悬浮 Tab 条
  },
  zones: {
    paddingHorizontal: tokens.space.md,
    paddingTop: tokens.space.md,
    gap: tokens.space.md,
  },
  offlineHint: {
    color: tokens.warn,
    fontSize: tokens.fontSize.caption,
    fontWeight: '500',
  },
  requestFailedHint: {
    color: tokens.err,
    fontSize: tokens.fontSize.caption,
    fontWeight: '500',
  },
});

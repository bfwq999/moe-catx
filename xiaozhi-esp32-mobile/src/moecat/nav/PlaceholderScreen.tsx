/**
 * 占位骨架（ui.md §1.3 / §8 MC-1，owner 20261110_moecat-header 改写）：未交付屏的统一占位——
 * 深底 + 归属需求 + 设备摘要。屏名与返回控件由框架统一外壳承接（套外壳屏经 ScreenShell 呈现
 * 标题与返回，AC-50/53：占位屏不再自绘标题栏或返回控件）；真实内容由归属需求替换（注册表换行即可）。
 * 页面零帧/通道字面量、零色值字面量（AC-12/AC-36）；读值只经 useStore（INV-3）。
 */
import React, { useCallback, useSyncExternalStore } from 'react';
import { StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useStoreApi } from '../store/MoeCatStoreProvider';

interface DeviceSummary {
  model?: string;
  battery?: number;
  online?: boolean;
}

const EMPTY_SUMMARY: DeviceSummary = {};

function deviceSummaryText(summary: DeviceSummary | null | undefined): string {
  if (!summary || Object.keys(summary).length === 0) {
    return '未连接';
  }
  const parts: string[] = [];
  if (summary.model) parts.push(String(summary.model));
  if (typeof summary.battery === 'number') parts.push(`电量 ${summary.battery}%`);
  if (typeof summary.online === 'boolean') parts.push(summary.online ? '在线' : '离线');
  return parts.length > 0 ? parts.join(' · ') : '未连接';
}

/**
 * 设备摘要读取（容忍零登记态，AC-31）：device 分区由通信层装配注册；
 * 分区未注册（如纯渲染测试/零登记启动）时按空摘要呈现「未连接」，不抛错、不白屏。
 */
function useDeviceSummary(): DeviceSummary {
  const storeApi = useStoreApi();
  const subscribe = useCallback(
    (onStoreChange: () => void) => {
      try {
        return storeApi.subscribe('device', onStoreChange);
      } catch {
        return () => {};
      }
    },
    [storeApi],
  );
  const getSnapshot = useCallback(() => {
    try {
      return (storeApi.read('device') as DeviceSummary) ?? EMPTY_SUMMARY;
    } catch {
      return EMPTY_SUMMARY;
    }
  }, [storeApi]);
  return useSyncExternalStore(subscribe, getSnapshot, getSnapshot);
}

export interface PlaceholderScreenProps {
  owner: string;
}

export function PlaceholderScreen({ owner }: PlaceholderScreenProps): React.ReactElement {
  // 设备摘要：状态中心设备分区（未收到推送时取初始值「未连接」，AC-20/AC-21/AC-31）
  const device = useDeviceSummary();
  return (
    <View style={styles.container}>
      <View style={styles.body}>
        <Text style={styles.owner}>该页面由 {owner} 交付</Text>
        <Text style={styles.summary}>设备摘要：{deviceSummaryText(device as DeviceSummary)}</Text>
      </View>
    </View>
  );
}

const styles = StyleSheet.create({
  container: { flex: 1, backgroundColor: tokens.bg, paddingTop: tokens.space.lg },
  body: { flex: 1, alignItems: 'center', justifyContent: 'center', gap: tokens.space.sm },
  owner: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  summary: { color: tokens.hint, fontSize: tokens.fontSize.caption },
});

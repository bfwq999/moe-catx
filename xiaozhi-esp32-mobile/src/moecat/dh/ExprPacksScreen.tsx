/**
 * 主题包列表页 ExprPacks（20261106_dh-expr-pack-ui · F-16 / mobile-ui.md §2 / AC-86）。
 * 首页「表情库」入口卡导航到达；卡片竖向列表，项数 == 服务端清单条数（动态、不预设）；
 * 每项：封面（cover_url）+ 名称 + 状态角标（status 三态映射文案）+（会员专属）会员标记
 * +（下载中）进度；点击卡片 → Expr 明细页（携带包 id），纯导航零请求（AC-18 同款）。
 * 强制口径：零色值字面量（tokens）、零文案字面量（t()）、零主题/表情 ID 字面量（AC-91）、
 * 网络只经统一请求封装（api.ts → comm.request，AC-36）、请求失败不影响其它屏（就地提示）。
 */
import React, { useCallback, useEffect, useState } from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { navigateTo } from '../nav/index';
import { listThemePacks } from './api';
import type { XiaozhiThemeItem, XiaozhiThemeStatus } from './types';

/** status → 状态角标文案键（三态映射单点；未知值不映射——零预设口径的防御位） */
function statusTextKey(status: XiaozhiThemeStatus): 'dh.status.factory' | 'dh.status.free' | 'dh.status.coming_soon' | null {
  if (status === 'factory') return 'dh.status.factory';
  if (status === 'free') return 'dh.status.free';
  if (status === 'coming_soon') return 'dh.status.coming_soon';
  return null;
}

function PackCard({ item }: { item: XiaozhiThemeItem }): React.ReactElement {
  const t = useText();
  const statusKey = statusTextKey(item.status);
  return (
    <Pressable
      style={styles.card}
      accessibilityLabel={`expr-pack-${item.id}`}
      testID={`expr-pack-${item.id}`}
      onPress={() => navigateTo('Expr', { packId: item.id })}
    >
      {item.cover_url ? (
        <Image source={{ uri: item.cover_url }} style={styles.cover} />
      ) : (
        <View style={[styles.cover, styles.coverPlaceholder]} />
      )}
      <View style={styles.info}>
        <View style={styles.titleRow}>
          <Text style={styles.name} numberOfLines={1}>
            {item.name}
          </Text>
          {item.is_default ? <View style={styles.defaultDot} /> : null}
        </View>
        <View style={styles.badgeRow}>
          {statusKey ? <Text style={styles.badge}>{t(statusKey)}</Text> : null}
          {item.member_only ? <Text style={[styles.badge, styles.memberBadge]}>{t('dh.member.badge')}</Text> : null}
        </View>
        {item.download_progress != null ? (
          <View style={styles.progressRow}>
            <View style={styles.progressTrack}>
              <View style={[styles.progressFill, { width: `${Math.max(0, Math.min(100, item.download_progress))}%` }]} />
            </View>
            <Text style={styles.progressText}>
              {t('dh.progress.downloading', { progress: Math.max(0, Math.min(100, item.download_progress)) })}
            </Text>
          </View>
        ) : null}
      </View>
    </Pressable>
  );
}

export function ExprPacksScreen(): React.ReactElement {
  const t = useText();
  const [packs, setPacks] = useState<XiaozhiThemeItem[] | null>(null);
  const [loadFailed, setLoadFailed] = useState(false);

  const refresh = useCallback(async (): Promise<void> => {
    const res = await listThemePacks();
    if (res.ok) {
      setPacks(res.packs);
      setLoadFailed(false);
    } else {
      // 请求失败就地提示，不影响其它屏（mobile-ui §5 独立性）
      setLoadFailed(true);
    }
  }, []);

  useEffect(() => {
    void refresh();
  }, [refresh]);

  return (
    <View style={styles.screen}>
      <Text style={styles.screenTitle}>{t('dh.packs.title')}</Text>
      {loadFailed ? <Text style={styles.error}>{t('dh.packs.load_failed')}</Text> : null}
      <ScrollView contentContainerStyle={styles.list}>
        {packs === null ? null : packs.length === 0 ? (
          <Text style={styles.empty}>{t('dh.packs.empty')}</Text>
        ) : (
          // 渲染项数 == 服务端清单条数（动态；集合零预设，AC-86）
          packs.map((item) => <PackCard key={item.id} item={item} />)
        )}
      </ScrollView>
    </View>
  );
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg, paddingHorizontal: tokens.space.lg, paddingTop: tokens.space.xl },
  screenTitle: { color: tokens.text, fontSize: tokens.fontSize.title, marginBottom: tokens.space.md },
  list: { gap: tokens.space.md, paddingBottom: tokens.space.xl },
  card: {
    flexDirection: 'row',
    gap: tokens.space.md,
    backgroundColor: tokens.card,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.lg,
    padding: tokens.space.md,
    alignItems: 'center',
  },
  cover: { width: 72, height: 72, borderRadius: tokens.radius.md, backgroundColor: tokens.panel },
  coverPlaceholder: { borderColor: tokens.line, borderWidth: 1 },
  info: { flex: 1, gap: tokens.space.xs },
  titleRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.xs },
  name: { color: tokens.text, fontSize: tokens.fontSize.body, flexShrink: 1 },
  defaultDot: { width: 8, height: 8, borderRadius: 4, backgroundColor: tokens.ok },
  badgeRow: { flexDirection: 'row', gap: tokens.space.sm },
  badge: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  memberBadge: { color: tokens.warn },
  progressRow: { flexDirection: 'row', alignItems: 'center', gap: tokens.space.sm },
  progressTrack: {
    flex: 1,
    height: 4,
    borderRadius: 2,
    backgroundColor: tokens.panel,
    overflow: 'hidden',
  },
  progressFill: { height: 4, backgroundColor: tokens.accent },
  progressText: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  empty: { color: tokens.subText, fontSize: tokens.fontSize.body, textAlign: 'center', marginTop: tokens.space.xl },
  error: { color: tokens.err, fontSize: tokens.fontSize.caption, marginBottom: tokens.space.sm },
});

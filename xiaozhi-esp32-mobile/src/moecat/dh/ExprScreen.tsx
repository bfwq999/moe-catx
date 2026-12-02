/**
 * 主题包明细页 Expr（20261106_dh-expr-pack-ui · F-16 / mobile-ui.md §3 / AC-87~90）。
 * 按 ExprPacks 卡片导航进入（params.packId），各包同构；表情网格 == 该包 expressions 长度，
 * 每项：静态缩略图（icon_url，打包工具链生成的预览图）+ 显示名（name）。
 * 试看：点表情 → 单表情播放下发（不切包、不持久化，AC-88）；应用整套：update/<id>（AC-89），
 * ok 后进入轮询刷新 download_progress、完成/失败退出；coming_soon 应用禁用 + 零下发（AC-90）；
 * factory 无「卸载」入口（本页不渲染任何卸载控件，AC-90）。配色统一机制层令牌（CHK-4）。
 */
import React, { useCallback, useEffect, useRef, useState } from 'react';
import { Image, Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { useRoute, type RouteProp } from '@react-navigation/native';
import { tokens } from '../theme/tokens';
import { useText } from '../i18n/index';
import { listThemePacks, applyThemePack, previewExpression } from './api';
import type { XiaozhiThemeItem } from './types';

/** 轮询间隔/上限（§5 行为约定：应用后轮询 list 刷 download_progress，完成/失败退出） */
const POLL_INTERVAL_MS = 2000;
const POLL_MAX_MS = 90000;

/** 路由参数（ExprPacks 卡片导航携带包 id；各包同构页） */
interface ExprRouteParams {
  packId?: string;
}

export function ExprScreen(): React.ReactElement {
  const t = useText();
  const route = useRoute<RouteProp<Record<string, ExprRouteParams | undefined>, string>>();
  const packId = route.params?.packId ?? '';
  const [pack, setPack] = useState<XiaozhiThemeItem | null>(null);
  const [loadFailed, setLoadFailed] = useState(false);
  const [busy, setBusy] = useState(false);
  const [statusText, setStatusText] = useState<string | null>(null);
  const pollRef = useRef<ReturnType<typeof setInterval> | null>(null);
  const pollDeadlineRef = useRef(0);
  const sawProgressRef = useRef(false);

  const stopPolling = useCallback((): void => {
    if (pollRef.current !== null) {
      clearInterval(pollRef.current);
      pollRef.current = null;
    }
  }, []);

  const refresh = useCallback(async (): Promise<void> => {
    const res = await listThemePacks();
    if (!res.ok) {
      setLoadFailed(true);
      return;
    }
    setLoadFailed(false);
    const found = res.packs.find((it) => it.id === packId) ?? null;
    setPack(found);
    // 轮询退出判定：观察到进度后回到 null（终态清空）或到达 100 → 停
    const progress = found?.download_progress;
    if (progress != null) {
      sawProgressRef.current = true;
      if (progress >= 100) stopPolling();
    } else if (sawProgressRef.current) {
      stopPolling();
    }
  }, [packId, stopPolling]);

  useEffect(() => {
    void refresh();
    return stopPolling;
  }, [refresh, stopPolling]);

  const startPolling = useCallback((): void => {
    stopPolling();
    sawProgressRef.current = false;
    pollDeadlineRef.current = Date.now() + POLL_MAX_MS;
    pollRef.current = setInterval(() => {
      if (Date.now() > pollDeadlineRef.current) {
        stopPolling();
        return;
      }
      void refresh();
    }, POLL_INTERVAL_MS);
  }, [refresh, stopPolling]);

  const onPreview = useCallback(
    async (exprId: string): Promise<void> => {
      if (!pack || busy) return;
      const res = await previewExpression(pack.id, exprId);
      setStatusText(res.ok ? null : res.message ?? null);
      if (!res.ok) setStatusText(res.message ?? t('dh.expr.preview_failed'));
    },
    [pack, busy, t],
  );

  const onApply = useCallback(async (): Promise<void> => {
    if (!pack || busy) return;
    // coming_soon：应用禁用语义由渲染层承担（按钮 disabled + 零下发，AC-90）
    if (pack.status === 'coming_soon') return;
    setBusy(true);
    setStatusText(null);
    try {
      const res = await applyThemePack(pack.id);
      if (res.ok) {
        setStatusText(t('dh.expr.apply_done'));
        startPolling(); // 应用后进入「下载中」态：轮询刷新进度（AC-89/AC-93 消费侧）
      } else {
        setStatusText(res.message ?? null); // 失败码/文案透出（服务端语义，AC-89）
      }
    } finally {
      setBusy(false);
    }
  }, [pack, busy, t, startPolling]);

  const comingSoon = pack?.status === 'coming_soon';
  const progress = pack?.download_progress;

  return (
    <ScrollView style={styles.screen} contentContainerStyle={styles.content}>
      {loadFailed ? <Text style={styles.error}>{t('dh.packs.load_failed')}</Text> : null}
      {pack === null ? null : (
        <>
          <View style={styles.header}>
            {pack.cover_url ? (
              <Image source={{ uri: pack.cover_url }} style={styles.cover} />
            ) : (
              <View style={[styles.cover, styles.coverPlaceholder]} />
            )}
            <View style={styles.headerInfo}>
              <Text style={styles.name}>{pack.name}</Text>
              {progress != null ? (
                <Text style={styles.progress}>
                  {t('dh.progress.downloading', { progress: Math.max(0, Math.min(100, progress)) })}
                </Text>
              ) : null}
            </View>
          </View>

          {/* 表情网格：数量 == 该包 expressions 声明长度（AC-87）；ID/名/图同源清单（AC-91） */}
          <View style={styles.grid}>
            {pack.expressions.map((expr) => (
              <Pressable
                key={expr.id}
                style={styles.cell}
                accessibilityLabel={`expr-${expr.id}`}
                testID={`expr-${expr.id}`}
                onPress={() => {
                  void onPreview(expr.id);
                }}
              >
                {expressionIcon(expr) ? (
                  <Image source={{ uri: expressionIcon(expr) ?? undefined }} style={styles.thumb} />
                ) : (
                  <View style={[styles.thumb, styles.coverPlaceholder]} />
                )}
                <Text style={styles.exprName} numberOfLines={1}>
                  {expr.name}
                </Text>
               {/*  <Text style={styles.previewHint}>{t('dh.expr.preview')}</Text> */}
              </Pressable>
            ))}
          </View>

          {/* 应用整套（AC-89）；coming_soon 禁用 + 提示 + 零下发（AC-90）；factory 无卸载入口 */}
          <Pressable
            style={[styles.applyBtn, (comingSoon || busy) && styles.applyBtnDisabled]}
            accessibilityLabel="expr-apply"
            testID="expr-apply"
            disabled={comingSoon || busy}
            onPress={() => {
              void onApply();
            }}
          >
            <Text style={styles.applyText}>{busy ? t('dh.expr.applying') : t('dh.expr.apply')}</Text>
          </Pressable>
          {comingSoon ? <Text style={styles.comingSoonHint}>{t('dh.status.coming_soon')}</Text> : null}
          {statusText ? <Text style={styles.statusText}>{statusText}</Text> : null}
        </>
      )}
    </ScrollView>
  );
}

/** 表情缩略图 URL（服务端拼好的 icon_url；缺登记 → null 占位） */
function expressionIcon(expr: { icon_url?: string }): string | null {
  return expr.icon_url || null;
}

const styles = StyleSheet.create({
  screen: { flex: 1, backgroundColor: tokens.bg },
  content: { padding: tokens.space.lg, gap: tokens.space.lg },
  header: { flexDirection: 'row', gap: tokens.space.md, alignItems: 'center' },
  cover: { width: 88, height: 88, borderRadius: tokens.radius.lg, backgroundColor: tokens.panel },
  coverPlaceholder: { borderColor: tokens.line, borderWidth: 1 },
  headerInfo: { flex: 1, gap: tokens.space.xs },
  name: { color: tokens.text, fontSize: tokens.fontSize.title },
  progress: { color: tokens.accent, fontSize: tokens.fontSize.caption },
  grid: { flexDirection: 'row', flexWrap: 'wrap', gap: tokens.space.md },
  cell: {
    width: 96,
    alignItems: 'center',
    gap: tokens.space.xs,
    backgroundColor: tokens.card,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.md,
    padding: tokens.space.sm,
  },
  thumb: { width: 64, height: 64, borderRadius: tokens.radius.sm, backgroundColor: tokens.panel },
  exprName: { color: tokens.text, fontSize: tokens.fontSize.caption, maxWidth: 80 },
  previewHint: { color: tokens.hint, fontSize: tokens.fontSize.caption },
  applyBtn: {
    alignItems: 'center',
    backgroundColor: tokens.accent,
    borderRadius: tokens.radius.pill,
    paddingVertical: tokens.space.md,
  },
  applyBtnDisabled: { opacity: 0.4 },
  applyText: { color: tokens.bg, fontSize: tokens.fontSize.body },
  comingSoonHint: { color: tokens.warn, fontSize: tokens.fontSize.caption, textAlign: 'center' },
  statusText: { color: tokens.subText, fontSize: tokens.fontSize.caption, textAlign: 'center' },
  error: { color: tokens.err, fontSize: tokens.fontSize.caption },
});

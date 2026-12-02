/**
 * 角色选择屏（20261115_xiaozhi-role · mobile-ui §1，F-19 / AC-109~AC-110；
 * 20261117_device-switch-page 交互改版：逐角色卡行尾「选择」按钮，底部确认/跳过按钮废止）。
 * 挂载 → `listRoles()` → 渲染清单（已绑定角色卡角标回显）→ 按压某卡「选择」按钮 →
 * 按进入模式落选——`edit` / `register` 为暂存模式：仅写角色草稿分区（`setRoleDraft`）
 * 并 `goBack()` 返回入口屏，**屏内零绑定请求**（绑定调用收敛在 moecat-device 注册提交链 /
 * 编辑保存链）；〔20261119_inline-edit〕`detail` 为即选即绑模式：屏内恰一次 `bindRole` →
 * 成功写 role 镜像 + 刷新 devices 镜像 + 返回详情屏；失败停留本屏就地提示
 * `role.select.bind_fail`（AC-35）。
 * 取消路径 = 外壳返回键（goBack），无独立「暂不选择」按钮。
 * 顶部栏由框架统一外壳承接（titleKey `role.select.title`），屏内不自绘标题/返回。
 * 零色值字面量（tokens）、零文案字面量（t()）、上行只经 role/api.ts（INV-1，本屏仅清单接口）
 * 与 device/api.ts（detail 模式镜像刷新）。
 */
import React, { useCallback, useEffect, useState } from 'react';
import { Pressable, ScrollView, StyleSheet, Text, View } from 'react-native';
import { tokens } from '../../theme/tokens';
import { useText } from '../../i18n/index';
import type { MoeCatTextKey } from '../../i18n/schema';
import { goBack, navigateTo } from '../../nav/index';
import { bindRole, listRoles, type RoleRecord } from './api';
import { getCurrentRoleId, getRoleDraft, setCurrentRole, setRoleDraft } from './store';
import { syncDevicesFromServer } from '../../device/store';

/** 导航 params 形状（navigateToRoleSelect(deviceId, mode?)）。
 *  〔20261117〕mode 收敛 'edit' | 'register' 两种暂存模式（bind 模式已移除）；
 *  〔20261119_inline-edit〕新增 'detail' 即选即绑模式（详情屏角色行编辑图标进入）；
 *  〔20261122〕新增 origin：跨主入口来源栈声明（'ai' = AI 页签角色卡进入，
 *  绑定成功后切回 AI 主入口，规避「弹回我的根屏」中转）。 */
export interface RoleSelectParams {
  deviceId: string;
  /** 'edit'（缺省）= 编辑设备页角色行：选中仅暂存草稿、返回编辑页，点「保存」才落库；
   *  'register' = 注册表单角色行：选中仅暂存草稿、返回注册屏，随注册提交链落库；
   *  'detail'（20261119）= 详情屏行级编辑：选中即屏内绑定落库、成功返回详情屏。 */
  mode?: 'edit' | 'register' | 'detail';
  /** 跨主入口来源栈（20261122）：缺省 'me'（同栈入口无感）；'ai' = 绑定成功后切回 AI 主入口 */
  origin?: 'ai' | 'me';
}

interface RoleSelectScreenProps {
  route?: { params?: Partial<RoleSelectParams> };
}

export function RoleSelectScreen({ route }: RoleSelectScreenProps): React.ReactElement {
  const t = useText();
  // 绑定目标只来自导航 params（同 EditorScreen 口径：读 params，不由父屏直喂 props）
  const params = (route?.params as Partial<RoleSelectParams> | undefined) ?? {};
  const deviceId = params.deviceId ?? '';
  // mode：'edit'/'register' 暂存语义（屏内零请求）；'detail' 即选即绑（屏内 bindRole）
  const mode = params.mode ?? 'edit';
  // 跨主入口来源栈（20261122）：'ai' = 从 AI 页签进入，绑定成功后切回 AI 主入口
  const origin = params.origin ?? 'me';

  const [roles, setRoles] = useState<RoleRecord[] | null>(null);
  const [loading, setLoading] = useState(true);
  // 当前已绑定角色（角标回显）：草稿优先（从入口屏往返时草稿即最新意图），否则读镜像真相
  const [boundId, setBoundId] = useState<number | null>(null);
  // 〔20261119_inline-edit〕detail 即选即绑：请求进行态 + 失败就地提示（AC-35）
  const [binding, setBinding] = useState(false);
  const [bindError, setBindError] = useState<string | null>(null);

  const loadRoles = useCallback(async (): Promise<void> => {
    setLoading(true);
    try {
      const result = await listRoles();
      if (result.ok && result.data) {
        setRoles(result.data.roles);
        // 角标回填：优先读编辑/注册暂存草稿（含 null=未设置），否则读镜像真相
        const draft = getRoleDraft(deviceId);
        setBoundId(draft !== undefined ? draft : getCurrentRoleId(deviceId));
      } else {
        // 拉取失败按空态呈现（§1 空态口径：服务端异常 → 居中 empty；返回走外壳返回键）
        setRoles([]);
      }
    } finally {
      setLoading(false);
    }
  }, [deviceId]);

  useEffect(() => {
    void loadRoles();
  }, [loadRoles]);

  /** 逐项「选择」（20261117 改版）：暂存模式——写角色草稿分区并返回入口屏；零绑定请求。
   *  草稿键存在即「有草稿」，由入口屏（注册提交链 / 编辑保存链）统一落库。
   *  〔20261119_inline-edit〕detail 即选即绑：屏内恰一次 bindRole → 成功写 role 镜像 +
   *  刷新 devices 镜像（roleId 服务端真相）+ goBack 返回详情屏；失败停留本屏就地提示。 */
  const onPick = (roleId: number): void => {
    if (mode === 'detail') {
      // detail 即选即绑必须有真实设备 id，空 id 无法发起绑定（正常入口不会发生）
      if (!deviceId) return;
      void onPickBind(roleId);
      return;
    }
    // edit/register 暂存模式：允许空串设备 id（注册屏「先选角色后输 ID」的空串键起点），
    // 草稿以空串键暂存，注册屏 onChangeDeviceId 在填 ID 时随迁重键
    setRoleDraft(deviceId, roleId);
    goBack();
  };

  // detail 即选即绑链（AC-35）：bindRole → setCurrentRole（role 镜像）→ syncDevicesFromServer
  // （devices 镜像 roleId 服务端真相）→ goBack；失败置 bindError 停留本屏、镜像不变。
  // 〔20261122〕跨主入口来源（origin='ai'）：goBack 先弹掉 me 栈上的压栈层（防残留），
  // 再切回 AI 主入口——AC-106 冻结口径 goBack 弹回乙栈根屏 Me，AI 入口不经「我的」中转
  const onPickBind = async (roleId: number): Promise<void> => {
    if (binding) return;
    setBinding(true);
    setBindError(null);
    try {
      const result = await bindRole(deviceId, roleId);
      if (!result.ok) {
        setBindError(t('role.select.bind_fail', { msg: result.message ?? '' }));
        return;
      }
      setCurrentRole(deviceId, roleId);
      await syncDevicesFromServer();
      goBack();
      if (origin === 'ai') {
        navigateTo('AI');
      }
    } finally {
      setBinding(false);
    }
  };

  if (loading) {
    return (
      <View style={styles.screen} testID="role-select-screen">
        <Text style={styles.centerText} testID="role-select-loading">
          {t('role.select.loading')}
        </Text>
      </View>
    );
  }

  return (
    <ScrollView
      style={styles.screenScroll}
      contentContainerStyle={styles.screen}
      testID="role-select-screen"
    >
      {(roles?.length ?? 0) === 0 ? (
        <Text style={styles.centerText} testID="role-select-empty">
          {t('role.select.empty')}
        </Text>
      ) : (
        <>
        {bindError ? (
          <Text style={styles.bindError} testID="role-select-bind-error">
            {bindError}
          </Text>
        ) : null}
        <View style={styles.cardList}>
          {roles!.map((role) => {
            const bound = role.id === boundId;
            return (
              <View
                key={role.id}
                style={[styles.card, bound && styles.cardBound]}
                testID={`role-select-card-${role.id}`}
                accessibilityLabel={role.name}
              >
                <View style={styles.cardBody}>
                  <View style={styles.cardHead}>
                    <Text style={styles.cardName}>{role.name}</Text>
                    {bound ? (
                      <Text style={styles.currentBadge} testID={`role-select-current-${role.id}`}>
                        {t('role.select.current')}
                      </Text>
                    ) : null}
                  </View>
                  <Text style={styles.cardMeta}>
                    {t(`role.gender.${role.gender}` as MoeCatTextKey)}
                    {' · '}
                    {t(`role.age.${role.age_tier}` as MoeCatTextKey)}
                  </Text>
                  {role.personality_tags.length > 0 ? (
                    <View style={styles.tagRow}>
                      {role.personality_tags.map((tag) => (
                        <View key={tag} style={styles.tagPill}>
                          <Text style={styles.tagText}>{tag}</Text>
                        </View>
                      ))}
                    </View>
                  ) : null}
                  {role.persona_note ? (
                    <Text style={styles.cardNote} numberOfLines={2}>
                      {role.persona_note}
                    </Text>
                  ) : null}
                </View>
                {/* 逐项「选择」按钮（20261117 改版）：卡行尾一枚，暂存模式按压即暂存落选并返回；
                    detail 即选即绑模式按压即 bindRole（请求期间禁用，AC-35） */}
                <Pressable
                  style={[styles.pickButton, binding && styles.pickButtonDisabled]}
                  onPress={() => onPick(role.id)}
                  disabled={binding}
                  testID={`role-select-pick-${role.id}`}
                  accessibilityRole="button"
                  accessibilityLabel={`${t('role.select.pick')} ${role.name}`}
                >
                  <Text style={styles.pickText}>{t('role.select.pick')}</Text>
                </Pressable>
              </View>
            );
          })}
        </View>
        </>
      )}
    </ScrollView>
  );
}

const styles = StyleSheet.create({
  screenScroll: { flex: 1, backgroundColor: tokens.bg },
  screen: { flexGrow: 1, paddingHorizontal: tokens.space.lg, paddingTop: tokens.space.xl, paddingBottom: tokens.space.xl, gap: tokens.space.md },
  centerText: {
    color: tokens.subText,
    fontSize: tokens.fontSize.body,
    textAlign: 'center',
    marginTop: tokens.space.xl,
  },
  cardList: { gap: tokens.space.md },
  card: {
    flexDirection: 'row',
    alignItems: 'center',
    backgroundColor: tokens.card,
    borderColor: tokens.line,
    borderWidth: 1,
    borderRadius: tokens.radius.lg,
    padding: tokens.space.lg,
    gap: tokens.space.md,
  },
  cardBound: { borderColor: tokens.accent },
  cardBody: { flex: 1, gap: tokens.space.xs },
  cardHead: { flexDirection: 'row', alignItems: 'center', justifyContent: 'space-between' },
  cardName: { color: tokens.text, fontSize: tokens.fontSize.title, fontWeight: '700' },
  currentBadge: { color: tokens.accent, fontSize: tokens.fontSize.caption },
  cardMeta: { color: tokens.subText, fontSize: tokens.fontSize.caption },
  tagRow: { flexDirection: 'row', flexWrap: 'wrap', gap: tokens.space.xs, marginTop: tokens.space.xs },
  tagPill: {
    backgroundColor: tokens.panel,
    borderRadius: tokens.radius.pill,
    paddingHorizontal: tokens.space.md,
    paddingVertical: 4,
  },
  tagText: { color: tokens.accent, fontSize: tokens.fontSize.caption },
  cardNote: { color: tokens.hint, fontSize: tokens.fontSize.caption, marginTop: tokens.space.xs },
  pickButton: {
    borderRadius: tokens.radius.md,
    backgroundColor: tokens.accent,
    paddingHorizontal: tokens.space.md,
    paddingVertical: tokens.space.sm,
    alignItems: 'center',
  },
  pickButtonDisabled: { opacity: 0.5 }, // detail 即选即绑请求进行态（防重复提交）
  bindError: { color: tokens.err, fontSize: tokens.fontSize.caption }, // 即选即绑失败就地提示（AC-35）
  pickText: { color: tokens.text, fontSize: tokens.fontSize.caption, fontWeight: '700' },
});

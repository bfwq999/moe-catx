/**
 * 导航注册表（data-model.md §7 单点真源，28 项；api.md API-4；20261106_dh-expr-pack-ui 增 ExprPacks 行，
 * 20261107_device_manage 增 DeviceRegister/DeviceDetail 行，20261102_moecat-remind 第 2 轮 UI-CHA-02 增 RemindEditor 行，
 * 20261114_device-timezone 增 Timezone 行，20261115_xiaozhi-role 增 RoleSelect 行；
 * 20261107_moecat-sleep 曾增 SleepTheme 行、随 20261117_sleep-converge-real 删除回退）。
 * 新增一屏 = ① 本表追加一行 ② 页面自身文件（SC-1 注册点 ≤2）；不得改通信层或令牌表。
 * component = null → 渲染占位骨架（PlaceholderScreen），由归属需求交付时替换。
 * `Login` 为守卫界面：tab=null 不入任何栈，由 LaunchGate 在导航容器外渲染（AC-29）。
 * `RemindEditor`（UI-CHA-03）：header:'none' 不套外壳——标题按 params kind 动态、外壳静态
 * titleKey 无法表达；屏内自绘返回与动态标题（同批唯一自绘头部屏），避免外壳叠加双返回。
 */
import type { ComponentType } from 'react';
import type { MoeCatTextKey } from '../i18n/schema';
import { PlaceholderMain } from '../screens/PlaceholderMain';
import { HomeScreen } from '../home/HomeScreen'; // 20261102_moecat-home：Main 屏接线（Offline 行保持占位）
import { LangScreen } from '../me/LangScreen'; // 20261102_moecat-me：语言切换入口
// 20261106_dh-expr-pack-ui：主题包预览/选择接线（直引屏文件——经 dh 桶文件会在
// 「registry ↔ dh ↔ nav」循环里于模块求值期取到未初始化绑定；HomeScreen 同款直引口径）
import { ExprPacksScreen } from '../dh/ExprPacksScreen';
import { ExprScreen } from '../dh/ExprScreen';
import { SleepScreen } from '../sleep/SleepScreen'; // 20261102_moecat-sleep：Sleep 屏接线
import { AIScreen } from '../ai/AIScreen'; // 20261102_moecat-ai：AI 屏接线（直引屏文件，同 SleepScreen 口径）
import { RemindScreen } from '../remind/RemindScreen'; // 20261102_moecat-remind：提醒设置屏接线（直引屏文件，同 AIScreen 口径）
import { EditorScreen } from '../remind/EditorScreen'; // 20261102_moecat-remind 第 2 轮 UI-CHA-02：编辑器导航子屏（直引屏文件，同上口径）
import { MeScreen } from '../me/MeScreen'; // 20261107_device_manage：我的主屏（含设备入口）
import { TimezoneScreen } from '../me/TimezoneScreen'; // 20261114_device-timezone：时区设置屏接线（直引屏文件，同 LangScreen 口径）
import { PrivacyScreen } from '../me/PrivacyScreen'; // 20261102_moecat-me：隐私与权限屏接线
import { HelpScreen } from '../me/HelpScreen'; // 20261102_moecat-me：帮助与反馈屏接线
import { AboutScreen } from '../me/AboutScreen'; // 20261102_moecat-me：关于我们屏接线
import { DeviceRegisterScreen } from '../device/DeviceRegisterScreen'; // 20261107_device_manage：设备注册屏
// 20261202_ble-provisioning：配网向导四屏接线（直引屏文件，同 HomeScreen 口径避免桶循环）
import { Pair1Screen } from '../pairing/Pair1Screen';
import { Pair2Screen } from '../pairing/Pair2Screen';
import { Pair3Screen } from '../pairing/Pair3Screen';
import { Pair4Screen } from '../pairing/Pair4Screen';
import { DeviceDetailScreen } from '../device/DeviceDetailScreen'; // 20261107_device_manage：设备详情屏
import { RoleSelectScreen } from '../screens/role/RoleSelectScreen'; // 20261115_xiaozhi-role：角色选择屏（直引屏文件，同 AIScreen 口径）
import { WatchScreen } from '../watch/WatchScreen'; // 20261102_moecat-expr-watch：时钟表盘屏接线（替换占位骨架）
import { DeviceSwitchScreen } from '../device/DeviceSwitchScreen'; // 20261117_device-switch-page：设备切换页（列表+开关）
// 〔20261119_inline-edit〕DeviceEditScreen 随 F-8 编辑设备页废止整体移除（路由注销，编辑职责归详情屏行级编辑）

export type MoeCatScreenId =
  | 'Main' | 'Offline' | 'AI' | 'Sleep' | 'Me'
  | 'ExprPacks' | 'Expr' | 'Trigger' | 'Watch'
  | 'Pair1' | 'Pair2' | 'Pair3' | 'Pair4' | 'DeviceInfo'
  | 'DeviceRegister' | 'DeviceDetail' | 'DeviceSwitch' | 'RoleSelect'
  | 'DevMode' | 'Remind' | 'RemindEditor' | 'Lang' | 'Timezone' | 'Privacy' | 'Help' | 'About'
  | 'Consent' | 'Login' | 'PermPrompt';

export type MoeCatTab = 'home' | 'ai' | 'sleep' | 'me';

/** 头部显隐与返回按钮的唯一声明（DEC-20 定稿；none = 不套外壳，20261110_moecat-header） */
export type MoeCatHeaderMode = 'title-back' | 'title-only' | 'none';

export interface MoeCatScreenDef {
  id: MoeCatScreenId;
  /** 头部标题文案键（唯一文案出处在 locales；仅套外壳的 21 屏登记，5 屏 header:'none' 不登记） */
  titleKey?: MoeCatTextKey;
  /** 是否套框架统一外壳（ScreenShell）的唯一声明：title-back = 标题+返回 / title-only = 仅标题 / none = 不套外壳 */
  header: MoeCatHeaderMode;
  kind: 'main' | 'sub';
  /** 归属主入口栈；null = 不注册进任何栈（仅守卫界面 Login） */
  tab: MoeCatTab | null;
  owner: string;
  component: ComponentType<any> | null; // null → 占位骨架
}

/** 26+1 屏逐行对应 data-model.md §7 + 归属需求扩展行（不可改拼写；入边关系在原型页间链接取证档） */
export const MOECAT_SCREENS: readonly MoeCatScreenDef[] = [
  { id: 'Main', header: 'none', kind: 'main', tab: 'home', owner: '20261102_moecat-home', component: HomeScreen },
  { id: 'Offline', titleKey: 'nav.title.Offline', header: 'title-back', kind: 'main', tab: 'home', owner: '20261102_moecat-home', component: PlaceholderMain },
  { id: 'AI', header: 'none', kind: 'main', tab: 'ai', owner: '20261102_moecat-ai', component: AIScreen },
  { id: 'Sleep', header: 'none', kind: 'main', tab: 'sleep', owner: '20261102_moecat-sleep', component: SleepScreen },
  { id: 'Me', header: 'none', kind: 'main', tab: 'me', owner: '20261102_moecat-me', component: MeScreen },
  // 20261106_dh-expr-pack-ui：主题包列表页（新登记行，F-16 双页形态）+ Expr 明细页归属改判接线
  { id: 'ExprPacks', titleKey: 'nav.title.ExprPacks', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261106_dh-expr-pack-ui', component: ExprPacksScreen },
  { id: 'Expr', titleKey: 'nav.title.Expr', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261106_dh-expr-pack-ui', component: ExprScreen },
  { id: 'Trigger', titleKey: 'nav.title.Trigger', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261102_moecat-expr-watch', component: null },
  { id: 'Watch', titleKey: 'nav.title.Watch', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261102_moecat-expr-watch', component: WatchScreen },
  { id: 'Pair1', titleKey: 'nav.title.Pair1', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261202_ble-provisioning', component: Pair1Screen },
  { id: 'Pair2', titleKey: 'nav.title.Pair2', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261202_ble-provisioning', component: Pair2Screen },
  { id: 'Pair3', titleKey: 'nav.title.Pair3', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261202_ble-provisioning', component: Pair3Screen },
  { id: 'Pair4', titleKey: 'nav.title.Pair4', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261202_ble-provisioning', component: Pair4Screen },
  { id: 'DeviceInfo', titleKey: 'nav.title.DeviceInfo', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-pairing', component: null },
  // 20261107_device_manage：设备管理能力（注册 / 详情 / 切换），独立于 pairing 硬件信息页
  { id: 'DeviceRegister', titleKey: 'nav.title.DeviceRegister', header: 'title-back', kind: 'sub', tab: 'me', owner: 'moecat-device', component: DeviceRegisterScreen },
  { id: 'DeviceDetail', titleKey: 'nav.title.DeviceDetail', header: 'title-back', kind: 'sub', tab: 'me', owner: 'moecat-device', component: DeviceDetailScreen },
  // 20261117_device-switch-page：设备切换页（右上角入口进入，全量列表+逐台开关）与编辑设备页（弹层改页面）
  { id: 'DeviceSwitch', titleKey: 'device.switch.title', header: 'title-back', kind: 'sub', tab: 'me', owner: 'moecat-device', component: DeviceSwitchScreen },
  // 〔20261119_inline-edit〕DeviceEdit 注册行随编辑页废止删除（AC-7 断言路由无该节点）
  // 20261115_xiaozhi-role：角色选择子屏（入参 deviceId 必传，绑定目标设备；mobile-ui §4.3.1）
  // 〔20261121_ai-settings-relocate〕tab 归属 me→ai：角色入口统一迁 AI 页签（角色卡 detail
  // 即选即绑），注册屏/详情屏角色入口已随本需求删除——唯一入边在 ai 栈；原 tab:'me' 会使
  // AI 页跨栈压子页到 me 栈，选完角色 goBack 落在「我的」页签（跨主入口返回语义）
  { id: 'RoleSelect', titleKey: 'role.select.title', header: 'title-back', kind: 'sub', tab: 'ai', owner: '20261115_xiaozhi-role', component: RoleSelectScreen },
  { id: 'DevMode', titleKey: 'nav.title.DevMode', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-devmode', component: null },
  { id: 'Remind', titleKey: 'nav.title.Remind', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-remind', component: RemindScreen },
  // UI-CHA-02：闹钟/自定义提醒共用编辑子屏，navigateTo 携 params {kind, id?} 逐跳（UI-C2/UI-C3）
  { id: 'RemindEditor', header: 'none', kind: 'sub', tab: 'me', owner: '20261102_moecat-remind', component: EditorScreen },
  { id: 'Lang', titleKey: 'nav.title.Lang', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-me', component: LangScreen },
  // 20261114_device-timezone：时区设置子屏（入边 Me「设备与个性化」分组行，F-7/AC-13）
  { id: 'Timezone', titleKey: 'tz.title', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261114_device-timezone', component: TimezoneScreen },
  { id: 'Privacy', titleKey: 'nav.title.Privacy', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-me', component: PrivacyScreen },
  { id: 'Help', titleKey: 'nav.title.Help', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-me', component: HelpScreen },
  { id: 'About', titleKey: 'nav.title.About', header: 'title-back', kind: 'sub', tab: 'me', owner: '20261102_moecat-me', component: AboutScreen },
  { id: 'Consent', titleKey: 'nav.title.Consent', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261102_moecat-onboarding', component: null },
  { id: 'Login', header: 'none', kind: 'sub', tab: null, owner: '20261103_moecat-auth', component: null },
  { id: 'PermPrompt', titleKey: 'nav.title.PermPrompt', header: 'title-back', kind: 'sub', tab: 'home', owner: '20261102_moecat-onboarding', component: null },
];

export function findScreen(id: string): MoeCatScreenDef | undefined {
  return MOECAT_SCREENS.find((screen) => screen.id === id);
}

/** 四个主入口的固定顺序（F-1：不得增删改序） */
export const MAIN_TABS: readonly { tab: MoeCatTab; label: string; screenId: MoeCatScreenId }[] = [
  { tab: 'home', label: '首页', screenId: 'Main' },
  { tab: 'ai', label: 'AI', screenId: 'AI' },
  { tab: 'sleep', label: '睡眠', screenId: 'Sleep' },
  { tab: 'me', label: '我的', screenId: 'Me' },
];

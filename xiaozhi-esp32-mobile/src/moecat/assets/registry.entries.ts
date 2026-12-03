/**
 * 资源登记入口（**内容登记处**；AC-14/AC-31）。
 * 各归属需求在此用 ESM import 引入来源并调用 registerAsset 登记（DEC-5 定稿：
 * ESM import 优先、require 回落、平台变体仅兜底且仅限本登记层）。
 */

// —— 登录屏 3 个第三方入口图标（归属 20261103_moecat-auth，DEC-17 已定稿：由本条登记处登记）——
// 真实图标文件尚未交付：按 DEC-17/AC-14 口径先登记占位来源（渲染为空图，灰块由页面样式兜底）；
// 图标文件交付后替换为 ESM import（import wechatIcon from '../../assets/images/auth-wechat.png'）。
// 页面视觉当前以复刻原型内联 SVG 承载（LoginScreen 先例），登记行保留待真资产。
import { registerAsset } from './registry';

registerAsset({ id: 'auth.thirdparty.wechat', source: { uri: '' }, owner: '20261103_moecat-auth' });
registerAsset({ id: 'auth.thirdparty.onekey', source: { uri: '' }, owner: '20261103_moecat-auth' });
registerAsset({ id: 'auth.thirdparty.apple', source: { uri: '' }, owner: '20261103_moecat-auth' });

// —— 首页资源（归属 20261102_moecat-home）——
// 2026-11-07 用户纠偏按原型重做：原型位图资产（Moe-Cat 设计源 design/assets）已交付，
// 按 DEC-5 ESM import 优先口径替换原 {uri:''} 占位；原型内联 SVG（电池 / Wi-Fi / 加号 /
// 爪印 / 爱心等）仍由页面 SVG 复刻承载，相应登记行保留待真资产交付。
import heroImage from '../../assets/images/home/home-hero.jpg';
import heroOfflineImage from '../../assets/images/home/home-hero-offline.jpg';
import moodCatImage from '../../assets/images/home/mood-cat.jpg';
import exprDeviceImage from '../../assets/images/home/expr-device.jpg';
import clockDeviceImage from '../../assets/images/home/clock-device.jpg';

registerAsset({ id: 'home.hero', source: heroImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.offline.illustration', source: heroOfflineImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.mood.face.happy', source: moodCatImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.mood.face.good', source: moodCatImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.mood.face.calm', source: moodCatImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.mood.face.low', source: moodCatImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.mood.face.miss', source: moodCatImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.entry.expr.preview', source: exprDeviceImage, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.entry.watch.preview', source: clockDeviceImage, owner: '20261102_moecat-home' });
// 原型内联 SVG 图标（电池三形态 / Wi-Fi 两态 / 加号）：页面 SVG 复刻，登记行待真资产
registerAsset({ id: 'home.icon.battery', source: { uri: '' }, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.icon.battery.low', source: { uri: '' }, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.icon.battery.charging', source: { uri: '' }, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.icon.wifi', source: { uri: '' }, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.icon.wifi.off', source: { uri: '' }, owner: '20261102_moecat-home' });
registerAsset({ id: 'home.icon.add', source: { uri: '' }, owner: '20261102_moecat-home' });

// —— AI 设置屏资源（归属 20261102_moecat-ai；2026-11-07 用户验收纠偏按原型 AI.dc.html 补齐）——
// 头图位图取自 Moe-Cat 设计源 design/assets（ai-hero）。
// 〔20261121_ai-settings-relocate〕方言 7 图登记删除（方言卡废止，CHK-5），替换为语言
// 2 图：icon id = 服务端 data/ai_languages.json 的 icon 字段值（language-zh / language-en，
// 清单下发驱动、端上零硬编码）；素材沿用方言 1 / 2 图占位（中文卡复用原型普通话图语义贴切，
// 英文卡占位待设计物料交付后替换），登记行 owner 归本需求。
import aiHeroImage from '../../assets/images/ai/ai-hero.jpg';
import languageZhImage from '../../assets/images/ai/dialect-1.jpg';
import languageEnImage from '../../assets/images/ai/dialect-2.jpg';

registerAsset({ id: 'ai.hero', source: aiHeroImage, owner: '20261102_moecat-ai' });
registerAsset({ id: 'language-zh', source: languageZhImage, owner: '20261121_ai-settings-relocate' });
registerAsset({ id: 'language-en', source: languageEnImage, owner: '20261121_ai-settings-relocate' });

// —— 「我的」域资源（归属 20261102_moecat-me；原型 Me.dc.html / About.dc.html 头像与 App 图标同源一图）——
// 位图取自 Moe-Cat 设计源 design/assets（avatar.png）；DEC-5 ESM import 优先口径。
// me.avatar（Me 屏头像）与 about.appIcon（About 屏 App 图标）按 data-model.md §3 两 id 登记、共用同一来源。
import meAvatarImage from '../../assets/images/me/avatar.png';

registerAsset({ id: 'me.avatar', source: meAvatarImage, owner: '20261102_moecat-me' });
registerAsset({ id: 'about.appIcon', source: meAvatarImage, owner: '20261102_moecat-me' });

// —— 我的设备屏头像（归属 20261202_device-info-align；DEC-2 专属登记项，不复用 home.hero）——
// 与原型 DeviceInfo.dc.html 的 ai-hero 同源，按设备域 id 单点登记、零硬编码路径。
import deviceAvatarImage from '../../assets/images/ai/ai-hero.jpg';
registerAsset({ id: 'device.info.avatar', source: deviceAvatarImage, owner: '20261202_device-info-align' });

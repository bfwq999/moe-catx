/**
 * 数字人主题包上行请求（归 20261106_dh-expr-pack-ui，F-16；mobile-ui.md §4 消费契约）。
 * 全部经统一请求封装 comm.request（唯一网络出口，Bearer 由封装按登录态注入，AC-36）；
 * 响应为统一响应体 {ok, code?, message?, data?}（SP-CHA-28），失败永不 reject（AC-41）。
 */
import { comm } from '../comm/comm';
import type {
  XiaozhiApplyData,
  XiaozhiThemeExpression,
  XiaozhiThemeItem,
  XiaozhiThemeListData,
} from './types';

/** 拉取主题包清单：GET /xiaozhi/xiaozhi/list → data = 清单项数组（无登录态亦可用） */
export async function listThemePacks(): Promise<{
  ok: boolean;
  message?: string;
  packs: XiaozhiThemeItem[];
}> {
  const res = await comm.request<XiaozhiThemeListData>({
    method: 'GET',
    path: '/xiaozhi/xiaozhi/list',
  });
  // 索引缺失/损坏时服务端返回 ok:true + data:[]（空清单，不报错）
  return { ok: res.ok, message: res.message, packs: Array.isArray(res.data) ? res.data : [] };
}

/** 应用整套主题包：GET /xiaozhi/xiaozhi/update/<id>（Bearer 必需）→ ok + data.theme_id */
export async function applyThemePack(themeId: string): Promise<{
  ok: boolean;
  code?: string;
  message?: string;
}> {
  const res = await comm.request<XiaozhiApplyData>({
    method: 'GET',
    path: `/xiaozhi/xiaozhi/update/${encodeURIComponent(themeId)}`,
  });
  return { ok: res.ok, code: res.code, message: res.message };
}

/** 试看单表情：GET /xiaozhi/xiaozhi/preview/<theme_id>/<expr_id>（Bearer 必需）→ 设备侧按名播放 */
export async function previewExpression(themeId: string, exprId: string): Promise<{
  ok: boolean;
  message?: string;
}> {
  const res = await comm.request<null>({
    method: 'GET',
    path: `/xiaozhi/xiaozhi/preview/${encodeURIComponent(themeId)}/${encodeURIComponent(exprId)}`,
  });
  return { ok: res.ok, message: res.message };
}

/** 表情预览图 URL：直接取清单项 `icon_url`（服务端按 asset 路由拼好，与 cover_url 同款约定） */
export function expressionIconUrl(item: XiaozhiThemeExpression): string | null {
  return item.icon_url || null;
}

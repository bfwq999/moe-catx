/**
 * 数字人主题包域类型（归 20261106_dh-expr-pack-ui，F-16）。
 * 字段口径单源 = specs/specs/digital-human/specify/xiaozhi-esp32-server-api.md §1.6
 * （清单项）与 data-model.md §5（expressions {id,name,icon}）；本文件只声明消费面类型。
 */

/** 主题包状态三态（server 索引登记值；移动端零预设集合，AC-86） */
export type XiaozhiThemeStatus = 'factory' | 'free' | 'coming_soon';

/** 清单项表情对象（CHK-3 定案：服务端返回显示名与预览图路径；icon_url 为拼好的绝对地址） */
export interface XiaozhiThemeExpression {
  id: string;
  name: string;
  icon: string;
  icon_url: string;
}

/** 数字人主题包清单项（server-api §1.6 统一响应体 data 数组项） */
export interface XiaozhiThemeItem {
  id: string;
  name: string;
  cover: string;
  cover_url: string;
  url: string;
  is_default: boolean;
  expressions: XiaozhiThemeExpression[];
  status: XiaozhiThemeStatus;
  member_only: boolean;
  download_progress: number | null;
}

/** list 响应体（统一响应体 data = 清单项数组，SP-CHA-28） */
export type XiaozhiThemeListData = XiaozhiThemeItem[];

/** apply 响应体（server-api §1.8：成功 data.theme_id） */
export interface XiaozhiApplyData {
  theme_id: string;
}

/**
 * 资源注册表类型（data-model.md §4 / api.md API-5）。
 */
import type { ImageSourcePropType } from 'react-native';

export interface AssetEntry {
  /** 资源标识（任意键，命名规则由登记方决定） */
  id: string;
  /** 可渲染资源值（原生资源 id / Web 引用），由登记方提供 */
  source: ImageSourcePropType;
  /** 登记方需求 ID */
  owner: string;
}

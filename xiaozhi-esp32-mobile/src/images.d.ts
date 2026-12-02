/**
 * 图片资源模块类型声明（TS 编译期）：
 * ESM import 静态图片（.jpg/.png）在 Metro/ RN 资源体系下编译为资源注册号（number），
 * 声明为 ImageSourcePropType 以直接喂给资源注册表 registerAsset 的 source 字段。
 */
declare module '*.jpg' {
  import type { ImageSourcePropType } from 'react-native';
  const source: ImageSourcePropType;
  export default source;
}

declare module '*.png' {
  import type { ImageSourcePropType } from 'react-native';
  const source: ImageSourcePropType;
  export default source;
}

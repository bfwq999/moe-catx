/**
 * 本地 Babel 插件：把 `import.meta` 替换为空对象字面量 `{}`。
 *
 * 背景：src/services/api.ts 用 `typeof import.meta !== 'undefined'` 探测 Vite
 * 环境变量（Web 构建专用）。Jest 以 CJS 方式跑测试，无法解析 import.meta 语法，
 * 导致所有 import api.ts 的测试套件（含既有 App.test.tsx）直接解析失败。
 * 替换为 `{}` 后：`typeof` 判定为 'object'，`.env` 为 undefined，
 * api.ts 回退默认 '/api' 基址 —— 与 RN 运行时语义一致；Web 端走 Vite（esbuild），
 * 不经过本插件，行为不变。
 */
module.exports = function transformImportMeta({types: t}) {
  return {
    name: 'transform-import-meta',
    visitor: {
      MetaProperty(path) {
        const meta = path.get('meta');
        const prop = path.get('property');
        if (meta.isIdentifier({name: 'import'}) && prop.isIdentifier({name: 'meta'})) {
          path.replaceWith(t.objectExpression([]));
        }
      },
    },
  };
};

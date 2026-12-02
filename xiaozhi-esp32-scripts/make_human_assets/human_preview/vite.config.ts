import { defineConfig } from 'vite';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const here = path.dirname(fileURLToPath(import.meta.url));
/** 主题源根目录：../themes（与打包脚本同一份数据源，预览不读打包产物） */
export const THEMES_DIR = path.resolve(here, '..', 'themes');

/** 列出可用主题：跳过下划线开头的归档目录（如 _legacy）。 */
export function listThemes() {
  if (!fs.existsSync(THEMES_DIR)) return [];
  return fs.readdirSync(THEMES_DIR, { withFileTypes: true })
    .filter((d) => d.isDirectory() && !d.name.startsWith('_') && !d.name.startsWith('.'))
    .sort((a, b) => a.name.localeCompare(b.name))
    .map((d) => {
      const id = d.name;
      let name = id, version = null, engine = null;
      try {
        const meta = JSON.parse(fs.readFileSync(path.join(THEMES_DIR, id, 'theme.json'), 'utf8')).meta ?? {};
        name = meta.name ?? id;
        version = meta.version ?? null;
        engine = meta.engine ?? null;
      } catch {
        /* 主题描述不可读时不阻塞列表，标记为空即可 */
      }
      return { id, name, version, engine };
    });
}

/** dev 中间件：/__themes 返回可用主题列表。 */
function themesApi() {
  return {
    name: 'themes-api',
    configureServer(server) {
      server.middlewares.use('/__themes', (_req, res) => {
        res.setHeader('Content-Type', 'application/json; charset=utf-8');
        res.end(JSON.stringify({ dir: THEMES_DIR, themes: listThemes() }));
      });
    },
  };
}

export default defineConfig({
  base: './',
  // 主题源目录即静态根：/<主题id>/theme.json 与 /<主题id>/assets/... 直接可读
  publicDir: THEMES_DIR,
  server: {
    // 主题源在 vite root 之外，必须显式放行
    fs: { allow: [path.resolve(here, '..')] },
  },
  build: {
    outDir: 'dist',
    assetsInlineLimit: 0,
    // 构建产物不复制主题素材（预览以 dev 服务源目录为主）
    copyPublicDir: false,
  },
  plugins: [themesApi()],
});

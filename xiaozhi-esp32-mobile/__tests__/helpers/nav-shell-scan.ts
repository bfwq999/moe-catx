/**
 * 统一外壳静态扫描助手（owner 20261110_moecat-header；quickstart.md S-10① 机判口径）。
 * 扫描套外壳屏目录（me / device / sleep）的 .tsx 源码：自绘返回控件与「返回」文案命中数
 * ——套外壳屏内容区不得再自绘标题栏或返回控件（AC-50）。
 *
 * 〔20261117_device-switch-page 扫描精度修正（owner 需求登记：specs/feedback/）〕
 * 原逐行实现有两类与自述契约不符的误判：
 * ① 多行 JSX/JS 块注释（/* … *\/）的**续行**不被行首注释判定覆盖，注释正文里的
 *   「返回」字样被误记（master 上 DeviceDetailScreen 注释续行即误报，套件常红）；
 * ② **程序化导航**（保存/取消成功后的 `goBack();` 语句）被当作「返回控件」——控件是
 *   UI 触点，动作后的编程式返回不是控件；AC-50 约束的是自绘返回**控件**。
 * 修正口径（真源仍为 AC-50 语义，不放宽约束本体）：
 * - 先剥离整份源码的注释块与行注释，再对**代码行**匹配；
 * - goBack 命中收窄为「返回控件触点」形态：`onPress={goBack}` 直绑（自绘返回按钮）；
 * - 「返回」文案命中保留（代码行内出现即记，自绘返回按钮文案仍是违规）。
 * 不套外壳屏（登录页 / 四个页签根屏）按归属需求原样保留、不计违规；
 * 含 ScreenShell 引用的文件属框架包装接线，豁免。
 */
import * as fs from 'fs';
import * as path from 'path';

const MOBILE_ROOT = path.resolve(__dirname, '../..');

export interface SelfDrawnHit {
  file: string;
  line: number;
  text: string;
}

/** 判断一行是否注释行（粗粒度：修剪后以注释定界符开头） */
function isCommentLine(trimmed: string): boolean {
  return (
    trimmed.startsWith('//') ||
    trimmed.startsWith('/*') ||
    trimmed.startsWith('*') ||
    trimmed.startsWith('{/*') ||
    trimmed.startsWith('*\\')
  );
}

/** 剥离源码的块注释与行注释（跨行 /* … *\/ 整块移除，规避续行误判），返回逐行文本 */
function stripComments(src: string): string[] {
  const withoutBlocks = src.replace(/\/\*[\s\S]*?\*\//g, (match) =>
    // 保留换行结构，行号不失真
    match.replace(/[^\n]/g, ''),
  );
  return withoutBlocks
    .split('\n')
    .map((line) => line.replace(/\/\/.*$/, ''));
}

/** 扫描套外壳屏目录内的自绘返回控件 / 「返回」文案命中（期望 0） */
export function scanShellScreenSelfDrawn(): SelfDrawnHit[] {
  const domains = ['src/moecat/me', 'src/moecat/device', 'src/moecat/sleep'];
  const hits: SelfDrawnHit[] = [];
  const walk = (dir: string): void => {
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        if (entry.name === '__tests__') {
          continue; // 测试目录非屏源码
        }
        walk(full);
        continue;
      }
      if (!entry.name.endsWith('.tsx')) {
        continue;
      }
      const src = fs.readFileSync(full, 'utf-8');
      if (src.includes('ScreenShell')) {
        continue; // 外壳包装接线文件豁免
      }
      const lines = stripComments(src);
      for (let i = 0; i < lines.length; i += 1) {
        const trimmed = lines[i].trim();
        if (isCommentLine(trimmed)) {
          continue; // 兜底：剥离后仍以注释定界符开头的行
        }
        // 返回控件触点①：onPress 直绑 goBack（自绘返回按钮的标准形态）；
        // 程序化导航语句（如保存/取消成功后的 `goBack();`）不是控件、不算命中
        const isBackControlBinding = /onPress=\{\s*goBack\s*\}/.test(trimmed);
        // 返回控件触点②：自绘返回箭头（框架外壳同款路径字面量出现在屏源码即自绘）
        const isBackChevron = /M15\s+5l-7\s+7\s+7\s+7/.test(trimmed);
        // 触点③：代码行内「返回」文案（自绘返回按钮文案）
        const hasBackLabel = /返回/.test(trimmed);
        if (isBackControlBinding || isBackChevron || hasBackLabel) {
          hits.push({ file: path.relative(MOBILE_ROOT, full), line: i + 1, text: trimmed });
        }
      }
    }
  };
  for (const d of domains) {
    walk(path.join(MOBILE_ROOT, d));
  }
  return hits;
}

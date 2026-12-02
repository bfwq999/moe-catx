/**
 * IP-3 / IT-3（MoeCatAssetsIT）：资源注册表 → 真实图片 → 页面消费（5 组断言）。
 * 真实依赖：工程真实 jest preset（assetFileTransformer）、真实图片文件（fixtures/pixel.png）、真实注册表模块；
 * 不使用手写 moduleNameMapper 桩。Web 打包器（Vite）侧不在本 IT（「本期不做」+ quickstart 手跑覆盖）。
 * 装配同构：使用工程真实 jest 预设与真实资源目录（未映射到 fake 目录）。
 */
import * as fs from 'fs';
import * as path from 'path';
import { Image } from 'react-native';
import { registerAsset, asset, __resetAssetsForTest } from '../../src/moecat/assets/registry';
import { act, create } from '../helpers/it-utils';

// 真实图片资源（经 jest assetFileTransformer 解析为资源模块）
// eslint-disable-next-line @typescript-eslint/no-require-imports
const pixelSource = require('../fixtures/pixel.png');

beforeEach(() => {
  __resetAssetsForTest();
  jest.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

describe('IP-3 MoeCatAssetsIT', () => {
  test('IP-3① AC-14 登记真实资源后 asset(id) 返回可渲染值（非 undefined/null）', () => {
    registerAsset({ id: 'test.pixel', source: pixelSource, owner: 'test' });
    const source = asset('test.pixel');
    expect(source).not.toBeNull();
    expect(source).not.toBeUndefined();
  });

  test('IP-3② AC-14 未登记 id → 占位资源且不抛异常', () => {
    expect(() => asset('missing')).not.toThrow();
    expect(asset('missing')).toBeTruthy();
  });

  test('IP-3③ 重复登记同 id → 后值生效并留 warn，不抛异常', () => {
    registerAsset({ id: 'dup', source: pixelSource, owner: 'test' });
    registerAsset({ id: 'dup', source: { uri: 'https://example.invalid/other.png' }, owner: 'test' });
    expect(asset('dup')).toEqual({ uri: 'https://example.invalid/other.png' });
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('重复登记'));
  });

  test('IP-3④ 渲染 <Image source={asset(id)} /> 后渲染树 source 非空', () => {
    registerAsset({ id: 'render.pixel', source: pixelSource, owner: 'test' });
    let root: any;
    act(() => {
      root = create(<Image source={asset('render.pixel')} style={{ width: 8, height: 8 }} />);
    });
    const imageNode = root.root.findByType(Image);
    expect(imageNode.props.source).toBeTruthy();
  });

  test('IP-3⑤ AC-15 静态扫描：src/moecat/ 内资源路径字面量命中 0（quickstart §3 S-2 同源）', () => {
    const pattern = /require\(['"][^'"]*\.(jpg|png)/;
    const walk = (dir: string): string[] => {
      const hits: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = path.join(dir, entry.name);
        if (entry.isDirectory()) hits.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name)) {
          if (pattern.test(fs.readFileSync(full, 'utf8'))) hits.push(full);
        }
      }
      return hits;
    };
    // 唯一豁免 assets/registry.entries.ts（资源登记处，登记方在此写来源）
    expect(walk('src/moecat').filter((f) => !f.includes('registry.entries'))).toEqual([]);
  });
});

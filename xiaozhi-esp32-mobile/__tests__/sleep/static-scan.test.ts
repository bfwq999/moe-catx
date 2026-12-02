/**
 * S 系静态扫描单测（owner 20261102_moecat-sleep，tasks.md T1/T12；quickstart.md §2 机判口径）。
 * 覆盖 AC-2（色值/文案字面量 0）、AC-19（页面零定时器/零分区直写/零帧通道字面量）、
 * AC-5（命令名字面量 0）。实现细节见 __tests__/helpers/sleep-scan.ts。
 */
import * as fs from 'fs';
import {
  listSleepSourceFiles,
  scanColorLiterals,
  scanCommandNameLiterals,
  scanCopyLiterals,
  scanPageForbidden,
} from '../helpers/sleep-scan';

const SLEEP_FILES = listSleepSourceFiles();
/** 登记模块（S-3 豁免 setInterval/setTimeout/store.write/PushFrame；quickstart S-3 注记） */
const REGISTRATION_MODULES = /\/(state|index)\.ts$/;

describe('20261102_moecat-sleep static scan (S-1~S-4)', () => {
  test('AC-2 S-1 zero color literals in the whole sleep domain (token single source, no exempt file)', () => {
    expect(SLEEP_FILES.length).toBeGreaterThan(0);
    for (const file of SLEEP_FILES) {
      const hits = scanColorLiterals(file);
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-2/AC-8 S-2 zero user-visible copy literals in the sleep domain (copy lives only in locales)', () => {
    for (const file of SLEEP_FILES) {
      const hits = scanCopyLiterals(file);
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-19 S-3 page/component files: zero timers, partition writes, frame/channel/network primitives', () => {
    for (const file of SLEEP_FILES) {
      if (REGISTRATION_MODULES.test(file)) {
        continue; // 登记模块豁免（tick 单定时器与唯一分区写入口所在，INV-3/DEC-4）
      }
      const hits = scanPageForbidden(file);
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('AC-5 S-3 zero prototype command-name literals anywhere in the domain (demo rig not copied)', () => {
    for (const file of SLEEP_FILES) {
      const hits = scanCommandNameLiterals(file);
      expect({ file, hits }).toEqual({ file, hits: [] });
    }
  });

  test('S-1 guard: the scanner itself catches a planted hex literal (mutation self-check)', () => {
    // 变异判红自检（implement 共同纪律 10）：往临时文件写入色值字面量，扫描必须命中——防扫描器恒真
    const target = 'src/moecat/sleep/__scan_probe__.ts';
    fs.writeFileSync(target, 'export const probe = "#0a0d18";\n');
    try {
      expect(scanColorLiterals(target).length).toBeGreaterThan(0);
      expect(scanCopyLiterals(target)).toEqual([]); // 英文非文案
    } finally {
      fs.unlinkSync(target);
    }
  });
});

/**
 * 登录界面单测（AC-1 / AC-2 / AC-3 / AC-9 / AC-10）。
 * 真渲染 LoginScreen（守卫 fallback 生产形态）；iOS/非 iOS 平台取值注入判定 Apple 入口可见性。
 * 20261103_moecat-auth 修复轮：断言对齐原型 UI（视觉真源 Login.dc.html）——要素含标题/副标题/字段标签/分隔行，
 * 协议行拆分为勾选框（无障碍标签寻址）+ 可点击协议名（Modal 正文查看器），新增未勾选提交抖动断言；
 * 2026-11-07 二轮：发送验证码真调服务端预留接口（sim 受理应答），受理成功才启动倒计时。
 */
import * as fs from 'fs';
import React from 'react';
import { Animated, Platform } from 'react-native';
import { LoginScreen } from '../../src/moecat/auth/LoginScreen';
import { registerAuth } from '../../src/moecat/auth/index';
import { registerSimResponder } from '../../src/moecat/comm/channel/sim';
import { installSimChannel, resetAllRegistries, act, create } from '../helpers/it-utils';
import { textOf } from '../helpers/test-utils';

function mountLogin(): any {
  let root: any;
  act(() => {
    root = create(<LoginScreen />);
  });
  return root;
}

function pressByLabel(root: any, label: string): void {
  const node = root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => JSON.stringify(n.props?.accessibilityLabel ?? '').includes(label));
  if (!node) throw new Error(`pressable ${label} not found`);
  act(() => {
    node.props.onPress();
  });
}

/** 异步按压（signIn 走 Promise 链——微任务内 setState，须在 async act 内冲刷后断言） */
async function pressByLabelAsync(root: any, label: string): Promise<void> {
  const node = root.root
    .findAll((n: any) => typeof n.props?.onPress === 'function')
    .find((n: any) => JSON.stringify(n.props?.accessibilityLabel ?? '').includes(label));
  if (!node) throw new Error(`pressable ${label} not found`);
  await act(async () => {
    node.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 0));
  });
}

function typeByPlaceholder(root: any, placeholder: string, value: string): void {
  const input = root.root.findByProps({ placeholder });
  act(() => {
    input.props.onChangeText(value);
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  resetAllRegistries();
  // 发送验证码走服务端预留接口（sim 回环受理应答）——2026-11-07 用户裁定：真调后端
  registerSimResponder((spec) => {
    if (spec.path === '/xiaozhi/user/sms') {
      return { ok: true, data: { sent: true, reserved: true } };
    }
    return { ok: true, data: {} };
  });
  registerAuth();
  installSimChannel();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
});

// AC-1：元素齐备、无独立注册入口、Apple 仅 iOS（视觉要素对齐原型 Login.dc.html）
describe('AC-1 登录界面要素', () => {
  test('AC-1 非 iOS 装配：标题/副标题/字段/协议/分隔行齐备、含微信与本机号码、不含 Apple、注册控件 0', () => {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    const root = mountLogin();
    const texts = textOf(root.toJSON()).join();
    expect(texts).toContain('欢迎回来'); // 标题
    expect(texts).toContain('登录后即可绑定并控制你的小泡泡'); // 副标题
    expect(texts).toContain('手机号'); // 字段标签
    expect(texts).toContain('验证码');
    expect(texts).toContain('+86');
    expect(texts).toContain('获取验证码');
    expect(texts).toContain('我已阅读并同意'); // 协议分段（可点击协议名拆段）
    expect(texts).toContain('《用户服务协议》');
    expect(texts).toContain('《隐私政策》');
    expect(texts).toContain('未注册的手机号将自动注册');
    expect(texts).toContain('其他登录方式'); // 分隔行
    expect(texts).toContain('微信'); // 第三方标签行
    expect(texts).toContain('本机号码一键登录');
    // aria 标签（图标按钮不落可见文本，经无障碍标签寻址）
    const ariaLabels = root.root
      .findAll((n: any) => typeof n.props?.onPress === 'function')
      .map((n: any) => String(n.props?.accessibilityLabel ?? ''));
    expect(ariaLabels.filter((l: string) => l.includes('微信登录'))).toHaveLength(1);
    expect(ariaLabels.filter((l: string) => l.includes('本机号码一键登录'))).toHaveLength(1);
    expect(ariaLabels.some((l: string) => l.includes('Apple'))).toBe(false); // Apple 仅 iOS
    expect(texts).not.toContain('去注册');
    // 「独立注册入口」判据：不存在以注册为语义的可点控件（协议说明文案中的「注册」不算入口）
    const registerControls = mountLogin().root.findAll(
      (n: any) => typeof n.props?.onPress === 'function' && String(n.props?.accessibilityLabel ?? '').includes('注册'),
    );
    expect(registerControls).toHaveLength(0);
  });

  test('AC-1 iOS 装配另含 Apple 入口（按钮 aria + 标签行）', () => {
    Object.defineProperty(Platform, 'OS', { value: 'ios', configurable: true });
    const root = mountLogin();
    const ariaLabels = root.root
      .findAll((n: any) => typeof n.props?.onPress === 'function')
      .map((n: any) => String(n.props?.accessibilityLabel ?? ''));
    expect(ariaLabels.filter((l: string) => l.includes('通过 Apple 登录'))).toHaveLength(1); // aria 标签
    expect(textOf(root.toJSON()).join()).toContain('Apple'); // 标签行可见文本
  });
});

// AC-2：提交被拒就地提示（按钮不置灰不禁用）、改动清提示、未勾选抖动、协议名点击守卫
describe('AC-2 就地提示与纠偏交互', () => {
  test('AC-2 空表单提交 → 就地提示、按钮仍带 onPress（不禁用）；改手机号清提示', async () => {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    const root = mountLogin();
    await pressByLabelAsync(root, '登录');
    expect(textOf(root.toJSON()).join()).toContain('请输入手机号和验证码');
    const submit = root.root
      .findAll((n: any) => typeof n.props?.onPress === 'function')
      .find((n: any) => String(n.props?.accessibilityLabel ?? '') === '登录');
    expect(submit.props.disabled).toBeFalsy(); // 提交被拒不置灰不禁用
    typeByPlaceholder(root, '请输入手机号', '13800138000');
    expect(textOf(root.toJSON()).join()).not.toContain('请输入手机号和验证码'); // 改动清提示
  });

  test('AC-2 合法输入未勾选提交 → 就地提示 + 勾选框抖动动画启动（2026-11-06 纠偏②）', async () => {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    const startMock = jest.fn();
    const seqSpy = jest
      .spyOn(Animated, 'sequence')
      .mockReturnValue({ start: startMock } as unknown as Animated.CompositeAnimation);
    try {
      const root = mountLogin();
      typeByPlaceholder(root, '请输入手机号', '13800138000');
      typeByPlaceholder(root, '6 位验证码', '123456');
      await pressByLabelAsync(root, '登录'); // 未勾选
      expect(textOf(root.toJSON()).join()).toContain('请先阅读并同意协议');
      expect(startMock).toHaveBeenCalled(); // 抖动动画已启动
    } finally {
      seqSpy.mockRestore();
    }
  });

  test('AC-2 协议名点击 → 打开协议正文查看器（Modal）并可关闭（2026-11-06 纠偏①）', () => {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    const root = mountLogin();
    pressByLabel(root, '《用户服务协议》');
    expect(textOf(root.toJSON()).join()).toContain('协议正文占位'); // 查看器正文出现
    pressByLabel(root, '关闭');
    expect(textOf(root.toJSON()).join()).not.toContain('协议正文占位'); // 关闭后卸载
    pressByLabel(root, '《隐私政策》');
    expect(textOf(root.toJSON()).join()).toContain('协议正文占位');
    pressByLabel(root, '关闭');
    expect(textOf(root.toJSON()).join()).not.toContain('协议正文占位');
  });
});

// AC-3：倒计时（发送验证码经服务端预留接口，受理成功才启动）
describe('AC-3 验证码倒计时', () => {
  test('AC-3 合法手机号点发送 → 预留接口受理后 60 递减、期间禁用、重复点不重置；归零恢复可重发', async () => {
    jest.useFakeTimers();
    try {
      Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
      const root = mountLogin();
      typeByPlaceholder(root, '请输入手机号', '13800138000');
      pressByLabel(root, '获取验证码');
      // 统一请求封装合并窗口（120ms）发出 → sim 受理应答 → 倒计时启动（异步链冲刷）
      await act(async () => {
        await jest.advanceTimersByTimeAsync(300);
      });
      expect(textOf(root.toJSON()).join()).toContain('60s 后重发');
      // 倒计时内重复点 → 不重置不重发（按钮禁用 + 组件守卫）
      pressByLabel(root, '获取验证码');
      act(() => {
        jest.advanceTimersByTime(3000);
      });
      expect(textOf(root.toJSON()).join()).toContain('57s 后重发'); // 从 60 递减、未重置
      act(() => {
        jest.advanceTimersByTime(57000);
      });
      expect(textOf(root.toJSON()).join()).toContain('获取验证码'); // 归零恢复
      // 再次点击重新从 60 开始
      pressByLabel(root, '获取验证码');
      await act(async () => {
        await jest.advanceTimersByTimeAsync(300);
      });
      expect(textOf(root.toJSON()).join()).toContain('60s 后重发');
    } finally {
      jest.useRealTimers();
    }
  });

  test('AC-3 手机号非法时点发送 → 就地提示（本地校验，零网络）、不启动倒计时', async () => {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    const root = mountLogin();
    typeByPlaceholder(root, '请输入手机号', '12345'); // 非法手机号
    pressByLabel(root, '获取验证码');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 200)); // 微任务冲刷（本地校验失败路径）
    });
    expect(textOf(root.toJSON()).join()).toContain('手机号格式不正确');
    expect(textOf(root.toJSON()).join()).not.toContain('后重发');
  });

  test('AC-3 预留接口受理失败 → 就地提示、不启动倒计时（2026-11-07 真调后端口径）', async () => {
    Object.defineProperty(Platform, 'OS', { value: 'android', configurable: true });
    registerSimResponder((spec) => {
      if (spec.path === '/xiaozhi/user/sms') {
        return { ok: false, code: 'SERVER_ERROR', message: '发送失败' };
      }
      return { ok: true, data: {} };
    });
    const root = mountLogin();
    typeByPlaceholder(root, '请输入手机号', '13800138000');
    pressByLabel(root, '获取验证码');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 200)); // 合并窗口 + 受理失败应答
    });
    expect(textOf(root.toJSON()).join()).toContain('登录失败，请稍后重试'); // server 失败文案
    expect(textOf(root.toJSON()).join()).not.toContain('后重发');
  });
});

// AC-9：第三方入口占位
describe('AC-9 第三方登录占位', () => {
  test('AC-9 三入口点击就地提示「暂未开放」、零鉴权请求（无网络桩调用）', () => {
    Object.defineProperty(Platform, 'OS', { value: 'ios', configurable: true });
    const fetchSpy = jest.spyOn(globalThis, 'fetch');
    const root = mountLogin();
    for (const label of ['微信登录', '本机号码一键登录', '通过 Apple 登录']) {
      pressByLabel(root, label);
      expect(textOf(root.toJSON()).join()).toContain('暂未开放');
    }
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});

// AC-10：静态扫描（S-1/S-2 同源）
describe('AC-10 静态扫描', () => {
  test('AC-10 LoginScreen 内中文文案字面量命中 0；auth/ 内色值字面量命中 0', () => {
    const loginSource = fs.readFileSync('src/moecat/auth/LoginScreen.tsx', 'utf8');
    // S-1 机判口径（同 moecat-app S-8①）：字符串字面量内的中文命中 0（注释非用户可见文案）
    expect(/(['"])[^'"\n]*[\u4e00-\u9fa5][^'"\n]*\1/.test(loginSource)).toBe(false); // S-1
    const walk = (dir: string): string[] => {
      const files: string[] = [];
      for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
        const full = `${dir}/${entry.name}`;
        if (entry.isDirectory()) files.push(...walk(full));
        else if (/\.(ts|tsx)$/.test(entry.name)) files.push(full);
      }
      return files;
    };
    for (const file of walk('src/moecat/auth')) {
      expect(/#[0-9A-Fa-f]{3,8}\b|rgba?\(/.test(fs.readFileSync(file, 'utf8'))).toBe(false); // S-2
    }
  });
});

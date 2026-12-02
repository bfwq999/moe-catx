/**
 * 角色选择屏单测（20261115_xiaozhi-role，AC-109 / AC-110；20261117_device-switch-page 改版）。
 * 编排断言以接口替身驱动（jest.mock role/api——**仅替身网络层语义的上游 api 缝**，
 * 屏组件与 role/store 真渲染；IT 层（roleSelect.it）进一步收窄到只替身 sim 通道缝）。
 * 〔20261117〕交互改版：逐角色卡行尾「选择」按钮按压即写草稿并返回（**零绑定请求**）；
 * 底部确认/跳过按钮废止；bind 模式移除（xiaozhi-service DEC-1）；绑定调用收敛在
 * moecat-device 注册提交链 / 编辑保存链（其 IT-7/IT-8 覆盖调用序列）。
 * AC-109：按压「选择」→ setRoleDraft + goBack、零 bindRole；已绑定卡角标回显。
 * AC-110：界面零色值/文案字面量（静态扫描）、上行只经 role/api.ts 单一出口（本屏仅清单接口）。
 */
import * as fs from 'fs';
import path from 'path';
import React from 'react';

import {
  registerRoleSlice,
  getCurrentRoleId,
  setCurrentRole,
  setRoleDraft,
  getRoleDraft,
  clearRoleDraft,
} from '../../src/moecat/screens/role/store';
import { RoleSelectScreen } from '../../src/moecat/screens/role/RoleSelectScreen';
import { navigateToRoleSelect } from '../../src/moecat/screens/role/nav';
import { __setNavRef } from '../../src/moecat/nav/index';
import { resetAllRegistries, act, create } from '../helpers/it-utils';

// 接口替身（AC-109 编排驱动；IT 层改为 sim 通道缝，不桩本模块）
jest.mock('../../src/moecat/screens/role/api', () => {
  const listRoles = jest.fn();
  const bindRole = jest.fn();
  return { listRoles, bindRole, __mocks: { listRoles, bindRole } };
});

import { listRoles, bindRole } from '../../src/moecat/screens/role/api';

const mockedListRoles = listRoles as jest.Mock;
const mockedBindRole = bindRole as jest.Mock;

const SAMPLE_ROLES = [
  {
    id: 1, name: '小雨', gender: 'female', age_tier: 'youth',
    personality_tags: ['温柔', '暖心'], persona_note: '会记得你上次聊到的话题',
  },
  {
    id: 2, name: '豆豆', gender: 'male', age_tier: 'infant',
    personality_tags: [], persona_note: undefined,
  },
];

function mountScreen(deviceId = 'd1', mode: 'edit' | 'register' | 'detail' = 'edit'): any {
  let root: any;
  act(() => {
    root = create(<RoleSelectScreen route={{ params: { deviceId, mode } }} />);
  });
  return root;
}

function findByTestId(root: any, testID: string): any {
  const node = root.root.findAll((n: any) => n.props?.testID === testID);
  if (node.length === 0) throw new Error(`testID ${testID} not found`);
  return node[0];
}

async function pressAsync(node: any): Promise<void> {
  await act(async () => {
    node.props.onPress();
    await new Promise((resolve) => setTimeout(resolve, 0));
  });
}

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  __setNavRef(null); // 导航引用复位（goBack 无引用时静默）
  registerRoleSlice();
  mockedListRoles.mockReset();
  mockedBindRole.mockReset();
});

afterEach(() => {
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

describe('20261117_device-switch-page RoleSelectScreen 逐项选择改版（AC-109）', () => {
  it('AC-109 按压角色卡「选择」→ 写草稿 + goBack、零 bindRole 请求（暂存模式 edit）', async () => {
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: SAMPLE_ROLES } });
    const root = mountScreen('d1', 'edit');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });

    // 按压「小雨」卡行尾「选择」按钮 → 暂存草稿并返回
    await pressAsync(findByTestId(root, 'role-select-pick-1'));

    // 草稿写入（键存在即有草稿；落库由编辑保存链/注册提交链统一发起）
    expect(getRoleDraft('d1')).toBe(1);
    // 零绑定请求（bindRole 收敛在提交链；本屏零绑定请求是改版硬口径）
    expect(mockedBindRole).not.toHaveBeenCalled();
  });

  it('AC-109 register 模式同口径：写草稿、零请求', async () => {
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: SAMPLE_ROLES } });
    const root = mountScreen('d9', 'register');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    await pressAsync(findByTestId(root, 'role-select-pick-2'));
    expect(getRoleDraft('d9')).toBe(2);
    expect(mockedBindRole).not.toHaveBeenCalled();
  });

  it('AC-109 缺陷回归：注册时未填设备 ID（空串）点「选择」仍暂存草稿、零请求', async () => {
    // 缺陷：onPick 原有 `if (!deviceId) return` 吞掉空 ID 的暂存，弹列表后点「选择」无反应；
    // 注册屏支持「先选角色后输 ID」，草稿先写空串键，填 ID 时再随迁（见 DeviceRegisterScreen.onChangeDeviceId）
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: SAMPLE_ROLES } });
    const root = mountScreen('', 'register');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    await pressAsync(findByTestId(root, 'role-select-pick-1'));
    expect(getRoleDraft('')).toBe(1); // 空串键草稿写入 = 选择有响应
    expect(mockedBindRole).not.toHaveBeenCalled();
  });

  it('AC-35 detail 即选即绑：空设备 ID 不发绑定请求（保留非空校验边界）', async () => {
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: SAMPLE_ROLES } });
    const root = mountScreen('', 'detail');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    await pressAsync(findByTestId(root, 'role-select-pick-1'));
    expect(mockedBindRole).not.toHaveBeenCalled(); // 空 ID 无法绑定，不应发请求
  });

  it('AC-109 底部按钮废止：不存在 confirm/skip 节点；已绑定卡角标回显', async () => {
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: SAMPLE_ROLES } });
    setCurrentRole('d1', 2); // 镜像回填：d1 已绑定豆豆
    const root = mountScreen('d1', 'edit');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    // 底部两按钮不存在（20261117 用户指令：下面按钮都不要了）
    expect(root.root.findAll((n: any) => n.props?.testID === 'role-select-confirm')).toHaveLength(0);
    expect(root.root.findAll((n: any) => n.props?.testID === 'role-select-skip')).toHaveLength(0);
    // 已绑定卡角标回显
    expect(findByTestId(root, 'role-select-current-2')).toBeTruthy();
    // 每张卡行尾一枚「选择」按钮
    expect(findByTestId(root, 'role-select-pick-1')).toBeTruthy();
    expect(findByTestId(root, 'role-select-pick-2')).toBeTruthy();
  });

  it('AC-109 草稿优先于镜像回显角标（入口屏往返时草稿即最新意图；本屏为纯函数读取、两次挂载验证）', async () => {
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: SAMPLE_ROLES } });
    setCurrentRole('d1', 1);
    setRoleDraft('d1', 2);
    // 有草稿：角标落在草稿指向的豆豆卡（草稿优先）
    const rootWithDraft = mountScreen('d1', 'edit');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    expect(findByTestId(rootWithDraft, 'role-select-current-2')).toBeTruthy();
    await act(async () => {
      rootWithDraft.unmount();
    });
    // 无草稿：角标回退镜像真相（小雨卡）
    clearRoleDraft('d1');
    const rootNoDraft = mountScreen('d1', 'edit');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    expect(findByTestId(rootNoDraft, 'role-select-current-1')).toBeTruthy();
    await act(async () => {
      rootNoDraft.unmount();
    });
  });

  it('AC-109 清单为空：空态文案（返回走外壳返回键，无跳过按钮）', async () => {
    mockedListRoles.mockResolvedValue({ ok: true, data: { roles: [] } });
    const root = mountScreen('d1');
    await act(async () => {
      await new Promise((resolve) => setTimeout(resolve, 0));
    });
    expect(findByTestId(root, 'role-select-empty')).toBeTruthy();
    expect(root.root.findAll((n: any) => n.props?.testID === 'role-select-skip')).toHaveLength(0);
    expect(mockedBindRole).not.toHaveBeenCalled();
  });

  it('AC-109 setCurrentRole 覆盖旧绑定（更换角色镜像语义，存量口径不变）', () => {
    setCurrentRole('d1', 1);
    setCurrentRole('d1', 2);
    expect(getCurrentRoleId('d1')).toBe(2);
    setCurrentRole('d1', null);
    expect(getCurrentRoleId('d1')).toBeNull();
  });
});

describe('20261115_xiaozhi-role 入口 helper（AC-109 编排）', () => {
  it('navigateToRoleSelect 携 deviceId + mode 压 RoleSelect 子屏（mode 收敛 edit/register）', () => {
    // 未登记导航引用时 navigateTo 只 warn 不抛错——这里仅断言 helper 可调用不 reject
    expect(() => navigateToRoleSelect('d1')).not.toThrow();
    expect(() => navigateToRoleSelect('d9', 'register')).not.toThrow();
  });
});

describe('20261115_xiaozhi-role AC-110 静态断言', () => {
  const roleDir = path.join(__dirname, '../../src/moecat/screens/role');

  it('AC-110 屏组件零色值字面量（tokens 唯一取值出口）', () => {
    const source = fs.readFileSync(path.join(roleDir, 'RoleSelectScreen.tsx'), 'utf8');
    expect(/#[0-9A-Fa-f]{3,8}\b|rgba?\(/.test(source)).toBe(false);
  });

  it('AC-110 屏组件零文案字面量（文案仅在 locales 文件）', () => {
    // 屏组件 tsx 源码内不应出现中文文案字面量（注释除外——先剥注释再断言）
    const source = fs.readFileSync(path.join(roleDir, 'RoleSelectScreen.tsx'), 'utf8');
    const withoutComments = source
      .replace(/\/\*[\s\S]*?\*\//g, '')
      .replace(/\/\/.*$/gm, '');
    expect(/[\u4e00-\u9fff]/.test(withoutComments)).toBe(false);
  });

  it('AC-110 上行只经 role/api.ts 单一出口（屏组件零 comm.request / fetch）', () => {
    const source = fs.readFileSync(path.join(roleDir, 'RoleSelectScreen.tsx'), 'utf8');
    expect(source.includes('comm.request')).toBe(false);
    expect(/\bfetch\(/.test(source)).toBe(false);
  });

  it('AC-110 role 域文件自身零色值字面量（store/api/nav）', () => {
    const pattern = /#[0-9A-Fa-f]{3,8}\b|rgba?\(/;
    for (const file of ['store.ts', 'api.ts', 'nav.ts']) {
      const source = fs.readFileSync(path.join(roleDir, file), 'utf8');
      expect(pattern.test(source)).toBe(false);
    }
  });
});

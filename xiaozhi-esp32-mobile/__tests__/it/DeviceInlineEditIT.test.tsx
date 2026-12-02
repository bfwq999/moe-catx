/**
 * IP-8 / IT-8 `DeviceInlineEditIT`（moecat-device，20261119_inline-edit · F-9 / AC-33~AC-35）。
 * 〔前身为 `DeviceEditIT`（20261117_device-switch-page 编辑弹层改独立页面）；随 F-8 编辑设备页
 * 废止整体改写——承接方改为详情屏行级编辑（TC-CHA-04）〕
 *
 * 装配同构：真渲染 MoeCatApp 全链 + 真实 navigateTo/goBack + sim 通道按服务端语义应答
 * /xiaozhi/device/list、/xiaozhi/device/update、/xiaozhi/wake-words、/xiaozhi/app/roles、
 * /xiaozhi/app/roles/bind（有状态台账），不桩中间层、不直喂 props。
 *
 * 断言：① 名称编辑弹层回显当前名 → 改名确认 → 恰一次 update 请求体**仅携 device_name**
 * → 详情聚焦重拉回显新名；空值样本零请求 + name_empty 提示；② update 失败 → 弹层保留、
 * 就地提示、镜像与详情不变（AC-33）；③ 唤醒词弹层（服务端清单）选中即恰一次 update
 * **仅携 wake_word** → 弹层关闭 + 详情回显新词文本；关闭弹层零请求（AC-34）；④ 角色行
 * 编辑图标 → 角色选择屏 detail 即选即绑：点「选择」→ 恰一次 bind → 返回详情、角色行回显
 * 新角色名；bind 失败停留选择屏就地提示 role.select.bind_fail；外壳返回取消零请求（AC-35）。
 */
import { navigateTo, goBack } from '../../src/moecat/nav/index';
import { registerDevicesSlice } from '../../src/moecat/device/store';
import { registerRoleSlice } from '../../src/moecat/screens/role/store';
import { registerSimResponder, type SimResponder } from '../../src/moecat/comm/channel/sim';
import { mountApp, hostTexts, resetAllRegistries, act, unmountAllTrees } from '../helpers/it-utils';

interface ServerDevice {
  device_id: string;
  device_name: string;
  is_default: boolean;
  status: string;
  wake_word?: string;
  wake_word_text?: string;
  role_id?: number;
}

const ROLES = [
  { id: 1, name: '小雨', gender: 'female', age_tier: 'youth', personality_tags: [], persona_note: '' },
  { id: 2, name: '豆豆', gender: 'male', age_tier: 'infant', personality_tags: [], persona_note: '' },
];

let serverDevice: ServerDevice;
let updateCalls: Array<Record<string, unknown>>;
let bindCalls: Array<Record<string, unknown>>;
let failUpdate: boolean;
let failBind: boolean;

beforeEach(() => {
  jest.spyOn(console, 'warn').mockImplementation(() => {});
  jest.spyOn(console, 'error').mockImplementation(() => {});
  resetAllRegistries();
  registerDevicesSlice();
  registerRoleSlice();
  serverDevice = {
    device_id: 'd1',
    device_name: 'qemu',
    is_default: true,
    status: 'online',
    wake_word: 'wn9_hilexin',
    wake_word_text: '嗨乐鑫',
  };
  updateCalls = [];
  bindCalls = [];
  failUpdate = false;
  failBind = false;
  registerSimResponder(((spec) => {
    if (spec.path === '/xiaozhi/wake-words') {
      return {
        ok: true,
        data: {
          wake_words: [
            { model: 'wn9l_nihaoxiaozhi_tts3', text: '你好小智', is_default: true },
            { model: 'wn9_hilexin', text: '嗨乐鑫', is_default: false },
            { model: 'wn9_xiaoaitongxue', text: '小爱同学', is_default: false },
          ],
        },
      };
    }
    if (spec.path === '/xiaozhi/device/list') {
      return { ok: true, data: { devices: [{ ...serverDevice }] } };
    }
    if (spec.path === '/xiaozhi/app/roles') {
      return { ok: true, data: { roles: ROLES } };
    }
    if (spec.path === '/xiaozhi/app/roles/bind') {
      bindCalls.push((spec.body ?? {}) as Record<string, unknown>);
      if (failBind) {
        return { ok: false, message: '绑定被拒绝' };
      }
      // 服务端语义（xiaozhi-service server 份 §1.11）：落库后 device/list 回显 role_id
      serverDevice.role_id = ((spec.body as any)?.role_id ?? null) as number | undefined;
      return { ok: true, data: { device_id: 'd1', role_id: (spec.body as any)?.role_id ?? null } };
    }
    if (spec.path === '/xiaozhi/device/update') {
      const body = (spec.body ?? {}) as Record<string, unknown>;
      updateCalls.push(body);
      if (failUpdate) {
        return { ok: false, message: '服务端拒绝' };
      }
      // 服务端语义（20261118_wakenet-switch §1.13）：仅更新携带字段（「缺省不改」）——
      // 行级编辑单字段提交语义的服务端承接面
      if (typeof body.device_name === 'string') serverDevice.device_name = body.device_name;
      if (typeof body.wake_word === 'string') {
        if (body.wake_word) {
          serverDevice.wake_word = body.wake_word;
          serverDevice.wake_word_text =
            body.wake_word === 'wn9_hilexin' ? '嗨乐鑫' : body.wake_word === 'wn9_xiaoaitongxue' ? '小爱同学' : '你好小智';
        } else {
          delete serverDevice.wake_word;
          delete serverDevice.wake_word_text;
        }
      }
      return { ok: true, data: { device: { ...serverDevice } } };
    }
    return { ok: true, data: {} };
  }) as SimResponder);
});

afterEach(() => {
  unmountAllTrees();
  (console.warn as jest.Mock).mockRestore();
  (console.error as jest.Mock).mockRestore();
});

async function flush(ms = 300): Promise<void> {
  await act(async () => {
    await new Promise((resolve) => setTimeout(resolve, ms));
  });
}

/** 全链挂载 → 详情屏（行级编辑入口就绪） */
async function openDetail(): Promise<any> {
  const root = await mountApp();
  await act(async () => {
    navigateTo('DeviceDetail');
  });
  await flush();
  return root;
}

function findByTestID(root: any, id: string): any[] {
  return root.root.findAll((n: any) => n.props?.testID === id);
}

function press(node: any): void {
  const onPress = node.props?.onPress;
  expect(typeof onPress).toBe('function');
  act(() => {
    onPress();
  });
}

function changeText(node: any, text: string): void {
  const onChangeText = node.props?.onChangeText;
  expect(typeof onChangeText).toBe('function');
  act(() => {
    onChangeText(text);
  });
}

describe('IP-8 DeviceInlineEditIT（20261119_inline-edit · 详情屏行级编辑）', () => {
  it('AC33_名称编辑保存：弹层回显当前名 → 确认 → 请求仅携 device_name → 详情回显新名', async () => {
    const root = await openDetail();
    press(findByTestID(root, 'device-detail-edit-name')[0]);
    await flush(50);
    expect(findByTestID(root, 'device-detail-name-modal').length).toBeGreaterThan(0);
    expect(findByTestID(root, 'device-detail-name-input')[0].props.value).toBe('qemu'); // 回显当前名
    changeText(findByTestID(root, 'device-detail-name-input')[0], '  我的小智  ');
    press(findByTestID(root, 'device-detail-name-ok')[0]);
    await flush(900);

    expect(updateCalls.length).toBe(1);
    expect(updateCalls[0]).toMatchObject({ device_id: 'd1', device_name: '我的小智' });
    expect(updateCalls[0].wake_word).toBeUndefined(); // 单字段提交：不携 wake_word
    expect(findByTestID(root, 'device-detail-name-modal').length).toBe(0); // 弹层关闭
    expect(findByTestID(root, 'device-detail-screen').length).toBeGreaterThan(0);
    expect(hostTexts(root)).toContain('我的小智'); // 详情回显新名称
  });

  it('AC33_名称空值：就地提示、零请求、弹层保留', async () => {
    const root = await openDetail();
    press(findByTestID(root, 'device-detail-edit-name')[0]);
    await flush(50);
    changeText(findByTestID(root, 'device-detail-name-input')[0], '   ');
    press(findByTestID(root, 'device-detail-name-ok')[0]);
    await flush(50);

    expect(updateCalls.length).toBe(0);
    expect(findByTestID(root, 'device-detail-name-error').length).toBeGreaterThan(0);
    expect(hostTexts(root)).toContain('设备名称不能为空');
    expect(findByTestID(root, 'device-detail-name-modal').length).toBeGreaterThan(0);
  });

  it('AC33_名称保存失败：弹层保留、就地提示、镜像与详情不变', async () => {
    failUpdate = true;
    const root = await openDetail();
    press(findByTestID(root, 'device-detail-edit-name')[0]);
    await flush(50);
    changeText(findByTestID(root, 'device-detail-name-input')[0], '不该生效');
    press(findByTestID(root, 'device-detail-name-ok')[0]);
    await flush();

    expect(updateCalls.length).toBe(1);
    expect(findByTestID(root, 'device-detail-name-error').length).toBeGreaterThan(0);
    expect(findByTestID(root, 'device-detail-name-modal').length).toBeGreaterThan(0); // 弹层保留
    expect(hostTexts(root)).toContain('qemu'); // 原名不变（镜像未刷新）
  });

  // 〔20261121_ai-settings-relocate〕AC-34 唤醒词行级编辑与 AC-35 角色编辑链用例废止删除：
  // 详情屏编辑入口统一迁 AI 页签（CHK-9），唤醒词/角色行改纯展示、行尾编辑图标删除；
  // 设置闭环（语言卡/角色卡/唤醒词卡）由 AI 页 IT（MoeCatAiScreenIT 等）覆盖。
});

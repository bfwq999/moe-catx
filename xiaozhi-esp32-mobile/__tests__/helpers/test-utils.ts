/**
 * 移动端单元测试共享工具集。
 *
 * 提取各业务页 / 接口测试中反复出现的渲染树文本收集、可点击节点查找、
 * fetch 桩等逻辑，统一在此沉淀，降低后续单测编写成本（规范见 AGENTS.md
 * 「单元测试规范」）。所有函数均不依赖具体业务，可在任意测试文件复用。
 */
/* eslint-disable @typescript-eslint/no-explicit-any */
import {act, create} from 'react-test-renderer';
import {registerSlice, store} from '../../src/moecat/store/store';

/**
 * 装配 devices 台账镜像并把当前默认设备指到指定 id（20261111 起 state 帧归属过滤真源）。
 * 分区形状与 moecat-device 装配（registerDevicesSlice/applyServerList：list + currentId）一致；
 * 机制单测经此按 id 直注、不经业务域模块。注意：state 帧样例须带 `deviceId: currentId`
 * 才会被 device 分区唯一写入点接纳（AC-55，fail-closed——镜像未装配则全部 state 帧丢弃）。
 */
export function assembleDevicesMirror(currentId: string): void {
  try {
    registerSlice({id: 'devices', initial: {list: [], currentId: null}, owner: 'moecat-device'});
  } catch {
    // 已注册（如用例先行经业务装配注册）——容忍
  }
  store.write('devices', {
    list: [{id: currentId, name: currentId, isDefault: true, status: 'online' as const}],
    currentId,
  });
}

/** 收集渲染树上所有 Text 节点的字符串内容（兼容字符串 / 数组 / 复合节点）。 */
export function textOf(node: any): string[] {
  if (node == null) return [];
  if (typeof node === 'string') return [node];
  if (Array.isArray(node)) return node.flatMap(textOf);
  if (typeof node !== 'object') return [];
  const children: string[] = Array.isArray(node.props?.children)
    ? node.props.children.flatMap(textOf)
    : textOf(node.props?.children);
  const rendered = (node.children || []).flatMap(textOf);
  return [...children, ...rendered].filter(Boolean);
}

/**
 * 在**测试实例树**（而非 host JSON 树）上找「带 onPress 且子树文案命中 label」的节点。
 * RN 的 TouchableOpacity 等是复合组件，onPress 只存在于实例树，toJSON() 里查不到。
 */
export function findPressable(root: any, label: string): any {
  const candidates = root.findAll((n: any) => typeof n.props?.onPress === 'function');
  for (const node of candidates) {
    const labels: string[] = node
      .findAll((m: any) => m.type === 'Text')
      .map((m: any) =>
        ([] as any[])
          .concat(m.props?.children ?? [])
          .filter((v: any) => typeof v === 'string')
          .join(''),
      );
    if (labels.some((t: string) => t.includes(label))) return node;
  }
  return null;
}

/**
 * 桩：按 URL 子串分发响应（不真连后端）。
 * 返回本次所有调用记录（URL 串 + 请求选项），便于断言请求方法 / 头 / 路径。
 */
export function stubFetch(
  handlers: Record<string, any> = {},
): {calls: string[]; opts: any[]} {
  const calls: string[] = [];
  const opts: any[] = [];
  (globalThis as any).fetch = jest.fn(async (url: any, init?: any) => {
    calls.push(String(url));
    opts.push(init || {});
    const key = Object.keys(handlers).find((k) => String(url).includes(k));
    const body = key ? handlers[key] : {success: false, code: 'ERROR', message: '未桩到'};
    return {json: async () => body, ok: true, status: 200} as any;
  }) as any;
  return {calls, opts};
}

/** 渲染组件树并等待初始 effect（含异步数据加载）完成，返回 react-test-renderer 实例。 */
export async function render(element: any) {
  let tree: any;
  await act(async () => {
    tree = create(element);
  });
  return tree;
}

export {act, create};

/**
 * 时钟 watch 上行请求封装测试（T7 / AC-23 统一请求封装上行）。
 * 验证三个上行接口均经 comm 统一封装、路径契约正确，不再用旧 api.ts 裸 fetch。
 */
import { getClockToday, listClockPackages, applyClockPackage } from '../api';
import { comm } from '../../comm/comm';

jest.mock('../../comm/comm', () => ({
  comm: { request: jest.fn() },
}));

describe('clock watch api（AC-23 统一封装上行）', () => {
  beforeEach(() => jest.clearAllMocks());

  it('listClockPackages 走 comm.request，路径为 /xiaozhi/clock/list', async () => {
    (comm.request as jest.Mock).mockResolvedValue({
      ok: true,
      code: 'OK',
      data: { success: true, code: 'OK', items: [] },
    });
    const res = await listClockPackages();
    expect(comm.request).toHaveBeenCalledWith({ method: 'GET', path: '/xiaozhi/clock/list' });
    expect(res.ok).toBe(true);
  });

  it('getClockToday 路径为 /xiaozhi/clock/today', async () => {
    (comm.request as jest.Mock).mockResolvedValue({
      ok: true,
      code: 'OK',
      data: { success: true, code: 'OK', clock_id: 'monday', url: 'u' },
    });
    const res = await getClockToday();
    expect(comm.request).toHaveBeenCalledWith({ method: 'GET', path: '/xiaozhi/clock/today' });
    expect(res.data?.clock_id).toBe('monday');
  });

  it('applyClockPackage 下发到 /xiaozhi/clock/update/{id}', async () => {
    (comm.request as jest.Mock).mockResolvedValue({ ok: true, code: 'OK' });
    await applyClockPackage('cat-week-7d');
    expect(comm.request).toHaveBeenCalledWith({
      method: 'GET',
      path: '/xiaozhi/clock/update/cat-week-7d',
    });
  });
});

# -*- coding: utf-8 -*-
"""moecat-home 设备事实转发与状态模块（归属需求 20261102_moecat-home）。

契约唯一真源：specs/specs/moecat-home/specify/xiaozhi-esp32-server-api.md（§1.1~§1.7）。

职责（F-10 / AC-30~AC-34）：
- 设备状态当前值缓存：进程内 dict（DEC-5 推翻 2026-11-08，不再落库 t_device_state；单进程部署，重启由设备重连 / 上线钩子 / device_state 上报重建）；
- 转写映射表单点（§1.5）：设备上报 / 连接生命周期 / 绑定关系 → app 推送事件与 d 字段；
- 心情维护（§1.6，按 B 默认口径）：mood 由服务端维护、初值 100（CHK-9）、互动 +1 钳制
  [0,100]、120ms 合并窗口去重；固件不上报 mood、本模块忽略上行 payload 中的 mood（INV-6）；
- app 推送接缝：内存 app 连接登记表——真实 app WS 通道（/xiaozhi/app/ws）归
  20261104_moecat-server-channel（契约已冻结、实现未落地），本期由 pytest 以内存连接桩
  接入 seam 验收；未来真实通道就绪后经同一组入口接入，通道代码零改动（INV-7 红线：
  moecat-app 冻结通道只引用不复制）。

app 帧形状引用冻结契约（moecat-app server 份 §3.2）：{"t":"evt","n":<事件名>,"s":<连接内
单调递增>,"d":{...}}，d 必带 deviceId；s 每连接从 1 单调递增、重连（重新登记）从头计。
"""
import asyncio
import json
import time
from typing import Any, Dict, List, Tuple

from config.logger import setup_logging
from core.user.database import get_session
from core.user.models import Device

TAG = "moecat_home_forward"

# 模块级 logger（handler 内经 conn.logger 打设备上下文；无 conn 场景回退本 logger）
_module_logger = setup_logging()

# ---------------------------------------------------------------------------
# 定稿常量（CHK/DEC 答复回写，2026-11-06 契约冻结）
# ---------------------------------------------------------------------------
MOOD_INITIAL = 100          # CHK-9 定稿：心情初值
MOOD_MAX = 100              # 有效域上界（钳制）
MOOD_MIN = 0                # 有效域下界（钳制；衰减扩点启用后使用）
EVENT_DEDUP_WINDOW_MS = 120  # server 份 §1.2：合并窗口，去重键 = session_id + action
BATTERY_MIN = 0
BATTERY_MAX = 100

# §1.2 定稿：互动 action 有效集（与移动端 / 固件三侧逐字一致，IP-5 断言）
VALID_ACTIONS = ("touch", "picked", "shaken")

# 转写映射表（§1.5 单点）的行清单——机器可读版，供测试逐行断言（AC-30~AC-32）
# 行语义：device_state.battery → state.battery；device_state.charging → state.charging；
# 连接生命周期 → state.online；绑定关系 → state.bound；mood（服务端维护）→ state.mood；
# device_event.touch → touch 帧附 state{mood}；device_event.picked/shaken → imu 帧附 state{mood}
TRANSCRIBE_TABLE_ROWS: List[Tuple[str, str, str, str]] = [
    ("device_state", "battery", "state", "battery"),
    ("device_state", "charging", "state", "charging"),
    ("connection", "lifecycle", "state", "online"),
    ("binding", "user_id->device_id", "state", "bound"),
    ("mood", "server-maintained", "state", "mood"),
    ("device_event", "action=touch", "touch", "deviceId"),
    ("device_event", "action=picked|shaken", "imu", "deviceId,action"),
]

# ---------------------------------------------------------------------------
# app 连接内存登记表（seam）：真实通道归 20261104_moecat-server-channel
# ---------------------------------------------------------------------------
class _AppConnectionEntry:
    """一条 app 连接登记：绑定用户 + 连接对象 + 帧序号（每连接单调，重连从头计）。"""

    __slots__ = ("user_id", "conn", "seq")

    def __init__(self, user_id: int, conn: Any):
        self.user_id = user_id
        self.conn = conn
        self.seq = 0  # 发帧前自增，首个帧 s=1


_app_connections: List[_AppConnectionEntry] = []

# 互动事件去重表：键 (session_id, action) → 最近一次处理的 monotonic 毫秒
_event_last_seen: Dict[Tuple[str, str], float] = {}

# 越界钳制的可观察记录去重（同一越界值只告警一次，AC-12 一次性记录口径的服务端侧）
_clamp_warned: set = set()


def register_app_connection(user_id: int, conn: Any) -> None:
    """登记一条 app 连接（真实通道建立 / 测试注入时调用）。"""
    _app_connections.append(_AppConnectionEntry(user_id, conn))


def unregister_app_connection(conn: Any) -> None:
    """按连接对象注销（app 断开 / 重连先注销再登记）。"""
    _app_connections[:] = [e for e in _app_connections if e.conn is not conn]


def _push_frame(entry: _AppConnectionEntry, event: str, d: Dict[str, Any]) -> None:
    """向单条 app 连接推一帧（s 每连接单调递增；一帧一事件，不合并多设备）。"""
    entry.seq += 1
    frame = {"t": "evt", "n": event, "s": entry.seq, "d": d}
    result = entry.conn.send(frame)
    # 真实 WS 通道的 send 是协程：调度执行不阻塞设备消息链路；内存桩（同步）直接返回
    if asyncio.iscoroutine(result):
        asyncio.ensure_future(result)


async def push_to_user(user_id: int, event: str, d: Dict[str, Any]) -> int:
    """向指定用户当前登记的全部 app 连接推一帧；返回推送的连接数。"""
    entries = [e for e in _app_connections if e.user_id == user_id]
    for entry in entries:
        _push_frame(entry, event, d)
    return len(entries)


async def push_to_bound_users(device_id: str, event: str, d: Dict[str, Any]) -> int:
    """按 t_devices 绑定关系向设备的绑定用户推帧（AC-33：未绑定设备不推任何 app 帧）。"""
    user_ids = await asyncio.to_thread(_sync_bound_user_ids, device_id)
    pushed = 0
    for user_id in user_ids:
        pushed += await push_to_user(user_id, event, d)
    return pushed


def _sync_bound_user_ids(device_id: str) -> List[int]:
    """查询设备在 t_devices 中的绑定用户（一帧一事件：调用方逐用户推）。"""
    with get_session() as session:
        rows = (
            session.query(Device.user_id)
            .filter(Device.device_id == device_id)
            .all()
        )
        return [row[0] for row in rows]


# ---------------------------------------------------------------------------
# 设备状态当前值（进程内缓存，DEC-5 推翻 2026-11-08：不再落库 t_device_state）
# ---------------------------------------------------------------------------
# 进程内设备状态缓存：单进程部署前提下，重启后由设备重连 / 上线钩子 / device_state
# 上报自动重建；多进程部署需另评估外部缓存（按 I-8.2 优先第三方）。字段语义同原
# t_device_state：battery / charging / online / mood；未知（从未上报）为 None / False。
_state_cache: Dict[str, Dict[str, Any]] = {}


def _ensure_cache(device_id: str) -> Dict[str, Any]:
    """取（或按需创建）设备状态缓存；创建时写入心情初值 100（20261203_mood-init / AC-48）。

    DEC-5 推翻落库改进程内缓存后，原「首次绑定时写入初值」无实现载体——绑定 handler
    不触缓存，导致绑定后首次互动前快照恒缺 mood。现以缓存首次建立为写入时机，覆盖
    上线钩子 / device_state / device_event / 快照读取各入口；进程重启后重建同样回初值，
    互动累加口径（_sync_bump_mood 的 min(+1,100)）不变。
    """
    s = _state_cache.get(device_id)
    if s is None:
        s = {"battery": None, "charging": False, "online": False, "mood": MOOD_INITIAL}
        _state_cache[device_id] = s
    return s


def _sync_upsert_device_state(device_id: str, battery: int, charging: bool, online: bool) -> None:
    """写入设备状态当前值（device_state 受理路径；进程内缓存，经 to_thread 调用）。"""
    s = _ensure_cache(device_id)
    s["battery"] = battery
    s["charging"] = charging
    s["online"] = online


def _sync_set_online(device_id: str, online: bool) -> None:
    """连接生命周期推导的在线事实（真实通道接入时由握手/断开处调用）。"""
    s = _ensure_cache(device_id)
    s["online"] = online


def _sync_bump_mood(device_id: str) -> int:
    """心情 +1（初值 100；钳制 [0,100]），返回维护后的值（AC-32）。"""
    s = _ensure_cache(device_id)
    current = MOOD_INITIAL if s["mood"] is None else s["mood"]
    s["mood"] = max(MOOD_MIN, min(current + 1, MOOD_MAX))
    return s["mood"]


def _sync_read_state(device_id: str):
    """读设备状态当前值（无缓存返回 None）。"""
    s = _state_cache.get(device_id)
    if s is None:
        return None
    return {
        "battery": s["battery"],
        "charging": bool(s["charging"]),
        "online": bool(s["online"]),
        "mood": s["mood"],
    }


async def set_device_online(device_id: str, online: bool) -> None:
    """在线事实写入 + 触发上线 / 下线快照重推（F-12 / AC-38 / AC-39）。

    连接生命周期事件 → 置缓存 online → 推一帧 state（含缓存已知 battery/charging/
    mood + online）；设备刚上线、尚无电量时帧仅带 online；断连 → online=false 推离线帧。
    """
    await asyncio.to_thread(_sync_set_online, device_id, online)
    # 连接生命周期事件 → 推一帧 state 给绑定用户（snapshot_state 内部读缓存 +
    # 仅绑定用户推；重连重推一次由调用点保证每连接只调一次）
    await snapshot_state(device_id)


# ---------------------------------------------------------------------------
# 受理入口（由 core/handle/textHandler/ 两个 handler 调用）
# ---------------------------------------------------------------------------
def _clamp_battery(value: Any, device_id: str):
    """电量钳制（§1.1）：越界钳到 [0,100] 并留一条可观察日志；非数值返回 None（丢弃）。"""
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        return None
    battery = int(value)
    if battery < BATTERY_MIN or battery > BATTERY_MAX:
        key = (device_id, battery)
        if key not in _clamp_warned:
            _clamp_warned.add(key)
            _module_logger.bind(tag=TAG).warning(
                f"battery 越界钳制 device={device_id} raw={battery} -> "
                f"{max(BATTERY_MIN, min(battery, BATTERY_MAX))}"
            )
        battery = max(BATTERY_MIN, min(battery, BATTERY_MAX))
    return battery


async def handle_device_state(conn, msg_json: Dict[str, Any]) -> None:
    """受理 device_state（§1.1）：钳制 → 落库 → 推 state{deviceId,battery,charging}。"""
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        _log(conn, f"device_state 缺设备标识，整条丢弃: {msg_json}")
        return
    raw_battery = msg_json.get("battery")
    if raw_battery is None:
        # 缺 battery：整条丢弃、不推帧、不抛异常（§1.1 失败语义）
        _log(conn, f"device_state 缺 battery，整条丢弃: {msg_json}")
        return
    battery = _clamp_battery(raw_battery, device_id)
    if battery is None:
        _log(conn, f"device_state battery 非数值，整条丢弃: {msg_json}")
        return
    charging = bool(msg_json.get("charging", False))
    # 设备仍在发消息 → 在线（连接生命周期推导，非设备自报）
    await asyncio.to_thread(_sync_upsert_device_state, device_id, battery, charging, True)
    # 转写映射：device_state.battery/charging → state.d（d 必带 deviceId）
    await push_to_bound_users(
        device_id, "state", {"deviceId": device_id, "battery": battery, "charging": charging}
    )


async def handle_device_event(conn, msg_json: Dict[str, Any]) -> None:
    """受理 device_event（§1.2/§1.6）：校验 → 去重 → 心情 +1 → 先事件帧后 state{mood}。"""
    device_id = getattr(conn, "device_id", None)
    if not device_id:
        _log(conn, f"device_event 缺设备标识，整条丢弃: {msg_json}")
        return
    action = msg_json.get("action")
    if action not in VALID_ACTIONS:
        # 非法 action：整条丢弃、不累加 mood、不推帧（§1.2 失败语义）
        _log(conn, f"device_event 非法 action，整条丢弃: {msg_json}")
        return
    # 上行 payload 若混入 mood 一律忽略（INV-6：固件不上报心情，服务端自维护）
    session_id = str(msg_json.get("session_id") or "")
    if not _event_allowed(session_id, action):
        _log(conn, f"device_event 合并窗口内重复，去重丢弃: session={session_id} action={action}")
        return
    mood = await asyncio.to_thread(_sync_bump_mood, device_id)
    # 两帧顺序固定：先事件帧、后 state{mood}（§1.2，首页事件条先于心情卡刷新）
    if action == "touch":
        await push_to_bound_users(device_id, "touch", {"deviceId": device_id})
    else:
        await push_to_bound_users(device_id, "imu", {"deviceId": device_id, "action": action})
    await push_to_bound_users(device_id, "state", {"deviceId": device_id, "mood": mood})


def _event_allowed(session_id: str, action: str) -> bool:
    """120ms 合并窗口去重（键 = session_id + action；§1.2）。"""
    now_ms = time.monotonic() * 1000.0
    key = (session_id, action)
    last = _event_last_seen.get(key)
    # 顺手清理窗口外的旧键，防长驻进程表膨胀
    for stale in [k for k, v in _event_last_seen.items() if now_ms - v > EVENT_DEDUP_WINDOW_MS]:
        _event_last_seen.pop(stale, None)
    if last is not None and now_ms - last < EVENT_DEDUP_WINDOW_MS:
        return False
    _event_last_seen[key] = now_ms
    return True


# ---------------------------------------------------------------------------
# 快照重推（AC-34；引用 moecat-app server 份 §3.4，本模块只登记 state 属快照事件集）
# ---------------------------------------------------------------------------
def _snapshot_d(device_id: str, state) -> Dict[str, Any]:
    """组装单设备快照帧载荷（push_user_snapshot / snapshot_state 共用）。

    只带已知事实：battery 从未上报不带该字段、mood 未初始化不带该字段（不臆造，AC-4
    未知态口径的服务端侧）；bound：有绑定记录即 true（转写映射表第 4 行）。
    """
    d: Dict[str, Any] = {"deviceId": device_id, "bound": True}
    if state is not None:
        # online / charging 为持久化布尔事实；battery / mood 未知（NULL）不臆造字段
        d["online"] = state["online"]
        d["charging"] = state["charging"]
        if state["battery"] is not None:
            d["battery"] = state["battery"]
        if state["mood"] is not None:
            d["mood"] = state["mood"]
    return d


async def push_user_snapshot(user_id: int) -> int:
    """向该用户当前登记的 app 连接重推一次当前 state 快照（每绑定设备一帧）。

    快照事件集按 moecat-app server 份 §3.4（重连后重推一次当前快照）；
    返回推送帧数。
    """
    device_ids = await asyncio.to_thread(_sync_user_device_ids, user_id)
    pushed = 0
    for device_id in device_ids:
        state = await asyncio.to_thread(_sync_read_state, device_id)
        pushed += await push_to_user(user_id, "state", _snapshot_d(device_id, state))
    return pushed


async def snapshot_state(device_id: str) -> int:
    """单设备快照重推：把该设备当前已知事实以一帧 state 推给其绑定用户（AC-34）。

    供未来 app 通道（20261104_moecat-server-channel）在连接建立 / 重连、设备上线等
    生命周期点调用；语义单点 = **每次调用恰推一帧**（重连重推一次由调用点保证每连接
    只调一次）；未绑定设备不推任何帧（AC-33）。返回推送帧数。
    """
    user_ids = await asyncio.to_thread(_sync_bound_user_ids, device_id)
    if not user_ids:
        return 0
    state = await asyncio.to_thread(_sync_read_state, device_id)
    d = _snapshot_d(device_id, state)
    pushed = 0
    for user_id in user_ids:
        pushed += await push_to_user(user_id, "state", d)
    return pushed


def _sync_user_device_ids(user_id: int) -> List[str]:
    """查询用户绑定的全部设备（快照按设备逐帧，一帧一事件）。

    排序（AC-43，T36）：默认设备帧固定为末帧——``is_default`` 升序（False=0 在前、
    True=1 在后），非默认帧之间按绑定主键 ``id`` 稳定排序；推送范围不变（仍推全部
    绑定设备，不改冻结契约），``_snapshot_d`` 形状零变更。
    """
    with get_session() as session:
        rows = (
            session.query(Device.device_id)
            .filter(Device.user_id == user_id)
            .order_by(Device.is_default.asc(), Device.id.asc())
            .all()
        )
        return [row[0] for row in rows]


def _log(conn, message: str) -> None:
    """统一日志（loguru + bind(tag)，server AGENTS.md；无 conn 时回退模块 logger）。"""
    logger = getattr(conn, "logger", None) or _module_logger
    logger.bind(tag=TAG).warning(message)


def load_transcribe_table() -> List[Dict[str, str]]:
    """转写映射表（§1.5）机器可读导出（测试逐行断言用；扩展新事件回设计份加行）。"""
    return [
        {"source": s, "source_field": f, "event": e, "d_fields": d}
        for (s, f, e, d) in TRANSCRIBE_TABLE_ROWS
    ]


def parse_device_payload(raw: str):
    """解析设备上行文本为 JSON 对象；非 JSON 返回 None（调用方整条丢弃）。"""
    try:
        obj = json.loads(raw)
    except (json.JSONDecodeError, TypeError):
        return None
    return obj if isinstance(obj, dict) else None


def __reset_for_test() -> None:
    """测试辅助：清空连接登记表 / 去重表 / 钳制告警记录 / 设备状态缓存（仅测试使用）。"""
    _app_connections.clear()
    _event_last_seen.clear()
    _clamp_warned.clear()
    _state_cache.clear()

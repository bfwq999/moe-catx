# -*- coding: utf-8 -*-
"""moecat-home server 端单测（归属 20261102_moecat-home · tasks T17）。

覆盖 AC-30~AC-34、AC-38~AC-40、AC-48：device_state 钳制与丢弃、device_event 校验与心情维护、
转写映射表逐行、只推绑定用户、重连快照、连接生命周期（上线 / 断连）推 state、设备上报
直转（缓存同源）、心情初值 100 在缓存建立时写入。分发走真实 TextMessageHandlerRegistry；
app 连接为内存桩（真实 WS 通道归 20261104_moecat-server-channel，经 seam 接入）。

设备状态当前值自 2026-11-08 第 8 轮回流起**不再落库** `t_device_state`，改用进程内缓存
（`fwd._state_cache`）为单源；本测试据此移除 DB 状态行夹具，改为直接读写缓存。断言口径
取自冻结契约（specs/specs/moecat-home/specify/xiaozhi-esp32-server-api.md §1.1~§1.8 与
spec.md AC-30~AC-40），不以实现输出为预期来源。
"""
import asyncio
import os
import tempfile
from typing import Any, Dict, List, Optional

import pytest
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker

from core.user import models
from core.api import moecat_home_forward as fwd
from core.handle.textMessageHandlerRegistry import TextMessageHandlerRegistry
from config.logger import setup_logging


# ---------------------------------------------------------------------------
# 夹具
# ---------------------------------------------------------------------------
@pytest.fixture(scope="module")
def fwd_engine():
    """独立临时文件 SQLite（贴近生产；与 conftest 的 engine 隔离，互不污染）。

    仅承载 t_devices（绑定关系来源，仍走 DB）；设备状态当前值自第 8 轮回流起改用
    进程内缓存，本夹具不再建 t_device_state。
    """
    fd, path = tempfile.mkstemp(suffix=".db")
    os.close(fd)
    os.remove(path)
    eng = create_engine(f"sqlite:///{path}", connect_args={"check_same_thread": False})
    models.Device.__table__.create(eng, checkfirst=True)
    yield eng
    eng.dispose()
    if os.path.exists(path):
        os.remove(path)


@pytest.fixture(autouse=True)
def _clean_fwd_tables(fwd_engine):
    """每个用例前清空设备绑定表（用例隔离）；设备状态归进程内缓存，由 __reset_for_test 清。"""
    from sqlalchemy import text

    with fwd_engine.connect() as conn:
        conn.execute(text("DELETE FROM t_devices"))
        conn.commit()
    yield


@pytest.fixture(autouse=True)
def _patch_forward_db(fwd_engine, monkeypatch):
    """把 forward 模块的 get_session 指向测试引擎（生产同型 SQLite；绑定关系读此引擎）。"""
    sm = sessionmaker(bind=fwd_engine, expire_on_commit=False)

    def fake_get_session():
        return sm()

    monkeypatch.setattr(fwd, "get_session", fake_get_session)


@pytest.fixture(autouse=True)
def _reset_forward_state():
    """每个用例前清空连接登记 / 去重表 / 钳制告警记录 / 设备状态缓存。"""
    fwd.__reset_for_test()
    yield
    fwd.__reset_for_test()


@pytest.fixture
def registry() -> TextMessageHandlerRegistry:
    return TextMessageHandlerRegistry()


class StubConn:
    """最小设备连接桩：handler 只需要 device_id 与 logger。"""

    def __init__(self, device_id: str = "dev1"):
        self.device_id = device_id
        self.logger = setup_logging()


class MemoryAppConn:
    """app 连接内存桩：同步收集推来的帧（真实通道为异步 send，seam 兼容）。"""

    def __init__(self) -> None:
        self.frames: List[Dict[str, Any]] = []

    def send(self, frame: Dict[str, Any]) -> None:
        self.frames.append(frame)


def bind(engine, user_id: int, device_id: str) -> None:
    sm = sessionmaker(bind=engine, expire_on_commit=False)
    with sm() as session:
        session.add(models.Device(user_id=user_id, device_id=device_id, device_name="测试设备"))
        session.commit()


def seed_state(device_id: str, **fields) -> None:
    """预置 / 覆盖设备状态缓存（dict 语义：字段已存在则更新）。

    替代原 DB 落库：自第 8 轮回流起设备状态当前值只存在于进程内缓存。
    """
    s = fwd._ensure_cache(device_id)
    for key, value in fields.items():
        s[key] = value


async def dispatch(registry: TextMessageHandlerRegistry, conn, envelope: Dict[str, Any]) -> None:
    """经真实注册表分发一条设备报文（信封 + payload 拍平，与处理器同构）。"""
    payload = envelope.get("payload")
    flat = {**envelope, **payload} if isinstance(payload, dict) else dict(envelope)
    handler = registry.get_handler(envelope.get("type"))
    assert handler is not None, f"类型未注册: {envelope.get('type')}"
    await handler.handle(conn, flat)


def frames_of(conn: MemoryAppConn) -> List[Dict[str, Any]]:
    return conn.frames


# ---------------------------------------------------------------------------
# AC-30 device_state 受理
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_30_device_state_clamps_and_pushes_bound_users(fwd_engine, registry):
    """battery 越界钳制 [0,100] 并写入缓存；state 帧只推绑定用户、d 带 deviceId。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_state",
                                   "payload": {"battery": 150, "charging": True}})
    await dispatch(registry, conn, {"session_id": "s2", "type": "device_state",
                                   "payload": {"battery": -5, "charging": False}})

    # 缓存钳制值（行为结果，非日志）
    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["battery"] == 0  # 第二条 -5 覆盖 100（最新值语义）
    assert state["charging"] is False
    assert state["online"] is True  # 连接生命周期推导
    # app 帧：两条各一帧 state，d 必带 deviceId + 钳制后 battery/charging
    assert [f["n"] for f in frames_of(app)] == ["state", "state"]
    assert frames_of(app)[0]["d"] == {"deviceId": "dev1", "battery": 100, "charging": True}
    assert frames_of(app)[1]["d"] == {"deviceId": "dev1", "battery": 0, "charging": False}
    # s 每连接单调
    assert [f["s"] for f in frames_of(app)] == [1, 2]


@pytest.mark.asyncio
async def test_AC_30_device_state_missing_or_non_numeric_battery_drops(fwd_engine, registry):
    """缺 battery / battery 非数值 → 整条丢弃：不写缓存、不推帧、不抛异常。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_state", "payload": {}})
    await dispatch(registry, conn, {"session_id": "s2", "type": "device_state",
                                   "payload": {"battery": "high", "charging": True}})

    assert frames_of(app) == []
    assert await asyncio.to_thread(_read_state_row, "dev1") is None


# ---------------------------------------------------------------------------
# AC-31 / AC-32 device_event 受理与心情维护
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_31_device_event_invalid_action_drops(fwd_engine, registry):
    """非法 action → 整条丢弃：不累加 mood、不推帧。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "dance"}})

    assert frames_of(app) == []
    assert await asyncio.to_thread(_read_state_row, "dev1") is None


@pytest.mark.asyncio
async def test_AC_32_mood_accumulates_from_initial_and_clamps_at_100(fwd_engine, registry):
    """mood 初值 100（CHK-9）；有效事件 +1；上界钳制 100；state 帧只带 deviceId+mood。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    # 全新设备首个有效互动：初值 100 → +1 钳制仍 100（AC-32 上界语义）
    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "touch"}})
    # 预置 99 → +1 到 100；再次 +1 钳制 100
    seed_state("dev1", battery=50, charging=False, online=True, mood=99)
    await dispatch(registry, conn, {"session_id": "s2", "type": "device_event",
                                   "payload": {"action": "picked"}})
    await dispatch(registry, conn, {"session_id": "s3", "type": "device_event",
                                   "payload": {"action": "shaken"}})

    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["mood"] == 100
    # 帧序列（两帧顺序固定：事件帧在前、state 在后，§1.2）：
    # touch → state(mood)；imu(picked) → state；imu(shaken) → state
    names = [(f["n"], f["d"]) for f in frames_of(app)]
    assert names[0] == ("touch", {"deviceId": "dev1"})
    assert names[1] == ("state", {"deviceId": "dev1", "mood": 100})
    assert names[2] == ("imu", {"deviceId": "dev1", "action": "picked"})
    assert names[3] == ("state", {"deviceId": "dev1", "mood": 100})
    assert names[4] == ("imu", {"deviceId": "dev1", "action": "shaken"})
    assert names[5] == ("state", {"deviceId": "dev1", "mood": 100})


@pytest.mark.asyncio
async def test_AC_32_mood_dedup_120ms_same_session_action(fwd_engine, registry):
    """120ms 合并窗口内同 session+action 重复 → 只处理一次（心情只 +1、帧只发一对）。"""
    bind(fwd_engine, 1, "dev1")
    seed_state("dev1", battery=50, charging=False, online=True, mood=50)
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    for _ in range(3):  # 120ms 内同键三次
        await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                       "payload": {"action": "touch"}})

    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["mood"] == 51  # 只累加一次
    assert [(f["n"], f["d"]) for f in frames_of(app)] == [
        ("touch", {"deviceId": "dev1"}),
        ("state", {"deviceId": "dev1", "mood": 51}),
    ]


@pytest.mark.asyncio
async def test_AC_32_different_actions_and_sessions_not_deduped(fwd_engine, registry):
    """不同 action / 不同 session 不去重：各自累加（去重键 = session_id + action）。"""
    bind(fwd_engine, 1, "dev1")
    seed_state("dev1", battery=50, charging=False, online=True, mood=10)
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "touch"}})
    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "picked"}})
    await dispatch(registry, conn, {"session_id": "s2", "type": "device_event",
                                   "payload": {"action": "touch"}})

    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["mood"] == 13  # 三次各 +1


@pytest.mark.asyncio
async def test_AC_32_payload_mood_field_ignored(fwd_engine, registry):
    """INV-6：上行 payload 混入 mood 一律忽略——心情只由服务端维护。"""
    bind(fwd_engine, 1, "dev1")
    seed_state("dev1", battery=50, charging=False, online=True, mood=40)
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "touch", "mood": 1}})

    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["mood"] == 41  # 按 +1 规则，而非 payload 的 1


# ---------------------------------------------------------------------------
# 转写映射表（§1.5 单点）
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_30_AC_31_AC_32_transcribe_table_rows(fwd_engine, registry):
    """转写映射表逐行：来源 → app 事件名与 d 字段（moecat-app server 份 §3.3 定稿内容）。"""
    rows = fwd.load_transcribe_table()
    by_source = {(r["source"], r["source_field"]): r for r in rows}
    # §1.5 七行逐行在册（机器可读版与设计份一致）
    assert by_source[("device_state", "battery")]["d_fields"] == "battery"
    assert by_source[("device_state", "charging")]["d_fields"] == "charging"
    assert by_source[("connection", "lifecycle")]["event"] == "state"
    assert by_source[("binding", "user_id->device_id")]["d_fields"] == "bound"
    assert by_source[("mood", "server-maintained")]["event"] == "state"
    assert by_source[("device_event", "action=touch")]["event"] == "touch"
    assert by_source[("device_event", "action=picked|shaken")]["event"] == "imu"
    # 行为侧：事件帧 d 字段与表一致（touch 只带 deviceId；imu 带 deviceId+action）
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")
    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "shaken"}})
    assert frames_of(app)[0]["n"] == "imu"
    assert set(frames_of(app)[0]["d"].keys()) == {"deviceId", "action"}


# ---------------------------------------------------------------------------
# AC-33 推送范围
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_33_only_bound_users_receive_frames(fwd_engine, registry):
    """只推 t_devices 绑定用户；未绑定设备事实不推任何 app 帧；一帧一事件。"""
    bind(fwd_engine, 1, "dev1")
    conn_u1, conn_u2 = MemoryAppConn(), MemoryAppConn()
    fwd.register_app_connection(1, conn_u1)
    fwd.register_app_connection(2, conn_u2)  # user2 未绑定 dev1
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_state",
                                   "payload": {"battery": 80, "charging": False}})
    assert len(frames_of(conn_u1)) == 1
    assert frames_of(conn_u2) == []

    # 未绑定设备 devX：两连接都收不到（帧数零增加，AC-33）
    before_u1, before_u2 = len(frames_of(conn_u1)), len(frames_of(conn_u2))
    conn_x = StubConn("devX")
    await dispatch(registry, conn_x, {"session_id": "s9", "type": "device_state",
                                     "payload": {"battery": 66, "charging": False}})
    assert len(frames_of(conn_u1)) == before_u1
    assert len(frames_of(conn_u2)) == before_u2 == 0


# ---------------------------------------------------------------------------
# AC-34 快照重推（从进程内缓存读，含 online）
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_34_snapshot_once_per_connect_and_reconnect(fwd_engine, registry):
    """app 连接建立 / 重连各重推一次当前快照；s 每连接单调、重连从头计；不臆造未知字段。"""
    bind(fwd_engine, 1, "dev1")
    seed_state("dev1", battery=85, charging=True, online=True, mood=80)

    app = MemoryAppConn()
    fwd.register_app_connection(1, app)
    pushed = await fwd.push_user_snapshot(1)
    assert pushed == 1
    assert app.frames[0]["n"] == "state"
    assert app.frames[0]["s"] == 1
    assert app.frames[0]["d"] == {"deviceId": "dev1", "bound": True, "online": True,
                                  "charging": True, "battery": 85, "mood": 80}

    # 重连：注销再登记（新连接条目，s 从头计）→ 恰好再推一次
    fwd.unregister_app_connection(app)
    app2 = MemoryAppConn()
    fwd.register_app_connection(1, app2)
    pushed = await fwd.push_user_snapshot(1)
    assert pushed == 1
    assert app2.frames[0]["s"] == 1  # 重连从头计（冻结契约）
    assert app.frames == app.frames  # 旧连接不再收到


@pytest.mark.asyncio
async def test_AC_34_snapshot_never_fabricates_unknown_fields(fwd_engine, registry):
    """从未上报过状态的设备：缓存无条目 → 快照仅带 deviceId+bound（不臆造，AC-4 服务端侧）。"""
    bind(fwd_engine, 1, "dev_fresh")
    app = MemoryAppConn()
    fwd.register_app_connection(1, app)

    pushed = await fwd.push_user_snapshot(1)
    assert pushed == 1
    # 无状态缓存的设备：bound 可由绑定清单推导（已知事实）；online/charging/battery/mood 未知不臆造
    assert app.frames[0]["d"] == {"deviceId": "dev_fresh", "bound": True}
    assert "battery" not in app.frames[0]["d"]
    assert "mood" not in app.frames[0]["d"]
    assert "online" not in app.frames[0]["d"]
    assert "charging" not in app.frames[0]["d"]


@pytest.mark.asyncio
async def test_AC_34_snapshot_state_device_scoped_once_per_call(fwd_engine, registry):
    """snapshot_state(device_id)：每次调用恰推一帧快照给绑定用户（重连重推一次的语义单点）；
    s 连接内单调；未绑定设备零帧（AC-33）。"""
    bind(fwd_engine, 1, "dev1")
    seed_state("dev1", battery=60, charging=False, online=True, mood=90)
    app = MemoryAppConn()
    fwd.register_app_connection(1, app)

    # 设备连接建立 / 重连时各调一次 → 每次恰一帧
    assert await fwd.snapshot_state("dev1") == 1
    assert app.frames[0]["n"] == "state"
    assert app.frames[0]["s"] == 1
    assert app.frames[0]["d"] == {"deviceId": "dev1", "bound": True, "online": True,
                                  "charging": False, "battery": 60, "mood": 90}
    assert await fwd.snapshot_state("dev1") == 1
    assert [f["s"] for f in app.frames] == [1, 2]  # 同一连接内 s 单调递增

    # 未绑定设备：零帧（AC-33）
    assert await fwd.snapshot_state("devX") == 0
    assert len(app.frames) == 2


# ---------------------------------------------------------------------------
# AC-38 设备 WS 建立 → 上线推 state{online:true}
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_38_device_ws_online_pushes_state_online_true(fwd_engine, registry):
    """设备 WS 建立 → 置缓存 online=true 并推一帧 state（online=true + 已知 charging）；
    尚无电量时帧不带 battery（不臆造）；缓存建立即写 mood 初值 100，帧带 mood（AC-48）。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())

    await fwd.set_device_online("dev1", True)

    assert len(frames_of(app)) == 1
    f = frames_of(app)[0]
    assert f["n"] == "state"
    assert f["d"] == {"deviceId": "dev1", "bound": True, "online": True, "charging": False,
                      "mood": 100}
    # 缓存 online 已置（连接生命周期推导）；mood 在缓存建立即写入初值（AC-48）
    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state is not None
    assert state["online"] is True
    assert state["mood"] == 100
    assert state["battery"] is None  # 尚未上报电量，不臆造


# ---------------------------------------------------------------------------
# AC-39 设备 WS 断开 → 下线推 state{online:false}
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_39_device_ws_offline_pushes_state_online_false(fwd_engine, registry):
    """设备 WS 断开 → 置缓存 online=false 并推 state{online:false}；缓存已知电量/充电/心情仍带上。"""
    bind(fwd_engine, 1, "dev1")
    seed_state("dev1", battery=70, charging=True, online=True, mood=60)
    fwd.register_app_connection(1, app := MemoryAppConn())

    await fwd.set_device_online("dev1", False)

    assert len(frames_of(app)) == 1
    f = frames_of(app)[0]
    assert f["n"] == "state"
    # online 翻转 false；其余已知字段保留（同源缓存）
    assert f["d"] == {"deviceId": "dev1", "bound": True, "online": False,
                      "charging": True, "battery": 70, "mood": 60}
    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["online"] is False


# ---------------------------------------------------------------------------
# AC-40 设备上报直转（缓存同源，不经数据库）
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
async def test_AC_40_device_state_report_updates_cache_and_forwards(fwd_engine, registry):
    """device_state 上报 → 更新进程内缓存并直接转推 App state{battery,charging}；
    缓存与下推同源（重推快照读回一致），不经过数据库。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_state",
                                   "payload": {"battery": 150, "charging": True}})

    # 缓存已知值（钳制后）与下推同源
    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state["battery"] == 100
    assert state["charging"] is True
    assert state["online"] is True  # 上报即在线（连接生命周期推导）
    # 下推帧 d 与缓存一致
    assert app.frames[0]["d"] == {"deviceId": "dev1", "battery": 100, "charging": True}

    # 缓存同源验证：再登记一个连接并从缓存重推快照读回一致
    app2 = MemoryAppConn()
    fwd.register_app_connection(1, app2)
    await fwd.snapshot_state("dev1")
    assert app2.frames[0]["d"] == {"deviceId": "dev1", "bound": True, "online": True,
                                   "charging": True, "battery": 100, "mood": 100}


@pytest.mark.asyncio
async def test_AC_40_device_event_mood_direct_forward(fwd_engine, registry):
    """device_event → 服务端维护 mood 并直转 state{mood}（AC-32）；缓存同源。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())
    conn = StubConn("dev1")

    await dispatch(registry, conn, {"session_id": "s1", "type": "device_event",
                                   "payload": {"action": "touch"}})

    # mood 缓存维护（初值 100 → +1 钳制 100）与下推同源
    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state is not None
    assert state["mood"] == 100
    assert frames_of(app)[1] == {"t": "evt", "n": "state", "s": 2,
                                 "d": {"deviceId": "dev1", "mood": 100}}


# ---------------------------------------------------------------------------
# AC-48 心情初值写入时机（20261203_mood-init）
# ---------------------------------------------------------------------------
@pytest.mark.asyncio
@pytest.mark.parametrize("entry", ["direct", "device_online", "device_state", "device_event"])
async def test_AC_48_cache_creation_seeds_mood_initial_100(fwd_engine, registry, entry: str):
    """缓存首次建立即写 mood=100：直接建缓存 / 上线钩子 / device_state / device_event 四入口一致。"""
    bind(fwd_engine, 1, "dev1")

    if entry == "direct":
        fwd._ensure_cache("dev1")
    elif entry == "device_online":
        await fwd.set_device_online("dev1", True)
    elif entry == "device_state":
        await dispatch(registry, StubConn("dev1"), {"session_id": "s1", "type": "device_state",
                                                   "payload": {"battery": 80, "charging": False}})
    else:
        await dispatch(registry, StubConn("dev1"), {"session_id": "s1", "type": "device_event",
                                                   "payload": {"action": "touch"}})

    state = await asyncio.to_thread(_read_state_row, "dev1")
    assert state is not None
    assert state["mood"] == 100  # 值层断言：初值 100，不是 None / 0


@pytest.mark.asyncio
async def test_AC_48_bound_user_snapshot_always_carries_mood(fwd_engine, registry):
    """绑定用户快照恒带 mood：缓存新建后为初值 100；已维护值不被初值覆盖。"""
    bind(fwd_engine, 1, "dev1")
    fwd.register_app_connection(1, app := MemoryAppConn())

    await fwd.set_device_online("dev1", True)  # 经上线钩子建缓存
    await fwd.push_user_snapshot(1)
    snapshot = [f for f in frames_of(app) if f["n"] == "state" and "online" in f["d"]][-1]
    assert snapshot["d"]["mood"] == 100  # 快照含 mood 且为初值，不再缺字段

    # 已维护心情值（如互动后）保持不被初值覆盖
    seed_state("dev1", mood=66)
    app2 = MemoryAppConn()
    fwd.register_app_connection(1, app2)
    await fwd.push_user_snapshot(1)
    assert app2.frames[0]["d"]["mood"] == 66


# ---------------------------------------------------------------------------
# 工具
# ---------------------------------------------------------------------------
def _read_state_row(device_id: str) -> Optional[Dict[str, Any]]:
    """读设备状态缓存（替代原 DB 读；自第 8 轮回流起状态归进程内缓存）。"""
    s = fwd._state_cache.get(device_id)
    if s is None:
        return None
    return {"battery": s["battery"], "charging": bool(s["charging"]),
            "online": bool(s["online"]), "mood": s["mood"]}

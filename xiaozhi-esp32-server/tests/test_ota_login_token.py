# -*- coding: utf-8 -*-
"""AC-12 派生单测：OTA 为已绑定设备下发可被统一鉴权校验的真实用户 JWT。

OTA 是设备侧请求、不携带用户 Bearer 态，本组用例验证服务端按 t_devices
绑定关系为真实用户签发（与登录接口同密钥 / 同 payload），且未绑定设备
不拿到任何登录态、WS 的 HMAC token 原逻辑不变。
"""
import json
from unittest.mock import AsyncMock, MagicMock

import jwt
import pytest
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker
from sqlalchemy.pool import StaticPool

import core.api.ota_handler as ota_mod
from core.api.ota_handler import OTAHandler
from core.user.jwt_util import get_jwt_secret
from core.user.models import Device, User

SECRET = "sleep-ota-jwt-secret"
CONFIG = {
    "server": {
        "auth_key": "device-hmac-key",
        "auth": {"enabled": True},
        "port": 8000,
        "http_port": 8003,
        "websocket": "ws://10.0.2.2:8000/xiaozhi/v1/",
    },
    "auth": {"jwt_secret": SECRET},
}


@pytest.fixture
def bound_db(monkeypatch):
    """独立会话工厂：只建 t_users / t_devices，不依赖根级 conftest 的库表集合。"""
    eng = create_engine(
        "sqlite://",
        connect_args={"check_same_thread": False},
        poolclass=StaticPool,
    )
    User.__table__.create(eng)
    Device.__table__.create(eng)
    factory = sessionmaker(bind=eng, expire_on_commit=False)
    monkeypatch.setattr("core.user.database.get_session", factory)
    yield factory
    eng.dispose()


@pytest.fixture
def handler(monkeypatch):
    h = OTAHandler(CONFIG)
    monkeypatch.setattr(h, "_refresh_bin_cache_if_needed", lambda: None)
    monkeypatch.setattr(ota_mod, "get_local_ip", lambda: "10.0.2.2")
    return h


def _request(device_id="dev1"):
    req = MagicMock()
    req.method = "POST"
    req.headers = {
        "device-id": device_id,
        "client-id": "cid",
        "device-version": "1.0.0",
    }
    req.text = AsyncMock(return_value="{}")
    return req


def _seed(factory, device_id="dev1", user_id=7, with_user=True):
    session = factory()
    if with_user:
        session.add(User(id=user_id, username="sleep-user", password_hash="x"))
    session.add(Device(
        user_id=user_id, device_id=device_id, device_name="qemu", is_default=True,
    ))
    session.commit()
    session.close()


def _ws(resp):
    return json.loads(resp.text)["websocket"]


@pytest.mark.asyncio
async def test_AC_12_bound_device_gets_verifiable_user_token(handler, bound_db):
    """已绑定设备拿到真实用户 JWT：可用统一鉴权单点密钥解出真实 sub。"""
    _seed(bound_db)
    resp = await handler.handle_post(_request())
    ws = _ws(resp)
    assert "user_token" in ws and ws["user_token"]
    payload = jwt.decode(ws["user_token"], get_jwt_secret(CONFIG), algorithms=["HS256"])
    assert payload["sub"] == "7" and payload["username"] == "sleep-user"
    assert payload["exp"] > 0
    # 设备 WS 的 HMAC token 原逻辑不变，双凭据并存
    assert isinstance(ws["token"], str) and ws["token"]


@pytest.mark.asyncio
async def test_AC_12_unbound_device_gets_no_login_state(handler, bound_db):
    """未绑定设备不下发登录态，也不加任何鉴权豁免。"""
    resp = await handler.handle_post(_request("unbound-dev"))
    ws = _ws(resp)
    assert "user_token" not in ws
    assert isinstance(ws["token"], str) and ws["token"]
    assert json.loads(resp.text)["binding"]["bound"] is False


@pytest.mark.asyncio
async def test_AC_12_missing_user_record_fails_closed(handler, bound_db):
    """绑定记录指向不存在的用户时 Fail-closed，不伪造身份、不下发令牌。"""
    _seed(bound_db, with_user=False, user_id=99)
    resp = await handler.handle_post(_request())
    assert "user_token" not in _ws(resp)

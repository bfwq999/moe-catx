# -*- coding: utf-8 -*-
"""IP-18（断言③）：OTA 响应恒携带唤醒词三键 AC-134（20261118_wakenet-switch）。

真实依赖：OTAHandler.handle_post 生产响应装配 + t_devices 真库查询（临时库）。
锁定口径：wake_word 恒携带（未设置/已清空/未绑定 = 默认 wn9l_nihaoxiaozhi_tts3）；
wake_word_text 随清单；wake_model_url 为该模型下载根绝对地址；既有键
（server_time/firmware/websocket/binding）零变更；bot_name(_pinyin) 键不再出现。
运行：cd xiaozhi-esp32-server && pytest tests/test_wake_word_ota.py -v
"""
import json
from unittest.mock import AsyncMock, MagicMock

import pytest
from aiohttp.test_utils import make_mocked_request
from sqlalchemy import create_engine
from sqlalchemy.orm import sessionmaker
from sqlalchemy.pool import StaticPool

import core.api.ota_handler as ota_mod
from core.api.ota_handler import OTAHandler
from core.user.models import Device, User
from core.wake_words import DEFAULT_WAKE_WORD

ALT_MODEL = "wn9_hilexin"

SECRET = "wake-word-ota-secret"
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
def ota_db(monkeypatch):
    """独立会话工厂：只建 t_users / t_devices（含 wake_word 列）。"""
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
    # 真实 yarl URL：wake_model_url 按 with_path 生成绝对地址
    from yarl import URL

    req.url = URL("http://10.0.2.2:8003/xiaozhi/ota")
    return req


def _seed(factory, device_id="dev1", user_id=7, wake_word=None):
    session = factory()
    session.add(User(id=user_id, username="ota-user", password_hash="x"))
    session.add(Device(user_id=user_id, device_id=device_id, device_name="ota",
                       is_default=True, wake_word=wake_word))
    session.commit()
    session.close()


async def _post(handler, device_id="dev1") -> dict:
    resp = await handler.handle_post(_request(device_id))
    assert resp.status == 200
    return json.loads(resp.text)


class TestOtaWakeWord_AC134:
    async def test_AC134_carries_alt_word_when_set(self, ota_db, handler):
        """设置非默认词 → wake_word=所选值、text 随清单、url=不含模型段的下载根
        （20261122 缺陷修复：base 携带模型段会使 WS 换词复用后拼出双段 404）。"""
        _seed(ota_db, wake_word=ALT_MODEL)
        body = await _post(handler)
        assert body["wake_word"] == ALT_MODEL
        assert body["wake_word_text"] == "嗨乐鑫"
        # wake_model_url = 下载根（固件拼 <base>/<model>/manifest.json），模型名不得混入 base
        assert body["wake_model_url"].endswith("/xiaozhi/wake-model/")
        assert ALT_MODEL not in body["wake_model_url"]
        assert body["wake_model_url"].startswith("http://")

    async def test_AC134_carries_default_when_unset_or_cleared(self, ota_db, handler):
        """未设置（NULL）→ 恒携带三键、wake_word 落默认词（AC-134 DEC-2 口径）。"""
        _seed(ota_db, wake_word=None)
        body = await _post(handler)
        assert body["wake_word"] == DEFAULT_WAKE_WORD
        assert body["wake_word_text"] == "你好小智"
        assert body["wake_model_url"].endswith("/xiaozhi/wake-model/")

    async def test_AC134_carries_default_when_unbound(self, ota_db, handler):
        """设备未绑定 → 三键仍恒携带（默认词）。"""
        body = await _post(handler, device_id="no-such-device")
        assert body["wake_word"] == DEFAULT_WAKE_WORD
        assert body["wake_word_text"] == "你好小智"

    async def test_AC134_bot_name_keys_gone(self, ota_db, handler):
        """bot_name / bot_name_pinyin 键不再出现（AC-138 响应面）。"""
        _seed(ota_db, wake_word=ALT_MODEL)
        body = await _post(handler)
        assert "bot_name" not in body
        assert "bot_name_pinyin" not in body

    async def test_AC134_existing_keys_unchanged(self, ota_db, handler):
        """既有键零变更：server_time / firmware / websocket / binding 在位。"""
        _seed(ota_db, wake_word=ALT_MODEL)
        body = await _post(handler)
        assert "server_time" in body and "firmware" in body
        assert "websocket" in body and "binding" in body
        assert body["binding"]["bound"] is True

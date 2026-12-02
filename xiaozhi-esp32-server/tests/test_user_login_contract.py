# -*- coding: utf-8 -*-
"""登录端点契约单测：AC-4 / AC-5 / AC-6 / AC-7 / AC-11。

断言到值类型与字段结构层：成功响应 data.token 为非空字符串、
data.registered 为 bool；失败响应无 data / 无 success 键。
测试库为临时文件 SQLite，用例间清理，不连生产库。
"""
import pytest

import core.user.models as models
from core.user.login import UserLogin


@pytest.fixture
def login_env(engine, session_factory, monkeypatch):
    """准备 t_users 表并把登录模块的 get_session 指向测试库。"""
    models.User.__table__.create(engine, checkfirst=True)

    def fake_get_session():
        return session_factory()

    monkeypatch.setattr("core.user.login.get_session", fake_get_session)
    yield session_factory
    with engine.connect() as conn:
        from sqlalchemy import text

        conn.execute(text("DELETE FROM t_users"))
        conn.commit()


def _login(phone="13800138000", code="123456"):
    return UserLogin(config={"auth": {"jwt_secret": "login-contract-secret"}}).login_by_phone(
        phone, code
    )


def test_AC_4_success_response_shape(login_env):
    """AC-4：合法手机号+6 位码 → 统一响应体，data 三个字段齐全且类型正确。"""
    result = _login()
    assert result["ok"] is True
    assert "success" not in result
    assert isinstance(result["data"]["token"], str) and result["data"]["token"]
    assert isinstance(result["data"]["user"], dict)
    assert isinstance(result["data"]["registered"], bool)
    assert result["data"]["registered"] is True


@pytest.mark.parametrize(
    "phone,code,label",
    [
        ("1380013800", "123456", "AC-4 手机号不足 11 位"),
        ("13800138000", "12a456", "AC-4 验证码非 6 位数字"),
        ("", "123456", "AC-4 手机号为空"),
        ("13800138000", "", "AC-4 验证码为空"),
    ],
)
def test_AC_4_invalid_params_no_token(login_env, phone, code, label):
    """AC-4：参数/凭证非法 → ok=false、带 code、无 data、不签发 token。"""
    result = _login(phone, code)
    assert result["ok"] is False, label
    assert result["code"], label
    assert "message" in result, label
    assert "data" not in result, label
    assert "success" not in result, label


def test_AC_5_login_creates_user_once(login_env):
    """AC-5：首次登录即注册、再次登录不产生第二条注册事实。"""
    first = _login()
    second = _login()
    assert first["data"]["registered"] is True
    assert second["data"]["registered"] is False
    with login_env() as session:
        users = session.query(models.User).filter(models.User.username == "13800138000").all()
        assert len(users) == 1


def test_AC_6_token_is_server_issued_jwt(login_env):
    """AC-6：token 只由服务端签发，可解出 sub 且等于新建用户 ID。"""
    import jwt

    result = _login()
    payload = jwt.decode(
        result["data"]["token"], "login-contract-secret", algorithms=["HS256"]
    )
    assert payload["sub"] == str(result["data"]["user"]["id"])
    assert payload["username"] == "13800138000"
    assert "exp" in payload


def test_AC_7_server_side_credential_source(login_env):
    """AC-7 服务端侧：每次登录签发独立 token，凭据唯一来源为服务端响应。"""
    first = _login()
    second = _login("13900139000")
    assert first["data"]["token"] != second["data"]["token"]
    assert first["data"]["user"]["id"] != second["data"]["user"]["id"]


def test_AC_11_disabled_account_rejects(login_env):
    """AC-11/边界：账号禁用 → 统一失败响应、不签发 token。"""
    _login(phone="13700137000")
    with login_env() as session:
        user = session.query(models.User).filter(models.User.username == "13700137000").one()
        user.is_active = False
        session.commit()
    result = _login(phone="13700137000")
    assert result["ok"] is False
    assert result["code"] == "UNAUTHORIZED"
    assert "data" not in result


def test_sms_reserved_accepts_valid_phone(login_env):
    """发送验证码（预留接口）：合法手机号 → 已受理应答，零短信通道不下发。"""
    result = UserLogin(config={"auth": {"jwt_secret": "login-contract-secret"}}).send_sms_code(
        "13800138000"
    )
    assert result["ok"] is True
    assert result["data"]["sent"] is True
    assert result["data"]["reserved"] is True


@pytest.mark.parametrize(
    "phone,label",
    [
        ("1380013800", "手机号不足 11 位"),
        ("12a45678901", "手机号含非数字"),
        ("", "手机号为空"),
    ],
)
def test_sms_reserved_rejects_invalid_phone(login_env, phone, label):
    """发送验证码（预留接口）：参数非法 → INVALID_PARAM、无 data。"""
    result = UserLogin(config={"auth": {"jwt_secret": "login-contract-secret"}}).send_sms_code(
        phone
    )
    assert result["ok"] is False, label
    assert result["code"] == "INVALID_PARAM"
    assert "data" not in result

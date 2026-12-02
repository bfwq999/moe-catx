"""http_server 路由注册回归测试。

锁定缺陷：睡眠主题包下发路由登记时，把 app.router.add_route 语句混进
app.add_routes([...]) 列表字面量且漏了逗号，导致 core.http_server 在
import 阶段抛 SyntaxError，整个服务端无法启动。
"""
import asyncio
import importlib
from pathlib import Path
from unittest.mock import MagicMock

import pytest

# 构造 SimpleHttpServer 时需要替身化的处理器：仅验证路由装配，不触发真实资源加载
HANDLER_NAMES = (
    "OTAHandler",
    "VisionHandler",
    "EmojiHandler",
    "XiaozhiThemeHandler",
    "ClockHandler",
    "SleepHandler",
    "AlarmHandler",
    "VoiceprintHandler",
    "UserHandler",
    "DeviceHandler",
)

# 本次缺陷涉及的路由：主题包下发（新增）与睡眠播放（既有），按惯例均为 GET + OPTIONS
EXPECTED_SLEEP_ROUTES = {
    ("GET", "/xiaozhi/sleep/theme/update/{scene_id}"),
    ("OPTIONS", "/xiaozhi/sleep/theme/update/{scene_id}"),
    ("GET", "/xiaozhi/sleep/play/{scene_id}"),
    ("OPTIONS", "/xiaozhi/sleep/play/{scene_id}"),
}

# 设备接口家族（20261107_device_manage F-CHA-02 契约路径）。锁定缺陷：生产路由表
# 只注册了旧版遗留路径 /xiaozhi/device/default，冻结契约路径 /xiaozhi/device/set-default
# 漏注册——移动端切换设备 / 注册后设默认 POST 404，comm 层静默判失败，界面无任何响应。
EXPECTED_DEVICE_ROUTES = {
    ("POST", "/xiaozhi/device/bind"),
    ("OPTIONS", "/xiaozhi/device/bind"),
    ("GET", "/xiaozhi/device/list"),
    ("OPTIONS", "/xiaozhi/device/list"),
    ("DELETE", "/xiaozhi/device/unbind/{device_id}"),
    ("OPTIONS", "/xiaozhi/device/unbind/{device_id}"),
    ("POST", "/xiaozhi/device/set-default"),
    ("OPTIONS", "/xiaozhi/device/set-default"),
    ("POST", "/xiaozhi/device/default"),
    ("OPTIONS", "/xiaozhi/device/default"),
    ("POST", "/xiaozhi/device/role"),
    ("OPTIONS", "/xiaozhi/device/role"),
}


class _RoutesRegistered(Exception):
    """路由表装配完成后中断 start() 的驻留循环，避免测试真的监听端口。"""


def test_http_server_source_compiles():
    """源文件必须能被真实编译：旧实现在此处抛 SyntaxError，import 直接失败。"""
    path = Path(__file__).resolve().parents[1] / "core" / "http_server.py"
    compile(path.read_text(encoding="utf-8"), str(path), "exec")


def _capture_registered_routes(monkeypatch):
    """替身化处理器后真实执行 start() 的路由装配，返回 (method, path) 已登记集合。"""
    http_server = importlib.import_module("core.http_server")

    for name in HANDLER_NAMES:
        monkeypatch.setattr(http_server, name, lambda *args, **kwargs: MagicMock())
    monkeypatch.setattr(http_server, "init_db", lambda config: None)

    captured = []

    class FakeApp:
        def __init__(self, **kwargs):
            pass

        def add_routes(self, routes):
            captured.extend(routes)
            raise _RoutesRegistered()

    monkeypatch.setattr(http_server.web, "Application", FakeApp)

    server = http_server.SimpleHttpServer(
        {
            "server": {"ip": "127.0.0.1", "http_port": 8003},
            "read_config_from_api": True,
        }
    )

    with pytest.raises(_RoutesRegistered):
        asyncio.run(server.start())

    # 列表里只允许是路由定义对象，防止再把语句或 add_route 返回值混入
    assert all(hasattr(route, "method") and hasattr(route, "path") for route in captured)
    return {(route.method, route.path) for route in captured}


def test_sleep_routes_registered(monkeypatch):
    """真实执行 start() 的路由装配，断言四条睡眠路由均为合法的 RouteDef 且已登记。"""
    registered = _capture_registered_routes(monkeypatch)
    assert EXPECTED_SLEEP_ROUTES <= registered


def test_device_routes_registered(monkeypatch):
    """设备接口家族按冻结契约登记：set-default 契约路径与旧版 default 别名双路同在。"""
    registered = _capture_registered_routes(monkeypatch)
    assert EXPECTED_DEVICE_ROUTES <= registered

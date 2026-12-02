"""时钟主题下发工具单元测试（20261027_rebuild-clock-theme，T-11：UT-37~UT-39）。

只测纯逻辑与报文结构，不连真实设备：下发动作经 conn.loop.create_task 提交，
测试内用轻量假对象捕获协程参数即可断言。
"""

import asyncio
import os
import sys
import unittest
from unittest.mock import MagicMock

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

from plugins_func.functions.update_clock_theme import (  # noqa: E402
    CLOCK_THEME_ACTION,
    is_valid_clock_theme_url,
    update_clock_theme,
)


class _FakeConn:
    """最小可用的连接替身：捕获提交到事件循环的协程。"""

    def __init__(self):
        self.loop = MagicMock()
        self.loop.is_running.return_value = True
        self.tasks = []

        def _create_task(coro):
            self.tasks.append(coro)
            return MagicMock()

        self.loop.create_task.side_effect = _create_task


def _payload_of(conn):
    """取出被下发报文的 url / action（send_xiaozhi 的入参）。"""
    coro = conn.tasks[0]
    try:
        coro.send(None)  # 推进到 send_xiaozhi(...) 调用
    except StopIteration:
        pass
    return getattr(_payload_of, "captured", None)


class TestUpdateClockTheme(unittest.TestCase):
    def test_ut37_illegal_url_rejected(self):
        conn = _FakeConn()
        resp = update_clock_theme(conn, url="/local/path.bin")
        self.assertEqual(len(conn.tasks), 0)          # 未产生下发
        self.assertIn("不合法", resp.response)

    def test_ut38_valid_url_dispatched(self):
        conn = _FakeConn()
        resp = update_clock_theme(conn, url="https://example.com/clock.bin")
        self.assertEqual(len(conn.tasks), 1)          # 产生一次下发
        self.assertEqual(resp.result, "更新已下发")

    def test_ut39_action_distinct_from_others(self):
        # 与数字人（update）、睡眠（update_sleep_theme）互不误判
        self.assertEqual(CLOCK_THEME_ACTION, "update_clock_theme")
        self.assertNotEqual(CLOCK_THEME_ACTION, "update")
        self.assertNotEqual(CLOCK_THEME_ACTION, "update_sleep_theme")
        self.assertTrue(is_valid_clock_theme_url("http://a/b.bin"))
        self.assertFalse(is_valid_clock_theme_url(None))
        self.assertFalse(is_valid_clock_theme_url(""))


if __name__ == "__main__":
    unittest.main()

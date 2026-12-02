"""时钟下发任务终态语义单元测试（clock-theme 失败上报对齐）。

核心契约：MCP 工具受理成功 ≠ 下载成功——任务终态唯一事实源是设备上报的
notifications/clock-download-progress 的 status（success/failed）：
  · status=success  ⇒ completed（progress 强制 100）；
  · status=failed   ⇒ failed（设备已保持当前主题，detail 给出原因）；
  · status=downloading / 缺省 ⇒ 仅刷进度，不改终态；
  · 设备长时间不上报 ⇒ 服务端看门狗兜底落 failed（finish_task）。
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))

from core.api.clock_task_store import (  # noqa: E402
    create_task,
    finish_task,
    get_task,
    update_clock_progress,
    update_progress,
)


class TestClockTaskTerminalStates(unittest.TestCase):
    def setUp(self):
        self.task = create_task(1, "dev-1", "http://x/c.bin")
        self.task_id = self.task["task_id"]

    def test_created_is_pending(self):
        self.assertEqual(self.task["status"], "pending")

    def test_accept_only_marks_downloading_not_completed(self):
        # 受理成功（_push_task）只置 downloading，不得直接判成
        update_progress(self.task_id, 0, 0, 0, status="downloading")
        task = get_task(self.task_id)
        self.assertEqual(task["status"], "downloading")

    def test_device_failed_marks_failed(self):
        update_progress(self.task_id, 0, 0, 0, status="downloading")
        ok = update_clock_progress(self.task_id, -1, 0, 0,
                                   device_id="dev-1", status="failed")
        self.assertTrue(ok)
        task = get_task(self.task_id)
        self.assertEqual(task["status"], "failed")
        self.assertTrue(task["detail"])

    def test_device_success_marks_completed_with_progress_100(self):
        update_progress(self.task_id, 0, 0, 0, status="downloading")
        ok = update_clock_progress(self.task_id, -1, 123, 456,
                                   device_id="dev-1", status="success")
        self.assertTrue(ok)
        task = get_task(self.task_id)
        self.assertEqual(task["status"], "completed")
        self.assertEqual(task["progress"], 100)

    def test_downloading_notice_keeps_status_and_updates_bytes(self):
        update_progress(self.task_id, 0, 0, 0, status="downloading")
        update_clock_progress(self.task_id, -1, 100, 0,
                              device_id="dev-1", status="downloading")
        task = get_task(self.task_id)
        self.assertEqual(task["status"], "downloading")   # 未到终态
        self.assertEqual(task["received"], 100)

    def test_watchdog_fallback_marks_failed(self):
        # 看门狗兜底：超时仍停在 downloading ⇒ finish_task failed
        update_progress(self.task_id, 0, 0, 0, status="downloading")
        finish_task(self.task_id, "failed", "设备下载超时，已保持当前主题")
        task = get_task(self.task_id)
        self.assertEqual(task["status"], "failed")


if __name__ == "__main__":
    unittest.main()

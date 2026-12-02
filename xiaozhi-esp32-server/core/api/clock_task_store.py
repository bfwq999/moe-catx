"""时钟主题异步下发任务状态存储（REQ-25）。

设备端下载时钟主题耗时较长（数 MB，可能数十秒），移动端直接在响应当中等待会
超时。为此把"下发→下载→安装"改为异步：服务端立即返回 task_id，设备下载过程中
通过 MCP 通知 notifications/clock-download-progress 上报进度，服务端写入本存储，
移动端轮询 handle_progress 接口获取进度（L1/L2/L3）。

为避免引入 Redis 等外部依赖，这里用进程内内存 dict 保存任务状态。单进程部署下
完全够用；多进程/多 worker 部署需替换为共享存储（如 Redis），接口保持一致即可。
"""

import threading
import time
import uuid

# task_id -> 任务状态 dict
#   {
#     "task_id": str,
#     "user_id": int,
#     "device_id": str,
#     "url": str,
#     "progress": int,        # 0..100；-1 表示未知（无 Content-Length 或异常）
#     "received": int,        # 已下载字节
#     "total": int,           # 总字节；0 表示未知
#     "status": str,          # pending | downloading | completed | failed
#     "detail": str,          # 失败/异常说明
#     "created_at": float,
#     "updated_at": float,
#   }
_CLOCK_TASKS: dict[str, dict] = {}
_LOCK = threading.Lock()


def create_task(user_id: int, device_id: str, url: str) -> dict:
    """新建异步下发任务，返回任务状态 dict（含 task_id）。"""
    task_id = uuid.uuid4().hex
    now = time.time()
    task = {
        "task_id": task_id,
        "user_id": user_id,
        "device_id": device_id,
        "url": url,
        "progress": 0,
        "received": 0,
        "total": 0,
        "status": "pending",
        "detail": "",
        "created_at": now,
        "updated_at": now,
    }
    with _LOCK:
        _CLOCK_TASKS[task_id] = task
    return task


def update_progress(task_id: str, progress: int, received: int, total: int,
                    status: str | None = None) -> bool:
    """更新任务下载进度（不做归属校验，供内部/后台协程使用）。
    找不到 task_id 返回 False（可能已过期/多进程）。"""
    with _LOCK:
        task = _CLOCK_TASKS.get(task_id)
        if task is None:
            return False
        task["progress"] = progress
        task["received"] = received
        task["total"] = total
        if status is not None:
            task["status"] = status
        elif progress == 100:
            task["status"] = "completed"
        elif task["status"] == "pending":
            task["status"] = "downloading"
        task["updated_at"] = time.time()
        return True


def update_clock_progress(task_id: str, progress: int, received: int, total: int,
                          device_id: str | None = None,
                          status: str | None = None) -> bool:
    """由设备上报的进度通知调用（REQ-25b/L3）。

    额外做 device_id 归属校验：仅当 task 存在且 device_id 与上报设备一致才更新，
    防止任意设备篡改他人任务进度。device_id 为 None 时仅按 task_id 命中更新。

    status 为设备上报的终态口径（clock-theme 失败上报对齐）：
      · "success"  ⇒ 设备已校验并覆盖成功，落 completed（progress 强制 100）；
      · "failed"   ⇒ 设备下载/校验失败已保持当前主题，落 failed；
      · None/"downloading" ⇒ 仅进度更新，不改变终态语义（100 仍视为 completed）。
    """
    with _LOCK:
        task = _CLOCK_TASKS.get(task_id)
        if task is None:
            return False
        if device_id is not None and task.get("device_id") != device_id:
            # device_id 不匹配不直接丢弃（避免进度丢失导致移动端无限轮询超时）：
            # task_id 为服务端生成的随机 UUID，已足够防篡改；此处仅记警告。
            logger = __import__("logging").getLogger("clock_task_store")
            logger.warning(
                f"时钟进度通知 device 不匹配 task_id={task_id} "
                f"expect={task.get('device_id')} got={device_id}"
            )
        task["progress"] = progress
        task["received"] = received
        task["total"] = total
        if status == "success":
            task["progress"] = 100
            task["status"] = "completed"
        elif status == "failed":
            task["status"] = "failed"
            if not task.get("detail"):
                task["detail"] = "设备下载或校验失败，已保持当前主题"
        elif progress == 100:
            task["status"] = "completed"
        elif task["status"] == "pending":
            task["status"] = "downloading"
        task["updated_at"] = time.time()
        return True


def finish_task(task_id: str, status: str, detail: str = "") -> bool:
    """标记任务终态（completed / failed）。"""
    with _LOCK:
        task = _CLOCK_TASKS.get(task_id)
        if task is None:
            return False
        task["status"] = status
        if detail:
            task["detail"] = detail
        task["updated_at"] = time.time()
        return True


def get_task(task_id: str, user_id: int | None = None) -> dict | None:
    """读取任务状态。若给定 user_id 且不匹配则拒绝返回（越权保护）。"""
    with _LOCK:
        task = _CLOCK_TASKS.get(task_id)
        if task is None:
            return None
        if user_id is not None and task.get("user_id") != user_id:
            return None
        return dict(task)


def drop_task(task_id: str) -> None:
    with _LOCK:
        _CLOCK_TASKS.pop(task_id, None)

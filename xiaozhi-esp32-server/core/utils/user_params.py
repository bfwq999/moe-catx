"""
用户参数表模块 (user_params)

提供以 (user_id_, key_) 为主键的用户参数存储表，支持短字符串值
(str_value_) 与长文本值 (clob_value_) 两类值的存取，以及参数说明
(description_)。

数据持久化在 data/user_params.json，进程内通过内存字典缓存并提供
线程安全的读写接口。
"""

import os
import json
import threading

# 持久化文件路径（位于项目 data 目录下）
_DATA_DIR = os.path.join(
    os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "data"
)
_STORE_PATH = os.path.join(_DATA_DIR, "user_params.json")

# 内存缓存：(user_id_, key_) -> {user_id_, key_, str_value_, clob_value_, description_}
_params = {}
_lock = threading.RLock()

TAG = __name__


def _load():
    """从 JSON 文件加载参数表到内存（仅在未加载时）。"""
    global _params
    if _params:
        return
    if not os.path.exists(_STORE_PATH):
        _params = {}
        return
    try:
        with open(_STORE_PATH, "r", encoding="utf-8") as f:
            raw = json.load(f)
        for item in raw:
            _params[(item["user_id_"], item["key_"])] = item
    except Exception:
        _params = {}


def _persist():
    """将内存中的参数表写回 JSON 文件。"""
    os.makedirs(_DATA_DIR, exist_ok=True)
    with open(_STORE_PATH, "w", encoding="utf-8") as f:
        json.dump(
            list(_params.values()),
            f,
            ensure_ascii=False,
            indent=4,
        )


def save_str_value(user_id_, key_, str_value_, description_=None):
    """
    保存某用户的短字符串类型的参数值。

    Args:
        user_id_: 用户标识
        key_: 参数主键
        str_value_: 短字符串值
        description_: 参数说明（可选，未提供时保留原有说明）
    """
    with _lock:
        _load()
        pk = (user_id_, key_)
        record = _params.get(
            pk,
            {
                "user_id_": user_id_,
                "key_": key_,
                "str_value_": None,
                "clob_value_": None,
                "description_": None,
            },
        )
        record["user_id_"] = user_id_
        record["key_"] = key_
        record["str_value_"] = str_value_
        record["clob_value_"] = None
        if description_ is not None:
            record["description_"] = description_
        _params[pk] = record
        _persist()


def save_clob_value(user_id_, key_, clob_value_, description_=None):
    """
    保存某用户的长文本 (CLOB) 类型的参数值。

    Args:
        user_id_: 用户标识
        key_: 参数主键
        clob_value_: 长文本值
        description_: 参数说明（可选，未提供时保留原有说明）
    """
    with _lock:
        _load()
        pk = (user_id_, key_)
        record = _params.get(
            pk,
            {
                "user_id_": user_id_,
                "key_": key_,
                "str_value_": None,
                "clob_value_": None,
                "description_": None,
            },
        )
        record["user_id_"] = user_id_
        record["key_"] = key_
        record["clob_value_"] = clob_value_
        record["str_value_"] = None
        if description_ is not None:
            record["description_"] = description_
        _params[pk] = record
        _persist()


def get_str_value(user_id_, key_):
    """
    获取某用户的短字符串类型的参数值。

    Args:
        user_id_: 用户标识
        key_: 参数主键

    Returns:
        str | None: 对应的短字符串值；不存在或类型不匹配时返回 None
    """
    with _lock:
        _load()
        record = _params.get((user_id_, key_))
        if record is None:
            return None
        return record.get("str_value_")


def get_clob_value(user_id_, key_):
    """
    获取某用户的长文本 (CLOB) 类型的参数值。

    Args:
        user_id_: 用户标识
        key_: 参数主键

    Returns:
        str | None: 对应的长文本值；不存在或类型不匹配时返回 None
    """
    with _lock:
        _load()
        record = _params.get((user_id_, key_))
        if record is None:
            return None
        return record.get("clob_value_")

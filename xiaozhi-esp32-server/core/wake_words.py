# -*- coding: utf-8 -*-
"""唤醒词配置清单（清单真源：data/wakenet/wakenet.json，改配置重启生效）。

词清单与模型文件均落运行区 `data/wakenet/`：
- `wakenet.json`：词清单（`words: [{model, text, path, is_default}]`，其中
  `path` 为相对本目录的模型目录名）；
- `<path>/`：对应模型文件（_MODEL_INFO_ / wn9_data / wn9_index 等，md5 与
  esp-sr 2.4.7 原始模型一致）。

模块加载时读取一次 json（重启生效）；json 缺失/损坏/清空时回退内置兜底清单
并告警——保证服务不崩，但 json 是唯一真源，告警后须尽快修复配置。
清单外 model 不可被任何写入口接受。

消费点：① device bind/update 枚举校验（AC-132）；② `GET /xiaozhi/wake-words`
清单查询与 `GET /xiaozhi/wake-model/...` manifest/文件分发（AC-133）；
③ OTA 响应恒携带三键（AC-134）；④ WS 热更新帧（AC-135）；⑤ 提示词注入（AC-136）。
"""

import hashlib
import json
import logging
from pathlib import Path

TAG = __name__
_logger = logging.getLogger(__name__)

# 运行区配置根：data/wakenet/（清单 json 与模型目录都在这里）
WAKENET_DIR = Path(__file__).resolve().parent.parent / "data" / "wakenet"
CONFIG_PATH = WAKENET_DIR / "wakenet.json"

# 兜底清单：仅当 wakenet.json 缺失/损坏/清空时生效（正常时以 json 为唯一真源）
_FALLBACK_WORDS = [
    {"model": "wn9l_nihaoxiaozhi_tts3", "text": "你好小智"},
    {"model": "wn9_hilexin", "text": "嗨乐鑫"},
    {"model": "wn9_hiesp", "text": "Hi ESP"},
    {"model": "wn9_xiaoaitongxue", "text": "小爱同学"},
    {"model": "wn9_nihaoxiaoxin_tts", "text": "你好小鑫"},
    {"model": "wn9_himiaomiao_tts", "text": "嗨喵喵"},
    {"model": "wn9_nihaomiaoban_tts2", "text": "你好喵伴"},
    {"model": "wn9_nihaodongdong_tts2", "text": "你好东东"},
    {"model": "wn9_xiaomingtongxue_tts2", "text": "小明同学"},
]
_FALLBACK_DEFAULT = "wn9l_nihaoxiaozhi_tts3"


def _load_words():
    """读取 wakenet.json → (words, default_model)。

    words 元素形状：{"model", "text", "path"}（path = 相对 WAKENET_DIR 的模型
    目录名，缺省回退 model 名）；is_default 取第一个置 true 的条目，无则取首条。
    json 缺失/损坏/words 为空 → 回退内置兜底清单并告警（服务不崩）。
    """
    try:
        raw = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
        entries = raw.get("words")
        if not isinstance(entries, list) or not entries:
            raise ValueError("wakenet.json 的 words 为空或非数组")
        words = []
        default = None
        for e in entries:
            if not isinstance(e, dict):
                raise ValueError("words 条目非对象")
            model = e.get("model")
            text = e.get("text")
            if not isinstance(model, str) or not model:
                raise ValueError("words 条目缺 model")
            if not isinstance(text, str) or not text:
                raise ValueError(f"唤醒词 {model} 缺 text")
            path = e.get("path")
            if not isinstance(path, str) or not path:
                path = model  # path 缺省回退 model 名
            words.append({"model": model, "text": text, "path": path})
            if e.get("is_default") is True and default is None:
                default = model
        return words, (default or words[0]["model"])
    except Exception as e:  # noqa: BLE001——兜底路径：任何配置异常都回退内置清单
        _logger.warning(
            "唤醒词配置 %s 加载失败（%s），回退内置兜底清单（重启生效口径：修复 json 后重启）",
            CONFIG_PATH,
            e,
        )
        return [dict(w) for w in _FALLBACK_WORDS], _FALLBACK_DEFAULT


_WORDS, _DEFAULT_MODEL = _load_words()

# 默认唤醒词（设备 assets 出厂预置，未设置/已清空时 resolve 落到这里）
DEFAULT_WAKE_WORD = _DEFAULT_MODEL

# 词清单（对外消费形状保持 {"model","text",...}；path 供模型分发定位）
WAKE_WORDS = _WORDS

# 全部唤醒词展示文本集合（20261203_wakeword-match-source / AC-203）：服务端唤醒
# 识别（listen.detect 文本判定）唯一匹配真源——随 wakenet.json 词表演进、重启生效。
WAKE_WORD_TEXTS = {w["text"] for w in WAKE_WORDS}

_MODELS = {w["model"]: w for w in WAKE_WORDS}

# 模型文件根（运行区 data/wakenet/；旧导出名 MODELS_DIR 保留兼容既有引用）
MODELS_DIR = WAKENET_DIR


def is_valid(model) -> bool:
    """model 是否在清单内（非字符串一律 False）。"""
    return isinstance(model, str) and model in _MODELS


def text_of(model):
    """model → 词展示文本；清单外/None 返回 None。"""
    w = _MODELS.get(model) if isinstance(model, str) else None
    return w["text"] if w else None


def resolve(model) -> str:
    """OTA 恒携带口径（AC-134）：None/空/清单外 ⇒ 默认词；合法 ⇒ 原值。"""
    return model if is_valid(model) else DEFAULT_WAKE_WORD


def model_dir(model):
    """模型目录 Path（data/wakenet/<path>）；非法模型返回 None（防穿越：model 必须命中清单）。"""
    if not is_valid(model):
        return None
    return WAKENET_DIR / _MODELS[model]["path"]


def manifest(model):
    """模型文件清单（AC-133）：[{name,size,sha256}]；非法模型/目录缺失 → None。

    文件名取目录内普通文件排序；sha256 为文件字节摘要（64 hex 小写）。
    """
    d = model_dir(model)
    if d is None or not d.is_dir():
        return None
    files = []
    for p in sorted(d.iterdir()):
        if not p.is_file():
            continue
        data = p.read_bytes()
        files.append(
            {
                "name": p.name,
                "size": len(data),
                "sha256": hashlib.sha256(data).hexdigest(),
            }
        )
    return files or None

import json
import re
import time
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from core.connection import ConnectionHandler

TAG = __name__
# 表情下发语义（20261116_standard-emotion-set · AC-108/AC-113）：服务端不再持有
# 写死的 23 情绪名映射表（该常量已删除，其存量符号集唯一留存于跨仓真源文件
# xiaozhi-esp32-scripts/make_human_assets/data/standard_emotions.json 的
# symbol_fallback）；下发载荷 = 当前主题表情形象名（LLM 符号 → 当前主题卡 → 形象名，
# 解析经 expression_catalog / device_theme，见下方三个 _emote/_theme 助手）。
EMOJI_RANGES = [
    (0x1F600, 0x1F64F),
    (0x1F300, 0x1F5FF),
    (0x1F680, 0x1F6FF),
    (0x1F900, 0x1F9FF),
    (0x1FA70, 0x1FAFF),
    (0x2600, 0x26FF),
    (0x2700, 0x27BF),
]


def get_string_no_punctuation_or_emoji(s):
    """去除字符串首尾的空格、标点符号和表情符号"""
    chars = list(s)
    # 处理开头的字符
    start = 0
    while start < len(chars) and is_punctuation_or_emoji(chars[start]):
        start += 1
    # 处理结尾的字符
    end = len(chars) - 1
    while end >= start and is_punctuation_or_emoji(chars[end]):
        end -= 1
    return "".join(chars[start : end + 1])


def is_punctuation_or_emoji(char):
    """检查字符是否为空格、指定标点或表情符号"""
    # 定义需要去除的中英文标点（包括全角/半角）
    punctuation_set = {
        "，",
        ",",  # 中文逗号 + 英文逗号
        "。",
        ".",  # 中文句号 + 英文句号
        "！",
        "!",  # 中文感叹号 + 英文感叹号
        "“",
        "”",
        '"',  # 中文双引号 + 英文引号
        "：",
        ":",  # 中文冒号 + 英文冒号
        "-",
        "－",  # 英文连字符 + 中文全角横线
        "、",  # 中文顿号
        "[",
        "]",  # 方括号
        "【",
        "】",  # 中文方括号
    }
    if char.isspace() or char in punctuation_set:
        return True
    return is_emoji(char)


async def send_emote(conn: "ConnectionHandler", emotion="smile"):
    """主动下发数字人情绪消息（REQ-43.1，specs/xiaozhi-service design §8.13）。

    发送 {"type":"emote","emotion":<emotion>,"session_id":...}，由设备侧
    （xiaozhi-esp32-embedded2 REQ-10）按当前主题包直接播放该表情形象名并驱动切换。
    不依赖 LLM 文本路径，供主动切换场景（MCP 工具 / HTTP 接口）复用；
    发送失败仅告警不上抛（会话不中断）。emotion 取值域 = 当前主题声明的表情
    形象名（server-api §1.2；20261116_standard-emotion-set 换代，服务端旧
    23 情绪名映射常量与设备侧 server_emotion_map.h 均已退役，解析链见
    get_emotion / send_emote_for_sentence——符号 → 当前主题卡 → 形象名，
    跨仓退役守护由 tests/test_server_emotion_sync.py 承担）。
    """
    try:
        await conn.websocket.send(
            json.dumps(
                {
                    "type": "emote",
                    "emotion": emotion,
                    "session_id": conn.session_id,
                }
            )
        )
    except Exception as e:
        conn.logger.bind(tag=TAG).warning(f"发送情绪表情失败，错误:{e}")
    return


async def send_xiaozhi(conn: "ConnectionHandler", url: str, action: str = "update"):
    """主动下发数字人主题包更新消息（V16 REQ-16.2，specs/digital-human design §16.6）。

    发送 {"type":"xiaozhi","url":<url>,"action":<action>,"session_id":...}，由设备侧
    （xiaozhi-esp32-embedded2 REQ-16.1）解析 url 后下载-校验-翻槽并热替换生效
    （REQ-15.3/REQ-17，无需重启）。url 须为设备可达的绝对地址（.bin/.dhpack）。
    发送失败仅告警不上抛（会话不中断），同 send_emote 口径。
    """
    try:
        await conn.websocket.send(
            json.dumps(
                {
                    "type": "xiaozhi",
                    "url": url,
                    "action": action,
                    "session_id": conn.session_id,
                }
            )
        )
    except Exception as e:
        conn.logger.bind(tag=TAG).warning(f"发送数字人主题更新失败，错误:{e}")
    return


def _current_theme_cards(conn: "ConnectionHandler") -> list:
    """当前主题卡清单（device_theme §1.12 唯一判定点；无主题 → []）。

    函数级导入：device_theme → core.api.xiaozhi_handler → 本模块存在顶层导入环
    （xiaozhi_handler 顶层 import 本模块），与 connection.py 渲染接线同款处理。
    """
    from core.utils import device_theme

    return device_theme.get_current_theme_cards(conn)


def _emote_scan_symbols(cards: list) -> set:
    """表情符号扫描集（AC-108）：当前主题卡 symbol ∪ 真源 symbol_fallback 键。

    组合去重；主题无卡时仅兜底符号集——轮末 🙂 兜底解析在无卡主题下不崩溃、
    也不发送（解析按主题卡进行，无卡即无解析结果）。真源经
    expression_catalog.load_standard_emotions() 直读跨仓文件，不打桩、不内置副本。
    """
    from core.utils import expression_catalog

    symbols = set(expression_catalog.load_standard_emotions()["symbol_fallback"])
    for card in cards or []:
        if isinstance(card, dict) and card.get("symbol"):
            symbols.add(card["symbol"])
    return symbols


def _resolve_emote_expr(cards: list, symbol: str):
    """符号 → 当前主题表情形象名（AC-108 解析链：LLM 符号 → 当前主题卡 → 形象名）。

    未命中主题卡 / 卡缺 expr → 返回 None（调用方静默忽略：不换表情、不改心情、
    不报错，AC-108）；命中返回卡上的形象名（str）。
    """
    from core.utils import expression_catalog

    resolved = expression_catalog.resolve_theme_symbol(cards, symbol)
    if resolved and resolved[0]:
        return resolved[0]
    return None


async def get_emotion(conn: "ConnectionHandler", text):
    """获取文本内的情绪消息（AC-108：LLM 符号 → 当前主题卡 → 形象名下发）。

    提取算法不变——沿用「扫文本首命中」顺序语义提符号（符号集 =
    当前主题卡 symbol ∪ 真源兜底符号，AC-108/AC-113）；主题外符号忽略
    （跳过继续扫，不换表情、不改心情、不报错）；首个可解析符号经 send_emote
    下发其形象名。无主题 / 无可解析符号 → 不发送（静默）；轮末缺省表情
    兜底由 finish_round_emote 承担（本函数不再默认发 smile）。
    """
    cards = _current_theme_cards(conn)
    scan_symbols = _emote_scan_symbols(cards)
    for char in text:
        if char not in scan_symbols:
            continue
        expr_name = _resolve_emote_expr(cards, char)
        if expr_name is None:
            continue
        await send_emote(conn, expr_name)
        return
    return


async def send_emote_for_sentence(conn: "ConnectionHandler", sentence_text: str) -> int:
    """按播报分句同步下发表情（20261113_refine-agent-expression B 层，AC-73~75；
    解析口径换代 20261116_standard-emotion-set AC-108：符号 → 当前主题卡 → 形象名）。

    锚点为 TTS 播报分句（tts 线程 `_get_segment_text` 产句点，server-api §1.2 冻结口径），
    逐句扫表情符号（当前主题卡 symbol ∪ 真源兜底符号）并按出现次序解析为当前主题
    形象名经既有 `send_emote` 下发，使脸与声同源；主题外符号忽略（不发送、不报错）。
    去抖（DEC-3）：同形象连续不重复下发（轮内，去重键 = 解析出的形象名——同形象
    不重复发送）+ 相邻下发最小间隔（`emoji_min_send_interval_ms` 配置驱动，默认 0
    不启用，具体值由设备联调确定）；`features.emoji=false` 不下发；
    跨轮重置（每轮开头表情保兜底语义）。返回本句实际下发次数。
    """
    if not ((getattr(conn, "features", None) or {}).get("emoji", True)):
        return 0
    state = getattr(conn, "_emote_scan_state", None)
    if state is None:
        state = {
            "round_id": None, "last_emotion": None,
            "last_sent_ms": 0.0, "sent_this_round": 0, "scanned_any": False,
        }
        conn._emote_scan_state = state
    round_id = getattr(conn, "sentence_id", None)
    if state["round_id"] != round_id:  # 新一轮：重置去重与兜底计数
        state.update(round_id=round_id, last_emotion=None, sent_this_round=0,
                     scanned_any=False)
    state["scanned_any"] = True
    cards = _current_theme_cards(conn)
    scan_symbols = _emote_scan_symbols(cards)
    try:
        interval_ms = float(conn.config.get("emoji_min_send_interval_ms", 0) or 0)
    except (TypeError, ValueError):
        interval_ms = 0.0
    now_ms = time.monotonic() * 1000
    sent = 0
    for char in sentence_text:
        if char not in scan_symbols:
            continue
        expr_name = _resolve_emote_expr(cards, char)
        if expr_name is None:  # 主题外符号忽略（AC-108：不换表情、不改心情、不报错）
            continue
        if expr_name == state["last_emotion"]:  # 同形象连续不重复（去重键=形象名）
            continue
        if interval_ms > 0 and (now_ms - state["last_sent_ms"]) < interval_ms:
            continue
        await send_emote(conn, expr_name)
        state["last_emotion"] = expr_name
        state["last_sent_ms"] = now_ms
        state["sent_this_round"] += 1
        sent += 1
    return sent


async def finish_round_emote(conn: "ConnectionHandler"):
    """轮末兜底（AC-75；解析换代 AC-108）：整轮无表情 ⇒ 默认符号 🙂 走同一主题解析。

    仅聊天轮且本轮确有被扫描的播报分句时兜底（`_emote_round_is_chat` 由 chat 轮起点
    置位、`scanned_any` 由分句扫描置位）——工具 say 轮 / 纯工具轮不产生多余下发（AC-77）。
    🙂 按当前主题卡解析为形象名后下发（恰一次，靠 `sent_this_round` 守卫）；
    无主题 / 主题无 🙂 卡 → 不发送（不崩溃、不报错，AC-108）。
    """
    if not ((getattr(conn, "features", None) or {}).get("emoji", True)):
        return
    state = getattr(conn, "_emote_scan_state", None)
    if not state:
        return
    if (
        getattr(conn, "_emote_round_is_chat", False)
        and state.get("scanned_any")
        and state.get("sent_this_round", 0) == 0
    ):
        cards = _current_theme_cards(conn)
        expr_name = _resolve_emote_expr(cards, "🙂")
        if expr_name is None:
            return
        await send_emote(conn, expr_name)
        state["sent_this_round"] = 1
        state["last_emotion"] = expr_name


def is_emoji(char):
    """检查字符是否为emoji表情"""
    code_point = ord(char)
    return any(start <= code_point <= end for start, end in EMOJI_RANGES)


def check_emoji(text):
    """去除文本中的所有emoji表情"""
    return "".join(char for char in text if not is_emoji(char) and char != "\n")


# ---------- 中文数字归一化（阿拉伯数字 -> 中文读法） ----------
# 解决部分 TTS 引擎把阿拉伯数字按英文朗读的问题，例如
# "已为你设置13点16分的闹钟" 被读成 "thirteen sixteen"。
# 仅转换中文语境下的数字：保护英文标识符（GPT4 / v2 / 4G）、
# 版本号（1.2.3）、前后紧邻字母/数字/小数点的串不被误转；支持小数与百分比。

_CN_DIGITS = ["零", "一", "二", "三", "四", "五", "六", "七", "八", "九"]
_CN_UNITS = ["", "十", "百", "千"]
_CN_BIG = ["", "万", "亿"]


def _section_to_cn(num: int) -> str:
    """将 0 <= num < 10000 转为中文读法（不做跨段补零修饰）。"""
    if num == 0:
        return ""
    s = str(num)
    out = []
    length = len(s)
    for idx, ch in enumerate(s):
        d = int(ch)
        pos = length - 1 - idx  # 0:个位 1:十位 2:百位 3:千位
        if d == 0:
            # 零：避免连续重复零，且末尾零不读
            if out and out[-1] != "零":
                out.append("零")
        else:
            out.append(_CN_DIGITS[d] + _CN_UNITS[pos])
    if out and out[-1] == "零":
        out.pop()
    return "".join(out)


def _num_to_cn_int(n: int) -> str:
    """非负整数转中文（支持到千亿级别，自动处理跨段补零）。"""
    if n == 0:
        return "零"
    sections = []
    while n > 0:
        sections.append(n % 10000)
        n //= 10000
    sections.reverse()
    total = len(sections)
    result = ""
    for i, sec in enumerate(sections):
        big = _CN_BIG[total - 1 - i]
        s = _section_to_cn(sec)
        if s:
            # 非首段且高位为 0（数值 < 1000）时，前面补一个零
            if i > 0 and sec < 1000 and not result.endswith("零"):
                result += "零"
            result += s + big
    # 压缩连续零并去掉尾部零
    result = re.sub(r"零+", "零", result)
    if result.endswith("零"):
        result = result[:-1]
    # 最前导的"一十"读成"十"（如 13 -> 十三）
    if result.startswith("一十"):
        result = result[1:]
    return result


def _number_to_cn(raw: str) -> str:
    """单个数字串转中文（支持小数）。

    >= 8 位的纯整数串（电话/证件号等）改为逐位读，避免读成天文数字。
    """
    if "." in raw:
        int_part, dec_part = raw.split(".")
        cn_int = _num_to_cn_int(int(int_part)) if int_part else "零"
        cn_dec = "".join(_CN_DIGITS[int(d)] for d in dec_part)
        return cn_int + "点" + cn_dec
    # 长整型串逐位读（电话/证件号等，>= 11 位；如 13800138000 -> 一三八零零一三八零零零）
    if len(raw) >= 11:
        return "".join(_CN_DIGITS[int(d)] for d in raw)
    return _num_to_cn_int(int(raw))


# 仅匹配“不被字母/数字/小数点紧邻包裹”的数字串，保护英文标识符与版本号
_NUM_RE = re.compile(r"(?<![A-Za-z0-9.])(\d+(?:\.\d+)?)(?![A-Za-z0-9.])")
_PCT_RE = re.compile(r"(?<![A-Za-z0-9.])(\d+(?:\.\d+)?)%")


def normalize_cn_numbers(text: str) -> str:
    """把文本中的阿拉伯数字按中文读法归一化，便于中文 TTS 正确朗读。

    - 13 -> 十三，16 -> 十六，"13点16分" -> "十三点十六分"
    - 3.14 -> 三点一四，50% -> 百分之五十
    - GPT4 / v2.4G / 1.2.3 等不会被误转
    """
    if not text:
        return text
    # 先处理百分比（百分号不属于数字边界，单独处理避免被 _NUM_RE 遗漏）
    text = _PCT_RE.sub(lambda m: "百分之" + _number_to_cn(m.group(1)), text)
    return _NUM_RE.sub(lambda m: _number_to_cn(m.group(1)), text)

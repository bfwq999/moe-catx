"""自动登记声纹单测：复用主对话同一次 LLM 请求（report_speaker_identity 工具）。

不依赖真实模型加载：mock _ensure_loaded / _extract_embedding。

设计要点（对应 specs/voiceprint 本轮变更）：
- 未知说话人音频不再暂存于连接对象（conn），改由声纹 provider 在 identify_speaker
  时内部保留"最近一次识别音频"，登记时复用。
- 新增说话人说话频率统计与单设备 Top-N（默认 5）裁剪：超出上限时按频率升序裁剪
  最低频的自动登记说话人，预配置说话人受保护不被自动裁剪。
"""

import json
import os
import sys
from pathlib import Path

import pytest

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from core.utils import voiceprint_auto_enroll as vae
from core.utils.voiceprint_provider import LocalVoiceprintProvider, VoiceprintProvider

MODEL_OK = "/home/leiyf/esp/xiaozhi-esp32-dev/xiaozhi-esp32-server/models/voiceprint"


def _make_provider(tmp_path, speakers=None):
    cfg = {
        "mode": "local",
        "speakers": speakers if speakers is not None else ["test1,张三,程序员", "test2,李四,产品经理"],
        "similarity_threshold": 0.4,
        "local": {
            "model_id": "iic/speech_campplus_sv_zh-cn_16k-common",
            "local_model_dir": MODEL_OK,
            "enroll_dir": str(tmp_path / "enroll"),
            "enroll_cache": str(tmp_path / "enroll_embeddings.json"),
            "per_client_isolation": False,
        },
        "auto_enroll": {"enabled": True},
    }
    p = VoiceprintProvider(cfg, client_id="dev_auto_test")
    p._ensure_loaded = lambda: None
    p._extract_embedding = lambda data: [0.1] * 192
    if not hasattr(p, "_enroll_embeddings") or p._enroll_embeddings is None:
        p._enroll_embeddings = {}
    return p


# --------------------------------------------------------------------------- #
# 回归：仅返回 report_speaker_identity（无 direct_answer）时不得进入统一工具执行链
# （此前过滤回写藏在 direct_answer 分支内，导致播报"工具 report_speaker_identity 不存在"）
# --------------------------------------------------------------------------- #
def test_filter_virtual_tool_calls_identity_only():
    from core.connection import ConnectionHandler

    # 仅身份上报：过滤后为空，chat 据此跳过工具执行块
    identity_only = [{"id": "1", "name": "report_speaker_identity", "arguments": "{}"}]
    assert ConnectionHandler._filter_virtual_tool_calls(identity_only) == []

    # 混合场景：虚拟/内部工具全部剔除，真实工具保留
    mixed = [
        {"id": "1", "name": "report_speaker_identity", "arguments": "{}"},
        {"id": "2", "name": "direct_answer", "arguments": "{}"},
        {"id": "3", "name": "play_music", "arguments": "{}"},
    ]
    filtered = ConnectionHandler._filter_virtual_tool_calls(mixed)
    assert [tc["name"] for tc in filtered] == ["play_music"]


# --------------------------------------------------------------------------- #
# AC-5: 工具定义 + 仅在未知说话人注入（由 conn.chat 控制，这里验证工具结构）
# --------------------------------------------------------------------------- #
def test_report_tool_schema():
    tool = vae.REPORT_SPEAKER_IDENTITY_TOOL
    assert tool["type"] == "function"
    assert tool["function"]["name"] == "report_speaker_identity"
    assert "name" in tool["function"]["parameters"]["properties"]


# --------------------------------------------------------------------------- #
# AC-6: 收到工具调用 -> 用 provider 最近识别音频 enroll + 动态 roster 持久化
# --------------------------------------------------------------------------- #
def test_handle_report_enrolls_with_provider_audio(tmp_path):
    """handle_speaker_identity_report 复用 provider 内最近一次识别音频 enroll，不依赖 conn 暂存"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"  # 模拟 identify_speaker 时由 provider 保留的音频

    class FakeConn:
        def __init__(self):
            self.voiceprint_provider = p

    conn = FakeConn()
    tc = {"name": "report_speaker_identity", "arguments": json.dumps({"name": "张三"})}
    vae.handle_speaker_identity_report(conn, tc)
    assert "test1" in p._enroll_embeddings  # 命中已配置姓名
    assert not hasattr(conn, "_pending_auto_enroll_wav")  # 音频不再挂在 conn 上


def test_handle_report_dynamic_registers_and_persists(tmp_path):
    """新姓名 -> 动态注册 auto_<slug> 并持久化 roster"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"
    class FakeConn:
        def __init__(self):
            self.voiceprint_provider = p
    conn = FakeConn()
    tc = {"name": "report_speaker_identity", "arguments": json.dumps({"name": "赵六"})}
    vae.handle_speaker_identity_report(conn, tc)
    dyn = [sid for sid in p.speaker_map if sid.startswith("auto_")]
    assert dyn and p.speaker_map[dyn[0]]["name"] == "赵六"
    assert os.path.exists(p._dynamic_roster_path)
    roster = json.load(open(p._dynamic_roster_path, encoding="utf-8"))
    assert dyn[0] in roster


def test_handle_report_disabled_skips(tmp_path):
    """auto_enroll 关闭时不登记"""
    p = _make_provider(tmp_path)
    p.auto_enroll_enabled = False
    p._last_audio = b"FAKEWAV"
    class FakeConn:
        def __init__(self):
            self.voiceprint_provider = p
    conn = FakeConn()
    tc = {"name": "report_speaker_identity", "arguments": json.dumps({"name": "张三"})}
    vae.handle_speaker_identity_report(conn, tc)
    assert "test1" not in p._enroll_embeddings


def test_handle_report_no_name_skips(tmp_path):
    """工具未带有效姓名时不登记"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"
    class FakeConn:
        def __init__(self):
            self.voiceprint_provider = p
    conn = FakeConn()
    tc = {"name": "report_speaker_identity", "arguments": json.dumps({"name": ""})}
    vae.handle_speaker_identity_report(conn, tc)
    # 未登记；且 conn 上不残留音频暂存
    assert not hasattr(conn, "_pending_auto_enroll_wav")


def test_handle_report_missing_audio_skips(tmp_path):
    """provider 内无最近识别音频时，登记失败且不污染状态"""
    p = _make_provider(tmp_path)
    p._last_audio = None  # 音频缺失
    class FakeConn:
        def __init__(self):
            self.voiceprint_provider = p
    conn = FakeConn()
    tc = {"name": "report_speaker_identity", "arguments": json.dumps({"name": "张三"})}
    vae.handle_speaker_identity_report(conn, tc)
    assert "test1" not in p._enroll_embeddings


def test_auto_enroll_reuses_identify_embedding(tmp_path):
    """自动登记应复用识别阶段已算出的 embedding，不再对同一句音频重复提取"""
    p = _make_provider(tmp_path)
    # 一旦再次调用 _extract_embedding 直接报错，验证复用路径不触发二次特征提取
    p._extract_embedding = lambda data: (_ for _ in ()).throw(RuntimeError("不应重复提取"))
    p._last_audio = b"wav"            # 即便存在最近音频也不应使用
    p._last_embedding = [0.2] * 192  # 识别阶段已算出的 embedding
    ok = p.enroll_speaker_by_name("张三")
    assert ok is True
    assert p._enroll_embeddings["test1"] == [0.2] * 192


def test_dynamic_speakers_reloaded_on_init(tmp_path):
    """重启后动态说话人能从 roster 重载进 speaker_map"""
    p = _make_provider(tmp_path)
    p.enroll_speaker_by_name("钱七", b"FAKEWAV")
    cfg = {
        "mode": "local",
        "speakers": [],
        "similarity_threshold": 0.4,
        "local": {
            "model_id": "iic/speech_campplus_sv_zh-cn_16k-common",
            "local_model_dir": MODEL_OK,
            "enroll_dir": str(tmp_path / "enroll"),
            "enroll_cache": str(tmp_path / "enroll_embeddings.json"),
            "per_client_isolation": False,
        },
        "auto_enroll": {"enabled": True},
    }
    p2 = VoiceprintProvider(cfg, client_id="dev_auto_test")
    assert any(sid.startswith("auto_") and p2.speaker_map[sid]["name"] == "钱七" for sid in p2.speaker_map)


# --------------------------------------------------------------------------- #
# 回归：未知说话人 WAV 不再暂存于连接对象（audio 改由 provider 内部保留）
# --------------------------------------------------------------------------- #
def test_base_no_longer_stashes_wav_on_conn():
    src = (Path(__file__).parent.parent / "core/providers/asr/base.py").read_text(encoding="utf-8")
    assert "_pending_auto_enroll_wav" not in src
    assert "_speaker_unknown" in src  # 仍通过布尔标记控制工具注入


# --------------------------------------------------------------------------- #
# AC-10: 说话人说话频率统计 + 持久化
# --------------------------------------------------------------------------- #
def test_speaker_freq_tracked_and_persisted(tmp_path):
    p = _make_provider(tmp_path)
    # 同一说话人多次亮明身份 -> 频率累加
    p.enroll_speaker_by_name("张三", b"wav1")
    p.enroll_speaker_by_name("张三", b"wav2")
    p.enroll_speaker_by_name("张三", b"wav3")
    assert p._speaker_freq.get("test1") == 3
    # 识别到已知说话人也会累加频率
    p._identify_blocking(b"wav4", "sess")
    assert p._speaker_freq.get("test1") == 4
    # 持久化
    assert os.path.exists(p._freq_path)
    freq = json.load(open(p._freq_path, encoding="utf-8"))
    assert freq.get("test1") == 4


# --------------------------------------------------------------------------- #
# AC-11: 单设备仅保留 Top-N 最常说者（默认 5），低频自动说话人被裁剪
# --------------------------------------------------------------------------- #
def test_prune_keeps_top5_by_freq(tmp_path):
    p = _make_provider(tmp_path)
    p.max_speakers = 5
    names = ["甲", "乙", "丙", "丁", "戊", "己", "庚"]
    for n in names:
        p.enroll_speaker_by_name(n, b"wav")
    # 超出上限 -> 裁剪到 5 个自动说话人
    assert len(p._enroll_embeddings) == 5
    enrolled_auto = [s for s in p._enroll_embeddings if s.startswith("auto_")]
    assert len(enrolled_auto) == 5
    # 被裁剪的是最先登记、频率最低的两个
    assert "auto_甲" not in p._enroll_embeddings
    assert "auto_乙" not in p._enroll_embeddings


def test_preconfigured_protected_from_prune(tmp_path):
    """预配置说话人受保护，裁剪只发生在自动登记说话人上"""
    p = _make_provider(tmp_path, speakers=["t1,a,A", "t2,b,B", "t3,c,C"])
    p.max_speakers = 4
    # 先登记 3 个预配置说话人
    for sid in ("t1", "t2", "t3"):
        p.enroll_speaker(sid, b"wav")
    # 再自动登记 3 个，总数 6 > 4 -> 仅裁剪自动说话人到剩余 1 个
    for n in ("x", "y", "z"):
        p.enroll_speaker_by_name(n, b"wav")
    for sid in ("t1", "t2", "t3"):
        assert sid in p._enroll_embeddings
    auto = [s for s in p._enroll_embeddings if s.startswith("auto_")]
    assert len(auto) == 1  # 3 预配置 + 1 自动 = 4


# --------------------------------------------------------------------------- #
# AC-6（20261112_voiceprint-rename 修订）：识别命中已知说话人后用户自称新名字
# -> 更名既有记录（不插入新条目）；未知说话人 -> 维持动态新增
# --------------------------------------------------------------------------- #
def test_ac6_rename_updates_existing_speaker(tmp_path):
    """本轮识别命中已知说话人 + 新名字 -> 更新原记录的姓名，不插入新条目"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"
    # 模拟本轮识别命中预配置说话人 test1（张三）
    p._last_speaker_id = "test1"
    p._enroll_embeddings["test1"] = [0.2] * 192
    p._speaker_freq["test1"] = 7

    ok = p.enroll_speaker_by_name("王小明")
    assert ok
    # 原记录被更新：speaker_id 保留、姓名更名、声纹与频率保留
    assert p.speaker_map["test1"]["name"] == "王小明"
    assert "test1" in p._enroll_embeddings
    assert p._speaker_freq.get("test1") == 8  # 登记成功 +1，账本连续
    # 未插入新条目
    assert not [sid for sid in p.speaker_map if sid.startswith("auto_")]


def test_ac6_rename_auto_speaker_persists_roster(tmp_path):
    """改名的对象是动态登记说话人时，roster 同步持久化更新"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"
    # 先动态注册赵六
    p.enroll_speaker_by_name("赵六", b"wav1")
    auto_sid = next(sid for sid in p.speaker_map if sid.startswith("auto_"))
    # 模拟本轮识别命中赵六，用户自称新名字
    p._last_speaker_id = auto_sid
    ok = p.enroll_speaker_by_name("赵小六")
    assert ok
    assert p.speaker_map[auto_sid]["name"] == "赵小六"
    roster = json.load(open(p._dynamic_roster_path, encoding="utf-8"))
    assert roster[auto_sid]["name"] == "赵小六"
    # 无新插入
    assert [sid for sid in p.speaker_map if sid.startswith("auto_")] == [auto_sid]


def test_ac6_new_name_hits_other_speaker_maps_there(tmp_path):
    """新名字命中另一既有说话人姓名 -> 归入该说话人（不更名、不插入）"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"
    p._last_speaker_id = "test1"  # 本轮识别命中张三
    ok = p.enroll_speaker_by_name("李四")  # 但报的名字命中预配置李四
    assert ok
    assert "test2" in p._enroll_embeddings
    assert p.speaker_map["test1"]["name"] == "张三"  # 原记录不被更名


def test_ac6_unknown_speaker_still_inserts(tmp_path):
    """本轮为未知说话人 -> 维持动态新增现状"""
    p = _make_provider(tmp_path)
    p._last_audio = b"FAKEWAV"
    p._last_speaker_id = None  # 未知
    ok = p.enroll_speaker_by_name("钱七")
    assert ok
    dyn = [sid for sid in p.speaker_map if sid.startswith("auto_")]
    assert dyn and p.speaker_map[dyn[0]]["name"] == "钱七"


# --------------------------------------------------------------------------- #
# AC-9（20261112_voiceprint-rename 修订）：注入门控放宽——本轮有识别结果
# （未知 ∨ 已知说话人）均注入，改名场景依赖此入口
# --------------------------------------------------------------------------- #
def test_ac9_inject_gate_covers_known_speaker():
    src = (Path(__file__).parent.parent / "core/connection.py").read_text(encoding="utf-8")
    # 注入条件同时覆盖未知标记与已知说话人两条路径
    assert "_speaker_unknown" in src
    assert "current_speaker" in src
    # 识别链路仍以「未知说话人」字样判定未知标记
    base_src = (Path(__file__).parent.parent / "core/providers/asr/base.py").read_text(encoding="utf-8")
    assert "未知说话人" in base_src

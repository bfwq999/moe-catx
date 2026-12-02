# -*- coding: utf-8 -*-
"""IT-17 StandardEmotionContractIT —— 跨单元链路集成测试（integration-test.md IP-17）。

链路：主题卡（`xiaozhi-esp32-scripts` 打包/部署登记）↔ 服务端解析下发
（`xiaozhi-esp32-server`）↔ 标准表情真源（跨仓共享）↔ 设备侧形象名直播
（`xiaozhi-esp32-embedded2` 真实源码）。

装配同构声明（IP-17 硬约束，与单元测试的分工边界）：
  - 标准表情真源 = **真实跨仓共享文件直读**
    `xiaozhi-esp32-scripts/make_human_assets/data/standard_emotions.json`（禁 mock），
    且双消费方（服务端 expression_catalog 与 scripts 打包器 pack_rig）读同一份文件；
  - 主题卡数据 = **真实主题源** `themes/{paopao,robot}/theme.json` 的 cards 与
    **真实部署登记** `data/xiaozhi/index.json` 的 cards（禁测试私造卡表）；
    断言①的三类非法卡为注入真实主题副本的**非法测试输入**，合法基线始终真实主题；
  - 服务端解析/下发 = **生产同款函数入口**：device_theme（真实部署索引）→
    expression_catalog.resolve_theme_symbol / resolve_standard → textUtils.get_emotion
    （真实下发载荷捕获）；
  - 设备侧断言 = **embedded2 真实源码静态扫描**（退役映射表标识符，与设备侧 host
    守护 test_server_emotion_retired.cc AC110_1/AC110_2 同一标识符集）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网、不读写运行中的
data/xiaozhi.db（device_theme 会话缝已桩到 conftest 临时 SQLite，且上报有效主题
时判定路径根本不触库）；打包用例仅在 tmp 目录复制真实主题源。
"""
import importlib.util
import json
import os
import shutil
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock

import pytest

SERVER_ROOT = Path(__file__).resolve().parents[2]
WORKSPACE_ROOT = SERVER_ROOT.parent
EMBEDDED2_MAIN = WORKSPACE_ROOT / "xiaozhi-esp32-embedded2" / "main"
MHA = WORKSPACE_ROOT / "xiaozhi-esp32-scripts" / "make_human_assets"
TRUTH_FILE = MHA / "data" / "standard_emotions.json"
THEME_SOURCES = {
    tid: MHA / "themes" / tid / "theme.json" for tid in ("paopao", "robot")
}
DEPLOY_INDEX = SERVER_ROOT / "data" / "xiaozhi" / "index.json"

from core.utils import device_theme as device_theme_mod  # noqa: E402
from core.utils import textUtils  # noqa: E402
from core.utils.expression_catalog import (  # noqa: E402
    load_standard_emotions,
    render_expression_list,
    resolve_standard,
    resolve_theme_symbol,
)

# 真源冻结契约值（server-api §1.5 / AC-106：6 档、权重区间 [-5, +4]）
SIX_TIERS = {"love": 4, "joy": 3, "surprise": 1, "calm": 0, "sad": -4, "angry": -5}
WEIGHT_RANGE = (-5, 4)
FALLBACK_COUNT = 23

# 断言③用的共享符号与期望解析值（真实两主题卡的数据事实，跨主题形象名差异回归锁）
SHARED_SYMBOL_EXPECTS = {
    "😠": (("CUTE_ANGRY", "angry"), ("ANGRY", "angry")),   # 形象名不同
    "😔": (("WRONGED", "sad"), ("SAD", "sad")),            # 形象名不同
    "😲": (("STAR_EYES", "surprise"), ("SURPRISED", "surprise")),  # 形象名不同
    "🙂": (("HAPPY", "joy"), ("HAPPY", "joy")),
    "😪": (("SLEEP", "calm"), ("SLEEP", "calm")),
}
# 主题外符号：😍 只在 paopao 卡表、😶 只在 robot 卡表（AC-108 忽略语义输入）
OUT_OF_THEME_SYMBOLS = {"robot": "😍", "paopao": "😶"}


# ── 装配缝（沿既有测试替身缝：索引缝 / 会话缝 / 真源 env 缝）─────────────────


@pytest.fixture(autouse=True)
def it17_env(monkeypatch, session_factory):
    """索引缝指向真实部署目录（绝对路径、cwd 无关）；会话缝指向临时 SQLite
    （防御性：上报有效主题的判定路径不触库，桩仅兜意外回退，绝不读 data/xiaozhi.db）；
    真源 env 缝清空 → 缺省直读工作区跨仓真源文件。"""
    monkeypatch.delenv("XIAOZHI_STANDARD_EMOTIONS_PATH", raising=False)
    monkeypatch.setattr(
        device_theme_mod, "_xiaozhi_dir",
        lambda: str(SERVER_ROOT / "data" / "xiaozhi"),
    )
    monkeypatch.setattr(device_theme_mod, "get_session", session_factory)
    yield


@pytest.fixture(scope="module")
def pack_rig():
    """importlib 以文件路径加载 scripts 仓真实打包器 pack_rig.py（真源路径取其
    自身所在目录，跨仓共享文件直读不打桩）。"""
    sys.path.insert(0, str(MHA))
    try:
        spec = importlib.util.spec_from_file_location(
            "pack_rig_it17", MHA / "pack_rig.py"
        )
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        return module
    finally:
        sys.path.remove(str(MHA))


@pytest.fixture(scope="module")
def theme_sources():
    """真实主题源 cards：{tid: cards[]}（直读 scripts theme.json，禁私造）。"""
    out = {}
    for tid, path in THEME_SOURCES.items():
        data = json.loads(path.read_text(encoding="utf-8"))
        cards = data.get("cards")
        assert isinstance(cards, list) and cards, f"真实主题源 {tid} 缺 cards"
        out[tid] = cards
    return out


@pytest.fixture(scope="module")
def deploy_cards():
    """真实部署登记 cards：{tid: cards[]}（经生产读取路径 load_theme_entries）。"""
    from core.api.xiaozhi_handler import find_theme_entry, load_theme_entries

    entries = load_theme_entries(str(DEPLOY_INDEX.parent))
    out = {}
    for tid in ("paopao", "robot"):
        entry = find_theme_entry(entries, tid)
        assert entry is not None, f"部署索引未登记主题 {tid}"
        cards = entry.get("cards")
        assert isinstance(cards, list) and cards, f"部署索引 {tid} 缺 cards 登记"
        out[tid] = cards
    return out


def _make_conn(theme_id, session_id="sess-it17"):
    """连接替身：设备已上报 theme_id（经索引校验后的连接态形态）。"""
    return SimpleNamespace(
        device_id="dev-it17",
        device_theme_id=theme_id,
        session_id=session_id,
        logger=MagicMock(),
        websocket=SimpleNamespace(send=AsyncMock()),
    )


def _load_cards(theme_id):
    """经生产判定路径取当前主题卡清单（device_theme → 真实部署索引）。"""
    conn = _make_conn(theme_id)
    from core.utils import device_theme

    return device_theme.get_current_theme_cards(conn)


# ── 断言①（AC-105）：三类非法卡打包期被拒 + 真实主题对照组通过 ──────────────


# 三类非法卡（单故障注入：每类只引入一个非法维度，非法数据本身是测试输入）
def _illegal_cards(base_cards):
    first = base_cards[0]
    n = len(base_cards)
    return {
        "expr 不存在": (
            {"symbol": "🚀", "name": "rocket",
             "desc": "注入非法卡（测试输入）", "expr": "NO_SUCH_EXPR",
             "standard": "joy"},
            f"卡 #{n}：expr 指向的形象 NO_SUCH_EXPR 不存在",
        ),
        "symbol 重复": (
            {"symbol": first["symbol"], "name": "dup_symbol",
             "desc": "注入非法卡（测试输入）", "expr": first["expr"],
             "standard": first.get("standard", "calm")},
            f"卡 #{n}：symbol {first['symbol']} 重复（卡 #0 已使用）",
        ),
        "standard 清单外": (
            {"symbol": "🎯", "name": "target",
             "desc": "注入非法卡（测试输入）", "expr": first["expr"],
             "standard": "ecstatic"},
            f"卡 #{n}：standard ecstatic 不在标准表情清单内",
        ),
    }


class StandardEmotionContractIT:
    """IP-17 五条断言（主题卡 ↔ 服务端解析 ↔ 标准表情真源 ↔ 设备直播）。

    类名由 integration-test.md 集成点矩阵冻结（`StandardEmotionContractIT`），
    非 pytest 默认 `Test*` 前缀，以 `__test__ = True` 显式纳入收集。
    """

    __test__ = True

    # ── 断言①（AC-105）──

    def test_it17_1a_ac105_control_real_theme_cards_pass_pack_validation(
        self, pack_rig, theme_sources
    ):
        """对照组：未注入的真实主题（paopao/robot 真实卡表）打包校验全部通过；
        robot（全量小主题）与 paopao 经真实打包入口 build() 产包且反向校验通过——
        证明校验链与打包链本身是绿的，后续拒绝只可能来自注入的非法卡。"""
        for tid, cards in theme_sources.items():
            theme = json.loads(THEME_SOURCES[tid].read_text(encoding="utf-8"))
            errs = pack_rig.check_theme(theme)
            assert errs == [], f"真实主题 {tid} 打包校验应零错误，实际：{errs}"

        for tid in ("robot", "paopao"):
            packed = pack_rig.build(str(THEME_SOURCES[tid].parent))
            assert isinstance(packed, bytes) and packed[:4] == b"XZRG", (
                f"真实主题 {tid} 打包产物应为首部 XZRG 的资源包"
            )
            assert pack_rig.verify_bytes(packed) == [], (
                f"真实主题 {tid} 打包产物反向校验应通过"
            )

    def test_it17_1b_ac105_pack_rejects_three_illegal_card_inputs(
        self, pack_rig, theme_sources
    ):
        """三类非法卡注入真实主题副本 → 打包期被拒：
        校验层（check_theme，双主题逐类精确报错）+ 打包入口层（build，临时目录
        复制真实 robot 主题源注入非法卡 → RuntimeError）。"""
        # 校验层：双主题 × 三类非法输入，逐类精确断言错误行
        for tid, base_cards in theme_sources.items():
            theme = json.loads(THEME_SOURCES[tid].read_text(encoding="utf-8"))
            for label, (bad_card, expected_err) in _illegal_cards(base_cards).items():
                mutated = json.loads(THEME_SOURCES[tid].read_text(encoding="utf-8"))
                mutated["cards"] = list(base_cards) + [bad_card]
                errs = pack_rig.check_theme(mutated)
                assert expected_err in errs, (
                    f"主题 {tid} 注入非法卡（{label}）应在打包校验被拒，"
                    f"期望错误行 {expected_err!r}，实际：{errs}"
                )
                # 单故障注入：除该非法维度外不得引入其它校验错误
                assert len(errs) == 1, (
                    f"主题 {tid} 非法卡（{label}）应恰报 1 条错误，实际：{errs}"
                )

        # 打包入口层：临时目录复制真实 robot 主题源 → 注入非法卡 → build 拒绝
        for label, (bad_card, expected_err) in _illegal_cards(
            theme_sources["robot"]
        ).items():
            tmp = Path(tempfile.mkdtemp(prefix="it17-pack-"))
            try:
                dst = tmp / "robot"
                shutil.copytree(THEME_SOURCES["robot"].parent, dst)
                manifest = dst / "theme.json"
                mutated = json.loads(manifest.read_text(encoding="utf-8"))
                mutated["cards"] = list(theme_sources["robot"]) + [bad_card]
                manifest.write_text(
                    json.dumps(mutated, ensure_ascii=False, indent=2),
                    encoding="utf-8",
                )
                with pytest.raises(RuntimeError) as exc_info:
                    pack_rig.build(str(dst))
                msg = str(exc_info.value)
                assert "主题描述非法" in msg, (
                    f"打包入口应因非法卡（{label}）拒绝，实际异常：{msg}"
                )
                assert expected_err in msg, (
                    f"打包入口拒绝信息应含精确错误行 {expected_err!r}，实际：{msg}"
                )
            finally:
                shutil.rmtree(tmp, ignore_errors=True)

    # ── 断言②（AC-106 / AC-109）──

    def test_it17_2_ac106_ac109_truth_source_six_tiers_weights_fallback_complete(
        self, pack_rig
    ):
        """标准表情真源（跨仓共享文件直读）：6 档齐备、权重有界整数、符号兜底
        映射齐备（23 键全落 6 档）；且双消费方（服务端 expression_catalog 与
        scripts 打包器 pack_rig）读同一份文件得同一档位集合——真源无跨仓漂移。"""
        assert TRUTH_FILE.is_file(), f"跨仓真源文件缺失：{TRUTH_FILE}"

        truth = load_standard_emotions()
        emotions = truth["emotions"]
        assert emotions == SIX_TIERS, (
            f"标准表情应恰 6 档且权重与 server-api §1.5 一致，实际：{emotions}"
        )
        bad_weights = {
            k: v for k, v in emotions.items()
            if not isinstance(v, int) or isinstance(v, bool)
            or not (WEIGHT_RANGE[0] <= v <= WEIGHT_RANGE[1])
        }
        assert not bad_weights, (
            f"权重应为有界整数 [{WEIGHT_RANGE[0]}, {WEIGHT_RANGE[1]}]，越界：{bad_weights}"
        )

        fallback = truth["symbol_fallback"]
        assert len(fallback) == FALLBACK_COUNT, (
            f"符号兜底映射应齐备 {FALLBACK_COUNT} 键，实际 {len(fallback)}"
        )
        bad_keys = [k for k in fallback if not (isinstance(k, str) and len(k) == 1)]
        assert not bad_keys, f"兜底键应为单符号 emoji：{bad_keys}"
        bad_values = {k: v for k, v in fallback.items() if v not in emotions}
        assert not bad_values, (
            f"兜底归档值须全落 6 档 {sorted(emotions)}，越界：{bad_values}"
        )

        # 跨仓双消费方一致性：scripts 打包器读侧（_standard_emotion_keys）与
        # 服务端读侧直读同一份文件，档位键集合必须一致
        pack_keys, pack_err = pack_rig._standard_emotion_keys()
        assert pack_err is None, f"scripts 打包器读真源失败：{pack_err}"
        assert pack_keys == set(emotions), (
            f"跨仓真源漂移：scripts 打包器档位 {sorted(pack_keys)} != "
            f"服务端档位 {sorted(emotions)}"
        )

    # ── 断言③（AC-108）拆两方法 ──

    @pytest.mark.asyncio
    async def test_it17_3a_ac108_same_symbol_dual_theme_downlink_different_expr(
        self, deploy_cards
    ):
        """同一符号（😠）在两主题下经生产下发链路解析出**不同**的形象名：
        device_theme 判定 → get_emotion 符号扫描 → send_emote 下发载荷逐字段相等；
        双主题共享符号的解析元组逐值回归锁。"""
        payloads = {}
        for tid in ("paopao", "robot"):
            conn = _make_conn(tid)
            cards = device_theme_mod.get_current_theme_cards(conn)
            assert cards == deploy_cards[tid], (
                f"主题 {tid} 判定卡清单应等于真实部署登记"
            )
            await textUtils.get_emotion(conn, "你真让人生气😠")
            sent = conn.websocket.send.call_args_list
            assert len(sent) == 1, f"主题 {tid} 恰下发一条 emote，实际 {len(sent)}"
            payloads[tid] = json.loads(sent[0].args[0])

        assert payloads["paopao"] == {
            "type": "emote", "emotion": "CUTE_ANGRY", "session_id": "sess-it17",
        }, f"paopao 下发载荷应为 CUTE_ANGRY 形象名，实际：{payloads['paopao']}"
        assert payloads["robot"] == {
            "type": "emote", "emotion": "ANGRY", "session_id": "sess-it17",
        }, f"robot 下发载荷应为 ANGRY 形象名，实际：{payloads['robot']}"
        assert payloads["paopao"]["emotion"] != payloads["robot"]["emotion"], (
            "同一符号在两主题下必须下发不同的形象名"
        )

        # 双主题共享符号解析元组逐值回归锁（解析层：卡 → (形象名, 标准表情)）
        for symbol, (paopao_expect, robot_expect) in SHARED_SYMBOL_EXPECTS.items():
            got_paopao = resolve_theme_symbol(deploy_cards["paopao"], symbol)
            got_robot = resolve_theme_symbol(deploy_cards["robot"], symbol)
            assert got_paopao == paopao_expect, (
                f"符号 {symbol} 在 paopao 下解析应 {paopao_expect}，实际 {got_paopao}"
            )
            assert got_robot == robot_expect, (
                f"符号 {symbol} 在 robot 下解析应 {robot_expect}，实际 {got_robot}"
            )
        differing = [
            s for s, (a, b) in SHARED_SYMBOL_EXPECTS.items() if a[0] != b[0]
        ]
        assert set(differing) == {"😠", "😔", "😲"}, (
            f"真实两主题卡下形象名不同的共享符号应为 😠/😔/😲，实际：{differing}"
        )

    @pytest.mark.asyncio
    async def test_it17_3b_ac108_out_of_theme_symbol_ignored_no_emote_no_mood(
        self, deploy_cards
    ):
        """主题外符号被忽略（不换表情、不改心情）：判定卡清单中无该符号卡 →
        生产下发链路零载荷（不换表情）；解析面返回 None（无形象名、无标准表情
        归档 → 心情值无输入，不改心情）；双向（😍↛robot、😶↛paopao）。"""
        for theme_id, symbol in OUT_OF_THEME_SYMBOLS.items():
            conn = _make_conn(theme_id)
            cards = device_theme_mod.get_current_theme_cards(conn)
            assert symbol not in {c.get("symbol") for c in cards}, (
                f"夹具前提：符号 {symbol} 不应在主题 {theme_id} 卡表内"
            )
            await textUtils.get_emotion(conn, f"哇{symbol}好可爱")
            assert conn.websocket.send.call_args_list == [], (
                f"主题外符号 {symbol}（主题 {theme_id}）必须零下发（不换表情）"
            )
            assert resolve_theme_symbol(cards, symbol) is None, (
                f"主题外符号 {symbol}（主题 {theme_id}）解析必须 None——"
                "无形象名、无标准表情归档（心情值无输入，不改心情）"
            )

    # ── 断言④（AC-110）──

    def test_it17_4_ac110_device_hardcoded_emotion_map_retired_static_scan(self):
        """设备侧「服务端情绪名 → 固定预设表情名」硬编码映射表退役（静态扫描）：
        embedded2 真实 main/ 源码递归扫描退役标识符零命中（与设备侧 host 守护
        test_server_emotion_retired.cc AC110_2 同一标识符集）+ 头文件不存在
        （AC110_1）+ 保留 API PushServerEmotion 仍在（扫描树与标识符集有效且不误伤）。"""
        assert EMBEDDED2_MAIN.is_dir(), f"embedded2 main/ 缺失：{EMBEDDED2_MAIN}"

        # 退役标识符集（与 host 守护 AC110_2 一致；禁裸 "ServerEmotion"——
        # 会误命中保留 API PushServerEmotion）
        retired_identifiers = [
            "server_emotion_map",     # 表名 / 头名 / 头文件引用
            "server_emotion_resolve",  # 解析函数
            "server_emotion_name",     # 比较函数
            "kServerEmotion",          # kServerEmotionMap / kServerEmotionMapLen
            "ServerEmotionEntry",      # 条目结构体
        ]
        text_exts = (
            ".h", ".hh", ".hpp", ".c", ".cc", ".cpp",
            ".py", ".cmake", ".txt", ".json", ".csv",
        )

        scanned, hits = [], []
        for root, dirs, files in os.walk(EMBEDDED2_MAIN):
            dirs[:] = [d for d in dirs if d not in ("test", "tests")]
            for name in sorted(files):
                if not (
                    name.endswith(text_exts)
                    or name.startswith(("CMakeLists", "Kconfig"))
                ):
                    continue
                path = Path(root) / name
                scanned.append(path)
                try:
                    text = path.read_text(encoding="utf-8", errors="replace")
                except OSError:
                    continue
                for ident in retired_identifiers:
                    if ident in text:
                        for lineno, line in enumerate(
                            text.splitlines(), start=1
                        ):
                            if ident in line:
                                hits.append((str(path), lineno, ident, line.strip()))

        assert len(scanned) > 0, "静态扫描应收集到 embedded2 main/ 源码文件"
        scanned_names = {p.name for p in scanned}
        assert "application.h" in scanned_names, (
            "扫描树应覆盖 PushServerEmotion 所在的 application.h（扫描有效性前提）"
        )
        assert hits == [], (
            "设备侧仍残留「服务端情绪名 → 固定预设表情名」硬编码映射表痕迹："
            f"{hits[:10]}"
        )

        legacy_header = EMBEDDED2_MAIN / "digital_human" / "include" / "server_emotion_map.h"
        assert not legacy_header.exists(), (
            f"退役头文件不得重新出现：{legacy_header}"
        )
        assert list(EMBEDDED2_MAIN.rglob("server_emotion_map.h")) == [], (
            "main/ 任意层级均不得存在 server_emotion_map.h"
        )

        # 保留 API 有效性：PushServerEmotion（形象名直连直播入口）仍在源码中——
        # 证明扫描树真实可读、且退役标识符集不误伤保留 API
        app_header = EMBEDDED2_MAIN / "include" / "application.h"
        assert "PushServerEmotion" in app_header.read_text(encoding="utf-8"), (
            "保留 API PushServerEmotion 应仍在 application.h（扫描有效性对照）"
        )

    # ── 断言⑤（AC-109）──

    def test_it17_5_ac109_every_real_card_resolves_unique_standard_chain(
        self, pack_rig, theme_sources
    ):
        """每张卡可解析出唯一标准表情（卡标注 > 符号兜底 > 中性）：
        真实双主题全部 26 张卡经生产 resolve_standard 解析——逐卡唯一落 6 档、
        逐卡等于按真源文件独立推演的兜底链期望值；三支兜底链分支（卡标注 /
        符号兜底 / 中性）各以真实卡（或真实卡去标注变体）实证。"""
        truth = load_standard_emotions()
        fallback = truth["symbol_fallback"]
        tiers = set(truth["emotions"])

        total = 0
        for tid, cards in theme_sources.items():
            for card in cards:
                resolved = resolve_standard(card)
                assert resolved in tiers, (
                    f"主题 {tid} 卡 {card.get('symbol')} 解析出 6 档之外的标准表情："
                    f"{resolved}"
                )
                # 独立推演期望值（不经 resolve_standard 自身逻辑）：卡标注 >
                # 真源 symbol_fallback > calm
                expected = card.get("standard") or fallback.get(
                    card.get("symbol"), "calm"
                )
                assert resolved == expected, (
                    f"主题 {tid} 卡 {card.get('symbol')} 兜底链解析应 {expected}，"
                    f"实际 {resolved}"
                )
                # 唯一性：重复解析结果确定一致（同卡唯一归档）
                assert resolve_standard(card) == resolved, (
                    f"主题 {tid} 卡 {card.get('symbol')} 解析不确定（非唯一）"
                )
                total += 1
        assert total == 26, f"真实双主题应共 26 张卡（paopao 20 + robot 6），实际 {total}"

        # 兜底链分支实证（真实卡变体，非私造卡表）：
        # ① 符号兜底分支——真实卡 😆（paopao，符号在真源兜底表 → joy）去标注后
        #    仍解析出兜底档 joy（而非中性）
        laugh = next(c for c in theme_sources["paopao"] if c.get("symbol") == "😆")
        stripped = {k: v for k, v in laugh.items() if k != "standard"}
        assert resolve_standard(stripped) == fallback["😆"] == "joy", (
            "卡无标注 + 符号在兜底表 → 应解析出兜底档 joy"
        )
        # ② 中性分支——真实卡 🤪（paopao，符号不在兜底表）去标注后落中性 calm
        zany = next(c for c in theme_sources["paopao"] if c.get("symbol") == "🤪")
        stripped = {k: v for k, v in zany.items() if k != "standard"}
        assert "🤪" not in fallback and resolve_standard(stripped) == "calm", (
            "卡无标注 + 符号不在兜底表 → 应落中性 calm"
        )
        # ③ 卡标注分支——真实卡全部带标注且生效（逐卡 expected == 卡上标注值）
        annotated = [c for c in theme_sources["paopao"] if c.get("standard")]
        assert len(annotated) == 20, "paopao 真实卡应全部带 standard 标注"
        assert resolve_standard(annotated[0]) == annotated[0]["standard"], (
            "卡标注应优先生效（标注分支）"
        )

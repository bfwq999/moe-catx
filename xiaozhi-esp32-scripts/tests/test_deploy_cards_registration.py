# -*- coding: utf-8 -*-
"""部署登记 index.json 增 cards[]（20261116_standard-emotion-set · AC-112，T38-2）。

验证 make_human_assets.py 部署链路（deploy_server_data → _register_theme）把主题源
theme.json 顶层 `cards[]` 原样登记进服务端主题仓库索引（不加工、不排序、不改字段名）：
  · AC-112-1 含 cards 主题 → index.json 对应条目 cards 与 theme.json 逐项相等；
  · AC-112-2 无 cards 主题 → 条目不含 cards 键（不写空数组），既有七字段形态不变；
  · AC-112-3 同 id 重复部署 → cards 覆盖为最新份，status/member_only 人工口径保留；
  · AC-112-4 登记失败路径（主题源/索引真源异常）→ 不留半登记态（index 内容不变）。

夹具纪律：全部用临时目录充当主题源与 server data 目的地（复制真实 robot 主题源、
按需向夹具 theme.json 注入 cards），严禁写真实 xiaozhi-esp32-server/data/。
"""

import argparse
import importlib.util
import json
import shutil
import tempfile
import unittest
from pathlib import Path

SCRIPTS_ROOT = Path(__file__).resolve().parents[1]
MAKE_DIR = SCRIPTS_ROOT / "make_human_assets"

_SPEC = importlib.util.spec_from_file_location(
    "make_human_assets_under_test", MAKE_DIR / "make_human_assets.py")
make_human_assets = importlib.util.module_from_spec(_SPEC)
_SPEC.loader.exec_module(make_human_assets)

pack_rig = make_human_assets.pack_rig

ROBOT_SRC = MAKE_DIR / "themes" / "robot"
COVER_SRC = MAKE_DIR / "covers" / "robot.png"

# 形状合法的卡面夹具（{symbol,name,desc,expr,standard}；expr 均在 robot 表情内，
# standard 均在六档标准表情内，symbol 主题内唯一——兼容 T38-1 打包期卡校验）
CARDS_A = [
    {"symbol": "/joy", "name": "开心", "desc": "遇到值得高兴的事时使用",
     "expr": "HAPPY", "standard": "joy"},
    {"symbol": "/sad", "name": "难过", "desc": "表达低落或共情时使用",
     "expr": "SAD", "standard": "sad"},
    {"symbol": "/calm", "name": "平静", "desc": "默认待机或日常闲聊时使用",
     "expr": "CALM", "standard": "calm"},
]
CARDS_B = [
    {"symbol": "/surprise", "name": "惊讶", "desc": "听到意外的消息时使用",
     "expr": "SURPRISED", "standard": "surprise"},
]

# 无 cards 主题的既有条目七字段形态（20261106_dh-expr-pack-ui 起的稳定形态）
ENTRY_KEYS = {"id", "name", "file", "cover", "expressions", "status", "member_only"}
ROBOT_EXPR_IDS = ["CALM", "HAPPY", "SAD", "ANGRY", "SURPRISED", "SLEEP"]

_UNSET = object()  # 区分「不注入（保持源样）」与 cards=None


class DeployRegistrationTestBase(unittest.TestCase):
    """临时目录夹具基座：主题源与 server data 目的地全部落 tmp。"""

    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="t382_ac112_")
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.data_root = self.tmp / "srvdata"
        (self.data_root / "xiaozhi").mkdir(parents=True)
        self.index_path = self.data_root / "xiaozhi" / "index.json"

    def make_theme(self, theme_id, cards=_UNSET):
        """复制真实 robot 主题源为夹具；cards 非 _UNSET 时向夹具 theme.json 注入。"""
        theme_dir = self.tmp / theme_id
        shutil.copytree(ROBOT_SRC, theme_dir)
        if cards is not _UNSET:
            self.inject_cards(theme_dir, cards)
        return theme_dir

    @staticmethod
    def inject_cards(theme_dir, cards):
        path = theme_dir / "theme.json"
        data = json.loads(path.read_text(encoding="utf-8"))
        data["cards"] = cards
        path.write_text(json.dumps(data, ensure_ascii=False, indent=2),
                        encoding="utf-8")

    def build_pack(self, theme_dir):
        """按真实打包链路产出夹具资源包（deploy_server_data 只拷贝不打包）。"""
        pack_out = theme_dir / "emote.bin"
        pack_out.write_bytes(pack_rig.build(str(theme_dir)))
        return pack_out

    def deploy(self, theme_dir, theme_id, status=None, member_only=None,
               pack_out=None):
        """以显式封面走 deploy_server_data 部署链路（previews/登记均落 tmp）。"""
        if pack_out is None:
            pack_out = self.build_pack(theme_dir)
        args = argparse.Namespace(
            theme=theme_id, server_file=None, cover=str(COVER_SRC),
            status=status, member_only=member_only, title=None,
            deploy_server_data=str(self.data_root),
        )
        return make_human_assets.deploy_server_data(
            args, str(theme_dir), str(pack_out))

    def read_index(self):
        return json.loads(self.index_path.read_text(encoding="utf-8"))

    def entry_of(self, theme_id):
        entries = [it for it in self.read_index()["themes"]
                   if isinstance(it, dict) and it.get("id") == theme_id]
        self.assertEqual(len(entries), 1,
                         "index.json 应恰有一个 id=%s 条目" % theme_id)
        return entries[0]


class DeployCardsRegistrationTests(DeployRegistrationTestBase):

    def test_AC112_1_deploy_registers_cards_as_is(self):
        theme_dir = self.make_theme("robotfx", cards=CARDS_A)
        self.assertEqual(self.deploy(theme_dir, "robotfx"), 0)
        entry = self.entry_of("robotfx")
        # 元素级逐项相等：每张卡字段名不增不改、取值原样
        self.assertEqual(len(entry["cards"]), len(CARDS_A))
        for got, want in zip(entry["cards"], CARDS_A):
            self.assertDictEqual(got, want)
        # 整体相等：list 顺序即 theme.json 声明顺序（不排序）
        self.assertEqual(entry["cards"], CARDS_A)

    def test_AC112_2_deploy_without_cards_omits_field(self):
        theme_dir = self.make_theme("robotfx", cards=None)  # 显式剥 cards 键（robot 源自 20261116_standard-emotion-set T38-3 起带 cards，夹具需显式无卡主题）
        self.assertEqual(self.deploy(theme_dir, "robotfx"), 0)
        entry = self.entry_of("robotfx")
        self.assertNotIn("cards", entry)  # 不含 cards 字段、不写空数组
        # 既有字段集形态不变
        self.assertEqual(set(entry.keys()), ENTRY_KEYS)
        # 既有字段取值不受影响
        self.assertEqual(entry["name"], "ROBOT")
        self.assertEqual(entry["file"], "robotfx.bin")
        self.assertEqual(entry["cover"], "covers/robotfx.png")
        self.assertEqual(entry["status"], "free")
        self.assertFalse(entry["member_only"])
        self.assertEqual([e["id"] for e in entry["expressions"]], ROBOT_EXPR_IDS)

    def test_AC112_3_redeploy_same_id_overwrites_cards(self):
        theme_dir = self.make_theme("robotfx", cards=CARDS_A)
        self.assertEqual(
            self.deploy(theme_dir, "robotfx", status="factory", member_only=1), 0)
        self.assertEqual(self.entry_of("robotfx")["cards"], CARDS_A)

        # 同 id 第二份不同 cards 重新部署（status/member_only 不再显式给）
        self.inject_cards(theme_dir, CARDS_B)
        self.assertEqual(self.deploy(theme_dir, "robotfx"), 0)
        entry = self.entry_of("robotfx")
        self.assertEqual(entry["cards"], CARDS_B)        # index 为最新份
        self.assertEqual(entry["status"], "factory")     # 人工口径不被覆盖
        self.assertTrue(entry["member_only"])

    def test_AC112_4_registration_atomic_no_half_state(self):
        # 场景一：主题源损坏（theme.json 非法 JSON）→ 部署失败，index 内容不变
        theme_dir = self.make_theme("robotfx", cards=CARDS_A)
        pack_out = self.build_pack(theme_dir)
        self.assertEqual(
            self.deploy(theme_dir, "robotfx", status="factory", pack_out=pack_out), 0)
        before = self.index_path.read_bytes()
        (theme_dir / "theme.json").write_text("{broken json!!", encoding="utf-8")
        self.assertEqual(self.deploy(theme_dir, "robotfx", pack_out=pack_out), 1)
        self.assertEqual(self.index_path.read_bytes(), before)

        # 场景二：既有索引损坏（真源异常）→ 登记失败退出、损坏索引原样保留
        other = self.make_theme("robotfx2", cards=CARDS_B)
        self.index_path.write_bytes(b"{not-a-valid-index")
        before = self.index_path.read_bytes()
        self.assertEqual(self.deploy(other, "robotfx2"), 1)
        self.assertEqual(self.index_path.read_bytes(), before)
        # 不残留 .tmp 半成品
        self.assertFalse(Path(str(self.index_path) + ".tmp").exists())


if __name__ == "__main__":
    unittest.main()

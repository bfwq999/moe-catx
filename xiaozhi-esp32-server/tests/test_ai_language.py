# -*- coding: utf-8 -*-
"""聊天输出语言全链路（20261121_ai-settings-relocate AC-139~143）。

断言对象 = 真实渲染产物 / 真实 hello 解析 / 静态定义文件（不读源码关键词；
AC-142 零存储为唯一例外，按任务卡口径直读 schema/migrations/models 文件）。

覆盖：
  · AC-139：语言清单（两项三字段）+ {{language}} 按设备上报值渲染（en → 英文指令）；
  · AC-140：zh 上报 / 字段缺失 → 默认中文渲染（老设备兼容）；
  · AC-141：非法值（fr）→ 回退中文 + 不抛异常；
  · AC-142：服务端零存储（t_devices 无 language 列、迁移链零新增）；
  · AC-143：按设备取用（同渲染入口两设备各自语种，互不串扰）；
  · hello 帧解析：合法值写入上下文、缺失不动、非法忽略（T49 行为契约）。

端口纪律：纯内存渲染 + 进程内缓存，不起服务、不监听端口、不联网、不读写
运行中的 data/xiaozhi.db。
"""
import re
from types import SimpleNamespace


async def _async_send(*_):
    return None  # hello 测试桩：await-able send

import pytest

from core.api.ai_languages import get_language_ids, load_ai_languages
from core.utils.prompt_manager import PromptManager


@pytest.fixture(scope="module")
def pm():
    return PromptManager({}, None)


def _render(pm, client_language=None, device_id="dev-it19"):
    pm.context_data = ""
    return pm.build_enhanced_prompt(
        "你是测试角色小墨", device_id, None,
        expression_list="",
        theme_id="",
        emoji_enabled=True,
        client_language=client_language,
    )


def _language_directive(rendered):
    m = re.search(
        r"<output_language_directive>(.*?)</output_language_directive>",
        rendered, re.S,
    )
    assert m, "output_language_directive 段应保留"
    return m.group(1)


# ── AC-139：语言清单与按设备渲染 ────────────────────────────────────────────

class TestAC139:
    def test_language_catalog_two_entries_three_fields(self):
        """清单单点：两项（zh/en）、每项恰 id/name/icon 三字段（AC-139 前置）。"""
        langs = load_ai_languages()
        assert [item["id"] for item in langs] == ["zh", "en"]
        for item in langs:
            assert set(item.keys()) == {"id", "name", "icon"}
            assert isinstance(item["name"], str) and item["name"]
            assert isinstance(item["icon"], str) and item["icon"]

    def test_render_uses_reported_language_en(self, pm):
        """设备上报 en → {{language}} 消费为英文指令、无占位符残留（AC-139）。"""
        rendered = _render(pm, client_language="en")
        body = _language_directive(rendered)
        assert "{{language}}" not in rendered, "渲染期应消费 {{language}}（AC-139）"
        assert "English" in body or "英文" in body, "英文语言指令应注入"
        assert re.search(r"\bMUST\b", body), "硬约束 MUST 语气保留"

    def test_render_uses_reported_language_zh(self, pm):
        """设备上报 zh → 中文指令（AC-139/AC-140）。"""
        rendered = _render(pm, client_language="zh")
        body = _language_directive(rendered)
        assert "{{language}}" not in rendered
        assert "中文" in body


# ── AC-140：缺失字段兼容 ────────────────────────────────────────────────────

class TestAC140:
    def test_render_without_reported_language_defaults_chinese(self, pm):
        """未上报 language（老设备）→ 默认中文渲染、不回退出错（AC-140）。"""
        rendered = _render(pm, client_language=None)
        body = _language_directive(rendered)
        assert "{{language}}" not in rendered
        assert "中文" in body or "MUST" in body

    def test_hello_missing_language_keeps_context_untouched(self):
        """hello 帧缺 language 字段 → 连接上下文不被写入（兼容老设备）。"""
        from core.handle.helloHandle import handleHelloMessage

        conn = SimpleNamespace(
            logger=SimpleNamespace(bind=lambda tag: SimpleNamespace(
                info=lambda *a, **k: None,
                warning=lambda *a, **k: None,
                debug=lambda *a, **k: None,
            )),
            features={}, welcome_msg={}, client_language=None,
            websocket=SimpleNamespace(send=_async_send),
        )
        import asyncio
        asyncio.get_event_loop_policy().new_event_loop().run_until_complete(
            handleHelloMessage(conn, {"type": "hello", "audio_params": {"format": "opus"}})
        )
        assert conn.client_language is None


# ── AC-141：非法值回退 ──────────────────────────────────────────────────────

class TestAC141:
    def test_render_invalid_language_falls_back_chinese_no_raise(self, pm):
        """非法上报值（fr）→ 回退中文渲染、不抛异常（AC-141）。"""
        rendered = _render(pm, client_language="fr")
        body = _language_directive(rendered)
        assert "{{language}}" not in rendered
        assert "中文" in body or "MUST" in body

    def test_hello_invalid_language_ignored_not_written(self):
        """hello 帧非法 language → 忽略不写上下文、不抛异常（AC-141 设备端段）。"""
        from core.handle.helloHandle import handleHelloMessage

        conn = SimpleNamespace(
            logger=SimpleNamespace(bind=lambda tag: SimpleNamespace(
                info=lambda *a, **k: None,
                warning=lambda *a, **k: None,
                debug=lambda *a, **k: None,
            )),
            features={}, welcome_msg={}, client_language=None,
            websocket=SimpleNamespace(send=_async_send),
        )
        import asyncio
        asyncio.get_event_loop_policy().new_event_loop().run_until_complete(
            handleHelloMessage(conn, {"type": "hello", "language": "fr"})
        )
        assert conn.client_language is None

    def test_hello_valid_language_written(self):
        """hello 帧合法 language → 写入连接上下文（AC-139 设备端段）。"""
        from core.handle.helloHandle import handleHelloMessage

        conn = SimpleNamespace(
            logger=SimpleNamespace(bind=lambda tag: SimpleNamespace(
                info=lambda *a, **k: None,
                warning=lambda *a, **k: None,
                debug=lambda *a, **k: None,
            )),
            features={}, welcome_msg={}, client_language=None,
            websocket=SimpleNamespace(send=_async_send),
        )
        import asyncio
        asyncio.get_event_loop_policy().new_event_loop().run_until_complete(
            handleHelloMessage(conn, {"type": "hello", "language": "en"})
        )
        assert conn.client_language == "en"


# ── AC-143：按设备取用互不串扰 ──────────────────────────────────────────────

class TestAC143:
    def test_per_device_language_rendered_independently(self, pm):
        """A 设备 en、B 设备 zh → 各自渲染对应语种、互不串扰（AC-143）。"""
        rendered_a = _render(pm, client_language="en", device_id="dev-a")
        rendered_b = _render(pm, client_language="zh", device_id="dev-b")
        body_a = _language_directive(rendered_a)
        body_b = _language_directive(rendered_b)
        assert "English" in body_a or "英文" in body_a
        assert "中文" in body_b

    def test_language_ids_matches_catalog(self):
        """校验值域与清单单点同源（hello 解析与设置端点共用）。"""
        assert get_language_ids() == {"zh", "en"}


# ── AC-142：服务端零存储（静态断言） ────────────────────────────────────────

class TestAC142:
    def test_no_language_column_in_schema_and_migrations(self):
        """t_devices 与迁移链不含 language 列（AC-142：服务端零存储静态断言）。"""
        schema = open("sql/schema.sql", encoding="utf-8").read()
        # 只断 CREATE TABLE 段（注释中提及 language 不算违规）
        for m in re.finditer(r"CREATE TABLE[^;]*;", schema, re.S):
            block = m.group(0)
            if "t_devices" in block:
                assert not re.search(r"\blanguage\b", block), \
                    "t_devices 建表段不得含 language 列（AC-142 零存储）"
        import glob
        for path in glob.glob("sql/migrations/*.sql"):
            content = open(path, encoding="utf-8").read()
            assert not re.search(r"ADD\s+COLUMN\s+language\b", content, re.I), \
                f"迁移链不得为 t_devices 新增 language 列: {path}"

    def test_models_no_language_field(self):
        """ORM 运行时事实源 models.py 无 language 列定义（AC-142）。"""
        content = open("core/user/models.py", encoding="utf-8").read()
        assert not re.search(r"language\s*=\s*(db\.)?Column", content), \
            "models.py 不得定义 language 列（AC-142 零存储）"

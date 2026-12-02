# -*- coding: utf-8 -*-
"""A 层提示词渲染产物契约（20261113_refine-agent-expression AC-70~71 +
20261115_digital-human T38-5 AC-107 表情清单占位符化）。

断言对象 = `PromptManager.build_enhanced_prompt` **真实渲染产物**（不读源文件关键词，
I-8.4 / AC-70 验证手段；唯一例外是 AC-107_4 的模板占位符契约守护，按任务口径直读
模板文件）。装配：真实 PromptManager（Jinja2 渲染、缓存链路），`emoji_enabled`
两分支经 kwargs 传入（与生产 connection.py:626 同口径）；表情清单经
`expression_catalog.render_expression_list`（T38-4 唯一实现）产出后以纯文本注入
`expression_list` 参数（连接级接线归 T38-7，本文件直接走生产渲染入口）。

覆盖：
  · AC-70：冲突指令消解（先回应人，再回应事）、禁默认 smile 指引 + 跨轮沿用限定、
    轮内主动性触发与三条边界、≥2 组人味答法对照样例、输出语言硬约束保留且
    重复表述 ≤4 行；
  · AC-71：两阶段占位符契约（{{base_prompt}}/{{language}}/{{ dynamic_context }}
    渲染期消费、{{current_time}} 字面量、<memory> 空标签）、emoji_enabled 两分支
    （真分支渲染注入的主题卡清单、假分支不渲染任何清单内容）；
  · AC-72 遗存：原「恰 23 条清单零漂移」守护已被 AC-107 占位符化取代（DEC-1），
    条目格式契约「- emoji 名 — 说明」改为对注入清单生效；
  · AC-107：表情清单占位符化与动态渲染——双主题卡各自逐行渲染且互不相同、
    同设备换主题重渲染且缓存键按主题隔离、空卡渲染空段、模板含
    {{expression_list}} 占位符且无写死 23 名清单行、emoji_enabled=false
    不渲染表情清单。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网、不读写运行中的
data/xiaozhi.db（渲染为纯内存 Jinja2 + 进程内缓存）。
"""
import os
import re

import pytest

SERVER_ROOT = __file__.rsplit("/tests/", 1)[0]

from core.utils.expression_catalog import render_expression_list  # noqa: E402
from core.utils.prompt_manager import PromptManager  # noqa: E402

# 旧模板写死的 23 名表情清单语义名（AC-107 守护枚举：模板不得再含其清单行；
# 跨仓退役对拍由 test_server_emotion_sync.py / test_standard_emotion_truth.py 承载，EMOJI_MAP 已退役）
OLD_23_NAMES = [
    "neutral", "smile", "laughing", "tearsjoy", "sad", "angry", "crying",
    "adoring", "shy", "surprised", "shocked", "thinking", "wink", "cool",
    "relieved", "craving", "kiss", "smirk", "sleepy", "playful", "eyeroll",
    "music", "voice",
]

# 「- 符号 旧名 — 描述」形态的写死清单行守护正则
_HARDCODED_ROW_RE = re.compile(
    r"^\s*-\s*\S+\s+(?:%s)\s+—" % "|".join(OLD_23_NAMES)
)

# 条目行格式（T38-4 render_expression_list 冻结契约：「符号 语义名 — 描述」，
# 无 bullet 前缀；装饰由模板占位符位置承载）
_ENTRY_RE = re.compile(r"^(\S+)\s+(\S+)\s+—")

# 两套主题卡夹具（Python list，语义名刻意避开旧 23 名，防与写死清单混淆）
CARDS_THEME_A = [
    {"symbol": "😺", "name": "cheerful", "desc": "bright greeting and easy joy"},
    {"symbol": "🌙", "name": "dreamy", "desc": "soft late-night winding down"},
    {"symbol": "🛠", "name": "fixing", "desc": "hands-on troubleshooting focus"},
]
CARDS_THEME_B = [
    {"symbol": "🎩", "name": "formal", "desc": "polite ceremonial composure"},
    {"symbol": "🔥", "name": "fired", "desc": "urgent high-energy push"},
]


@pytest.fixture(scope="module")
def pm():
    return PromptManager({}, None)


def _role_prompt_text():
    """读一个真实角色提示词文档（豆豆.md），供已拆到角色段的断言使用。"""
    with open(os.path.join(SERVER_ROOT, "data/roles/豆豆.md"),
              encoding="utf-8") as f:
        return f.read()


def _render(pm, emoji_enabled=True, dynamic_context="", expression_list="",
            theme_id="", device_id="dev-it13", user_prompt=None):
    pm.context_data = dynamic_context  # 渲染器内部传参，经上下文源注入
    return pm.build_enhanced_prompt(
        user_prompt if user_prompt is not None else "你是测试角色小墨",
        device_id, None,
        expression_list=expression_list,
        theme_id=theme_id,
        emoji_enabled=emoji_enabled,
    )


def _split_nonempty(text):
    return [ln.strip() for ln in text.splitlines() if ln.strip()]


def _extract_list_block(rendered):
    """从渲染产物提取表情清单段条目行（[Available expressions ...] 与下一个
    [ 段标题之间的非空行）。"""
    lines, in_block = [], False
    for line in rendered.splitlines():
        stripped = line.strip()
        if stripped.startswith("[Available expressions"):
            in_block = True
            continue
        if not in_block:
            continue
        if stripped.startswith("["):
            break
        if stripped:
            lines.append(stripped)
    return lines


# ── AC-70：冲突指令消解 / 禁默认 smile / 主动性 / 对照样例 / 语言段压缩 ──────


class TestAC70:
    def test_no_conflicting_directive_pair(self, pm):
        """不得同时存在「直奔主题无寒暄」与「先反应再回答」的冲突指令；
        须含统一后的「先回应人，再回应事」（该口径已拆到角色提示词文档）。"""
        rendered = _render(pm, user_prompt=_role_prompt_text())
        assert "先回应人，再回应事" in rendered, "应含统一后的冲突消解口径"
        # 旧冲突表述不再同时出现
        assert "no unnecessary pleasantries or preamble" not in rendered
        assert "before offering information" not in rendered

    def test_anti_default_smile_guidance(self, pm):
        """须含「禁止把 smile 当默认表情、每轮按真实情绪重新选取」的指引。"""
        rendered = _render(pm)
        assert "never default to 🙂" in rendered.lower() or "Never default to 🙂" in rendered
        assert "🙂" in rendered
        # 跨轮沿用限定：情绪确实延续且上一轮并非无脑默认才沿用
        assert "genuinely continues" in rendered, "应含跨轮沿用的限定条件"

    def test_initiative_triggers_and_boundaries(self, pm):
        """轮内主动性：触发条件（接记忆旧事/用户卡住先接一句/真有话可说给延展）
        与三条边界（不无输入发起/不每轮追问/不替用户决定）。"""
        rendered = _render(pm, user_prompt=_role_prompt_text())
        # 触发条件
        assert "memory" in rendered.lower(), "应含接记忆旧事触发"
        assert "stuck" in rendered.lower() or "low" in rendered.lower(), "应含用户卡住/低落先接一句触发"
        assert "extend" in rendered.lower() or "specific" in rendered.lower(), "应含具体延展触发"
        # 三条边界
        assert "without any input" in rendered.lower(), "边界①不无输入主动发起"
        assert "every turn" in rendered.lower(), "边界②不每轮强行追问"
        assert "decide for" in rendered.lower(), "边界③不替用户做决定"

    def test_contrast_examples_at_least_two(self, pm):
        """不少于 2 组「机器人答法 / 人味答法」对照样例。"""
        rendered = _render(pm, user_prompt=_role_prompt_text())
        robotic = re.findall(r"❌\s*Robotic[:：]", rendered) or re.findall(
            r"Robotic[:：]", rendered
        )
        human = re.findall(r"✅\s*Human[:：]", rendered) or re.findall(
            r"Human[:：]", rendered
        )
        assert len(robotic) >= 2, f"对照样例机器人答法应 ≥2 组，实际 {len(robotic)}"
        assert len(human) >= 2, f"对照样例人味答法应 ≥2 组，实际 {len(human)}"

    def test_language_directive_compressed(self, pm):
        """输出语言单一硬约束保留、重复表述不超过 4 行。"""
        rendered = _render(pm)
        m = re.search(
            r"<output_language_directive>(.*?)</output_language_directive>",
            rendered, re.S,
        )
        assert m, "output_language_directive 段应保留"
        body = m.group(1)
        non_empty = [ln for ln in body.splitlines() if ln.strip()]
        assert len(non_empty) <= 4, f"语言段应压缩至 ≤4 行，实际 {len(non_empty)} 行"
        assert "{{language}}" not in body, "渲染期应消费 {{language}}"
        assert "中文" in body or "MUST" in body, "语言硬约束应保留（消费后语种可见）"
        assert re.search(r"\bMUST\b", body), "硬约束 MUST 语气应保留"


# ── AC-71：两阶段占位符契约 + emoji_enabled 两分支 ────────────────────────


class TestAC71:
    def test_two_phase_placeholders_contract(self, pm):
        rendered = _render(pm, dynamic_context="动态上下文内容XYZ")
        # 渲染期消费
        assert "你是测试角色小墨" in rendered, "{{base_prompt}} 应被消费"
        assert "{{base_prompt}}" not in rendered
        assert "中文" in rendered, "{{language}} 应被消费（默认中文）"
        assert "{{language}}" not in rendered
        assert "动态上下文内容XYZ" in rendered, "{{ dynamic_context }} 应被消费"
        assert "{{ dynamic_context }}" not in rendered and "{{dynamic_context}}" not in rendered
        # 字面量保留
        assert "{{current_time}}" in rendered, "{{current_time}} 保持字面量供请求期替换"
        # <memory> 空标签保留
        assert re.search(r"<memory>\s*</memory>", rendered), "<memory> 空标签应保留"

    def test_emoji_enabled_true_branch(self, pm):
        """真分支渲染注入的主题卡清单（清单内容来自 expression_list 注入）。"""
        rendered = _render(
            pm, expression_list=render_expression_list(CARDS_THEME_A)
        )
        assert "[Available expressions" in rendered
        assert "😺 cheerful" in rendered, "启用分支应渲染注入的主题卡清单"

    def test_emoji_enabled_false_branch(self, pm):
        """假分支沿用既有语义：不得出现表情清单（含注入内容）。"""
        rendered = _render(
            pm, emoji_enabled=False,
            expression_list=render_expression_list(CARDS_THEME_A),
        )
        assert "must NOT contain any emoji" in rendered or "MUST NOT" in rendered
        assert "😶 neutral" not in rendered, "关闭分支不得出现表情清单"
        assert "cheerful" not in rendered, "关闭分支不得渲染注入的清单内容"


# ── AC-72 遗存：条目格式契约（「恰 23 条零漂移」守护已由 AC-107 取代）──────


class TestAC72:
    def test_section_titles_and_item_format(self, pm):
        """段落标题保留；条目格式「符号 语义名 — 描述」对注入清单生效。"""
        rendered = _render(
            pm, expression_list=render_expression_list(CARDS_THEME_A)
        )
        assert "[Available expressions & when they fit]" in rendered
        assert "[Expression principles]" in rendered
        for line in rendered.splitlines():
            s = line.strip()
            if s.startswith("😺 "):
                assert _ENTRY_RE.match(s), "条目格式「符号 语义名 — 描述」不得漂移"
                assert re.match(r"^😺\s+cheerful\s+—", s)
                break
        else:
            pytest.fail("未找到注入清单首条（格式可能漂移）")


# ── AC-107：表情清单占位符化与动态渲染（T38-5）───────────────────────────


class TestAC107:
    def test_AC107_1_dual_theme_cards_render_different_lists(self, pm):
        """双主题卡夹具经 render_expression_list → build_enhanced_prompt 渲染：
        两份提示词的表情清单段互不相同，且各自逐行等于其卡清单渲染文本
        （期望文本取自生产函数 render_expression_list，不拼字符串绕过模板）。"""
        list_a = render_expression_list(CARDS_THEME_A)
        list_b = render_expression_list(CARDS_THEME_B)
        rendered_a = _render(pm, expression_list=list_a, theme_id="theme-a",
                             device_id="dev-ac107-1")
        rendered_b = _render(pm, expression_list=list_b, theme_id="theme-b",
                             device_id="dev-ac107-1")
        assert rendered_a != rendered_b, "两主题的渲染产物应互不相同"
        assert "{{expression_list}}" not in rendered_a, "占位符应被渲染消费"
        lines_a = _extract_list_block(rendered_a)
        lines_b = _extract_list_block(rendered_b)
        assert lines_a != lines_b, "两主题的表情清单段应互不相同"
        assert lines_a == _split_nonempty(list_a), (
            f"主题A清单段应逐行等于其卡清单渲染文本：{lines_a}"
        )
        assert lines_b == _split_nonempty(list_b), (
            f"主题B清单段应逐行等于其卡清单渲染文本：{lines_b}"
        )

    def test_AC107_2_theme_switch_rerender_changes(self, pm):
        """同设备先后注入两主题清单：渲染结果随之变化，且缓存键按主题隔离
        （第二次渲染未被第一次缓存污染、两键各持对应产物）。"""
        dev = "dev-ac107-2"
        cache = pm.cache_manager
        key_a = f"device_prompt:{dev}:theme-a"
        key_b = f"device_prompt:{dev}:theme-b"
        try:
            list_a = render_expression_list(CARDS_THEME_A)
            list_b = render_expression_list(CARDS_THEME_B)
            r1 = _render(pm, expression_list=list_a, theme_id="theme-a", device_id=dev)
            r2 = _render(pm, expression_list=list_b, theme_id="theme-b", device_id=dev)
            assert r1 != r2, "同设备换主题应重渲染出不同提示词"
            lines_a, lines_b = _extract_list_block(r1), _extract_list_block(r2)
            assert lines_b == _split_nonempty(list_b), "第二次渲染应为主题B清单"
            assert lines_b != lines_a, "第二次渲染未被第一次缓存污染（清单段已换）"
            # 再渲染主题B一次：与第二次结果一致（未被主题A缓存污染）
            r3 = _render(pm, expression_list=list_b, theme_id="theme-b", device_id=dev)
            assert r3 == r2, "同主题重复渲染结果应稳定（无缓存串味）"
            # 缓存键按主题隔离：同设备不同主题不互撞、同主题命中同一键
            assert cache.get(pm.CacheType.DEVICE_PROMPT, key_a) == r1, (
                "主题A渲染应写入 device_prompt:{dev}:theme-a 键"
            )
            assert cache.get(pm.CacheType.DEVICE_PROMPT, key_b) == r2, (
                "主题B渲染应写入 device_prompt:{dev}:theme-b 键"
            )
        finally:
            cache.delete(pm.CacheType.DEVICE_PROMPT, key_a)
            cache.delete(pm.CacheType.DEVICE_PROMPT, key_b)

    def test_AC107_3_no_cards_renders_empty_segment(self, pm):
        """cards 为空 → render_expression_list 产出空串 → 渲染空段可判定
        （标题保留但无任何表情清单条目）。"""
        rendered = _render(
            pm, expression_list=render_expression_list([]),
            device_id="dev-ac107-3",
        )
        assert "[Available expressions" in rendered, "启用分支标题应保留"
        lines = _extract_list_block(rendered)
        assert lines == [], f"空卡清单应渲染空段，实际条目 {lines}"
        # 渲染产物中不存在任何「- 符号 名 — 描述」形态条目行
        for line in rendered.splitlines():
            s = line.strip()
            assert not _ENTRY_RE.match(s), f"空卡渲染不得残留清单条目行：{s}"

    def test_AC107_4_template_has_placeholder_no_hardcoded_list(self, pm):
        """模板契约守护：模板含 {{expression_list}} 占位符，且无写死 23 名清单行。"""
        with open(os.path.join(SERVER_ROOT, "agent-base-prompt.txt"),
                  encoding="utf-8") as f:
            template = f.read()
        assert "{{expression_list}}" in template, "模板应含表情清单占位符"
        rows = [ln for ln in template.splitlines() if _HARDCODED_ROW_RE.match(ln)]
        assert rows == [], f"模板不得再含写死的 23 名清单行：{rows[:3]}"

    def test_AC107_5_emoji_disabled_no_expression_list(self, pm):
        """emoji_enabled=false：渲染结果不含表情清单内容（注入的清单也不出现）。"""
        rendered = _render(
            pm, emoji_enabled=False,
            expression_list=render_expression_list(CARDS_THEME_A),
            device_id="dev-ac107-5",
        )
        assert "[Available expressions" not in rendered, "关闭分支不得渲染清单段"
        assert "[Expression principles]" not in rendered
        for card in CARDS_THEME_A:
            assert card["name"] not in rendered, (
                f"关闭分支不得出现清单条目：{card['name']}"
            )
        assert "must NOT contain any emoji" in rendered or "MUST NOT" in rendered, (
            "关闭分支应保留禁 emoji 指引"
        )

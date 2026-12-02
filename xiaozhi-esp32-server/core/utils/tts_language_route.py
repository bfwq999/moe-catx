# -*- coding: utf-8 -*-
"""TTS 语言路由（20261128_tts-language-route）。

会话级按设备上报语言从配置映射中选 TTS 配置名；未启用、缺段、非法语言、
映射缺失或失效名一律回落既有选中配置，保证中文路径零回归。
"""
import logging

logger = logging.getLogger(__name__)


def resolve_tts_config_name(config, client_language):
    """按会话语言解析 TTS 配置名（纯函数，不修改 config）。

    :param config: 服务端完整配置字典（含 selected_module/TTS/可选 tts_language_route）
    :param client_language: 设备 hello 上报语言（zh/en/None/非法值）
    :return: 用于装配 TTS 的配置名（字符串）
    """
    selected = config.get("selected_module", {}).get("TTS")
    route = config.get("tts_language_route") or {}
    if not route.get("enabled", False):
        return selected

    default = route.get("default") or selected
    routes = route.get("routes") or {}
    candidate = routes.get(client_language) if isinstance(client_language, str) else None
    if not candidate:
        return default

    if candidate not in (config.get("TTS") or {}):
        logger.warning(
            "TTS 语言路由映射的配置名不存在，回落默认: language=%s, config=%s, default=%s",
            client_language, candidate, default,
        )
        return default
    return candidate

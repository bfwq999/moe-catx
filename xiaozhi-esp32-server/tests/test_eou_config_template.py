# -*- coding: utf-8 -*-
"""EOU 模板配置段落位（20261113_asr-eot T-11，DEC-3 参数默认值）。

覆盖：
  · config.yaml 模板含 EOU 段（FireRedChatEOU：type 装配 + 模型路径占位 +
    增量识别模型目录指向既有本地 SenseVoice）；
  · DEC-3 五参数默认值全部落配置：silence_to_evaluate_ms=400 /
    recheck_interval_ms=500 / commit_delay_ms=200 / max_utterance_ms=15000 /
    eou_threshold=0.5；
  · selected_module **不默认启用** EOU（运行期由用户在 data/.config.yaml 切换，
    模型未分发时不影响既有用户）；
  · 凭据卫生：EOU 段无任何外部凭据字段（DEC-4 影响面收敛、零联网）。

端口纪律：本组用例不起任何本地服务、不监听端口、不联网。
"""
import os
import sys

import pytest
import yaml

SERVER_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, SERVER_ROOT)

TEMPLATE = os.path.join(SERVER_ROOT, "config.yaml")

PARAM_DEFAULTS = {
    "silence_to_evaluate_ms": 400,
    "recheck_interval_ms": 500,
    "commit_delay_ms": 200,
    "max_utterance_ms": 15000,
    "eou_threshold": 0.5,
}

CREDENTIAL_KEYS = ("api_key", "apikey", "secret", "token", "password", "app_id")


@pytest.fixture(scope="module")
def template():
    with open(TEMPLATE, "r", encoding="utf-8") as f:
        return yaml.safe_load(f)


class TestEouConfigTemplate:
    def test_eou_section_exists_with_fire_red(self, template):
        eou = template.get("EOU") or {}
        fire = eou.get("FireRedChatEOU")
        assert fire, "config.yaml 模板应含 EOU.FireRedChatEOU 段"
        assert fire.get("type") == "fire_red_chat"

    def test_dec3_param_defaults(self, template):
        fire = (template.get("EOU") or {}).get("FireRedChatEOU") or {}
        for key, expected in PARAM_DEFAULTS.items():
            assert fire.get(key) == expected, f"{key} 默认值应为 {expected}"

    def test_model_paths_local_only(self, template, tmp_path):
        fire = (template.get("EOU") or {}).get("FireRedChatEOU") or {}
        model_dir = fire.get("model_dir")
        assert model_dir, "EOU 模型路径应落配置（models/ 下占位，用户离线分发）"
        assert not os.path.isabs(model_dir)
        asr_dir = fire.get("asr_model_dir")
        assert asr_dir and "sense-voice" in asr_dir, "增量识别目录应指向既有本地 SenseVoice"

    def test_selected_module_not_enabled_by_default(self, template):
        selected = template.get("selected_module") or {}
        assert "EOU" not in selected, "selected_module 不应默认启用 EOU（运行期用户切换）"

    def test_no_credentials_in_eou_section(self, template):
        fire = (template.get("EOU") or {}).get("FireRedChatEOU") or {}
        dumped = yaml.safe_dump(fire).lower()
        for cred in CREDENTIAL_KEYS:
            assert cred not in dumped, f"EOU 段不得含凭据字段: {cred}"


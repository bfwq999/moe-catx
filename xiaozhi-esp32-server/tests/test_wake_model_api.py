# -*- coding: utf-8 -*-
"""IP-18（断言②·③①段）：清单查询与模型文件分发 AC-131/AC-133（20261118_wakenet-switch）。

真实依赖：WakeModelHandler 经 aiohttp TestClient 走真实 HTTP 链路（动态端口，
不占 8000/8003/8013）+ 仓库内真实 models/wake_word 模型文件（sha256 实算对账）。
锁定口径：清单 9 项、恰一项 is_default；manifest 文件名/size/sha256 与磁盘实算
一致；文件下载逐字节可用；非法模型名/穿越/清单外文件名 404。
运行：cd xiaozhi-esp32-server && pytest tests/test_wake_model_api.py -v
"""
import hashlib

import pytest
from aiohttp import web
from aiohttp.test_utils import TestClient, TestServer

from core.api.wake_model_handler import WakeModelHandler
from core.wake_words import DEFAULT_WAKE_WORD, MODELS_DIR, WAKE_WORDS, manifest


@pytest.fixture
async def client():
    handler = WakeModelHandler(config={})
    app = web.Application()
    app.router.add_get("/xiaozhi/wake-words", handler.handle_list)
    app.router.add_get("/xiaozhi/wake-model/{model_name}/manifest.json",
                       handler.handle_manifest)
    app.router.add_get("/xiaozhi/wake-model/{model_name}/{filename}",
                       handler.handle_file)
    tc = TestClient(TestServer(app))
    await tc.start_server()
    try:
        yield tc
    finally:
        await tc.close()


class TestWakeWords_AC131:
    async def test_AC131_list_shape_and_default_flag(self, client):
        """清单恰 9 项、model 唯一、恰一项 is_default=默认词。"""
        resp = await client.get("/xiaozhi/wake-words")
        assert resp.status == 200
        body = await resp.json()
        assert body["ok"] is True
        items = body["data"]["wake_words"]
        assert len(items) == len(WAKE_WORDS) == 9
        models = [i["model"] for i in items]
        assert len(set(models)) == len(models)
        assert all({"model", "text", "is_default"} <= set(i) for i in items)
        defaults = [i for i in items if i["is_default"]]
        assert len(defaults) == 1 and defaults[0]["model"] == DEFAULT_WAKE_WORD

    async def test_AC131_model_files_present_on_disk(self, client):
        """清单内每个模型在 models/wake_word/<model>/ 均有文件（manifest 非空）。"""
        for w in WAKE_WORDS:
            files = manifest(w["model"])
            assert files, f"模型文件缺失: {w['model']}"
            names = {f["name"] for f in files}
            assert "_MODEL_INFO_" in names


class TestWakeModelApi_AC133:
    async def test_AC133_manifest_matches_disk(self, client):
        """manifest 的 name/size/sha256 与磁盘实算逐项一致。"""
        resp = await client.get(
            f"/xiaozhi/wake-model/{DEFAULT_WAKE_WORD}/manifest.json")
        assert resp.status == 200
        body = await resp.json()
        assert body["model"] == DEFAULT_WAKE_WORD
        disk = {f["name"]: f for f in manifest(DEFAULT_WAKE_WORD)}
        assert {f["name"] for f in body["files"]} == set(disk)
        for f in body["files"]:
            raw = (MODELS_DIR / DEFAULT_WAKE_WORD / f["name"]).read_bytes()
            assert f["size"] == len(raw)
            assert f["sha256"] == hashlib.sha256(raw).hexdigest()

    async def test_AC133_file_download_bytes_equal(self, client):
        """文件下载逐字节等于磁盘文件。"""
        files = manifest(DEFAULT_WAKE_WORD)
        target = next(f["name"] for f in files if f["name"] == "wn9_data")
        resp = await client.get(
            f"/xiaozhi/wake-model/{DEFAULT_WAKE_WORD}/{target}")
        assert resp.status == 200
        raw = await resp.read()
        assert raw == (MODELS_DIR / DEFAULT_WAKE_WORD / target).read_bytes()

    async def test_AC133_unknown_model_404(self, client):
        """清单外模型：manifest 与文件均 404。"""
        resp = await client.get("/xiaozhi/wake-model/自定义称呼/manifest.json")
        assert resp.status == 404
        resp = await client.get("/xiaozhi/wake-model/自定义称呼/wn9_data")
        assert resp.status == 404

    async def test_AC133_traversal_and_offlist_file_404(self, client):
        """路径穿越 / 清单外文件名 / 目录名 → 404。"""
        base = f"/xiaozhi/wake-model/{DEFAULT_WAKE_WORD}"
        resp = await client.get(f"{base}/..%2Fwn9_hilexin%2Fwn9_data")
        assert resp.status == 404
        resp = await client.get(f"{base}/../../etc/passwd")
        assert resp.status == 404
        resp = await client.get(f"{base}/not_in_manifest.bin")
        assert resp.status == 404

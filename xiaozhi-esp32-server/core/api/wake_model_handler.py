# -*- coding: utf-8 -*-
"""唤醒词清单与模型文件分发接口（20261118_wakenet-switch，§1.14 / AC-131、AC-133）。

三只读端点（与 OTA 同口径公开、无鉴权头）：
- `GET /xiaozhi/wake-words`                    清单查询（{ok,data:{wake_words}}）
- `GET /xiaozhi/wake-model/<model>/manifest.json`  模型文件清单（**设备侧直读原文**
  `{"model":...,"files":[{name,size,sha256}]}`，无 {ok} 信封——固件零依赖解析）
- `GET /xiaozhi/wake-model/<model>/<filename>`  模型文件字节流（octet-stream）

防穿越：`<model>` 必须命中固化清单、`<filename>` 必须命中该模型 manifest 文件名
白名单——非法模型名 / 含路径分隔符 / 清单外文件名一律 404。
"""

import json
from aiohttp import web

from core.api.base_handler import BaseHandler
from core.api.base_handler import add_cors_headers
from core.wake_words import WAKE_WORDS, DEFAULT_WAKE_WORD, is_valid, manifest, model_dir, text_of

TAG = __name__


class WakeModelHandler(BaseHandler):
    """唤醒词清单与模型文件分发 handler。"""

    async def handle_list(self, request):
        """清单查询（AC-131）：移动端选词下拉数据源。"""
        data = {
            "wake_words": [
                {
                    "model": w["model"],
                    "text": w["text"],
                    "is_default": w["model"] == DEFAULT_WAKE_WORD,
                }
                for w in WAKE_WORDS
            ]
        }
        return self._json({"ok": True, "data": data})

    async def handle_manifest(self, request):
        """模型文件清单（AC-133）：固件下载前取 name/size/sha256 对账。"""
        model = request.match_info.get("model_name", "")
        files = manifest(model)
        if files is None:
            return self._json({"ok": False, "message": "unknown wake word"}, status=404)
        resp = self._json({"model": model, "files": files})
        return resp

    async def handle_file(self, request):
        """模型文件字节流（AC-133）：白名单双校验（model + filename）。"""
        model = request.match_info.get("model_name", "")
        filename = request.match_info.get("filename", "")
        # filename 白名单：必须命中该模型 manifest 文件名集合（防穿越/防任意读）
        names = {f["name"] for f in (manifest(model) or [])}
        if not is_valid(model) or not filename or filename not in names:
            return self._json({"ok": False, "message": "not found"}, status=404)
        path = model_dir(model) / filename
        if not path.is_file():
            return self._json({"ok": False, "message": "not found"}, status=404)
        resp = web.FileResponse(path, chunk_size=16 * 1024)
        resp.content_type = "application/octet-stream"
        add_cors_headers(resp)
        return resp

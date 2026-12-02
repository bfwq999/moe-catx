import asyncio
import json
from typing import Optional

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.utils.voiceprint_provider import (
    get_voiceprint_provider,
    register_voiceprint_provider,
)

TAG = __name__


class VoiceprintHandler(BaseHandler):
    """声纹运行时管理接口

    仅对本地模式（voiceprint.mode: local）生效，支持按客户端（device-id / client-id）
    隔离的说话人声纹注册、删除与列出。HTTP 模式（外部服务）不支持运行时管理，
    调用将返回明确提示。

    端点（前缀 /xiaozhi/voiceprint）：
      - POST /enroll           multipart: speaker_id + file（WAV 或 16k/16bit/mono PCM）
      - POST /delete           表单/JSON: speaker_id
      - DELETE /{speaker_id}
      - GET  /list             列出当前客户端已配置说话人及注册状态
    """

    def _resolve_provider(self, request):
        """按请求头定位客户端对应的声纹提供者（device-id 优先，回退 client-id）"""
        client_id = request.headers.get("device-id") or request.headers.get("client-id")
        if not client_id:
            return None, None
        return get_voiceprint_provider(client_id), client_id

    def _json(self, data: dict, status: int = 200) -> web.Response:
        resp = web.Response(
            text=json.dumps(data, ensure_ascii=False, separators=(",", ":")),
            content_type="application/json",
            status=status,
        )
        self._add_cors_headers(resp)
        return resp

    async def handle_enroll(self, request):
        """注册/更新说话人声纹（multipart 上传音频）"""
        try:
            provider, client_id = self._resolve_provider(request)
            if provider is None:
                return self._json(
                    {"success": False, "message": "缺少 device-id/client-id 请求头，无法确定客户端"},
                    status=400,
                )

            reader = await request.multipart()
            speaker_id = None
            audio_bytes = None
            while True:
                field = await reader.next()
                if field is None:
                    break
                if field.name == "speaker_id":
                    speaker_id = (await field.read()).decode("utf-8").strip()
                elif field.name == "file":
                    audio_bytes = await field.read()

            if not speaker_id:
                return self._json({"success": False, "message": "缺少 speaker_id 字段"}, status=400)
            if not audio_bytes:
                return self._json({"success": False, "message": "缺少音频文件（file 字段）"}, status=400)

            try:
                loop = asyncio.get_event_loop()
                ok = await loop.run_in_executor(
                    None, provider.enroll_speaker, speaker_id, audio_bytes
                )
            except NotImplementedError:
                return self._json(
                    {"success": False, "message": "当前声纹模式（http）不支持运行时注册，请使用 local 模式"},
                    status=400,
                )

            if ok:
                return self._json(
                    {"success": True, "message": f"已注册/更新说话人 {speaker_id}", "client_id": client_id}
                )
            return self._json(
                {"success": False, "message": "注册失败：speaker_id 不在配置中或音频无效"}, status=400
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"声纹注册失败: {e}")
            return self._json({"success": False, "message": f"声纹注册失败: {str(e)}"}, status=500)

    async def handle_delete(self, request):
        """删除说话人声纹（支持 DELETE /{speaker_id} 或 POST /delete 带 speaker_id）"""
        try:
            provider, client_id = self._resolve_provider(request)
            if provider is None:
                return self._json(
                    {"success": False, "message": "缺少 device-id/client-id 请求头，无法确定客户端"},
                    status=400,
                )

            speaker_id = request.match_info.get("speaker_id")
            if not speaker_id:
                try:
                    if request.content_type and "application/json" in request.content_type:
                        body = await request.json()
                        speaker_id = body.get("speaker_id")
                    else:
                        post = await request.post()
                        speaker_id = post.get("speaker_id")
                except Exception:
                    speaker_id = None

            if not speaker_id:
                return self._json({"success": False, "message": "缺少 speaker_id"}, status=400)

            try:
                loop = asyncio.get_event_loop()
                ok = await loop.run_in_executor(None, provider.delete_speaker, speaker_id)
            except NotImplementedError:
                return self._json(
                    {"success": False, "message": "当前声纹模式（http）不支持运行时删除，请使用 local 模式"},
                    status=400,
                )

            if ok:
                return self._json(
                    {"success": True, "message": f"已删除说话人 {speaker_id}", "client_id": client_id}
                )
            return self._json(
                {"success": False, "message": "删除失败：说话人未注册或不在配置中"}, status=400
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"声纹删除失败: {e}")
            return self._json({"success": False, "message": f"声纹删除失败: {str(e)}"}, status=500)

    async def handle_list(self, request):
        """列出当前客户端已配置的说话人及注册状态"""
        try:
            provider, client_id = self._resolve_provider(request)
            if provider is None:
                return self._json(
                    {"success": False, "message": "缺少 device-id/client-id 请求头，无法确定客户端"},
                    status=400,
                )
            speakers = provider.list_speakers()
            return self._json(
                {"success": True, "client_id": client_id, "speakers": speakers}
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"声纹列表查询失败: {e}")
            return self._json({"success": False, "message": f"声纹列表查询失败: {str(e)}"}, status=500)

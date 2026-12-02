import asyncio
import json
import os
from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.utils.util import get_vision_url
from core.providers.tools.device_mcp import call_mcp_tool

TAG = __name__

# 设备端 MCP 工具原始名（含点号，与 mcp_server.cc 中 AddUserOnlyTool 注册名一致）。
# 该工具属于 user_only，设备默认不会在 tools/list 中上报给大模型，但 tools/call 仍可执行。
# 因此调用时直接指定原始名，并跳过 has_tool 检查（见 handle_update 中的 skip_has_tool=True）。
MCP_EMOJI_TOOL = "self.assets.update_and_reload"


class EmojiHandler(BaseHandler):
    """表情包下发接口，通过 MCP 向所有已连接设备调用工具下发表情包更新地址"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.emoji_dir = os.path.join(os.getcwd(), "data", "emoji")
        # 仍保留 websocket_server 引用，用于获取已连接的设备连接及其 mcp_client
        self.ws_server = websocket_server
        # 设备绑定业务，用于解析当前用户及其默认设备
        self.device_service = DeviceService()

    def _current_user_id(self, request) -> int | None:
        """从 Authorization 头解析 JWT，返回当前用户 ID；失败返回 None。"""
        auth = request.headers.get("Authorization", "")
        if auth.startswith("Bearer "):
            token = auth[7:].strip()
        else:
            token = auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    def _make_response(self, data: dict, status: int = 200) -> web.Response:
        """统一构造 JSON 响应并附带 CORS 头。"""
        resp = web.Response(
            text=json.dumps(data, ensure_ascii=False, separators=(",", ":")),
            content_type="application/json",
            status=status,
        )
        self._add_cors_headers(resp)
        return resp

    def _get_emoji_base_url(self) -> str:
        """获取表情包服务的基础URL前缀"""
        vision_url = get_vision_url(self.config)
        return vision_url.replace("/mcp/vision/explain", "/xiaozhi/emoji/download")

    def _load_index(self) -> dict:
        """读取 data/emoji/index.json，失败返回空字典。"""
        index_path = os.path.join(self.emoji_dir, "index.json")
        if not os.path.isfile(index_path):
            return {}
        try:
            with open(index_path, "r", encoding="utf-8") as f:
                return json.load(f)
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"读取表情索引失败: {e}")
            return {}

    def _resolve_emoji_dir(self, emoji_id: str):
        """依据 index.json 定位表情包目录与 manifest。

        返回 (abs_dir, manifest, entry)：abs_dir 为该表情包目录绝对路径；
        manifest 为解析后的 manifest.json（不存在时为空字典）；
        entry 为 index.json 中对应的表情登记项（用于读取 cover 等字段）。
        未登记或目录不存在时返回 (None, None, None)。
        """
        for entry in self._load_index().get("emojis", []):
            if entry.get("id") != emoji_id:
                continue
            sub = entry.get("path") or emoji_id
            abs_dir = os.path.join(self.emoji_dir, sub)
            if not os.path.isdir(abs_dir):
                return None, None, None
            manifest_path = os.path.join(abs_dir, "manifest.json")
            manifest = {}
            if os.path.isfile(manifest_path):
                try:
                    with open(manifest_path, "r", encoding="utf-8") as f:
                        manifest = json.load(f)
                except Exception as e:
                    self.logger.bind(tag=TAG).warning(
                        f"读取表情清单 {manifest_path} 失败: {e}"
                    )
            return abs_dir, manifest, entry
        return None, None, None

    async def _resolve_default_emoji_id(self, request) -> str | None:
        """依据登录态解析当前用户默认设备当前使用的表情 id。

        用于 /list 将默认表情置顶。无登录态或解析失败时返回 None（不置顶）。
        """
        auth = request.headers.get("Authorization", "")
        token = auth[7:].strip() if auth.startswith("Bearer ") else auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            user_id = int(sub) if sub is not None else None
        except Exception:
            return None
        if not user_id:
            return None
        try:
            loop = asyncio.get_event_loop()
            devs = await loop.run_in_executor(
                None, self.device_service.list_devices, user_id, set()
            )
        except Exception:
            return None
        if not devs.get("success"):
            return None
        default_device = next(
            (d for d in devs.get("devices", []) if d.get("is_default")), None
        )
        if not default_device:
            return None
        return default_device.get("current_emoji_id") or None

    def _find_emoji_file(self, emoji_id):
        """校验表情包是否可下发。

        依据 index.json 定位表情包目录（见 _resolve_emoji_dir），目录存在即视为
        可下发，返回其绝对路径；否则返回 None。bin 文件与 manifest.json 由
        handle_download 按 bundle 映射逐个下发，这里只做存在性校验。
        """
        abs_dir, manifest, _ = self._resolve_emoji_dir(emoji_id)
        if abs_dir is None or not os.path.isdir(abs_dir):
            return None
        return abs_dir

    async def handle_update(self, request):
        """处理 GET 请求 - 仅向当前用户的默认设备下发表情包更新地址

        URL: /xiaozhi/emoji/update/{emoji_id}

        实现方式：
          1. 校验登录态（Authorization: Bearer <JWT>）。
          2. 查询当前用户绑定的设备：
             - 无任何设备 -> 返回 code=NO_DEVICE，提示用户先添加设备。
             - 有设备但未设置默认设备 -> 返回 code=NO_DEFAULT_DEVICE，提示用户设置默认设备。
          3. 找到默认设备对应的在线连接，调用设备端 MCP 工具
             self.assets.update_and_reload（参数 url=下载地址），由设备侧立即下载资源并热重载
             表情（emoji/icon/font），无需重启。默认设备未在线时返回 code=DEVICE_OFFLINE。
        """
        try:
            # 1. 校验登录态
            user_id = self._current_user_id(request)
            if not user_id:
                return self._make_response(
                    {
                        "success": False,
                        "code": "UNAUTHORIZED",
                        "message": "未登录或登录态已失效",
                    },
                    status=401,
                )

            emoji_id = request.match_info.get("emoji_id", "")
            if not emoji_id:
                return self._make_response(
                    {"success": False, "code": "BAD_REQUEST", "message": "缺少表情id"},
                    status=400,
                )

            # 查找匹配的表情包文件
            emoji_filename = self._find_emoji_file(emoji_id)
            if emoji_filename is None:
                return self._make_response(
                    {
                        "success": False,
                        "code": "NOT_FOUND",
                        "message": f"表情包 '{emoji_id}' 不存在",
                    },
                    status=404,
                )

            base_url = self._get_emoji_base_url()
            # 指向包内 manifest.json；设备端据此推导同目录下的各 bin 文件地址。
            download_url = f"{base_url}/{emoji_id}/manifest.json"

            # 2. 查询当前用户的设备与默认设备
            loop = asyncio.get_event_loop()
            devices_result = await loop.run_in_executor(
                None, self.device_service.list_devices, user_id, set()
            )
            user_devices = (
                devices_result.get("devices") or []
                if devices_result.get("success")
                else []
            )
            if len(user_devices) == 0:
                self.logger.bind(tag=TAG).info(
                    f"下发表情被拒绝: 用户 {user_id} 未绑定任何设备"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_DEVICE",
                        "message": "您还没有绑定任何设备，请先添加设备后再下发表情",
                    }
                )

            default_device = next(
                (d for d in user_devices if d.get("is_default")), None
            )
            if default_device is None:
                self.logger.bind(tag=TAG).info(
                    f"下发表情被拒绝: 用户 {user_id} 未设置默认设备"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_DEFAULT_DEVICE",
                        "message": "您尚未设置默认设备，请先设置默认设备后再下发表情",
                    }
                )

            default_id = default_device.get("device_id")
            default_name = default_device.get("device_name") or default_id

            # 3. 找到默认设备对应的在线连接
            if self.ws_server is None:
                self.logger.bind(tag=TAG).warning(
                    "未配置 WebSocket 服务器，无法获取设备连接"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_WS_SERVER",
                        "message": "未配置 WebSocket 服务器，无法获取设备连接",
                    },
                    status=500,
                )

            async with self.ws_server._connections_lock:
                connections = list(self.ws_server._connections)

            self.logger.bind(tag=TAG).info(
                f"[emoji诊断] ws_server实例id={id(self.ws_server)}, "
                f"当前连接数={len(connections)}, "
                f"设备列表={[getattr(c, 'device_id', None) for c in connections]}, "
                f"目标默认设备={default_id}"
            )

            target_conn = None
            for conn in connections:
                if getattr(conn, "device_id", None) == default_id:
                    target_conn = conn
                    break

            if target_conn is None:
                self.logger.bind(tag=TAG).info(
                    f"下发表情被拒绝: 默认设备 {default_id} 未在线"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "DEVICE_OFFLINE",
                        "message": f"默认设备「{default_name}」未在线，请确认设备已连接后再下发",
                    }
                )

            # 4. 仅向默认设备调用 MCP 表情更新工具
            mcp_client = getattr(target_conn, "mcp_client", None)
            if mcp_client is None:
                return self._make_response(
                    {
                        "success": False,
                        "code": "DEVICE_NOT_SUPPORTED",
                        "message": f"默认设备「{default_name}」暂不支持表情下发（未启用 MCP）",
                    }
                )
            if not await mcp_client.is_ready():
                return self._make_response(
                    {
                        "success": False,
                        "code": "DEVICE_NOT_READY",
                        "message": f"默认设备「{default_name}」尚未就绪，请稍候重试",
                    }
                )

            try:
                await call_mcp_tool(
                    target_conn,
                    mcp_client,
                    MCP_EMOJI_TOOL,
                    {"url": download_url},
                    skip_has_tool=True,
                )
                self.logger.bind(tag=TAG).info(
                    f"已通过 MCP 向默认设备 {default_id} 下发表情包更新: "
                    f"emoji_id={emoji_id}, url={download_url}"
                )
                # 同步记录该默认设备当前使用的表情 id，便于前端标记/置顶默认表情
                try:
                    await loop.run_in_executor(
                        None,
                        self.device_service.set_current_emoji,
                        user_id,
                        default_id,
                        emoji_id,
                    )
                except Exception as e:
                    self.logger.bind(tag=TAG).warning(
                        f"记录设备当前表情失败（不影响下发）: {e}"
                    )
                return self._make_response(
                    {
                        "success": True,
                        "code": "OK",
                        "message": f"已向默认设备「{default_name}」下发表情包更新",
                        "success_count": 1,
                        "skip_count": 0,
                        "fail_count": 0,
                    }
                )
            except Exception as e:
                err = str(e)
                # 设备不支持该工具（未注册 / Unknown tool）时归为不支持
                if "不存在" in err or "Unknown tool" in err:
                    self.logger.bind(tag=TAG).warning(
                        f"默认设备 {default_id} 未注册工具 {MCP_EMOJI_TOOL}: {err}"
                    )
                    return self._make_response(
                        {
                            "success": False,
                            "code": "DEVICE_NOT_SUPPORTED",
                            "message": f"默认设备「{default_name}」未注册表情下发工具",
                        }
                    )
                self.logger.bind(tag=TAG).warning(
                    f"通过 MCP 调用默认设备表情更新工具失败: {err}"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "PUSH_FAILED",
                        "message": f"向默认设备「{default_name}」下发失败: {err}",
                    }
                )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"下发表情包更新失败: {e}")
            return self._make_response(
                {
                    "success": False,
                    "code": "ERROR",
                    "message": f"下发表情包失败: {str(e)}",
                },
                status=500,
            )

    async def handle_list(self, request):
        """表情清单接口：列出 data/emoji/index.json 中登记的表情包

        URL: GET /xiaozhi/emoji/list

        读取 data/emoji/index.json 的 emojis 数组，每项包含：
            id       表情id（与下载/更新接口一致）
            name     表情名称（来自 index.json）
            path     资源目录（来自 index.json）
            cover    封面图（相对包目录的路径，如 images/Happy.gif；
                     已去掉 index.json 中可能带有的资源目录前缀，便于前端
                     拼接 /xiaozhi/emoji/asset/{id}/{cover} 直接访问）
            url      下载地址（/xiaozhi/emoji/download/{id}）
        """
        try:
            index_path = os.path.join(self.emoji_dir, "index.json")
            if not os.path.isfile(index_path):
                self.logger.bind(tag=TAG).warning(
                    f"表情索引文件不存在: {index_path}"
                )
                items = []
            else:
                try:
                    with open(index_path, "r", encoding="utf-8") as f:
                        index_data = json.load(f)
                except Exception as e:
                    self.logger.bind(tag=TAG).error(f"读取表情索引失败: {e}")
                    index_data = {}
                base_url = self._get_emoji_base_url()
                items = []
                for entry in index_data.get("emojis", []):
                    emoji_id = entry.get("id")
                    if not emoji_id:
                        continue
                    # cover 可能带资源目录前缀（如 default/images/Happy.gif），
                    # 而 /asset 接口按 emoji_id 定位包目录，故去掉前缀只保留包内相对路径
                    cover_rel = entry.get("cover", "")
                    pkg_path = entry.get("path", "")
                    if pkg_path and cover_rel.startswith(pkg_path + "/"):
                        cover_rel = cover_rel[len(pkg_path) + 1:]
                    items.append(
                        {
                            "id": emoji_id,
                            "name": entry.get("name", ""),
                            "path": entry.get("path", ""),
                            "cover": cover_rel,
                            "url": f"{base_url}/{emoji_id}",
                            "is_default": False,
                        }
                    )

                # 若带登录态，定位该用户默认设备当前使用的表情，将其置顶并标记
                default_emoji_id = await self._resolve_default_emoji_id(request)
                if default_emoji_id:
                    for it in items:
                        if it["id"] == default_emoji_id:
                            it["is_default"] = True
                    # 默认表情排到最前，其余保持原顺序
                    items.sort(key=lambda x: (not x["is_default"],))

            return_json = {
                "success": True,
                "count": len(items),
                "data": items,
            }
            response = web.Response(
                text=json.dumps(
                    return_json, ensure_ascii=False, separators=(",", ":")
                ),
                content_type="application/json",
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"获取表情清单失败: {e}")
            return_json = {
                "success": False,
                "message": f"获取表情清单失败: {str(e)}",
            }
            response = web.Response(
                text=json.dumps(return_json, ensure_ascii=False),
                content_type="application/json",
                status=500,
            )
        finally:
            self._add_cors_headers(response)
            return response

    async def handle_download(self, request):
        """下载表情包接口。

        URL 两种形态：
          - /xiaozhi/emoji/download/{emoji_id}
                返回该表情包的 manifest.json（设备端据此解析 bundle 映射）。
          - /xiaozhi/emoji/download/{emoji_id}/{filename}
                返回包内具体文件，如 font.bin / icons.bin / emotes.bin / model.bin。
        设备端按 manifest 的 bundle 映射逐个请求对应的 bin 文件。
        """
        try:
            emoji_id = request.match_info.get("emoji_id", "")
            filename = request.match_info.get("filename", "")
            if not emoji_id:
                raise web.HTTPBadRequest(text="emoji_id required")

            abs_dir, manifest, _ = self._resolve_emoji_dir(emoji_id)
            if abs_dir is None:
                raise web.HTTPNotFound(text=f"emoji '{emoji_id}' not found")

            if not filename:
                # 无 filename 段：下发 manifest.json
                manifest_path = os.path.join(abs_dir, "manifest.json")
                if not os.path.isfile(manifest_path):
                    raise web.HTTPNotFound(text="manifest not found")
                resp = web.FileResponse(path=manifest_path)
            else:
                # 有 filename 段：下发具体 bin 文件（防穿越，仅允许包目录内文件）
                fname = os.path.basename(filename)
                target = os.path.normpath(os.path.join(abs_dir, fname))
                if target != abs_dir and not target.startswith(abs_dir + os.sep):
                    raise web.HTTPForbidden(text="forbidden")
                if not os.path.isfile(target):
                    raise web.HTTPNotFound(text="file not found")
                resp = web.FileResponse(path=target)
        except web.HTTPError as e:
            resp = e
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"表情包下载异常: {e}")
            resp = web.Response(text="download error", status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

    async def handle_asset(self, request):
        """表情包资源文件接口：直接读取包目录内 manifest 登记的图片等静态资源。

        URL: /xiaozhi/emoji/asset/{emoji_id}/{rel_path}

        仅允许访问 index.json 登记、且存在 manifest 的包目录内的文件，
        并对 rel_path 做防穿越校验，用于前端展示 preview 返回的图片 URL。
        """
        try:
            emoji_id = request.match_info.get("emoji_id", "")
            rel_path = request.match_info.get("rel_path", "")
            if not emoji_id or not rel_path:
                raise web.HTTPBadRequest(text="emoji_id and rel_path required")

            abs_dir, _, _ = self._resolve_emoji_dir(emoji_id)
            if abs_dir is None:
                raise web.HTTPNotFound(text=f"emoji '{emoji_id}' not found")

            # 防路径穿越：归一化后必须仍位于包目录内
            target = os.path.normpath(os.path.join(abs_dir, rel_path))
            if target != abs_dir and not target.startswith(abs_dir + os.sep):
                raise web.HTTPForbidden(text="forbidden")

            if not os.path.isfile(target):
                raise web.HTTPNotFound(text="file not found")

            resp = web.FileResponse(path=target)
        except web.HTTPError as e:
            resp = e
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"表情资源访问异常: {e}")
            resp = web.Response(text="asset error", status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

    async def handle_preview(self, request):
        """表情包预览接口：直接读取 manifest.json 的 images 列表返回可渲染图片。

        URL: GET /xiaozhi/emoji/preview/{emoji_id}

        不再解析/解压 bin 容器，而是依据 index.json 定位包目录，读取该目录下的
        manifest.json，将其 images 数组（每项含 name 与相对 path）转换为带可访问
        URL 的图片列表，供前端直接展示 GIF/PNG 等图片（图片经 /xiaozhi/emoji/asset
        接口提供）。用于前端“预览表情”按钮。
        """
        try:
            emoji_id = request.match_info.get("emoji_id", "")
            if not emoji_id:
                return_json = {"success": False, "message": "缺少表情id"}
                response = web.Response(
                    text=json.dumps(return_json, ensure_ascii=False),
                    content_type="application/json",
                    status=400,
                )
                self._add_cors_headers(response)
                return response

            abs_dir, manifest, entry = self._resolve_emoji_dir(emoji_id)
            if abs_dir is None:
                return_json = {"success": False, "message": f"表情包 '{emoji_id}' 不存在"}
                response = web.Response(
                    text=json.dumps(return_json, ensure_ascii=False),
                    content_type="application/json",
                    status=404,
                )
                self._add_cors_headers(response)
                return response

            # 资源访问基础路径：/xiaozhi/emoji/asset/{emoji_id}
            asset_base = self._get_emoji_base_url().replace("/download", "/asset")
            asset_base = f"{asset_base}/{emoji_id}"

            images = []
            for img in manifest.get("images", []):
                rel = img.get("path", "")
                if not rel:
                    continue
                images.append(
                    {
                        "name": img.get("name", ""),
                        "path": rel,
                        "url": f"{asset_base}/{rel}",
                    }
                )

            # 封面优先取 manifest，回退到 index.json 登记项
            cover = manifest.get("cover") or (entry or {}).get("cover")
            result = {
                "success": True,
                "id": emoji_id,
                "name": manifest.get("name")
                or (entry or {}).get("name", ""),
                "description": manifest.get("description", ""),
                "cover": f"{asset_base}/{cover}" if cover else "",
                "images": images,
            }
            response = web.Response(
                text=json.dumps(result, ensure_ascii=False, separators=(",", ":")),
                content_type="application/json",
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"表情包预览失败: {e}")
            return_json = {"success": False, "message": f"预览失败: {str(e)}"}
            response = web.Response(
                text=json.dumps(return_json, ensure_ascii=False),
                content_type="application/json",
                status=500,
            )
        finally:
            self._add_cors_headers(response)
            return response

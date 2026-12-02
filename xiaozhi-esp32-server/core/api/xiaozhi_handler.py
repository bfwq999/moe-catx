import asyncio
import json
import os

from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.database import get_session
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.user.models import UserTheme
from core.utils.textUtils import send_emote, send_xiaozhi
from core.utils.util import get_vision_url

TAG = __name__


def load_theme_entries(xiaozhi_dir: str) -> list:
    """读取主题索引的登记项；缺失/损坏时返回空列表（不抛异常、不 500）。

    模块级单点：清单/下发/asset 与 WS 进度受理共用同一份索引口径。
    """
    path = os.path.join(xiaozhi_dir, "index.json")
    if not os.path.isfile(path):
        return []
    try:
        with open(path, "r", encoding="utf-8") as f:
            data = json.load(f)
    except Exception:
        return []
    entries = data.get("themes") if isinstance(data, dict) else None
    if not isinstance(entries, list):
        return []
    return [e for e in entries if isinstance(e, dict) and e.get("id")]


def find_theme_entry(entries: list, theme_id: str):
    for entry in entries:
        if entry.get("id") == theme_id:
            return entry
    return None


def theme_file_path(xiaozhi_dir: str, entry: dict):
    """登记项对应的资源文件绝对路径（文件不在 → None）。"""
    fname = os.path.basename(entry.get("file", "") or "")
    if not fname:
        return None
    target = os.path.normpath(os.path.join(xiaozhi_dir, fname))
    if not target.startswith(xiaozhi_dir + os.sep):
        return None
    return target if os.path.isfile(target) else None


def allowed_asset_paths(entry: dict) -> set:
    """本主题登记项允许经 asset 路由读取的相对路径集合（只认登记项）。

    F-13：登记封面 cover；F-16（20261106_dh-expr-pack-ui）：索引 expressions[].icon
    登记的表情预览图（打包工具链生成、随主题部署、不进设备 bin）。
    """
    allowed = set()
    cover = entry.get("cover") or ""
    if cover:
        allowed.add(cover)
    expressions = entry.get("expressions")
    if isinstance(expressions, list):
        for item in expressions:
            if isinstance(item, dict):
                icon = item.get("icon") or ""
                if icon:
                    allowed.add(icon)
    return allowed


def normalize_expressions(entry: dict, asset_base_url: str = "") -> list:
    """索引登记的 expressions 规范化为 [{id,name,icon,icon_url}]（CHK-3 定案口径）。

    icon 为相对主题仓库根目录的登记路径（数据契约，AC-94）；icon_url 为按 §1.7
    asset 路由拼好的绝对地址（移动端 <Image> 直接可用，与 cover/cover_url 同款约定）。
    """
    expressions = entry.get("expressions")
    if not isinstance(expressions, list):
        return []
    out = []
    for item in expressions:
        if not isinstance(item, dict):
            continue
        expr_id = str(item.get("id", "") or "")
        if not expr_id:
            continue
        icon = str(item.get("icon") or "")
        icon_url = f"{asset_base_url}/{entry.get('id', '')}/{icon}" if icon and asset_base_url else ""
        out.append(
            {
                "id": expr_id,
                "name": str(item.get("name") or expr_id),
                "icon": icon,
                "icon_url": icon_url,
            }
        )
    return out


class XiaozhiThemeHandler(BaseHandler):
    """数字人主题仓库：下载 + 清单 + 预览/封面 + 用户端切换（specs/digital-human F-13/F-16）。

    对外接口：
      GET /xiaozhi/xiaozhi/download/{filename}        下载主题包（既有契约，未变）
      GET /xiaozhi/xiaozhi/list                       按索引登记项返回清单（统一响应体）
      GET /xiaozhi/xiaozhi/asset/{theme_id}/{rel_path} 读取登记封面/表情预览图
      GET /xiaozhi/xiaozhi/update/{theme_id}          向默认设备下发主题更新（Bearer）

    主题仓库由工具链部署：`data/xiaozhi/index.json` 登记可下发主题
    （id/name/file/cover/expressions/status/member_only），资源文件平铺在 data/xiaozhi/
    下，封面在 covers/ 下、表情预览图在 previews/ 下。清单与 asset **只认索引登记项**。
    响应包络：`20261106_dh-expr-pack-ui` 起为统一响应体 `{ok, code?, message?, data?}`
    （moecat-app server 份 §2.3 归属需求纳入义务，SP-CHA-28）。
    """

    INDEX_NAME = "index.json"

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        self.xiaozhi_dir = os.path.join(os.getcwd(), "data", "xiaozhi")
        self.ws_server = websocket_server
        self.device_service = DeviceService()

    # ───────────────────────── 索引 ─────────────────────────
    def _load_entries(self) -> list:
        return load_theme_entries(self.xiaozhi_dir)

    def _find_entry(self, theme_id: str):
        return find_theme_entry(self._load_entries(), theme_id)

    def _theme_file_path(self, entry: dict):
        return theme_file_path(self.xiaozhi_dir, entry)

    def _download_base_url(self) -> str:
        return get_vision_url(self.config).replace(
            "/mcp/vision/explain", "/xiaozhi/xiaozhi/download"
        )

    def _asset_base_url(self) -> str:
        return get_vision_url(self.config).replace(
            "/mcp/vision/explain", "/xiaozhi/xiaozhi/asset"
        )

    # ───────────────────────── 工具 ─────────────────────────
    def _make_response(self, data: dict, status: int = 200) -> web.Response:
        resp = web.Response(
            text=json.dumps(data, ensure_ascii=False, separators=(",", ":")),
            content_type="application/json",
            status=status,
        )
        self._add_cors_headers(resp)
        return resp

    def _fail(self, code: str, message: str, status: int = 200) -> web.Response:
        """统一失败响应体 {ok:false, code, message}（码表单源见 moecat-app server 份 §4.1）。"""
        return self._make_response({"ok": False, "code": code, "message": message}, status)

    def _current_user_id(self, request):
        """从 Authorization 头解析登录用户 ID；失败返回 None。"""
        auth = request.headers.get("Authorization", "")
        token = auth[7:].strip() if auth.startswith("Bearer ") else auth.strip()
        if not token:
            return None
        try:
            payload = decode_token(token, self.config)
            sub = payload.get("sub")
            return int(sub) if sub is not None else None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析用户令牌失败: {e}")
            return None

    def _sync_get_user_theme(self, user_id: int):
        """读该用户的当前应用主题行（无行返回 None；失败仅告警，读侧降级为无记录）。"""
        try:
            with get_session() as session:
                row = session.query(UserTheme).filter(UserTheme.user_id == user_id).one_or_none()
                if row is None:
                    return None
                # 脱离会话前取值，避免 detached 访问
                return {"theme_id": row.theme_id, "download_progress": row.download_progress}
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"读取用户当前主题失败: {e}")
            return None

    def _sync_upsert_user_theme(self, user_id: int, theme_id: str) -> None:
        """应用成功写库（UPSERT，重复应用覆盖更新，AC-92）；失败仅告警不影响返回值。"""
        try:
            with get_session() as session:
                row = session.query(UserTheme).filter(UserTheme.user_id == user_id).one_or_none()
                if row is None:
                    session.add(UserTheme(user_id=user_id, theme_id=theme_id))
                else:
                    row.theme_id = theme_id
                    # 新一次应用：进度随新下载重新计（旧进度清空）
                    row.download_progress = None
                session.commit()
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"写入用户当前主题失败: {e}")

    # ───────────────────────── 路由处理 ─────────────────────────
    async def handle_download(self, request):
        """下载数字人主题包：/xiaozhi/xiaozhi/download/{filename}"""
        try:
            filename = request.match_info.get("filename", "")
            if not filename:
                raise web.HTTPBadRequest(text="filename required")
            # 防路径穿越：仅取 basename（丢掉任何目录段），并限定后缀白名单。
            fname = os.path.basename(filename)
            if fname != filename or not fname.endswith((".bin", ".dhpack")):
                raise web.HTTPBadRequest(text="invalid filename")
            target = os.path.normpath(os.path.join(self.xiaozhi_dir, fname))
            if not target.startswith(self.xiaozhi_dir + os.sep):
                raise web.HTTPForbidden(text="path traversal denied")
            if not os.path.isfile(target):
                raise web.HTTPNotFound(text=f"theme '{fname}' not found")
            return web.FileResponse(path=target)
        except web.HTTPException:
            raise
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"下载主题包失败: {e}")
            return self._make_response({"ok": False, "code": "SERVER_ERROR", "message": str(e)}, status=500)

    async def handle_list(self, request):
        """数字人主题清单：/xiaozhi/xiaozhi/list

        返回索引登记项（统一响应体 `{ok:true, data:[清单项]}`，SP-CHA-28）；索引缺失或
        不可解析时返回空清单（HTTP 200），不报错、不泄露目录里的其它文件。
        带登录态时：该用户当前应用主题（t_user_theme）置顶并 `is_default=true`，
        并回显其 `download_progress`（无进行中的下载为 null，AC-92/AC-93）。
        """
        try:
            base_url = self._download_base_url()
            user_id = self._current_user_id(request)
            user_theme = self._sync_get_user_theme(user_id) if user_id else None
            default_theme_id = user_theme["theme_id"] if user_theme else None

            items = []
            for entry in self._load_entries():
                theme_id = entry.get("id")
                if self._theme_file_path(entry) is None:
                    continue  # 登记了但文件缺失：不出现在清单里
                cover = entry.get("cover", "") or ""
                asset_url = ""
                if cover:
                    asset_url = f"{self._asset_base_url()}/{theme_id}/{cover}"
                progress = None
                is_default = False
                if user_theme is not None and theme_id == default_theme_id:
                    is_default = True
                    progress = user_theme.get("download_progress")
                items.append(
                    {
                        "id": theme_id,
                        "name": entry.get("name", "") or theme_id,
                        "cover": cover,
                        "cover_url": asset_url,
                        "url": f"{base_url}/{os.path.basename(entry.get('file', '') or '')}",
                        "is_default": is_default,
                        "expressions": normalize_expressions(entry, self._asset_base_url()),
                        "status": entry.get("status") or "free",
                        "member_only": bool(entry.get("member_only", False)),
                        "download_progress": progress,
                    }
                )
            # 当前应用主题置顶（其余保持索引登记顺序）
            if default_theme_id:
                items.sort(key=lambda it: 0 if it["id"] == default_theme_id else 1)
            return self._make_response({"ok": True, "data": items})
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"列出数字人主题失败: {e}")
            return self._fail("SERVER_ERROR", f"获取数字人主题清单失败: {e}", status=500)

    async def handle_asset(self, request):
        """数字人主题封面/表情预览图：/xiaozhi/xiaozhi/asset/{theme_id}/{rel_path}

        只允许读取该主题**索引登记**的相对路径（封面 cover + expressions[].icon 表情
        预览图，F-16/AC-94），且不得越出主题仓库根目录；未登记路径不可读。
        """
        resp = None
        try:
            theme_id = request.match_info.get("theme_id", "")
            rel_path = request.match_info.get("rel_path", "")
            if not theme_id or not rel_path:
                raise web.HTTPBadRequest(text="theme_id and rel_path required")

            entry = self._find_entry(theme_id)
            if entry is None:
                raise web.HTTPNotFound(text=f"theme '{theme_id}' not found")

            # 先做穿越判定（越界即拒绝），再比对是否为本主题登记的路径
            target = os.path.normpath(os.path.join(self.xiaozhi_dir, rel_path))
            if target != self.xiaozhi_dir and not target.startswith(
                self.xiaozhi_dir + os.sep
            ):
                raise web.HTTPForbidden(text="path traversal denied")
            if rel_path not in allowed_asset_paths(entry):
                raise web.HTTPNotFound(text="file not found")
            if not os.path.isfile(target):
                raise web.HTTPNotFound(text="file not found")
            resp = web.FileResponse(path=target)
        except web.HTTPException as e:
            resp = e
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"读取数字人主题资源失败: {e}")
            resp = self._make_response({"ok": False, "code": "SERVER_ERROR", "message": str(e)}, status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

    async def handle_update(self, request):
        """向当前用户默认设备下发数字人主题更新：/xiaozhi/xiaozhi/update/{theme_id}

        沿用既有下行消息通道（send_xiaozhi），设备侧解析与更新闭环零改动。
        成功（下发完成）后写 `t_user_theme` 当前应用主题记录（AC-92，20261106 起持久化）。
        """
        try:
            user_id = self._current_user_id(request)
            if not user_id:
                return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)

            theme_id = request.match_info.get("theme_id", "")
            if not theme_id:
                return self._fail("INVALID_PARAM", "缺少主题id", status=400)

            entry = self._find_entry(theme_id)
            if entry is None or self._theme_file_path(entry) is None:
                return self._fail("NOT_FOUND", f"数字人主题 '{theme_id}' 不存在", status=404)

            download_url = (
                f"{self._download_base_url()}/{os.path.basename(entry['file'])}"
            )

            loop = asyncio.get_event_loop()
            devices_result = await loop.run_in_executor(
                None, self.device_service.list_devices, user_id, set()
            )
            user_devices = (
                devices_result.get("devices") or []
                if devices_result.get("success")
                else []
            )
            if not user_devices:
                return self._fail("NO_DEVICE", "您还没有绑定任何设备，请先添加设备后再切换主题")
            default_device = next(
                (d for d in user_devices if d.get("is_default")), None
            )
            if default_device is None:
                return self._fail("NO_DEFAULT_DEVICE", "您尚未设置默认设备，请先设置默认设备后再切换主题")

            default_id = default_device.get("device_id")
            default_name = default_device.get("device_name") or default_id

            if self.ws_server is None:
                return self._fail("SERVER_ERROR", "未配置 WebSocket 服务器，无法获取设备连接", status=500)
            # 连接选择走共用加固助手（最新连接优先，规避同 device_id 陈旧半死连接）
            target_conn = await self.select_device_connection(self.ws_server, default_id)
            if target_conn is None:
                return self._fail("DEVICE_OFFLINE", f"默认设备「{default_name}」未在线，请确认设备已连接后再切换")

            try:
                await send_xiaozhi(target_conn, download_url)
            except Exception as e:
                # send_xiaozhi 内部已吞异常；此处兜底防止任何异常穿透
                self.logger.bind(tag=TAG).warning(
                    f"向默认设备 {default_id} 下发数字人主题失败: {e}"
                )
                return self._fail("PUSH_FAILED", f"向默认设备「{default_name}」下发失败: {e}")

            # 下发成功 → 持久化该用户当前应用主题（AC-92；下发失败不写库）
            await asyncio.to_thread(self._sync_upsert_user_theme, user_id, theme_id)

            self.logger.bind(tag=TAG).info(
                f"已向默认设备 {default_id} 下发数字人主题: "
                f"theme_id={theme_id}, url={download_url}"
            )
            return self._make_response(
                {
                    "ok": True,
                    "data": {"theme_id": theme_id},
                    "message": f"已向默认设备「{default_name}」下发数字人主题",
                }
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"切换数字人主题失败: {e}")
            return self._fail("SERVER_ERROR", f"切换数字人主题失败: {e}", status=500)

    async def _resolve_default_conn_async(self, user_id: int):
        """异步版设备解析：返回 (conn, fail_code, fail_message)。"""
        loop = asyncio.get_event_loop()
        devices_result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, set()
        )
        user_devices = (
            devices_result.get("devices") or []
            if devices_result.get("success")
            else []
        )
        if not user_devices:
            return None, "NO_DEVICE", "您还没有绑定任何设备，请先添加设备后再试"
        default_device = next((d for d in user_devices if d.get("is_default")), None)
        if default_device is None:
            return None, "NO_DEFAULT_DEVICE", "您尚未设置默认设备，请先设置默认设备后再试"
        default_id = default_device.get("device_id")
        default_name = default_device.get("device_name") or default_id
        if self.ws_server is None:
            return None, "SERVER_ERROR", "未配置 WebSocket 服务器，无法获取设备连接"
        # 连接选择走共用加固助手（最新连接优先，规避同 device_id 陈旧半死连接）
        target_conn = await self.select_device_connection(self.ws_server, default_id)
        if target_conn is None:
            return None, "DEVICE_OFFLINE", f"默认设备「{default_name}」未在线，请确认设备已连接后再试"
        return target_conn, None, None

    async def handle_preview(self, request):
        """试看单表情：/xiaozhi/xiaozhi/preview/{theme_id}/{expr_id}

        经既有 emote 下发（send_emote，server-api §1.2）让设备按表情名播放（PlayByName）：
        不切换主题包、不写 t_user_theme、不持久化（AC-88）。
        """
        try:
            user_id = self._current_user_id(request)
            if not user_id:
                return self._fail("UNAUTHORIZED", "未登录或登录态已失效", status=401)

            theme_id = request.match_info.get("theme_id", "")
            expr_id = request.match_info.get("expr_id", "")
            if not theme_id or not expr_id:
                return self._fail("INVALID_PARAM", "缺少主题id或表情id", status=400)

            entry = self._find_entry(theme_id)
            expressions = normalize_expressions(entry) if entry else []
            if entry is None or not any(e["id"] == expr_id for e in expressions):
                return self._fail(
                    "NOT_FOUND", f"数字人主题 '{theme_id}' 或表情 '{expr_id}' 不存在", status=404
                )

            conn, fail_code, fail_message = await self._resolve_default_conn_async(user_id)
            if conn is None:
                return self._fail(fail_code, fail_message)

            try:
                await send_emote(conn, expr_id)
            except Exception as e:
                self.logger.bind(tag=TAG).warning(
                    f"试看单表情下发失败: theme={theme_id}, expr={expr_id}: {e}"
                )
                return self._fail("PUSH_FAILED", f"试看表情下发失败: {e}")

            self.logger.bind(tag=TAG).info(
                f"试看单表情已下发: theme_id={theme_id}, expr_id={expr_id}"
            )
            return self._make_response(
                {"ok": True, "data": {"theme_id": theme_id, "expr_id": expr_id}}
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"试看单表情失败: {e}")
            return self._fail("SERVER_ERROR", f"试看单表情失败: {e}", status=500)

    async def handle_options(self, request):
        """跨域预检"""
        response = web.Response(status=204)
        self._add_cors_headers(response)
        return response

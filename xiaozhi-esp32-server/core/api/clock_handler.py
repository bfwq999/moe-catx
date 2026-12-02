import asyncio
import datetime
import json
import os
from aiohttp import web

from core.api.base_handler import BaseHandler
from core.user.database import get_session
from core.user.device import DeviceService
from core.user.jwt_util import decode_token
from core.user.models import (
    ClockTheme,
    Device,
)
from core.utils.clock_package import resolve_today_theme, resolve_today_theme_idx
from core.utils.util import get_vision_url
from core.providers.tools.device_mcp import call_mcp_tool
from core.api.clock_task_store import (
    create_task,
    update_progress,
    finish_task,
    get_task,
)

TAG = __name__

# 设备端 MCP 工具原始名（含点号，与 mcp_server.cc 中 AddUserOnlyTool 注册名一致）。
# 该工具属于 user_only，设备默认不会在 tools/list 中上报给大模型，但 tools/call 仍可执行。
# 因此调用时直接指定原始名，并跳过 has_tool 检查（见 handle_update 中的 skip_has_tool=True）。
MCP_CLOCK_TOOL = "self.clock.update_and_reload"
# 表盘配置直调工具（20261126_clock-device-config）：设备端为配置唯一真源，
# 服务端仅做透传（GET 读 / POST 写）；user_only 同口径 skip_has_tool=True。
MCP_CLOCK_GET_CONFIG_TOOL = "self.clock.get_config"
MCP_CLOCK_SET_CONFIG_TOOL = "self.clock.set_config"
# 配置直调超时（秒）：读/写都是轻量 NVS 操作，远小于下载链路的 90s 看门狗。
MCP_CONFIG_CALL_TIMEOUT_SECONDS = 10

# 设备下载看门狗（秒）：MCP 工具受理成功 ≠ 下载成功，任务终态由设备
# notifications/clock-download-progress（status=success/failed）落定；设备端 HTTP
# 读超时为 60s（kTimeoutMs），整链路放宽到 90s。超时仍停在 pending/downloading
# ⇒ 判失败，防止移动端无限轮询。
CLOCK_DOWNLOAD_TIMEOUT_SECONDS = 90


def _theme_container_url(base_url: str, ident: str) -> str:
    """时钟主题**容器**下载地址（唯一构造点，data-model.md §5.5.1）。

    指向下载路由的**无 `filename` 形态**——设备侧（embedded2 `ClockUpdater`）下载的就是
    单个 CLKP 容器，不解析包内 manifest（§5.7）。本函数**不得**拼 `/manifest.json`：
    旧实现的下发侧与 `handle_download` 无 `filename` 分支口径不一致（给的是 JSON），
    导致设备必判「整包校验失败」（20261102_clock-download-clkp）。
    """
    return f"{base_url}/{ident}"


class ClockHandler(BaseHandler):
    """时钟主题下发接口，通过 MCP 向所有已连接设备调用工具下发时钟主题更新地址"""

    def __init__(self, config: dict, websocket_server=None):
        super().__init__(config)
        # 资源基址与主题目录：抽成属性供用例重定向（不落真实工程目录）
        self.data_dir = os.path.join(os.getcwd(), "data")
        self.clock_dir = os.path.join(self.data_dir, "clock")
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

    def _get_clock_base_url(self) -> str:
        """获取时钟主题服务的基础URL前缀"""
        vision_url = get_vision_url(self.config)
        return vision_url.replace("/mcp/vision/explain", "/xiaozhi/clock/download")

    def _load_index(self) -> dict:
        """读取 data/clock/index.json，失败返回空字典。"""
        index_path = os.path.join(self.clock_dir, "index.json")
        if not os.path.isfile(index_path):
            return {}
        try:
            with open(index_path, "r", encoding="utf-8") as f:
                return json.load(f)
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"读取时钟索引失败: {e}")
            return {}

    def _resolve_clock_dir(self, clock_id: str):
        """依据 index.json 定位时钟主题目录与 manifest。

        返回 (abs_dir, manifest, entry)：abs_dir 为该时钟主题目录绝对路径；
        manifest 为解析后的 manifest.json（不存在时为空字典）；
        entry 为 index.json 中对应的时钟登记项（用于读取 cover 等字段）。
        未登记或目录不存在时返回 (None, None, None)。
        """
        for entry in self._load_index().get("clocks", []):
            if entry.get("id") != clock_id:
                continue
            sub = entry.get("path") or clock_id
            abs_dir = os.path.join(self.clock_dir, sub)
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
                        f"读取时钟清单 {manifest_path} 失败: {e}"
                    )
            return abs_dir, manifest, entry
        return None, None, None

    def _locate_container_by_theme(self, theme_id: str):
        """库表口径定位容器绝对路径（`t_clock_themes.bin_path`，运行时事实源）。

        返回 `(located, abs_path)`：`located=True` 表示库表已有该主题行即**定位完成**，
        即便文件缺失也不得再退文件口径（data-model.md §5.5.1 规则 3）——避免
        「库里指错 → 悄悄下发另一个文件」。库不可用/无行 → `(False, None)`。
        """
        if not theme_id:
            return False, None
        try:
            with get_session() as session:
                theme = session.get(ClockTheme, theme_id)
                if theme is None or not theme.bin_path:
                    return False, None
                return True, os.path.join(self.data_dir, theme.bin_path)
        except Exception as e:
            self.logger.bind(tag=TAG).warning(
                f"按主题 '{theme_id}' 读库表容器失败（转文件口径）: {e}"
            )
            return False, None

    def _locate_container_by_index(self, clock_id: str):
        """回退文件口径：`index.json` 定位主题目录 + 该目录 `manifest.json` 的 `bg.path`
        （缺省 `clock.bin`），保持既有（库内无包）部署可用（§5.5.1 定位顺序 3）。"""
        abs_dir, manifest, _ = self._resolve_clock_dir(clock_id)
        if abs_dir is None:
            return None
        fname = ((manifest or {}).get("bg") or {}).get("path") or "clock.bin"
        target = os.path.join(abs_dir, os.path.basename(fname))
        return target if os.path.isfile(target) else None

    def _resolve_container_path(self, clock_id: str):
        """无 `filename` 段下载路由的容器定位（20261108 裁定：索引文件真源，data-model.md §5.5.1）。

        ① 把 `clock_id` 当**主题 id** 按 index.json 定位容器目录 + `bg.path`；
        ② 当**包 id** 时按 §5.6 解析今日主题，再走①；
        定位不到或容器文件不存在 → None（调用方给 404，**绝不回退返 manifest**）。
        """
        abs_dir, manifest, _ = self._resolve_clock_dir(clock_id)
        if abs_dir:
            fname = ((manifest or {}).get("bg") or {}).get("path") or "clock.bin"
            target = os.path.join(abs_dir, os.path.basename(fname))
            if os.path.isfile(target):
                return target
            self.logger.bind(tag=TAG).warning(
                f"主题 '{clock_id}' 的容器文件缺失: {target}"
            )
            return None

        theme_id, code = self._resolve_package_theme(clock_id)
        if theme_id:
            abs_dir, manifest, _ = self._resolve_clock_dir(theme_id)
            if abs_dir:
                fname = ((manifest or {}).get("bg") or {}).get("path") or "clock.bin"
                target = os.path.join(abs_dir, os.path.basename(fname))
                if os.path.isfile(target):
                    return target
                self.logger.bind(tag=TAG).warning(
                    f"包 '{clock_id}' 今日主题 '{theme_id}' 的容器缺失: {target}"
                )
                return None

        self.logger.bind(tag=TAG).warning(
            f"未能定位 '{clock_id}' 的 CLKP 容器（包解析码={code}）"
        )
        return None

    async def _resolve_default_device(self, request) -> dict | None:
        """依据登录态解析当前用户的默认设备记录；无登录态或解析失败返回 None。"""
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
        return next((d for d in devs.get("devices", []) if d.get("is_default")), None)

    async def _resolve_default_clock_id(self, request) -> str | None:
        """依据登录态解析默认设备当前使用的时钟主题 id（用于 /list 置顶）。"""
        device = await self._resolve_default_device(request)
        if not device:
            return None
        return device.get("current_clock_id") or None

    async def _resolve_default_package_id(self, request) -> str | None:
        """依据登录态解析默认设备当前绑定的主题包 id（用于新口径 /list 置顶）。"""
        device = await self._resolve_default_device(request)
        if not device:
            return None
        return device.get("current_clock_package_id") or None

    def _load_packages(self) -> list:
        """读取 data/clock/index.json 的 packages[]（20261108 裁定：索引文件真源）。"""
        return (self._load_index() or {}).get("packages") or []

    async def _package_items(self):
        """〔20261108 裁定 · 索引文件真源〕从 data/clock/index.json 的 packages[] 读包清单。

        无包 ⇒ 返回 None（由 handle_list 退回旧 clocks 清单口径）。每项携带 package_type；
        week 包附 7 天主题预览（取自 weekdays 内嵌），normal 包无。
        """
        def _load():
            index = self._load_index() or {}
            pkgs = index.get("packages") or []
            if not pkgs:
                return None
            base_url = self._get_clock_base_url()
            clock_entries = index.get("clocks", [])
            clock_names = {c.get("id"): c.get("name", "") for c in clock_entries}
            # 每主题封面相对路径：与 _legacy_items 同口径去掉资源目录前缀，
            # 供 week 包七天预览按 theme_id 拼各天封面（原 days 无 cover 致预览全同包级封面）
            clock_covers = {}
            for c in clock_entries:
                cover_rel = c.get("cover", "")
                pkg_path = c.get("path", "")
                if pkg_path and cover_rel.startswith(pkg_path + "/"):
                    cover_rel = cover_rel[len(pkg_path) + 1:]
                clock_covers[c.get("id")] = cover_rel
            items = []
            for pkg in pkgs:
                pkg_id = pkg.get("id")
                if not pkg_id:
                    continue
                weekdays = pkg.get("weekdays") or {}
                days = [
                    {
                        "weekday": int(wd),
                        "theme_id": weekdays[wd],
                        "name": clock_names.get(weekdays[wd], weekdays[wd]),
                        "cover": clock_covers.get(weekdays[wd], ""),
                    }
                    for wd in ("1", "2", "3", "4", "5", "6", "7")
                    if weekdays.get(wd)
                ]
                items.append(
                    {
                        "id": pkg_id,
                        "name": pkg.get("name", ""),
                        "cover": pkg.get("cover", ""),
                        "type": "package",
                        "package_type": pkg.get("package_type", "normal"),
                        "url": _theme_container_url(base_url, pkg_id),
                        "is_default": False,
                        "default_theme_id": pkg.get("default_theme_id"),
                        "items": days,
                    }
                )
            return items

        try:
            return await asyncio.get_event_loop().run_in_executor(None, _load)
        except Exception as e:
            self.logger.bind(tag=TAG).warning(
                f"读取主题包清单失败（按旧清单口径处理）: {e}"
            )
            return None

    def _legacy_items(self) -> list:
        """旧口径：读取 data/clock/index.json 的 clocks 数组。"""
        index_path = os.path.join(self.clock_dir, "index.json")
        if not os.path.isfile(index_path):
            self.logger.bind(tag=TAG).warning(f"时钟索引文件不存在: {index_path}")
            return []
        try:
            with open(index_path, "r", encoding="utf-8") as f:
                index_data = json.load(f)
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"读取时钟索引失败: {e}")
            return []
        base_url = self._get_clock_base_url()
        items = []
        for entry in index_data.get("clocks", []):
            clock_id = entry.get("id")
            if not clock_id:
                continue
            # cover 可能带资源目录前缀（如 monday/monday.png），
            # 而 /asset 接口按 clock_id 定位包目录，故去掉前缀只保留包内相对路径
            cover_rel = entry.get("cover", "")
            pkg_path = entry.get("path", "")
            if pkg_path and cover_rel.startswith(pkg_path + "/"):
                cover_rel = cover_rel[len(pkg_path) + 1:]
            items.append(
                {
                    "id": clock_id,
                    "name": entry.get("name", ""),
                    "path": entry.get("path", ""),
                    "cover": cover_rel,
                    "type": "theme",
                    "url": _theme_container_url(base_url, clock_id),
                    "is_default": False,
                }
            )
        return items

    def _find_clock_dir(self, clock_id):
        """校验时钟主题是否可下发。

        依据 index.json 定位时钟主题目录（见 _resolve_clock_dir），目录存在即视为
        可下发，返回其绝对路径；否则返回 None。bin 文件与 manifest.json 由
        handle_download 按 bundle 映射逐个下发，这里只做存在性校验。
        """
        abs_dir, manifest, _ = self._resolve_clock_dir(clock_id)
        if abs_dir is None or not os.path.isdir(abs_dir):
            return None
        return abs_dir

    def _package_count(self) -> int:
        """索引文件中的主题包数量（20261108 裁定：索引真源）。"""
        try:
            return len(self._load_packages())
        except Exception:
            return 0

    def _resolve_package_theme(self, ident: str):
        """把 ident 当作**主题包 id**解析今日该用的主题（20261108 裁定：读 index.json packages[]）。

        口径见 data-model.md §5.5 / §5.6：判定权在服务端，命中即止（节假日 > 星期 > 默认）。
        返回 (theme_id, code)：
          · (theme_id, "OK")            解析成功
          · (None, "NO_PACKAGE"|"PACKAGE_DISABLED"|"NO_THEME")  包口径下确无可用主题
          · (None, "NOT_A_PACKAGE")     ident 不是包（走旧清单口径）
        """
        packages = self._load_packages()
        if not any(p.get("id") == ident for p in packages):
            return None, "NOT_A_PACKAGE"
        try:
            result = resolve_today_theme_idx(packages, ident, datetime.date.today())
            if result.ok:
                return result.theme_id, "OK"
            return None, result.code
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析主题包 '{ident}' 今日主题失败: {e}")
            return None, "NOT_A_PACKAGE"

    def _resolve_today_for_device(self, device_id: str):
        """按设备绑定的主题包解析当日主题（20261108 裁定：今日解析改读 index.json）。

        设备绑定关系仍取自库表 Device（保留），但主题解析不再依赖库表。
        返回 (theme_id, code, size_bytes)；size_bytes 由 handle_today 按 index/clocks 推导。
        """
        try:
            with get_session() as session:
                device = (
                    session.query(Device).filter(Device.device_id == device_id).first()
                )
                if device is None:
                    return None, "NO_DEVICE", None
                result = resolve_today_theme_idx(
                    self._load_packages(), device.current_clock_package_id, datetime.date.today()
                )
                if not result.ok:
                    return None, result.code, None
                return result.theme_id, "OK", None
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"解析设备 {device_id} 今日主题失败: {e}")
            return None, "ERROR", None

    async def handle_today(self, request):
        """GET /xiaozhi/clock/today —— 设备每日零点询问「今天该用哪个主题」。

        规格：specify/xiaozhi-server-api.md §1.4（clock-theme 20261028）。
        · 判定权在服务端：设备不做星期 / 节假日判断，只取回解析结果；
        · 成功返回 {"success":true,"clock_id","url","size_bytes"}；
        · 未绑定包 / 包停用 / 包内无可用主题 ⇒ success=false + 明确 code，
          设备侧按 AC-17 保持当前主题不变、仅记一次失败。
        """
        try:
            user_id = self._current_user_id(request)
            if not user_id:
                # 设备身份解析（20261109_device-http-auth §1.4 授权语义）：设备端
                # 携带设备 token（HMAC，中间件已校验并注入 device_id）调用时，按
                # 「设备 → 绑定用户」解析归属用户继续业务；解析不到维持 401。
                device_id_header = (request.get("device_id") or "").strip()
                if device_id_header:
                    with get_session() as session:
                        device = (
                            session.query(Device)
                            .filter(Device.device_id == device_id_header)
                            .first()
                        )
                        if device is not None:
                            user_id = int(device.user_id)
                if not user_id:
                    return self._make_response(
                        {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                        status=401,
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
                return self._make_response(
                    {"success": False, "code": "NO_DEVICE", "message": "您还没有绑定任何设备"}
                )
            default_device = next((d for d in user_devices if d.get("is_default")), None)
            if default_device is None:
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_DEFAULT_DEVICE",
                        "message": "您尚未设置默认设备",
                    }
                )

            device_id = default_device.get("device_id")
            theme_id, code, size_bytes = await loop.run_in_executor(
                None, self._resolve_today_for_device, device_id
            )
            if not theme_id:
                return self._make_response(
                    {"success": False, "code": code, "message": f"今日主题不可用（{code}）"}
                )

            base_url = self._get_clock_base_url()
            abs_dir, manifest, _ = self._resolve_clock_dir(theme_id)
            if abs_dir is None or not os.path.isdir(abs_dir):
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_THEME_FILE",
                        "message": f"主题 '{theme_id}' 的容器文件缺失",
                    }
                )
            fname = ((manifest or {}).get("bg") or {}).get("path") or "clock.bin"
            abs_bin = os.path.join(abs_dir, os.path.basename(fname))
            if not os.path.isfile(abs_bin):
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_THEME_FILE",
                        "message": f"主题 '{theme_id}' 的容器文件缺失",
                    }
                )
            size_bytes = os.path.getsize(abs_bin)

            return self._make_response(
                {
                    "success": True,
                    "code": "OK",
                    "clock_id": theme_id,
                    "url": _theme_container_url(base_url, theme_id),
                    "size_bytes": size_bytes,
                }
            )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"获取今日主题失败: {e}")
            return self._make_response(
                {"success": False, "code": "ERROR", "message": f"获取今日主题失败: {str(e)}"},
                status=500,
            )

    async def _watch_clock_download(self, task_id: str):
        """下载看门狗：超时仍停在 pending/downloading ⇒ 判失败。

        设备端终态（status=success/failed）是任务完成的唯一事实源；若设备长时间
        不上报（断线 / 通知丢失 / 旧固件），据此兜底落 failed，避免移动端无限轮询。
        """
        await asyncio.sleep(CLOCK_DOWNLOAD_TIMEOUT_SECONDS)
        task = get_task(task_id)
        if task is None:
            return
        if task.get("status") in ("pending", "downloading"):
            finish_task(task_id, "failed", "设备下载超时，已保持当前主题")
            self.logger.bind(tag=TAG).warning(
                f"时钟下发任务 {task_id} 超时未收到设备终态，标记失败"
            )

    async def handle_update(self, request):
        """处理 GET 请求 - 仅向当前用户的默认设备下发时钟主题更新地址

        URL: /xiaozhi/clock/update/{clock_id}

        实现方式：
          1. 校验登录态（Authorization: Bearer <JWT>）。
          2. 查询当前用户绑定的设备：
             - 无任何设备 -> 返回 code=NO_DEVICE，提示用户先添加设备。
             - 有设备但未设置默认设备 -> 返回 code=NO_DEFAULT_DEVICE，提示用户设置默认设备。
          3. 找到默认设备对应的在线连接，调用设备端 MCP 工具
             self.clock.update_and_reload（参数 url=下载地址），由设备侧立即下载资源并热重载
             时钟主题，无需重启。默认设备未在线时返回 code=DEVICE_OFFLINE。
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

            clock_id = request.match_info.get("clock_id", "")
            if not clock_id:
                return self._make_response(
                    {"success": False, "code": "BAD_REQUEST", "message": "缺少时钟主题id"},
                    status=400,
                )

            base_url = self._get_clock_base_url()

            # ① 先按「主题包 id」处理（data-model.md §5.5）：判定权在服务端，
            #    设备下载的是**单个 CLKP 容器**，不再依赖包内 manifest。
            theme_id, code = await asyncio.get_event_loop().run_in_executor(
                None, self._resolve_package_theme, clock_id
            )
            pushed_package_id = None
            if theme_id:
                download_url = _theme_container_url(base_url, theme_id)
                push_clock_id = theme_id
                # ① 走的包口径：clock_id 即包 id，下发成功后需回写设备绑定
                pushed_package_id = clock_id
            elif code != "NOT_A_PACKAGE":
                # 是包，但今日解析不出可用主题：给明确错误码，设备保持当前主题不变
                return self._make_response(
                    {
                        "success": False,
                        "code": code,
                        "message": f"主题包 '{clock_id}' 今日无可用主题（{code}）",
                    }
                )
            else:
                # ② 旧清单形态（库内无该包）：沿用 manifest 路径，保持既有部署可用
                clock_dir = self._find_clock_dir(clock_id)
                if clock_dir is None:
                    return self._make_response(
                        {
                            "success": False,
                            "code": "NOT_FOUND",
                            "message": f"时钟主题 '{clock_id}' 不存在",
                        },
                        status=404,
                    )
                # 指向容器地址（无 `filename` 形态）；旧实现此处拼 `/manifest.json`，
                # 而重构固件只下载并校验单个 CLKP 容器，对同一部署形态也必失败。
                download_url = _theme_container_url(base_url, clock_id)
                push_clock_id = clock_id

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
                    f"下发时钟被拒绝: 用户 {user_id} 未绑定任何设备"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_DEVICE",
                        "message": "您还没有绑定任何设备，请先添加设备后再下发时钟主题",
                    }
                )

            default_device = next(
                (d for d in user_devices if d.get("is_default")), None
            )
            if default_device is None:
                self.logger.bind(tag=TAG).info(
                    f"下发时钟被拒绝: 用户 {user_id} 未设置默认设备"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "NO_DEFAULT_DEVICE",
                        "message": "您尚未设置默认设备，请先设置默认设备后再下发时钟主题",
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
                f"[clock诊断] ws_server实例id={id(self.ws_server)}, "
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
                    f"下发时钟被拒绝: 默认设备 {default_id} 未在线"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "DEVICE_OFFLINE",
                        "message": f"默认设备「{default_name}」未在线，请确认设备已连接后再下发",
                    }
                )

            # 4. 仅向默认设备调用 MCP 时钟更新工具
            mcp_client = getattr(target_conn, "mcp_client", None)
            if mcp_client is None:
                return self._make_response(
                    {
                        "success": False,
                        "code": "DEVICE_NOT_SUPPORTED",
                        "message": f"默认设备「{default_name}」暂不支持时钟下发（未启用 MCP）",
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
                # 4.1 生成异步任务并启动后台下发（不再同步 await，避免移动端超时）。
                # 设备下载过程中通过 notifications/clock-download-progress 上报进度，
                # 由 mcp_handler 写入 clock_task_store；移动端轮询 handle_progress 获取。
                task = create_task(user_id, default_id, download_url)

                async def _push_task():
                    try:
                        await call_mcp_tool(
                            target_conn,
                            mcp_client,
                            MCP_CLOCK_TOOL,
                            {
                                "url": download_url,
                                "task_id": task["task_id"],
                                # 20261126_clock-device-config：携带主题包 id，设备下载
                                # 成功终态时落设备端真源（NVS），移动端进页据此恢复选中态；
                                # 旧清单形态（旧服务端口径）为空串，设备保持既有值。
                                "package_id": pushed_package_id or "",
                            },
                            skip_has_tool=True,
                        )
                        # 受理成功仅代表设备接受更新，下载校验通过前不得判成：
                        # 终态由设备 notifications/clock-download-progress
                        # （status=success/failed）落定，此处只置 downloading 并起
                        # 看门狗，防止设备不上报终态时任务悬挂、移动端无限轮询。
                        update_progress(task["task_id"], 0, 0, 0, status="downloading")
                        asyncio.create_task(
                            self._watch_clock_download(task["task_id"])
                        )
                        # 同步记录该默认设备当前使用的时钟主题 id（不影响进度）
                        try:
                            await loop.run_in_executor(
                                None,
                                self.device_service.set_current_clock,
                                user_id,
                                default_id,
                                push_clock_id,
                            )
                        except Exception as e:
                            self.logger.bind(tag=TAG).warning(
                                f"记录设备当前时钟主题失败（不影响下发）: {e}"
                            )
                        # 同步绑定本次下发的**主题包**（§5.3.4）：current_clock_package_id
                        # 是 /clock/today 今日主题解析的唯一输入，不写则永远 NO_PACKAGE。
                        if pushed_package_id:
                            try:
                                await loop.run_in_executor(
                                    None,
                                    self.device_service.set_current_clock_package,
                                    user_id,
                                    default_id,
                                    pushed_package_id,
                                )
                            except Exception as e:
                                self.logger.bind(tag=TAG).warning(
                                    f"记录设备当前主题包失败（不影响下发）: {e}"
                                )
                    except Exception as e:
                        err = str(e)
                        if "不存在" in err or "Unknown tool" in err:
                            finish_task(
                                task["task_id"], "failed",
                                f"设备未注册时钟下发工具: {err}",
                            )
                        else:
                            finish_task(task["task_id"], "failed", err)
                        self.logger.bind(tag=TAG).warning(
                            f"通过 MCP 调用默认设备时钟更新工具失败: {err}"
                        )

                asyncio.create_task(_push_task())
                self.logger.bind(tag=TAG).info(
                    f"已异步向默认设备 {default_id} 下发时钟主题更新: "
                    f"clock_id={push_clock_id}, task_id={task['task_id']}, url={download_url}"
                )
                return self._make_response(
                    {
                        "success": True,
                        "code": "OK",
                        "message": f"已向默认设备「{default_name}」异步下发时钟主题更新",
                        "task_id": task["task_id"],
                    }
                )
            except Exception as e:
                err = str(e)
                # 设备不支持该工具（未注册 / Unknown tool）时归为不支持
                if "不存在" in err or "Unknown tool" in err:
                    self.logger.bind(tag=TAG).warning(
                        f"默认设备 {default_id} 未注册工具 {MCP_CLOCK_TOOL}: {err}"
                    )
                    return self._make_response(
                        {
                            "success": False,
                            "code": "DEVICE_NOT_SUPPORTED",
                            "message": f"默认设备「{default_name}」未注册时钟下发工具",
                        }
                    )
                self.logger.bind(tag=TAG).warning(
                    f"通过 MCP 调用默认设备时钟更新工具失败: {err}"
                )
                return self._make_response(
                    {
                        "success": False,
                        "code": "PUSH_FAILED",
                        "message": f"向默认设备「{default_name}」下发失败: {err}",
                    }
                )
        except Exception as e:
            self.logger.bind(tag=TAG).error(f"下发时钟主题更新失败: {e}")
            return self._make_response(
                {
                    "success": False,
                    "code": "ERROR",
                    "message": f"下发时钟主题失败: {str(e)}",
                },
                status=500,
            )

    async def handle_progress(self, request):
        """时钟主题异步下发进度查询接口（REQ-25b/L2）。

        URL: GET /xiaozhi/clock/progress?task_id=xxx
        返回该 task_id 的实时下载进度，供移动端轮询以驱动进度条。

        响应：{"success": true, "task": {...}}；task_id 不存在返回 success=false。
        task 字段见 core/api/clock_task_store.py。
        """
        task_id = request.query.get("task_id", "").strip()
        if not task_id:
            return self._make_response(
                {"success": False, "code": "BAD_REQUEST", "message": "缺少 task_id"},
                status=400,
            )
        user_id = self._current_user_id(request)
        task = get_task(task_id, user_id)
        if task is None:
            return self._make_response(
                {
                    "success": False,
                    "code": "NOT_FOUND",
                    "message": "任务不存在或不属于当前用户",
                },
                status=404,
            )
        return self._make_response({"success": True, "task": task})

    # ── 表盘配置直调（20261126_clock-device-config）──────────────────────────

    async def _resolve_device_mcp(self, user_id: int):
        """解析默认设备在线连接与其 MCP 客户端（device-config 直调前置）。

        返回 (conn, mcp_client, default_id, error)；不可达时前两值为 None 且携带
        error（错误码：NO_DEFAULT_DEVICE / DEVICE_OFFLINE / DEVICE_NOT_READY）。
        连接查找沿用 handle_update 的持锁口径（_connections_lock）。
        """
        loop = asyncio.get_event_loop()
        devices_result = await loop.run_in_executor(
            None, self.device_service.list_devices, user_id, set()
        )
        user_devices = (
            devices_result.get("devices") or []
            if devices_result.get("success")
            else []
        )
        default_device = next((d for d in user_devices if d.get("is_default")), None)
        if default_device is None:
            return None, None, None, "NO_DEFAULT_DEVICE"
        default_id = default_device.get("device_id")
        if self.ws_server is None:
            return None, None, default_id, "DEVICE_OFFLINE"
        async with self.ws_server._connections_lock:
            connections = list(self.ws_server._connections)
        target_conn = next(
            (c for c in connections if getattr(c, "device_id", None) == default_id), None
        )
        if target_conn is None:
            return None, None, default_id, "DEVICE_OFFLINE"
        mcp_client = getattr(target_conn, "mcp_client", None)
        if mcp_client is None or not await mcp_client.is_ready():
            return None, None, default_id, "DEVICE_NOT_READY"
        return target_conn, mcp_client, default_id, None

    def _mirror_package_id(self, user_id: int) -> str:
        """服务端镜像读取：默认设备最近一次下发受理的包 id（降级数据源）。"""
        try:
            with get_session() as session:
                device = (
                    session.query(Device)
                    .filter(Device.user_id == user_id, Device.is_default.is_(True))
                    .first()
                )
                return (device.current_clock_package_id or "") if device else ""
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"读取设备时钟包镜像失败: {e}")
            return ""

    async def handle_device_config_get(self, request):
        """GET /xiaozhi/clock/device-config —— 移动端进配置页拉取设备端表盘配置真源。

        设备在线 ⇒ source="device"，返回设备 NVS 真源（package_id / use_24h）；
        设备不可达（离线 / MCP 未就绪 / 老固件无工具）⇒ 降级 source="mirror"：
        package_id 取服务端镜像（t_devices.current_clock_package_id），use_24h=null。
        本端点恒 200（鉴权失败除外），由 source 字段区分数据来源，移动端逻辑简单。
        """
        user_id = self._current_user_id(request)
        if not user_id:
            return self._make_response(
                {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                status=401,
            )
        conn, mcp_client, _default_id, err = await self._resolve_device_mcp(user_id)
        if err == "NO_DEFAULT_DEVICE":
            return self._make_response(
                {
                    "success": True,
                    "source": "mirror",
                    "device_online": False,
                    "package_id": "",
                    "use_24h": None,
                    "code": err,
                    "message": "您尚未设置默认设备",
                }
            )
        if conn is not None and mcp_client is not None:
            try:
                text = await call_mcp_tool(
                    conn,
                    mcp_client,
                    MCP_CLOCK_GET_CONFIG_TOOL,
                    {},
                    timeout=MCP_CONFIG_CALL_TIMEOUT_SECONDS,
                    skip_has_tool=True,
                )
                cfg = json.loads(text)
                use_24h = cfg.get("use_24h")
                return self._make_response(
                    {
                        "success": True,
                        "source": "device",
                        "device_online": True,
                        "package_id": str(cfg.get("package_id") or ""),
                        "use_24h": None if use_24h is None else bool(use_24h),
                    }
                )
            except Exception as e:
                # 老固件无该工具（Unknown tool）/ 超时等 ⇒ 降级镜像，不视为请求失败
                self.logger.bind(tag=TAG).warning(f"读取设备表盘配置失败，降级服务端镜像: {e}")
        return self._make_response(
            {
                "success": True,
                "source": "mirror",
                "device_online": False,
                "package_id": self._mirror_package_id(user_id),
                "use_24h": None,
                "code": err,
            }
        )

    async def handle_device_config_set(self, request):
        """POST /xiaozhi/clock/device-config —— 移动端写设备端表盘配置（当前仅 use_24h）。

        请求体 {"use_24h": true|false}；经 MCP 直调设备 self.clock.set_config 落
        设备 NVS 并即时生效。写操作不做镜像降级：设备不可达必须明确失败（防止
        「假写成功」误导用户），移动端据失败码回滚乐观更新。
        """
        user_id = self._current_user_id(request)
        if not user_id:
            return self._make_response(
                {"success": False, "code": "UNAUTHORIZED", "message": "未登录或登录态已失效"},
                status=401,
            )
        try:
            body = await request.json()
        except Exception:
            body = None
        use_24h = (body or {}).get("use_24h") if isinstance(body, dict) else None
        if not isinstance(use_24h, bool):
            return self._make_response(
                {"success": False, "code": "BAD_REQUEST", "message": "use_24h 须为布尔值"},
                status=400,
            )
        conn, mcp_client, _default_id, err = await self._resolve_device_mcp(user_id)
        if conn is None:
            return self._make_response(
                {"success": False, "code": err, "message": "设备不可达，无法写入表盘配置"}
            )
        try:
            text = await call_mcp_tool(
                conn,
                mcp_client,
                MCP_CLOCK_SET_CONFIG_TOOL,
                {"use_24h": 1 if use_24h else 0},
                timeout=MCP_CONFIG_CALL_TIMEOUT_SECONDS,
                skip_has_tool=True,
            )
            ack = json.loads(text)
            confirmed = bool(ack.get("use_24h"))
            return self._make_response(
                {"success": True, "source": "device", "use_24h": confirmed}
            )
        except Exception as e:
            self.logger.bind(tag=TAG).warning(f"写入设备表盘配置失败: {e}")
            return self._make_response(
                {"success": False, "code": "DEVICE_CALL_FAILED", "message": str(e)}
            )

    async def handle_list(self, request):
        """时钟主题清单接口：列出 data/clock/index.json 中登记的时钟主题

        URL: GET /xiaozhi/clock/list

        读取 data/clock/index.json 的 clocks 数组，每项包含：
            id       时钟主题id（与下载/更新接口一致）
            name     主题名称（来自 index.json）
            path     资源目录（来自 index.json）
            cover    封面图（相对包目录的路径，如 monday/monday.png；
                     已去掉 index.json 中可能带有的资源目录前缀，便于前端
                     拼接 /xiaozhi/clock/asset/{id}/{cover} 直接访问）
            url      下载地址（/xiaozhi/clock/download/{id}）
        """
        try:
            # ① 新口径（data-model.md §5.5）：库内已有主题包 ⇒ 清单即**包清单**，
            #    id 是包 id（用户选择单位），下载地址落到「今日主题」解析。
            # ② 库内无包 ⇒ 退回旧清单口径，保持既有部署可用。
            items = await self._package_items()
            if items is None:
                items = self._legacy_items()
                default_id = await self._resolve_default_clock_id(request)
            else:
                default_id = await self._resolve_default_package_id(request)

            # 若带登录态，把该用户默认设备当前使用的项置顶并标记
            if default_id:
                for it in items:
                    if it["id"] == default_id:
                        it["is_default"] = True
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
            self.logger.bind(tag=TAG).error(f"获取时钟主题清单失败: {e}")
            return_json = {
                "success": False,
                "message": f"获取时钟主题清单失败: {str(e)}",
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
        """下载时钟主题接口（口径见 data-model.md §5.5 / §5.5.1）。

        URL 两种形态：
          - /xiaozhi/clock/download/{clock_id}
                返回该主题的 **CLKP 单文件容器**（设备侧 `ClockUpdater` 下载的就是这一个
                文件）；`clock_id` 为主题 id，传包 id 时按今日主题解析兜底。
                容器定位不到/文件缺失 → 404，**绝不回退返 manifest**（否则设备只报
                「整包校验失败」，下发侧任务已落 failed、无处查因）。
          - /xiaozhi/clock/download/{clock_id}/{filename}
                返回包目录内具体文件（如 `manifest.json` / `cover.jpg`），防穿越。
                供展示资源与**老固件**（embedded，已废弃只读）的 manifest→bundle 链路使用；
                重构固件不解析 manifest。
        """
        try:
            clock_id = request.match_info.get("clock_id", "")
            filename = request.match_info.get("filename", "")
            if not clock_id:
                raise web.HTTPBadRequest(text="clock_id required")

            if not filename:
                # 无 filename 段：下发 CLKP 容器（旧实现此处返 manifest.json，属契约违约）
                container = self._resolve_container_path(clock_id)
                if container is None:
                    raise web.HTTPNotFound(
                        text=f"clock '{clock_id}' container not found"
                    )
                resp = web.FileResponse(path=container)
            else:
                # 有 filename 段：下发包目录内具体文件（防穿越，仅允许包目录内文件）
                abs_dir, _manifest, _ = self._resolve_clock_dir(clock_id)
                if abs_dir is None:
                    raise web.HTTPNotFound(text=f"clock '{clock_id}' not found")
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
            self.logger.bind(tag=TAG).error(f"时钟主题下载异常: {e}")
            resp = web.Response(text="download error", status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

    async def handle_asset(self, request):
        """时钟主题资源文件接口：直接读取包目录内 manifest 登记的图片等静态资源。

        URL: /xiaozhi/clock/asset/{clock_id}/{rel_path}

        仅允许访问 index.json 登记、且存在 manifest 的包目录内的文件，
        并对 rel_path 做防穿越校验，用于前端展示主题封面/预览返回的图片 URL。
        """
        try:
            clock_id = request.match_info.get("clock_id", "")
            rel_path = request.match_info.get("rel_path", "")
            if not clock_id or not rel_path:
                raise web.HTTPBadRequest(text="clock_id and rel_path required")

            abs_dir, _, _ = self._resolve_clock_dir(clock_id)
            if abs_dir is None:
                # 包封面按 **包 id** 拼 asset 路径（data-model.md §5.5「包封面用包 id」）：
                # 包的资源目录与包 id 同名，直接从 data/clock/<id>/ 读取。
                cand = os.path.join(self.clock_dir, clock_id)
                abs_dir = cand if os.path.isdir(cand) else None
            if abs_dir is None:
                raise web.HTTPNotFound(text=f"clock '{clock_id}' not found")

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
            self.logger.bind(tag=TAG).error(f"时钟主题资源访问异常: {e}")
            resp = web.Response(text="asset error", status=500)
        finally:
            try:
                self._add_cors_headers(resp)
            except Exception:
                pass
            return resp

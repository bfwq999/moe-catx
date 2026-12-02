import importlib
import os
import sys
from config.logger import setup_logging
from core.providers.eou.base import EOUProviderBase

TAG = __name__
logger = setup_logging()


def create_instance(class_name: str, *args, **kwargs):
    """工厂方法创建 EOU 实例（20261113_asr-eot T-07）。

    与 vad/asr 工厂同口径：type 动态装配；未知 type 属配置错误 → ValueError。
    差异（design §3.5 / AC-92 加载段）：模型文件缺失或加载失败 ⇒ 返回 None +
    告警日志，不抛异常、不影响服务启动——调用方（判停协调器）对 None 走既有
    静音阈值回退路径。
    """
    if not os.path.exists(os.path.join("core", "providers", "eou", f"{class_name}.py")):
        raise ValueError(f"不支持的EOU类型: {class_name}，请检查该配置的type是否设置正确")

    lib_name = f"core.providers.eou.{class_name}"
    if lib_name not in sys.modules:
        sys.modules[lib_name] = importlib.import_module(f"{lib_name}")
    try:
        return sys.modules[lib_name].EOUProvider(*args, **kwargs)
    except Exception as e:
        logger.bind(tag="EOU_LOAD_FAIL").warning(
            f"EOU 语义判定组件加载失败，判停回退既有静音阈值路径: {type(e).__name__}: {e}"
        )
        return None

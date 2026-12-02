import importlib
import logging
import os
import sys
from core.providers.s2s.base import S2SProviderBase
from config.logger import setup_logging

TAG = __name__
logger = setup_logging()


def create_instance(class_name: str, *args, **kwargs) -> S2SProviderBase:
    """工厂方法创建S2S（实时语音到语音）实例，约定与 asr/tts 一致"""
    if os.path.exists(
        os.path.join("core", "providers", "s2s", f"{class_name}.py")
    ):
        lib_name = f"core.providers.s2s.{class_name}"
        if lib_name not in sys.modules:
            sys.modules[lib_name] = importlib.import_module(f"{lib_name}")
        return sys.modules[lib_name].S2SProvider(*args, **kwargs)

    raise ValueError(
        f"不支持的S2S类型: {class_name}，请检查该配置的type是否设置正确"
    )

from abc import ABC, abstractmethod


class EOUProviderBase(ABC):
    """话轮结束判定（EOU）语义模型基类（20261113_asr-eot）。

    输入为「识别中间文本」，输出为「说完概率」（[0,1] 浮点）。
    推理为同步调用——由判停协调器在专用线程中执行，provider 本身不建线程、
    不阻塞事件循环（xiaozhi-server AGENTS.md「异步优先」）。

    契约（AC-92 / AC-94）：
      - predict 对非法输入 / 推理异常**向上抛异常**，不得吞异常返回伪概率；
        回退决策由判停协调器（core/handle/turn_taking.py）统一做；
      - 加载失败由工厂层（core/utils/eou.py）转 None + 告警日志，不影响服务启动。
    """

    @abstractmethod
    def predict(self, text: str) -> float:
        """判定识别中间文本是否为完整话轮，返回说完概率 ∈ [0,1]。

        概率 ≥ eou_threshold（配置，默认 0.5）由协调器判为「说完」。
        """
        raise NotImplementedError

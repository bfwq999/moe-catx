"""FireRedChat-turn-detector EOU 语义判停 provider（20261113_asr-eot，DEC-1 采用）。

模型：FireRedChat-turn-detector（Apache-2.0、中文专用 chinese_best_model_q8.onnx，
输入 transcript、输出 EOU 概率，CPU Q8 ~10-30ms；ModelScope 离线分发）。

约束（design §3.5 / 冻结口径）：
  - 运行期零联网：仅加载本地已分发的模型文件，**禁止**任何模型下载；
  - 模型二进制不入库（models/ 下离线分发）；
  - 加载失败（文件缺失/权重损坏）由工厂层转 None + 告警（AC-92 加载段降级）；
  - 推理异常向上抛，由判停协调器捕获转既有静音阈值路径（AC-92 推理段降级）；
  - 128 token 窗口（design §4 风险项：充分性待真实权重实测，可配 max_tokens）。
"""

import os

import numpy as np
import onnxruntime
from config.logger import setup_logging
from core.providers.eou.base import EOUProviderBase

TAG = __name__
logger = setup_logging()

MODEL_FILE = "chinese_best_model_q8.onnx"
VOCAB_FILE = "vocab.txt"
SPECIAL_PAD = "[PAD]"
SPECIAL_UNK = "[UNK]"
SPECIAL_CLS = "[CLS]"
SPECIAL_SEP = "[SEP]"


class _WordPieceTokenizer:
    """极简 WordPiece 分词器：读 vocab.txt（每行一个 token），贪婪最长匹配。

    中文按单字切、ASCII 词按整词切后再贪婪匹配；未知片段降级 [UNK]。
    不引入 transformers 重依赖（工程依赖锁定约束，AGENTS.md「环境与运行」）。
    """

    def __init__(self, vocab_path: str):
        with open(vocab_path, "r", encoding="utf-8") as f:
            self.vocab = {line.rstrip("\n"): i for i, line in enumerate(f)}
        self.unk_id = self.vocab.get(SPECIAL_UNK)
        if self.unk_id is None:
            raise ValueError(f"vocab.txt 缺少 {SPECIAL_UNK} 条目: {vocab_path}")

    def _basic_split(self, text: str):
        tokens = []
        buf = []
        for ch in text:
            if ch.isspace():
                if buf:
                    tokens.append("".join(buf))
                    buf = []
            elif ord(ch) < 128:
                buf.append(ch.lower())
            else:
                if buf:
                    tokens.append("".join(buf))
                    buf = []
                tokens.append(ch)
        if buf:
            tokens.append("".join(buf))
        return tokens

    def _wordpiece(self, word: str):
        pieces, start = [], 0
        while start < len(word):
            end = len(word)
            piece = None
            while start < end:
                sub = word[start:end]
                if start > 0:
                    sub = "##" + sub
                if sub in self.vocab:
                    piece = sub
                    break
                end -= 1
            if piece is None:
                return [SPECIAL_UNK]
            pieces.append(piece)
            start = end
        return pieces

    def encode(self, text: str, max_tokens: int):
        """产出 [CLS] + wordpiece（截断留 [SEP] 位）+ [SEP] 的 id 序列。"""
        ids = [self.vocab[SPECIAL_CLS]]
        for word in self._basic_split(text):
            for piece in self._wordpiece(word):
                ids.append(self.vocab.get(piece, self.unk_id))
                if len(ids) >= max_tokens - 1:
                    break
            if len(ids) >= max_tokens - 1:
                break
        ids.append(self.vocab.get(SPECIAL_SEP, self.unk_id))
        return ids


class EOUProvider(EOUProviderBase):
    def __init__(self, config: dict):
        model_dir = config.get("model_dir")
        if not model_dir or not os.path.isdir(model_dir):
            raise FileNotFoundError(f"EOU 模型目录不存在: {model_dir}")

        self.threshold = float(config.get("eou_threshold") or 0.5)
        self.max_tokens = int(config.get("max_tokens") or 128)
        # 两类 logits 输出时「说完」类下标（实测 FireRedChat-turn-detector 类序：
        # logits[1]=说完、logits[0]=未说完——完整句 [−1.14, +1.10]、未完句 [+4.20, −4.34]）；
        # 单值输出按已归一概率透传。可经 eou_class_index 配置覆盖。
        self.eou_class_index = int(config.get("eou_class_index") or 1)

        model_path = os.path.join(model_dir, MODEL_FILE)
        # 词表位置自适应：分发布局可为 model_dir/vocab.txt 或 model_dir/tokenizer/vocab.txt
        vocab_path = self._resolve_vocab_path(model_dir)
        if not os.path.isfile(model_path):
            raise FileNotFoundError(f"EOU 模型权重缺失: {model_path}")
        if not os.path.isfile(vocab_path):
            raise FileNotFoundError(f"EOU 词表缺失: {vocab_path}")

        opts = onnxruntime.SessionOptions()
        opts.inter_op_num_threads = 1
        opts.intra_op_num_threads = 1
        self.session = onnxruntime.InferenceSession(
            model_path, providers=["CPUExecutionProvider"], sess_options=opts
        )
        self.input_names = {i.name for i in self.session.get_inputs()}
        self.output_names = [o.name for o in self.session.get_outputs()]
        self.tokenizer = _WordPieceTokenizer(vocab_path)

        logger.bind(tag=TAG).info(
            f"FireRedChatEOU 加载成功: model={model_path}, threshold={self.threshold}, "
            f"max_tokens={self.max_tokens}, inputs={sorted(self.input_names)}"
        )

    @staticmethod
    def _resolve_vocab_path(model_dir: str) -> str:
        candidates = (
            os.path.join(model_dir, VOCAB_FILE),
            os.path.join(model_dir, "tokenizer", VOCAB_FILE),
        )
        for path in candidates:
            if os.path.isfile(path):
                return path
        return candidates[0]

    def _build_ort_inputs(self, ids):
        mask = [1] * len(ids)
        feed = {}
        if "input_ids" in self.input_names:
            feed["input_ids"] = np.array([ids], dtype=np.int64)
        if "attention_mask" in self.input_names:
            feed["attention_mask"] = np.array([mask], dtype=np.int64)
        if "token_type_ids" in self.input_names:
            feed["token_type_ids"] = np.zeros((1, len(ids)), dtype=np.int64)
        if not feed:
            raise ValueError(f"EOU 模型输入接口不符: {sorted(self.input_names)}")
        return feed

    def predict(self, text: str) -> float:
        if not isinstance(text, str):
            raise TypeError(f"EOU 输入须为 str，收到 {type(text).__name__}")
        if not text:
            raise ValueError("EOU 输入为空文本（协调器应在无中间文本时跳过判定）")
        ids = self.tokenizer.encode(text, self.max_tokens)
        out = self.session.run(self.output_names, self._build_ort_inputs(ids))
        raw = np.asarray(out[0]).reshape(-1)
        if raw.size >= 2:
            # 两类 logits：softmax 取「说完」类概率
            exp = np.exp(raw - raw.max())
            softmax = exp / exp.sum()
            prob = float(softmax[self.eou_class_index])
        else:
            prob = float(raw[0])  # 单值输出按已归一概率透传（替身/单类档）
        if prob < 0.0 or prob > 1.0:
            # 概率越界原样上报，交协调器阈值侧判（不静默裁剪）
            logger.bind(tag=TAG).warning(f"EOU 概率越界: {prob}")
        return prob

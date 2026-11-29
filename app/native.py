"""原生加速模块的可选加载层。

设计原则：
* **有就用，没有就回退**：导入 `rssnative` 失败时使用等价的纯 Python 实现，
  应用行为完全一致，不因为缺少编译器而受影响；
* 只暴露三个纯函数（空白压缩、CSV 单元格、按字符截断），不引入状态；
* `describe()` 让 `/stats` 与日志能看出当前跑的是原生实现还是回退实现。

构建原生模块：`python native/build.py`（需要 C 编译器）。
"""
import logging

logger = logging.getLogger(__name__)

# 与 C 侧保持一致的判定集合
_FORMULA_PREFIXES = ("=", "+", "-", "@", "\t", "\r", "\n")
_SPACES = " \t\r\n\f\v"


def _py_collapse_whitespace(text):
    if not text:
        return ""
    out = []
    pending = False
    started = False
    for char in text:
        if char in _SPACES:
            if started:
                pending = True
            continue
        if pending:
            out.append(" ")
            pending = False
        out.append(char)
        started = True
    return "".join(out)


def _py_csv_cell(value):
    text = "" if value is None else str(value)
    if text and text[0] in _FORMULA_PREFIXES:
        return "'" + text
    return text


def _py_truncate_utf8(text, max_chars):
    if not text:
        return ""
    if max_chars is None or max_chars < 0:
        return ""
    return text[:max_chars]


try:
    import rssnative as _native  # type: ignore

    collapse_whitespace = _native.collapse_whitespace
    csv_cell = _native.csv_cell
    truncate_utf8 = _native.truncate_utf8
    HAS_NATIVE = True
except Exception as _exc:  # noqa: BLE001 - 缺模块、缺编译产物都按回退处理
    collapse_whitespace = _py_collapse_whitespace
    csv_cell = _py_csv_cell
    truncate_utf8 = _py_truncate_utf8
    HAS_NATIVE = False
    logger.debug("未启用原生加速模块（回退到纯 Python 实现）: %s", _exc)


def describe():
    """返回实现来源，供日志与统计页展示。"""
    return "native" if HAS_NATIVE else "python"


def build_hint():
    """给部署者的构建提示。"""
    return "python native/build.py"

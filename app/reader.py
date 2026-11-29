
import html
import re

CHARS_PER_MINUTE = 400
TAG_RE = re.compile(r"<[^>]+>")
SCRIPT_RE = re.compile(r"<(script|style)[^>]*>.*?</\1>", re.IGNORECASE | re.DOTALL)
BLANK_RE = re.compile(r"\n{3,}")


INLINE_SPACE_RE = re.compile(r"[ \t\f\v]+")


def plain_text(raw):
    """把 HTML 粗切成纯文本：去脚本/样式、去标签、反转义实体。

    注意：这里**只压缩行内空白**（空格/制表符），必须保留换行——
    段落分隔依赖换行，压平会把多段并成一段。
    """
    if not raw:
        return ""
    text = SCRIPT_RE.sub(" ", raw)
    text = re.sub(r"<br\s*/?>", "\n", text, flags=re.IGNORECASE)
    text = re.sub(r"</p\s*>", "\n\n", text, flags=re.IGNORECASE)
    text = TAG_RE.sub("", text)
    text = html.unescape(text)
    text = INLINE_SPACE_RE.sub(" ", text)
    return BLANK_RE.sub("\n\n", text).strip()


def paragraphs(raw):
    """拆成段落列表，保留空行以维持节奏。"""
    text = plain_text(raw)
    if not text:
        return []
    blocks = [block.strip() for block in re.split(r"\n{2,}", text)]
    return [block for block in blocks if block]


IMG_RE = re.compile(r"<img[^>]+src=[\"\']([^\"\']+)[\"\']", re.IGNORECASE)


def first_image(raw, max_len=2000):
    """取正文里的第一张图片地址；只接受 http(s) 或站内相对路径。"""
    if not raw:
        return None
    match = IMG_RE.search(raw)
    if not match:
        return None
    src = match.group(1).strip()
    if len(src) > max_len:
        return None
    if src.startswith(("http://", "https://")):
        return src
    return None


def reading_minutes(raw):
    """估算阅读时长，最少 1 分钟。"""
    length = len(plain_text(raw))
    return max(1, round(length / CHARS_PER_MINUTE))

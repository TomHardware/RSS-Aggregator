/*
 * rssnative —— RSS Aggregator 的可选原生加速模块。
 *
 * 只放三类「纯字符串、无状态」的热路径，便于审计与回退：
 *   1. collapse_whitespace(text)      把连续空白压成一个空格并去掉首尾空白
 *   2. csv_cell(text)                 给可能被表格软件当成公式的单元格加前缀
 *   3. truncate_utf8(text, max_chars) 按「字符」截断，不切断 UTF-8 多字节序列
 *
 * 设计约束：
 *   * 不接触网络、文件、数据库，也不持有全局状态；
 *   * 输入按 UTF-8 字节处理，只有 ASCII 的 '<' '>' 与空白参与判断；
 *   * 任何内存分配失败都返回 PyErr_NoMemory，不漏内存。
 */
#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include <string.h>

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v';
}

/* collapse_whitespace(text) -> str */
static PyObject *
py_collapse_whitespace(PyObject *self, PyObject *args)
{
    const char *src;
    Py_ssize_t len;
    if (!PyArg_ParseTuple(args, "s#", &src, &len)) {
        return NULL;
    }

    char *out = (char *)PyMem_Malloc((size_t)len + 1);
    if (out == NULL) {
        return PyErr_NoMemory();
    }

    Py_ssize_t written = 0;
    int pending_space = 0;   /* 遇到空白后先挂起，等下一个非空白出现再补一个空格 */
    int started = 0;         /* 是否已经写过非空白字符（用于去首部空白） */

    for (Py_ssize_t i = 0; i < len; i++) {
        char c = src[i];
        if (is_space(c)) {
            if (started) {
                pending_space = 1;
            }
            continue;
        }
        if (pending_space) {
            out[written++] = ' ';
            pending_space = 0;
        }
        out[written++] = c;
        started = 1;
    }
    out[written] = '\0';

    PyObject *result = PyUnicode_FromStringAndSize(out, written);
    PyMem_Free(out);
    return result;
}

/* csv_cell(text) -> str */
static PyObject *
py_csv_cell(PyObject *self, PyObject *args)
{
    const char *src;
    Py_ssize_t len;
    if (!PyArg_ParseTuple(args, "s#", &src, &len)) {
        return NULL;
    }

    int dangerous = 0;
    if (len > 0) {
        char first = src[0];
        dangerous = (first == '=' || first == '+' || first == '-' || first == '@'
                     || first == '\t' || first == '\r' || first == '\n');
    }
    if (!dangerous) {
        return PyUnicode_FromStringAndSize(src, len);
    }

    char *out = (char *)PyMem_Malloc((size_t)len + 2);
    if (out == NULL) {
        return PyErr_NoMemory();
    }
    out[0] = '\'';
    memcpy(out + 1, src, (size_t)len);
    out[len + 1] = '\0';

    PyObject *result = PyUnicode_FromStringAndSize(out, len + 1);
    PyMem_Free(out);
    return result;
}

/* truncate_utf8(text, max_chars) -> str
 *
 * max_chars 按 Unicode 码点计；只截断在 UTF-8 序列边界上，不会产生半个字符。
 */
static PyObject *
py_truncate_utf8(PyObject *self, PyObject *args)
{
    const char *src;
    Py_ssize_t len;
    Py_ssize_t max_chars;
    if (!PyArg_ParseTuple(args, "s#n", &src, &len, &max_chars)) {
        return NULL;
    }
    if (max_chars < 0) {
        max_chars = 0;
    }

    Py_ssize_t chars = 0;
    Py_ssize_t cut = len;
    int found_end = 0;

    for (Py_ssize_t i = 0; i < len; ) {
        unsigned char c = (unsigned char)src[i];
        Py_ssize_t step = 1;
        if ((c & 0x80) == 0x00) {
            step = 1;
        } else if ((c & 0xE0) == 0xC0) {
            step = 2;
        } else if ((c & 0xF0) == 0xE0) {
            step = 3;
        } else if ((c & 0xF8) == 0xF0) {
            step = 4;
        } else {
            step = 1;   /* 非法首字节：按单字节前进，保持边界安全 */
        }
        if (i + step > len) {
            break;      /* 末尾有不完整序列，直接停在这里 */
        }
        if (chars == max_chars) {
            cut = i;
            found_end = 1;
            break;
        }
        chars++;
        i += step;
    }
    if (!found_end) {
        cut = len;
    }

    return PyUnicode_FromStringAndSize(src, cut);
}

static PyMethodDef rssnative_methods[] = {
    {"collapse_whitespace", py_collapse_whitespace, METH_VARARGS,
     "Collapse runs of whitespace into a single space and strip both ends."},
    {"csv_cell", py_csv_cell, METH_VARARGS,
     "Prefix spreadsheet formula prefixes so the value stays text."},
    {"truncate_utf8", py_truncate_utf8, METH_VARARGS,
     "Truncate to a number of characters without splitting UTF-8 sequences."},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef rssnative_module = {
    PyModuleDef_HEAD_INIT,
    "rssnative",
    "Optional native helpers for RSS Aggregator (string hot paths only).",
    -1,
    rssnative_methods
};

PyMODINIT_FUNC
PyInit_rssnative(void)
{
    return PyModule_Create(&rssnative_module);
}

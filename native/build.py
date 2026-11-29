"""构建可选的 C 加速模块。

用法：
    python native/build.py            # 编译到项目根目录
    python native/build.py --check    # 只检查环境，不编译

没有 C 编译器时脚本会给出明确提示并返回非 0，但**不会**影响应用运行：
`app/native.py` 在导入失败时会自动回退到纯 Python 实现。
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def find_compiler():
    for name in ("cc", "gcc", "clang", "cl"):
        found = shutil.which(name)
        if found:
            return found
    return None


def main(argv):
    check_only = "--check" in argv

    compiler = find_compiler()
    print(f"编译器: {compiler or '未找到'}")
    if compiler is None:
        print(
            "没有找到 C 编译器（gcc / clang / cc / MSVC 的 cl）。\n"
            "本项目在缺少原生模块时会自动使用纯 Python 实现，功能不受影响；\n"
            "要启用加速请先安装编译器，再重新运行本脚本。"
        )
        return 2

    if check_only:
        print("环境检查通过（未编译）。")
        return 0

    try:
        from setuptools import Extension, setup
    except ImportError:
        print("缺少 setuptools，无法构建。请 pip install setuptools 后重试。")
        return 3

    os.chdir(ROOT)
    sys.argv = [
        "build.py", "build_ext", "--inplace",
    ]
    setup(
        name="rssnative",
        version="2.1.3",
        ext_modules=[Extension("rssnative", sources=[os.path.join("native", "rssnative.c")])],
        script_args=sys.argv[1:],
    )
    print("构建完成：rssnative 已就绪，重新启动应用即会启用。")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

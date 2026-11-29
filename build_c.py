"""构建 C 实现：桌面版 rssagg.exe + 命令行版 rssagg-cli.exe。

用法：
    python build_c.py                # 编译两个目标
    python build_c.py --test         # 编译并运行 C 单元测试
    python build_c.py --run          # 编译并启动桌面版
    python build_c.py --cli ARGS     # 编译并运行命令行版

工具链：zig（pip install ziglang）→ gcc/clang → MSVC cl。
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(ROOT, "src")

CORE = ["util.c", "config.c", "store.c", "crypto.c", "opml.c", "fetch.c", "auth.c",
        "update.c", "ai.c", "server.c", "summaries.c"]
GUI = ["app_main.c"] + CORE + ["webview_host.cpp"]
NATIVE_GUI = ["gui.c"] + CORE
CLI = ["cli.c"] + CORE
TEST = ["test_core.c", "util.c", "config.c", "store.c", "crypto.c", "opml.c"]

GUI_OUT = os.path.join(ROOT, "rssagg" + (".exe" if os.name == "nt" else ""))
NATIVE_OUT = os.path.join(ROOT, "rssagg-native" + (".exe" if os.name == "nt" else ""))
CLI_OUT = os.path.join(ROOT, "rssagg-cli" + (".exe" if os.name == "nt" else ""))
TEST_OUT = os.path.join(ROOT, "test_core" + (".exe" if os.name == "nt" else ""))

GUI_LIBS = ["-lwinhttp", "-lws2_32", "-lshell32", "-luser32", "-lole32", "-loleaut32",
            "-ladvapi32", "-luuid", "-lshlwapi", "-lgdi32", "-lcomctl32"]
WEBVIEW_DIR = os.path.join(ROOT, "third_party", "webview2")
WEBVIEW_LIB = os.path.join(WEBVIEW_DIR, "WebView2Loader.dll.lib")
NATIVE_LIBS = ["-lwinhttp", "-lws2_32", "-lcomctl32", "-lcomdlg32", "-lshell32", "-luser32", "-lgdi32", "-lole32"]
CLI_LIBS = ["-lwinhttp", "-lws2_32"]


def find_compiler():
    try:
        import ziglang

        candidate = os.path.join(
            os.path.dirname(ziglang.__file__),
            "zig.exe" if os.name == "nt" else "zig",
        )
        if os.path.exists(candidate):
            return [candidate, "cc"]
    except ImportError:
        pass
    zig = shutil.which("zig")
    if zig:
        return [os.path.abspath(zig), "cc"]
    for name in ("gcc", "clang", "cc"):
        found = shutil.which(name)
        if found:
            return [os.path.abspath(found)]
    if shutil.which("cl"):
        return [shutil.which("cl")]
    return None


def build(cc, sources, output, libs, cxx=False, includes=None, extra_objects=None):
    """编译并链接。

    cxx=True 时按文件后缀分别编译（.c 用 C11，.cpp 用 C++17），再用 C++ 驱动链接，
    因为 zig 的 c++ 驱动不接受把 -std=c++17 传给 .c 文件。
    """
    if not cxx:
        cmd = list(cc) + ["-std=c11", "-O2", "-Wall", "-Wextra"]
        cmd += [os.path.join(SRC, name) for name in sources]
        cmd += ["-o", output]
        if os.name == "nt":
            cmd += libs
        proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
        if proc.returncode != 0:
            print("编译失败:", " ".join(os.path.basename(s) for s in sources))
            print(proc.stderr[-4000:] if proc.stderr else "")
            return False
        warnings = [line for line in proc.stderr.splitlines() if "warning:" in line]
        if warnings:
            print(f"  警告 {len(warnings)} 条: {warnings[0].strip()[:120]}")
        print(f"  {os.path.basename(output):18} {os.path.getsize(output) / 1024:7.1f} KB")
        return True

    import tempfile

    work = tempfile.mkdtemp(prefix="rssagg-obj-")
    objects = []
    try:
        for name in sources:
            source = os.path.join(SRC, name)
            obj = os.path.join(work, name.replace("/", "_") + ".o")
            if name.endswith(".cpp"):
                cmd = [cc[0], "c++", "-std=c++17", "-O2"]
                for include in includes or []:
                    cmd += ["-I", include]
                cmd += ["-c", source, "-o", obj]
            else:
                cmd = list(cc) + ["-std=c11", "-O2", "-c", source, "-o", obj]
            proc = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
            if proc.returncode != 0:
                print(f"编译失败: {name}")
                print(proc.stderr[-4000:] if proc.stderr else "")
                return False
            objects.append(obj)

        link = [cc[0], "c++"] + objects + ["-o", output]
        for include in includes or []:
            link += ["-I", include]
        if os.name == "nt":
            link += libs
        link += extra_objects or []
        proc = subprocess.run(link, capture_output=True, text=True, errors="replace")
        if proc.returncode != 0:
            print("链接失败:")
            print(proc.stderr[-4000:] if proc.stderr else "")
            return False
        print(f"  {os.path.basename(output):18} {os.path.getsize(output) / 1024:7.1f} KB")
        return True
    finally:
        import shutil as _shutil

        _shutil.rmtree(work, ignore_errors=True)


def main(argv):
    cc = find_compiler()
    if cc is None:
        print("没有可用编译器。可执行 pip install ziglang 后重试。")
        return 2
    print("工具链:", " ".join(cc))

    ok = build(cc, GUI, GUI_OUT, GUI_LIBS, cxx=True,
               includes=[WEBVIEW_DIR], extra_objects=[WEBVIEW_LIB] if os.path.exists(WEBVIEW_LIB) else [])
    ok = build(cc, NATIVE_GUI, NATIVE_OUT, NATIVE_LIBS) and ok
    ok = build(cc, CLI, CLI_OUT, CLI_LIBS) and ok
    if not ok:
        return 3

    dll = os.path.join(WEBVIEW_DIR, "WebView2Loader.dll")
    if os.path.exists(dll):
        shutil.copyfile(dll, os.path.join(ROOT, "WebView2Loader.dll"))

    if "--test" in argv:
        if not build(cc, TEST, TEST_OUT, []):
            return 4
        return subprocess.call([TEST_OUT], cwd=ROOT)

    if "--run" in argv:
        return subprocess.call([GUI_OUT], cwd=ROOT)

    if "--cli" in argv:
        index = argv.index("--cli")
        return subprocess.call([CLI_OUT] + argv[index + 1:], cwd=ROOT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

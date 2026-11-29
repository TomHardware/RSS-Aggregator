"""编译 TypeScript 界面（esbuild）。

用法：
    python build_ui.py            # 编译 ui/app.ts -> ui/app.js
    python build_ui.py --watch    # 监听改动（开发用）

esbuild 二进制查找顺序：
1. 环境变量 ESBUILD_BINARY
2. 项目内 tools/esbuild/esbuild.exe
3. 工作区 _tools/esbuild/package/esbuild.exe
4. PATH 上的 esbuild
"""
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.abspath(__file__))
ENTRY = os.path.join(ROOT, "ui", "app.ts")
OUTPUT = os.path.join(ROOT, "ui", "app.js")


def find_esbuild():
    candidates = []
    if os.environ.get("ESBUILD_BINARY"):
        candidates.append(os.environ["ESBUILD_BINARY"])
    candidates.append(os.path.join(ROOT, "tools", "esbuild", "esbuild.exe"))
    candidates.append(os.path.join(os.path.dirname(ROOT), "_tools", "esbuild", "package",
                                   "esbuild.exe"))
    found = shutil.which("esbuild")
    if found:
        candidates.append(found)
    for candidate in candidates:
        if candidate and os.path.exists(candidate):
            return candidate
    return None


def main(argv):
    esbuild = find_esbuild()
    if esbuild is None:
        print("找不到 esbuild。安装方式（任选其一）：")
        print("  * 下载 @esbuild/win32-x64 并把 esbuild.exe 放到 tools/esbuild/")
        print("  * 设置环境变量 ESBUILD_BINARY 指向可执行文件")
        return 2

    if not os.path.exists(ENTRY):
        print(f"缺少入口文件: {ENTRY}")
        return 3

    command = [esbuild, ENTRY, "--bundle", "--minify", "--target=es2020",
               f"--outfile={OUTPUT}"]
    if "--watch" in argv:
        command.append("--watch")
    print("编译:", " ".join(os.path.basename(part) if i == 0 else part
                            for i, part in enumerate(command)))
    result = subprocess.run(command)
    if result.returncode != 0:
        return result.returncode
    if os.path.exists(OUTPUT):
        print(f"  ui/app.js  {os.path.getsize(OUTPUT) / 1024:.1f} KB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

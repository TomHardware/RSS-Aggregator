"""C 桌面版的统一测试入口。

全部临时产物写到项目外的 _test-artifacts/，运行结束后项目目录保持干净。

套件：
1. C 单元测试（字符串 / 配置 / 存储 / 密码学 / OPML / BOM 容错）
2. 命令行自检与 OPML 往返
3. 桌面界面冒烟：在隔离目录里启动 GUI 并自截图，确认能创建窗口并渲染
"""
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))
ARTIFACTS = os.environ.get("RSSAGG_ARTIFACTS_DIR") or os.path.join(
    os.path.dirname(ROOT), "_test-artifacts"
)
GUI = os.path.join(ROOT, "rssagg-native.exe" if os.name == "nt" else "rssagg-native")
CLI = os.path.join(ROOT, "rssagg-cli.exe" if os.name == "nt" else "rssagg-cli")


def run(label, cmd, cwd, env):
    print(f"\n===== {label} =====")
    proc = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True,
                          errors="replace", timeout=300)
    output = proc.stdout + proc.stderr
    tail = "\n".join(output.rstrip().splitlines()[-14:])
    print(tail)
    return proc.returncode, output


def main():
    os.makedirs(ARTIFACTS, exist_ok=True)
    env = dict(os.environ, RSSAGG_ARTIFACTS_DIR=ARTIFACTS, PYTHONIOENCODING="utf-8")
    results = []

    # 1) 构建 + C 单元测试（工作目录放到项目外）
    unit_dir = tempfile.mkdtemp(prefix="c-unit-", dir=ARTIFACTS)
    code, output = run("C 单元测试", [sys.executable, os.path.join(ROOT, "build_c.py"),
                                     "--test"], unit_dir, env)
    results.append(("C 单元测试", code, output))
    shutil.rmtree(unit_dir, ignore_errors=True)

    # 2) 命令行自检与 OPML 往返
    cli_dir = tempfile.mkdtemp(prefix="c-cli-", dir=ARTIFACTS)
    code, output = run("命令行自检", [CLI, "--selftest"], cli_dir, env)
    results.append(("命令行自检", code, output))

    opml_dir = tempfile.mkdtemp(prefix="c-opml-", dir=ARTIFACTS)
    os.makedirs(os.path.join(opml_dir, "data"), exist_ok=True)
    with open(os.path.join(opml_dir, "config.yaml"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("app:\n  name: \"RSS Aggregator\"\ndatabase:\n  data_dir: data\n")
    steps = [
        [CLI, "--add-source", "示例源", "http://example.com/feed"],
        [CLI, "--export-opml", "feeds.opml"],
        [CLI, "--import-opml", "feeds.opml"],
        [CLI, "--count"],
    ]
    ok = True
    outputs = []
    for step in steps:
        proc = subprocess.run(step, cwd=opml_dir, env=env, capture_output=True, text=True,
                              errors="replace")
        outputs.append(proc.stdout.strip())
        ok = ok and proc.returncode == 0
    print("\n===== OPML 往返 =====")
    for line in outputs:
        print("  " + line.replace("\n", "\n  "))
    results.append(("OPML 往返", 0 if ok else 1, "\n".join(outputs)))
    shutil.rmtree(opml_dir, ignore_errors=True)

    # 3) 桌面界面冒烟：隔离目录 + 自截图
    gui_dir = tempfile.mkdtemp(prefix="c-gui-", dir=ARTIFACTS)
    os.makedirs(os.path.join(gui_dir, "data"), exist_ok=True)
    with open(os.path.join(gui_dir, "data", "sources.tsv"), "w", encoding="utf-8",
              newline="\n") as fh:
        fh.write("1\t测试源\thttp://example.com/feed\tGeneral\t30\t1\t0\n")
    with open(os.path.join(gui_dir, "data", "articles.tsv"), "w", encoding="utf-8",
              newline="\n") as fh:
        fh.write("1\t1\t界面冒烟测试\thttp://example.com/1\t摘要内容\t1764300000\t0\t0\n")
    with open(os.path.join(gui_dir, "config.yaml"), "w", encoding="utf-8", newline="\n") as fh:
        fh.write("app:\n  name: \"RSS Aggregator\"\ndatabase:\n  data_dir: data\n"
                 "gui:\n  width: 900\n  height: 600\n")
    shot = os.path.join(gui_dir, "shot.bmp")
    code, output = run("原生界面冒烟（备用前端）", [GUI, "--screenshot", shot], gui_dir, env)
    shot_ok = os.path.exists(shot) and os.path.getsize(shot) > 20000
    print(f"  截图产出: {'ok' if shot_ok else 'failed'} "
          f"({os.path.getsize(shot) if os.path.exists(shot) else 0} bytes)")
    results.append(("原生界面冒烟（备用前端）", 0 if (code == 0 or shot_ok) and shot_ok else 1, output))
    shutil.rmtree(gui_dir, ignore_errors=True)

    # 4) 界面与 AI：真实浏览器渲染 + 点击 AI 总结
    ui_test = os.path.join(ROOT, "tests", "test_ui_ai.py")
    if os.path.exists(ui_test):
        code, output = run("界面与 AI 集成", [sys.executable, ui_test], ROOT, env)
        results.append(("界面与 AI 集成", code, output))

    landing_test = os.path.join(ROOT, "tests", "test_landing.py")
    if os.path.exists(landing_test):
        code, output = run("介绍页", [sys.executable, landing_test], ROOT, env)
        results.append(("介绍页", code, output))

    # 清理项目内可能残留的测试目录
    cleaned = []
    for name in os.listdir(ROOT):
        if name.startswith("test_") and os.path.isdir(os.path.join(ROOT, name)):
            shutil.rmtree(os.path.join(ROOT, name), ignore_errors=True)
            cleaned.append(name)

    print("\n" + "=" * 60)
    failed = 0
    for name, code, _ in results:
        status = "OK  " if code == 0 else "FAIL"
        if code != 0:
            failed += 1
        print(f"  {status} {name}")
    print(f"产物目录: {ARTIFACTS}")
    print(f"项目内清理: {cleaned if cleaned else '无残留'}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())

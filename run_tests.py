
import os
import shutil
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.abspath(__file__))
TESTS = os.path.join(REPO, "tests")
ARTIFACTS = os.environ.get("RSSAGG_ARTIFACTS_DIR") or os.path.join(
    os.path.dirname(REPO), "_test-artifacts"
)

SUITES = [
    "test_bugfixes",
    "test_v13_bugs",
    "test_v14_bugs",
    "test_v2_bugs",
    "test_v202_bugs",
    "test_v204_bugs",
    "test_v205_bugs",
    "test_v206_bugs",
    "test_v207_bugs",
    "test_v208_bugs",
    "test_v209_bugs",
    "test_v2091_palette",
    "test_v210_bugs",
    "test_v211_bugs",
    "test_v212_bugs",
    "test_e2e_smoke",
    "test_debug_reloader",
]


def clean_project():
    """兜底：删除项目目录里的运行时产物。"""
    removed = []
    for dirpath, dirnames, filenames in os.walk(REPO):
        dirnames[:] = [d for d in dirnames if d != ".git"]
        for name in list(dirnames):
            if name in {"__pycache__", "data"}:
                path = os.path.join(dirpath, name)
                shutil.rmtree(path, ignore_errors=True)
                removed.append(os.path.relpath(path, REPO))
        for name in filenames:
            if name.endswith((".pyc", ".log")) or name.endswith(".db"):
                path = os.path.join(dirpath, name)
                try:
                    os.remove(path)
                    removed.append(os.path.relpath(path, REPO))
                except OSError:
                    pass
    return removed


def main(argv):
    wanted = [token for token in argv[1:] if not token.startswith("-")]
    suites = [name for name in SUITES
              if not wanted or any(token in name for token in wanted)]

    os.makedirs(ARTIFACTS, exist_ok=True)
    env = dict(os.environ)
    env["PYTHONDONTWRITEBYTECODE"] = "1"
    env["RSSAGG_ARTIFACTS_DIR"] = ARTIFACTS
    env.setdefault("PYTHONIOENCODING", "utf-8")

    total = failed = 0
    results = []
    for index, name in enumerate(suites, 1):
        path = os.path.join(TESTS, name + ".py")
        if not os.path.exists(path):
            continue
        workdir = os.path.join(ARTIFACTS, f"run-{name}")
        os.makedirs(workdir, exist_ok=True)
        started = time.time()
        print(f"[{index}/{len(suites)}] {name} ...", flush=True)
        proc = subprocess.run(
            [sys.executable, path] + ([REPO] if name == "test_debug_reloader" else []),
            cwd=workdir, env=env, capture_output=True, text=True, errors="replace",
        )
        elapsed = time.time() - started
        output = proc.stdout + proc.stderr
        # 两套脚本输出格式不同，先识别它们各自的「成功」标记
        simple = None
        if name == "test_e2e_smoke":
            simple = (1, 1, 0) if "冒烟测试全部通过" in output else (0, 1, 1)
        elif name == "test_debug_reloader":
            simple = (1, 1, 0) if "结果: 正确" in output else (0, 1, 1)

        line = next((row for row in reversed(output.splitlines()) if "PASSED" in row), "")
        if simple is not None:
            total += simple[0]
            failed += simple[2]
            results.append((name, simple[0], simple[1], simple[2], elapsed))
            verdict = "OK" if simple[2] == 0 else "FAIL"
            print(f"    {verdict}（{simple[0]}/{simple[1]}）  ({elapsed:.1f}s)")
            continue
        if "PASSED" in line:
            parts = line.split()
            try:
                passed = int(parts[1])
                total_all = int(parts[3])
                bad = int(parts[6]) if len(parts) > 6 else 0
            except (IndexError, ValueError):
                passed, total_all, bad = 0, 0, 1
            total += passed
            failed += bad
            results.append((name, passed, total_all, bad, elapsed))
            print(f"    PASSED {passed}/{total_all}  FAILED {bad}  ({elapsed:.1f}s)")
        else:
            failed += 1
            results.append((name, 0, 0, 1, elapsed))
            print(f"    无法解析结果，输出末尾：\n{output[-800:]}")

    removed = clean_project()
    print("\n" + "=" * 68)
    for name, passed, total_all, bad, elapsed in results:
        flag = "OK  " if bad == 0 else "FAIL"
        print(f"  {flag} {name:22} {passed:3}/{total_all:<3} ({elapsed:.1f}s)")
    print("=" * 68)
    print(f"合计 {total} 通过 / {failed} 失败")
    print(f"测试产物目录: {ARTIFACTS}")
    print(f"项目内清理: {removed if removed else '无残留'}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

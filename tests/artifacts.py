"""测试运行时产物统一放到项目外的独立目录。

目标：运行完测试后，项目目录里不出现任何运行时产物（`__pycache__`、
`data/`、`*.log`、临时数据库）。所有中间文件都落到项目同级（或环境变量
指定）的 `_test-artifacts/` 下，便于整体清理，也不会被误提交。

可用环境变量：
* `RSSAGG_ARTIFACTS_DIR`：指定产物根目录（默认 `<项目同级>/_test-artifacts`）；
* `RSSAGG_KEEP_ARTIFACTS=1`：保留产物（默认在进程退出时清空本次运行的子目录）。
"""
import atexit
import os
import shutil
import sys
import tempfile
import uuid

_CREATED = []


def repo_root():
    return os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def artifacts_root():
    """产物根目录：默认在项目**外面**，避免污染仓库。"""
    configured = os.environ.get("RSSAGG_ARTIFACTS_DIR")
    if configured:
        root = os.path.abspath(configured)
    else:
        root = os.path.join(os.path.dirname(repo_root()), "_test-artifacts")
    os.makedirs(root, exist_ok=True)
    return root


def new_workdir(prefix="run-"):
    """在产物目录下新建一个独立子目录（替代 tempfile.mkdtemp 的系统临时目录）。"""
    path = tempfile.mkdtemp(prefix=prefix, dir=artifacts_root())
    _CREATED.append(path)
    return path


def disable_bytecode():
    """禁止生成 __pycache__，这是项目里最容易残留的产物。"""
    sys.dont_write_bytecode = True
    os.environ.setdefault("PYTHONDONTWRITEBYTECODE", "1")


def cleanup(path=None):
    """删除指定目录（默认删除本次运行创建的全部目录）。"""
    targets = [path] if path else list(_CREATED)
    for target in targets:
        shutil.rmtree(target, ignore_errors=True)
    if not path:
        _CREATED.clear()


def assert_project_clean(exclude=(".git", "__pycache__")):
    """检查项目目录里没有运行时产物；返回发现的路径列表。"""
    root = repo_root()
    found = []
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d not in {".git"}]
        for name in filenames:
            if name.endswith((".pyc", ".pyo", ".db", ".sqlite3", ".log")):
                found.append(os.path.relpath(os.path.join(dirpath, name), root))
        for name in list(dirnames):
            if name in {"data", "__pycache__"}:
                found.append(os.path.relpath(os.path.join(dirpath, name), root) + "/")
    return found


def _cleanup_at_exit():
    if os.environ.get("RSSAGG_KEEP_ARTIFACTS") == "1":
        return
    cleanup()


atexit.register(_cleanup_at_exit)

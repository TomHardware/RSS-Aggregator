"""v2.1.2：视图分页、vim 跳转、空状态 CTA 与「测试产物外置」的验证用例。"""
import json
import os
import re
import sys
import time
import traceback

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if REPO not in sys.path:
    sys.path.insert(0, REPO)
sys.path.insert(0, os.path.join(REPO, "tests"))

from test_bugfixes import SAMPLE_RSS, add_source_via_model, fake_response, make_env  # noqa: E402

TESTS = []


def test(fn):
    TESTS.append(fn)
    return fn


def _seed(app, count=7):
    from datetime import timedelta

    from app import db
    from app.models import Article, utcnow

    with app.app_context():
        source = add_source_via_model(name="分页源", url="http://page.example/feed")
        source.category = "Tech"
        db.session.commit()
        now = utcnow()
        for index in range(count):
            db.session.add(Article(
                title=f"分页文章 {index}", link=f"http://page.example/{index}",
                source_id=source.id, published=now - timedelta(minutes=index),
                read=(index % 2 == 0), bookmarked=(index < 2),
                summary="摘要内容" * 40,
            ))
        db.session.commit()


# --------------------------------------------------------------------------- #
# 1. 缺陷修复：分页接口必须遵守视图
# --------------------------------------------------------------------------- #
@test
def test_api_articles_respects_view():
    """视图内「加载更多」不能跳出当前视图。"""
    env = make_env()
    try:
        app = env.app()
        _seed(app, 7)
        client = app.test_client()

        unread = client.get("/api/articles?view=unread&limit=3").get_json()
        assert unread["total"] == 3, unread["total"]

        starred = client.get("/api/articles?view=starred&limit=10").get_json()
        assert starred["total"] == 2, starred["total"]

        today = client.get("/api/articles?view=today&limit=10").get_json()
        assert today["total"] == 7, today["total"]
    finally:
        env.close()


@test
def test_api_view_pagination_stays_in_view():
    env = make_env()
    try:
        app = env.app()
        _seed(app, 7)
        client = app.test_client()
        page1 = client.get("/api/articles?view=unread&limit=2&page=1").get_json()
        page2 = client.get("/api/articles?view=unread&limit=2&page=2").get_json()
        titles = [item["title"] for item in page1["items"] + page2["items"]]
        assert len(titles) == 3, titles
        # 未读视图里不应出现已读文章（偶数序号为已读）
        for title in titles:
            index = int(title.split()[-1])
            assert index % 2 == 1, f"已读文章出现在未读视图: {title}"
    finally:
        env.close()


@test
def test_search_function_supports_today_view():
    from app.search import search_articles

    env = make_env()
    try:
        app = env.app()
        _seed(app, 3)
        with app.app_context():
            page = search_articles("", view="today", page=1, per_page=10)
            assert page.total == 3, page.total
            older = search_articles("", view=None, page=1, per_page=10)
            assert older.total == 3
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 2. 新增：vim 视图跳转与空状态 CTA
# --------------------------------------------------------------------------- #
@test
def test_vim_view_shortcuts_wired():
    js = open(os.path.join(REPO, "app", "static", "app.js"), encoding="utf-8").read()
    assert "viewRoutes" in js, "缺少视图跳转映射"
    assert "gPending" in js, "缺少 g 前缀状态"
    for route in ("'/?view=unread'", "'/?view=starred'", "'/?view=today'"):
        assert route in js, f"缺少视图跳转目标 {route}"
    body = open(os.path.join(REPO, "app", "web", "templates", "index.html"), encoding="utf-8").read()
    assert "shortcut_goto" in body, "快捷键说明里没有 g 键"


@test
def test_view_empty_state_offers_next_step():
    env = make_env()
    try:
        app = env.app()
        with app.app_context():
            from app import db

            db.create_all()
            add_source_via_model(name="空源", url="http://empty212.example/feed")

        client = app.test_client()
        for view in ("all", "unread", "starred", "today"):
            url = "/" if view == "all" else f"/?view={view}"
            body = client.get(url).data.decode("utf-8")
            assert "view-empty-cta" in body, f"{view} 空状态没有下一步动作"
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 3. 测试产物外置（本轮明确要求）
# --------------------------------------------------------------------------- #
@test
def test_artifacts_module_keeps_files_outside_project():
    sys.path.insert(0, os.path.join(REPO, "tests"))
    import artifacts

    root = artifacts.artifacts_root()
    assert not os.path.abspath(root).startswith(os.path.abspath(REPO)), \
        f"产物目录不能在项目内: {root}"

    path = artifacts.new_workdir(prefix="verify-")
    try:
        project = os.path.abspath(REPO)
        assert not os.path.abspath(path).startswith(project), "工作目录跑进项目里了"
        with open(os.path.join(path, "x.txt"), "w", encoding="utf-8") as fh:
            fh.write("ok")
    finally:
        artifacts.cleanup(path)
    assert not os.path.exists(path), "cleanup 没有删除目录"


@test
def test_bytecode_writing_disabled_in_tests():
    import artifacts

    artifacts.disable_bytecode()
    assert sys.dont_write_bytecode is True, "没有禁止生成 __pycache__"
    assert os.environ.get("PYTHONDONTWRITEBYTECODE") == "1"


@test
def test_test_env_uses_external_artifacts():
    """Env 创建的临时目录必须在项目外。"""
    env = make_env()
    try:
        assert not os.path.abspath(env.tmp).startswith(os.path.abspath(REPO)), env.tmp
    finally:
        env.close()


@test
def test_project_tree_has_no_runtime_artifacts():
    """交付前项目里不应有数据库或日志。

    __pycache__ 属于可再生的字节码，由 run_tests.py 与导出脚本负责排除，
    这里只盯住会泄露数据、体积又大的数据库与日志文件。
    """
    problems = []
    for dirpath, dirnames, filenames in os.walk(REPO):
        dirnames[:] = [d for d in dirnames if d not in {".git", "__pycache__"}]
        for name in filenames:
            if name.endswith((".db", ".sqlite3", ".log")):
                problems.append(os.path.relpath(os.path.join(dirpath, name), REPO))
    assert not problems, f"项目内残留数据库或日志: {problems[:5]}"


@test
def test_run_tests_entrypoint_exists_and_cleans():
    path = os.path.join(REPO, "run_tests.py")
    assert os.path.exists(path), "缺少统一测试入口 run_tests.py"
    source = open(path, encoding="utf-8").read()
    assert "def clean_project" in source, "入口没有兜底清理"
    assert "PYTHONDONTWRITEBYTECODE" in source, "入口没有禁止字节码"
    assert "RSSAGG_ARTIFACTS_DIR" in source, "入口没有把产物目录指到项目外"
    assert "cwd=workdir" in source, "套件没有在独立工作目录里运行"


# --------------------------------------------------------------------------- #
# 4. 版本与文案
# --------------------------------------------------------------------------- #
@test
def test_version_and_docs_are_consistent():
    from app.version import __version__

    assert __version__ == "2.1.2", __version__
    changelog = open(os.path.join(REPO, "CHANGELOG.md"), encoding="utf-8").read()
    assert f"## [{__version__}]" in changelog
    for name in ("README.md", "README-zh.md"):
        assert __version__ in open(os.path.join(REPO, name), encoding="utf-8").read()


@test
def test_i18n_keys_are_complete():
    from app.i18n import TRANSLATIONS

    zh, en = TRANSLATIONS["zh"], TRANSLATIONS["en"]
    assert set(zh) == set(en), f"语言键不一致: {sorted(set(zh) ^ set(en))[:10]}"
    used = set()
    template_dir = os.path.join(REPO, "app", "web", "templates")
    for name in os.listdir(template_dir):
        if name.endswith(".html"):
            used |= set(re.findall(r"_\(\s*['\"]([a-z0-9_]+)['\"]",
                                   open(os.path.join(template_dir, name), encoding="utf-8").read()))
    missing = sorted(key for key in used if key not in zh)
    assert not missing, f"缺少翻译: {missing}"


@test
def test_healthz_reports_new_version():
    from app.version import __version__

    env = make_env()
    try:
        app = env.app()
        resp = app.test_client().get("/healthz")
        assert resp.status_code == 200 and __version__ in resp.data.decode()
    finally:
        env.close()


def main():
    passed, failed = [], []
    for fn in TESTS:
        started = time.time()
        try:
            fn()
        except Exception as exc:  # noqa: BLE001
            failed.append((fn.__name__, exc))
            print(f"FAIL  {fn.__name__}  ({time.time() - started:.1f}s)\n      {type(exc).__name__}: {exc}")
            if os.environ.get("RSSAGG_TRACE"):
                traceback.print_exc()
        else:
            passed.append(fn.__name__)
            print(f"PASS  {fn.__name__}  ({time.time() - started:.1f}s)")
    print("\n" + "=" * 72)
    print(f"PASSED {len(passed)} / {len(TESTS)}   FAILED {len(failed)}")
    for name, exc in failed:
        print(f"  - {name}: {type(exc).__name__}: {exc}")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())

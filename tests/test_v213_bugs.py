"""v2.1.3：Copilot 指出的安全修复 + C 加速层的验证用例。"""
import os
import re
import subprocess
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


# --------------------------------------------------------------------------- #
# 1. 登录限流不再信任可伪造的 X-Forwarded-For
# --------------------------------------------------------------------------- #
@test
def test_client_key_ignores_forwarded_header_by_default():
    env = make_env()
    try:
        app = env.app()
        app.config["TRUST_PROXY_HEADERS"] = False
        from app.auth import client_key

        with app.test_request_context(
            "/", headers={"X-Forwarded-For": "1.2.3.4"},
            environ_base={"REMOTE_ADDR": "10.0.0.9"},
        ):
            assert client_key() == "10.0.0.9", "默认不应采信 X-Forwarded-For"
    finally:
        env.close()


@test
def test_client_key_uses_forwarded_header_when_trusted():
    env = make_env()
    try:
        app = env.app()
        app.config["TRUST_PROXY_HEADERS"] = True
        from app.auth import client_key

        with app.test_request_context(
            "/", headers={"X-Forwarded-For": "1.2.3.4, 5.6.7.8"},
            environ_base={"REMOTE_ADDR": "10.0.0.9"},
        ):
            assert client_key() == "1.2.3.4"
    finally:
        env.close()


@test
def test_trust_proxy_defaults_off():
    import yaml

    with open(os.path.join(REPO, "config.yaml"), encoding="utf-8") as fh:
        config = yaml.safe_load(fh)
    assert config["security"]["trust_proxy_headers"] is False


# --------------------------------------------------------------------------- #
# 2. CSV 公式注入
# --------------------------------------------------------------------------- #
@test
def test_csv_cell_prefixes_dangerous_values():
    from app.exporter import csv_cell

    for raw in ("=SUM(A1)", "+1", "-2", "@cmd", "\tstart", "\rline", "\nline"):
        assert csv_cell(raw).startswith("'"), f"{raw!r} 未被防护"
    assert csv_cell("hello") == "hello"
    assert csv_cell("") == ""
    assert csv_cell(None) == ""


@test
def test_csv_export_is_sanitized():
    from app import db
    from app.models import Article

    env = make_env()
    try:
        app = env.app()
        with app.app_context():
            source = add_source_via_model(name="=恶意源", url="http://csv213.example/feed")
            db.session.add(Article(title='=HYPERLINK("http://x")', link="http://csv213.example/1",
                                   source_id=source.id, summary="+1+1"))
            db.session.commit()

        body = app.test_client().get("/export/articles.csv").data.decode("utf-8-sig")
        assert "'=恶意源" in body, body[:300]
        assert "'=HYPERLINK" in body
        assert ",=HYPERLINK" not in body
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 3. OPML 超长地址
# --------------------------------------------------------------------------- #
@test
def test_opml_rejects_overlong_url():
    from app.opml import import_opml

    env = make_env()
    try:
        app = env.app()
        long_url = "http://opml213.example/" + "a" * 600
        xml = (
            '<?xml version="1.0" encoding="UTF-8"?><opml version="2.0"><body>'
            f'<outline type="rss" text="Too long" xmlUrl="{long_url}"/>'
            '<outline type="rss" text="OK" xmlUrl="http://opml213.example/ok"/>'
            "</body></opml>"
        )
        with app.app_context():
            success, failed = import_opml(xml)
            from app.models import Source

            urls = {source.url for source in Source.query.all()}
        assert success == 1 and failed == 1, (success, failed)
        assert long_url not in urls, "超长地址不应入库"
        assert not any(len(url) == 500 for url in urls), "出现了被截断的地址"
        assert "http://opml213.example/ok" in urls
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 4. 「今天」按配置时区
# --------------------------------------------------------------------------- #
@test
def test_today_start_respects_timezone():
    from datetime import datetime, timezone

    env = make_env()
    try:
        app = env.app()
        app.config["APP_TIMEZONE"] = "Asia/Shanghai"
        from app.web.routes import _today_start

        with app.app_context():
            start = _today_start()
        assert start.tzinfo is None, "应返回 naive UTC 以匹配数据库"

        from zoneinfo import ZoneInfo

        local = datetime.now(ZoneInfo("Asia/Shanghai"))
        expected = local.replace(hour=0, minute=0, second=0, microsecond=0).astimezone(timezone.utc)
        assert abs((start - expected.replace(tzinfo=None)).total_seconds()) <= 1, (start, expected)
    finally:
        env.close()


@test
def test_today_start_falls_back_on_bad_timezone():
    env = make_env()
    try:
        app = env.app()
        app.config["APP_TIMEZONE"] = "Not/AZone"
        from app.web.routes import _today_start

        with app.app_context():
            assert _today_start().tzinfo is None
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 5. 健康检查写探测
# --------------------------------------------------------------------------- #
@test
def test_healthz_performs_write_probe():
    env = make_env()
    try:
        app = env.app()
        resp = app.test_client().get("/healthz")
        assert resp.status_code == 200, resp.data
        source = open(os.path.join(REPO, "app", "web", "routes.py"), encoding="utf-8").read()
        assert "rss_health_probe" in source, "缺少写探测"
        assert "db.engine.begin()" in source, "写探测不在事务里"
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 6. 入库异常回滚
# --------------------------------------------------------------------------- #
@test
def test_persist_rolls_back_on_dbapi_error():
    from unittest import mock

    from sqlalchemy.exc import DBAPIError

    from app import db
    from app.fetcher import _persist
    from app.models import Article

    env = make_env()
    try:
        app = env.app()
        with app.app_context():
            source = add_source_via_model(name="err", url="http://err213.example/feed")
            article = Article(title="boom", link="http://err213.example/1", source_id=source.id)

            def exploding_commit(*args, **kwargs):
                raise DBAPIError("SELECT 1", {}, Exception("disk full"))

            with mock.patch.object(db.session, "commit", side_effect=exploding_commit):
                try:
                    _persist([article])
                except DBAPIError:
                    pass
                else:
                    raise AssertionError("DBAPIError 应当继续抛出")
            assert Article.query.count() == 0
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 7. 手动刷新走后台
# --------------------------------------------------------------------------- #
@test
def test_refresh_source_uses_background_task():
    from unittest import mock

    env = make_env()
    try:
        app = env.app()
        with app.app_context():
            source_id = add_source_via_model(name="bg", url="http://bg213.example/feed").id

        called = {}

        def fake_start(source_id, source_name=None, kind="initial_fetch"):
            called["kind"] = kind
            return "task-id"

        with mock.patch("app.web.routes.start_background_fetch", side_effect=fake_start), \
             mock.patch("app.web.routes.fetch_source") as sync_fetch:
            resp = app.test_client().post(f"/refresh_source/{source_id}")

        assert resp.status_code in (301, 302)
        assert called.get("kind") == "manual_fetch", called
        assert not sync_fetch.called, "后台可用时不应同步抓取"
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 8. 原生加速层
# --------------------------------------------------------------------------- #
@test
def test_native_layer_semantics():
    from app import native

    assert native.describe() in ("native", "python")
    assert native.collapse_whitespace("  a \n\t b   c ") == "a b c"
    assert native.collapse_whitespace("") == ""
    assert native.csv_cell("=1+1") == "'=1+1"
    assert native.csv_cell("plain") == "plain"
    assert native.csv_cell(None) == ""
    assert native.truncate_utf8("中文测试内容", 4) == "中文测试"
    assert native.truncate_utf8("abc", 0) == ""


@test
def test_native_fallback_matches_python_impl():
    from app import native

    for sample in ("", "a", "  x  y  ", "中文  空白\n测试", "=", "'=x", "a\tb"):
        assert native._py_csv_cell(sample) == native.csv_cell(sample), sample
        assert native._py_truncate_utf8(sample, 3) == native.truncate_utf8(sample, 3), sample


@test
def test_native_sources_are_pure_and_present():
    c_path = os.path.join(REPO, "native", "rssnative.c")
    build_path = os.path.join(REPO, "native", "build.py")
    assert os.path.exists(c_path), "缺少 C 源码"
    assert os.path.exists(build_path), "缺少构建脚本"

    source = open(c_path, encoding="utf-8").read()
    for symbol in ("py_collapse_whitespace", "py_csv_cell", "py_truncate_utf8", "PyInit_rssnative"):
        assert symbol in source, f"C 源码缺少 {symbol}"
    for forbidden in ("socket(" , "fopen(", "sqlite3_", "system("):
        assert forbidden not in source, f"C 源码不应使用 {forbidden}"


@test
def test_build_script_degrades_gracefully():
    script = os.path.join(REPO, "native", "build.py")
    proc = subprocess.run([sys.executable, script, "--check"],
                          capture_output=True, text=True, timeout=180)
    output = proc.stdout + proc.stderr
    if "编译器: 未找到" in output:
        assert proc.returncode == 2, proc.returncode
        assert "纯 Python" in output
    else:
        assert proc.returncode in (0, 2, 3), proc.returncode


@test
def test_stats_page_reports_engine():
    env = make_env()
    try:
        app = env.app()
        body = app.test_client().get("/stats").data.decode("utf-8")
        assert "python" in body or "native" in body
    finally:
        env.close()


# --------------------------------------------------------------------------- #
# 9. 版本与文案
# --------------------------------------------------------------------------- #
@test
def test_version_and_docs_are_consistent():
    from app.version import __version__

    assert __version__ == "2.1.3", __version__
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

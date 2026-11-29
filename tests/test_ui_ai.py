"""端到端验证：本地服务 + TS/CSS 界面 + OpenAI 兼容 AI 总结。

流程：
1. 起一个 mock OpenAI 服务（/v1/chat/completions）；
2. 在隔离目录起 rssagg --headless，拿到端口与令牌；
3. 校验静态资源、/api/* 与 AI 总结；
4. 用 Edge 无头模式给界面截图，确认 TypeScript 界面真的渲染；
5. 清理。

所有产物写到项目外的 _test-artifacts/。
"""
import http.server
import json
import os
import re
import shutil
import socket
import subprocess
import tempfile
import threading
import time
import urllib.error
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BINARY = os.path.join(ROOT, "rssagg.exe" if os.name == "nt" else "rssagg")
ARTIFACTS = os.environ.get("RSSAGG_ARTIFACTS_DIR") or os.path.join(
    os.path.dirname(ROOT), "_test-artifacts"
)
EDGE = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"

PASSED, FAILED = [], []


def check(label, ok, detail=""):
    if ok:
        PASSED.append(label)
        print(f"PASS  {label}")
    else:
        FAILED.append((label, detail))
        print(f"FAIL  {label}  {detail}")


class MockOpenAI(http.server.BaseHTTPRequestHandler):
    last_request = {}

    def do_POST(self):
        length = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(length).decode("utf-8", "replace")
        MockOpenAI.last_request = {
            "path": self.path,
            "auth": self.headers.get("Authorization", ""),
            "body": body,
        }
        if self.path.endswith("/chat/completions"):
            payload = {
                "id": "chatcmpl-test",
                "object": "chat.completion",
                "choices": [
                    {
                        "index": 0,
                        "message": {"role": "assistant",
                                    "content": "1. 这是第一条要点\n2. 这是第二条要点\n3. 这是第三条要点"},
                        "finish_reason": "stop",
                    }
                ],
            }
            data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)
        else:
            self.send_error(404)

    def log_message(self, *args):
        pass


def free_port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


def request(url, method="GET", data=None, headers=None):
    req = urllib.request.Request(url, method=method, data=data, headers=headers or {})
    try:
        with urllib.request.urlopen(req, timeout=20) as response:
            return response.status, response.read().decode("utf-8", "replace")
    except urllib.error.HTTPError as exc:
        return exc.code, exc.read().decode("utf-8", "replace")


def main():
    os.makedirs(ARTIFACTS, exist_ok=True)
    workdir = tempfile.mkdtemp(prefix="ui-ai-", dir=ARTIFACTS)
    os.makedirs(os.path.join(workdir, "data"), exist_ok=True)

    with open(os.path.join(workdir, "data", "sources.tsv"), "w", encoding="utf-8",
              newline="\n") as fh:
        fh.write("1\t科技日报\thttp://demo.example/feed\tTech\t30\t1\t0\n")
    with open(os.path.join(workdir, "data", "articles.tsv"), "w", encoding="utf-8",
              newline="\n") as fh:
        fh.write("1\t1\tOpenAI 兼容接口接入完成\thttp://demo.example/1\t"
                 "C 端代理请求，前端只负责展示。\t1764300000\t0\t0\n"
                 "2\t1\tTypeScript 界面已编译\thttp://demo.example/2\t"
                 "esbuild 把 app.ts 打包成单个文件。\t1764290000\t1\t1\n")

    # mock OpenAI
    mock_port = free_port()
    server = http.server.ThreadingHTTPServer(("127.0.0.1", mock_port), MockOpenAI)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    config = os.path.join(workdir, "config.yaml")
    with open(config, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(
            'app:\n  name: "RSS Aggregator"\n'
            "database:\n  data_dir: data\n"
            "ui:\n  dir: " + os.path.join(ROOT, "ui").replace("\\", "/") + "\n"
            "ai:\n  enabled: true\n"
            f'  base_url: "http://127.0.0.1:{mock_port}/v1"\n'
            '  api_key: "test-key"\n  model: "gpt-test"\n'
        )

    port = free_port()
    proc = subprocess.Popen([BINARY, "--headless", "--config", config, "--port", str(port)],
                            cwd=workdir, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                            text=True)
    try:
        url = ""
        deadline = time.time() + 20
        while time.time() < deadline:
            line = proc.stdout.readline() if proc.stdout else ""
            if line.startswith("http://127.0.0.1:"):
                url = line.strip()
                break
        check("服务启动并打印本地地址", bool(url), url)

        match = re.search(r"token=([0-9a-f]+)", url or "")
        token = match.group(1) if match else ""
        base = f"http://127.0.0.1:{port}"

        status, html = request(base + "/")
        check("首页返回 HTML", status == 200 and "<title>RSS Aggregator</title>" in html, str(status))
        check("首页引用编译后的 JS", "/app.js" in html)

        status, js = request(base + "/app.js")
        check("TypeScript 产物可访问", status == 200 and "summarize" in js, str(status))

        status, css = request(base + "/style.css")
        check("CSS 可访问", status == 200 and "--accent" in css, str(status))

        status, _ = request(base + "/api/status")
        check("无令牌访问 API 被拒绝", status == 401, str(status))

        status, body = request(f"{base}/api/status?token={token}")
        payload = json.loads(body) if status == 200 else {}
        check("状态接口可用", status == 200 and payload.get("articles") == 2, body[:120])
        check("状态标明 AI 已配置", payload.get("ai") is True, str(payload.get("ai")))

        status, body = request(f"{base}/api/articles?token={token}")
        items = json.loads(body).get("items", []) if status == 200 else []
        check("文章接口返回两条", len(items) == 2, str(len(items)))

        # AI 总结
        status, body = request(
            f"{base}/api/summarize?token={token}",
            method="POST",
            data=json.dumps({"id": 1}).encode(),
            headers={"Content-Type": "application/json"},
        )
        result = json.loads(body) if status == 200 else {}
        check("AI 总结返回 200", status == 200, str(status))
        check("AI 总结内容正确", "第一条要点" in (result.get("summary") or ""), body[:160])

        sent = MockOpenAI.last_request
        check("请求路径符合 OpenAI 格式", sent.get("path", "").endswith("/chat/completions"),
              str(sent.get("path")))
        check("携带 Bearer 令牌", sent.get("auth", "").startswith("Bearer "), sent.get("auth", ""))
        body_json = json.loads(sent.get("body", "{}"))
        check("请求体含 model 与 messages",
              body_json.get("model") == "gpt-test" and isinstance(body_json.get("messages"), list),
              str(body_json)[:120])

        # 真实浏览器验证：Playwright 渲染、断言 DOM、点击 AI 总结并截图
        try:
            from playwright.sync_api import sync_playwright
        except ImportError:
            print("SKIP  未安装 playwright，跳过界面渲染验证")
        else:
            shot = os.path.join(workdir, "ui.png")
            with sync_playwright() as pw:
                browser = pw.chromium.launch()
                page = browser.new_page(viewport={"width": 1280, "height": 860})
                page.goto(url, wait_until="domcontentloaded")
                page.wait_for_selector(".article", timeout=15000)

                check("界面渲染出文章列表", page.locator(".article").count() == 2)
                check("界面标题正确", "RSS Aggregator" in page.title())
                check("状态栏显示篇数", page.locator("#status-line").inner_text().find("2") >= 0)

                # 选中第一篇，等待 AI 卡片
                page.locator(".article").first.click()
                page.wait_for_selector(".ai-card", timeout=10000)
                check("阅读区出现 AI 卡片", page.locator(".ai-card").count() == 1)

                # 点击生成总结
                page.locator("#btn-summarize").click()
                page.wait_for_function(
                    "() => document.querySelector('#ai-body')?.textContent?.includes('第一条要点')",
                    timeout=20000,
                )
                body = page.locator("#ai-body").inner_text()
                check("点击后展示 AI 总结", "第一条要点" in body, body[:80])

                page.screenshot(path=shot, full_page=False)
                browser.close()

            ok = os.path.exists(shot) and os.path.getsize(shot) > 20000
            check("界面截图", ok, f"{os.path.getsize(shot) if os.path.exists(shot) else 0} bytes")
            if ok:
                shutil.copyfile(shot, os.path.join(os.path.dirname(ARTIFACTS), "_ui_v2.2.0.png"))

    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
        server.shutdown()
        if FAILED:
            print("\n--- 工作目录 ---")
            print(workdir)
        else:
            shutil.rmtree(workdir, ignore_errors=True)

    print("\n" + "=" * 60)
    print(f"PASSED {len(PASSED)} / {len(PASSED) + len(FAILED)}   FAILED {len(FAILED)}")
    for label, detail in FAILED:
        print(f"  - {label}: {detail}")
    return 1 if FAILED else 0


if __name__ == "__main__":
    raise SystemExit(main())

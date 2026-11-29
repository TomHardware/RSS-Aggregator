"""介绍页测试：结构、资源与渲染。"""
import os

from playwright.sync_api import sync_playwright

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PAGE = "file:///" + os.path.join(ROOT, "docs", "index.html").replace("\\", "/")

checks = []


def check(label, ok, detail=""):
    checks.append((label, ok))
    print(("PASS  " if ok else "FAIL  ") + label + ("" if ok else f"  {detail}"))


with sync_playwright() as pw:
    browser = pw.chromium.launch()
    page = browser.new_page(viewport={"width": 1440, "height": 960})
    errors = []
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.goto(PAGE, wait_until="load")
    page.wait_for_timeout(800)

    check("标题包含 RSS Aggregator", "RSS Aggregator" in page.title())
    check("功能卡片 6 个", page.locator(".grid .card").count() == 6)
    check("架构节点 3 个", page.locator(".arch .node").count() == 3)
    check("下载卡片 3 个", page.locator(".dl-card").count() == 3)
    check("截图可用", page.evaluate(
        "() => { const i = document.querySelector('.frame img'); return !!i && i.naturalWidth > 0; }"
    ))
    check("版本徽标为 v2.2.1", "v2.2.1" in page.locator(".pill").inner_text())
    check("README 链接目标正确", "github.com/TomHardware/RSS-Aggregator" in page.content())
    check("无 JS 错误", not errors, errors[:2])
    browser.close()

failed = [c for c in checks if not c[1]]
print(f"\nPASSED {len(checks) - len(failed)} / {len(checks)}")
raise SystemExit(1 if failed else 0)

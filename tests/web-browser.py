"""Optional browser smoke; run after sh build-web.sh with Playwright + Chromium."""
from pathlib import Path
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler
from threading import Thread
import functools, os
from playwright.sync_api import sync_playwright, expect

root = Path(__file__).resolve().parents[1] / "build" / "web"
# Serve in a subdirectory so deploy paths match GitHub Pages rather than /.
handler = functools.partial(SimpleHTTPRequestHandler, directory=str(root.parent))
server=ThreadingHTTPServer(("127.0.0.1",0),handler); Thread(target=server.serve_forever,daemon=True).start()
url=f"http://127.0.0.1:{server.server_port}/web/"
try:
  with sync_playwright() as p:
    executable=os.environ.get("DAYDESK_CHROMIUM")
    browser=p.chromium.launch(executable_path=executable,headless=True,args=["--no-sandbox"])
    ctx=browser.new_context(viewport={"width":390,"height":844},accept_downloads=True)
    page=ctx.new_page()
    errors=[]; page.on("pageerror",lambda err: errors.append(str(err)))
    page.on("dialog",lambda dialog:dialog.accept())
    page.goto(url)
    expect(page.locator("#workspace")).to_be_visible()
    expect(page.locator("#offline")).to_contain_text("离线可用",timeout=15000)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    expect(page.locator("#export")).not_to_be_visible()
    expect(page.locator("h1")).to_have_text("待办")
    expect(page.locator(".journal h2")).to_have_text("随手记")
    for title in ["Review logs","Fix regression","Write unit test","Check release"]:
      page.locator("#task-input").fill(title)
      page.get_by_role("button",name="＋ 添加").click()
      expect(page.locator("#task-list")).to_contain_text(title)
    for _ in range(3):
      page.locator(".star[aria-pressed=false]").first.click()
    expect(page.locator(".star[aria-pressed=true]")).to_have_count(3)
    page.locator(".star[aria-pressed=false]").first.click()
    expect(page.locator("#status")).to_contain_text("3 项")
    page.locator(".task").first.get_by_role("checkbox").check()
    expect(page.locator("#metrics")).to_contain_text("今日完成 1")
    page.locator("#note").fill("测试：完成联调\n明天继续")
    expect(page.locator("#save-state")).to_have_text("已保存")
    page.reload()
    expect(page.locator("#note")).to_have_value("测试：完成联调\n明天继续")
    page.locator("#view-select").select_option("3")
    expect(page.locator(".task")).to_have_count(1)
    page.locator("#view-select").select_option("0")
    page.locator(".task").first.locator("summary").click()
    page.locator(".task").first.get_by_role("button",name="编辑").click()
    page.locator("#edit-input").fill("Edited task")
    page.locator("#edit-dialog").get_by_role("button",name="保存").click()
    expect(page.locator("#task-list")).to_contain_text("Edited task")
    page.locator(".task").first.locator("summary").click()
    page.locator(".task").first.get_by_role("button",name="删除").click()
    page.locator("#actions-menu summary").click()
    page.locator("#undo").click()
    expect(page.locator("#task-list")).to_contain_text("Edited task")
    page.locator("#actions-menu summary").click()
    with page.expect_download() as d:page.locator("#export").click()
    exported=d.value.path().read_text()
    assert exported.startswith("Daydesk/2") and "Edited task" in exported
    page.locator("#actions-menu summary").click()
    with page.expect_download() as d:page.locator("#download-report").click()
    assert "测试：" in d.value.path().read_text()
    # Two tabs with the same snapshot: second stale write must fail, not overwrite.
    stale=ctx.new_page();stale.goto(url);expect(stale.locator("#workspace")).to_be_visible()
    page.locator("#task-input").fill("First tab wins");page.locator("#add-form button").click()
    expect(page.locator("#task-list")).to_contain_text("First tab wins")
    stale.locator("#task-input").fill("Stale write");stale.locator("#add-form button").click()
    expect(stale.locator("#fatal")).to_be_visible()
    stale.close()
    # Offline navigation and local persistence.
    ctx.set_offline(True);page.reload()
    expect(page.locator("#workspace")).to_be_visible()
    expect(page.locator("#task-list")).to_contain_text("First tab wins")
    page.locator("#task-input").fill("Offline task");page.locator("#add-form button").click()
    expect(page.locator("#task-list")).to_contain_text("Offline task")
    ctx.set_offline(False)
    page.reload();expect(page.locator("#task-list")).to_contain_text("Offline task")
    assert not errors, errors
    browser.close()
    print("Mobile viewport, task flows, persistent notes, export, concurrent-tab protection and offline PWA passed")
finally:server.shutdown()

// Browser interactions for selection controls. Run against the built static site.
const assert = require("node:assert/strict");
const { chromium, devices } = require(process.env.TTF_PLAYWRIGHT_MODULE || "playwright");
const [url] = process.argv.slice(2);
if (!url) throw new Error("Usage: node tests/web/reading-editor.cjs SITE_URL");

(async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH });
  try {
    const context = await browser.newContext({ permissions: ["clipboard-read", "clipboard-write"] });
    const page = await context.newPage();
    const errors = [];
    page.on("pageerror", error => errors.push(error.message));
    await page.goto(url);
    const input = page.locator("#input"), menu = page.locator("#reading-menu");
    const action = id => menu.locator(`[data-control="${id}"]`);
    const done = page.getByText("변환 완료", { exact: true });
    const result = async expected => {
      await page.waitForFunction(value => document.querySelector("#output").value === value &&
        document.querySelector("#feedback").textContent === "변환 완료", expected, { timeout: 10000 });
    };
    await done.waitFor();
    await context.setOffline(true);

    // Drag across a substring, leaving its surrounding sentence unmarked.
    await input.fill("가격 21 원");
    const points = await input.evaluate(el => {
      const n = el.firstChild;
      return [3, 5].map(offset => {
        const range = document.createRange(); range.setStart(n, offset); range.collapse(true);
        const r = range.getBoundingClientRect(); return { x: r.left, y: (r.top + r.bottom) / 2 };
      });
    });
    await page.mouse.move(points[0].x, points[0].y); await page.mouse.down();
    await page.mouse.move(points[1].x, points[1].y, { steps: 6 }); await page.mouse.up();
    await action("@native").click();
    await result("가격 스물하나 원");
    assert.equal(await input.textContent(), "가격 21 원");
    const span = input.locator(".reading-span");
    assert.equal(await span.getAttribute("data-label"), "고유어 수");

    await span.click(); await action("alias").click();
    await menu.getByLabel("읽을 발음").fill("이름");
    await menu.getByRole("button", { name: "적용", exact: true }).click();
    await result("가격 이름 원");
    await span.click(); await menu.getByRole("button", { name: "지정 해제" }).click();
    await result("가격 이십일 원");
    await input.press("Control+z");
    assert.equal(await span.getAttribute("data-label"), "이름");
    await input.press("Control+Shift+z");
    assert.equal(await span.count(), 0);

    // Clipboard input uses the native parser, including escaped and protected text.
    const annotated = "한 줄\n[[국물이 맛있다]]{@pronounce} K7{케이세븐} `123{@digits}`";
    await page.evaluate(value => navigator.clipboard.writeText(value), annotated);
    await input.focus(); await input.press("Control+a"); await input.press("Control+v");
    await input.locator(".reading-span").nth(1).waitFor();
    assert.equal(await input.textContent(), "한 줄\n국물이 맛있다 K7 `123{@digits}`");
    await input.press("Control+Enter");
    await result("한 줄\n궁무리 마싣따 케이세븐 `123{@digits}`");
    await input.press("Control+a"); await input.press("Control+c");
    assert.equal(await page.evaluate(() => navigator.clipboard.readText()), await input.textContent());
    await page.locator("#clear").click();
    await input.press("Control+v");
    await input.locator(".reading-span").nth(1).waitFor();
    await input.press("Control+Enter"); await result("한 줄\n궁무리 마싣따 케이세븐 `123{@digits}`");

    // Select via keyboard, then enter the picker on a narrow screen.
    await page.setViewportSize({ width: 360, height: 740 });
    await input.fill("1234567"); await input.press("Control+a"); await input.press("Shift+F10");
    await menu.waitFor();
    const rect = await menu.boundingBox();
    assert.ok(rect.x >= 0 && rect.x + rect.width <= 360 && rect.y >= 0 && rect.y + rect.height <= 740);
    await action("groups").click();
    await menu.locator("input").fill("34");
    await menu.getByRole("button", { name: "적용", exact: true }).click();
    await done.waitFor();
    assert.equal(await span.getAttribute("data-label"), "자리 묶음 34");
    await input.fill("sample@example.com"); await input.press("Control+a");
    await action("@email").waitFor(); assert.equal(await action("@native").count(), 0);
    await input.press("Escape"); assert.ok(await menu.isHidden());

    // A quick submit must wait for an annotated text import, without losing a newline.
    await input.fill("첫 줄\n[[21]]{@native}");
    await input.press("Control+Enter");
    await result("첫 줄\n스물하나");
    assert.equal(await input.textContent(), "첫 줄\n21");
    await input.fill("{@mark:cough}");
    await input.locator(".reading-marker").filter({ hasText: "위치 표시 · cough" }).waitFor();
    await page.locator("#clear").click();
    assert.equal(await input.textContent(), "");
    assert.deepEqual(errors, []);
    await context.close();

    const mobile = await browser.newContext({ ...devices["Pixel 7"] });
    const phone = await mobile.newPage();
    await phone.goto(url);
    await phone.getByText("변환 완료", { exact: true }).waitFor();
    await mobile.setOffline(true);
    const touchEditor = phone.locator("#input");
    await touchEditor.fill("가격 21 원");
    await touchEditor.scrollIntoViewIfNeeded();
    const point = await touchEditor.evaluate(el => {
      const range = document.createRange();
      range.setStart(el.firstChild, 3); range.setEnd(el.firstChild, 5);
      const r = range.getBoundingClientRect();
      return { x: r.x + r.width / 2, y: r.y + r.height / 2 };
    });
    const touch = await mobile.newCDPSession(phone);
    await touch.send("Input.dispatchTouchEvent", { type: "touchStart", touchPoints: [point] });
    await new Promise(resolve => setTimeout(resolve, 750));
    await touch.send("Input.dispatchTouchEvent", { type: "touchEnd", touchPoints: [] });
    await phone.locator('#reading-menu [data-control="@native"]').tap();
    await phone.waitForFunction(() => document.querySelector("#output").value === "가격 스물하나 원");
    console.log("Selection, reading previews, alias, removal, undo/redo, clipboard, import, multiline and touch long-press passed offline.");
  } finally { await browser.close(); }
})().catch(error => { console.error(error); process.exitCode = 1; });

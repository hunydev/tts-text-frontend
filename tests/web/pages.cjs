// The language and control pages against a native CLI of the same revision.
const assert = require("node:assert/strict");
const { execFileSync } = require("node:child_process");
const { chromium } = require(process.env.TTF_PLAYWRIGHT_MODULE || "playwright");
const languages = require("../../web/languages.json");
const [url, cli] = process.argv.slice(2);
if (!url || !cli) throw new Error("Usage: node tests/web/pages.cjs SITE_URL NATIVE_TTF");
const native = (language, text, ...more) => execFileSync(cli,
  ["normalize", "--language", language, "--output-mode", "speech", ...more, "--", text], { encoding: "utf8" }).replace(/\n$/, "");

(async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH });
  try {
    const page = await browser.newPage(), errors = [];
    let compared = 0;
    page.on("pageerror", error => errors.push(error.message));
    page.on("request", request => assert.equal(new URL(request.url()).origin, new URL(url).origin));
    const filled = selector => page.waitForFunction(s => {
      const cells = [...document.querySelectorAll(s)];
      return cells.length && cells.every(c => c.textContent) && !document.querySelector("[aria-busy]");
    }, selector);
    const fits = async () => {
      await page.setViewportSize({ width: 360, height: 800 });
      assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), "No sideways scrolling on a phone");
      await page.setViewportSize({ width: 1280, height: 900 });
    };

    await page.goto(url + "/languages.html");
    for (const text of ["2026-03-01", "$5"]) {
      if (text !== "2026-03-01") await page.locator("#inputs").getByText(text, { exact: true }).click();
      await page.waitForFunction(() => !document.querySelector("[aria-busy]") && document.querySelector("#readings td").textContent);
      const readings = await page.locator("#readings td").allTextContents();
      assert.deepEqual(readings, languages.map(l => native(l.tag, text)), text);
      compared += readings.length;
    }
    for (const { tag, examples } of languages) {
      await page.locator(`#tongues [data-tag="${tag}"]`).click();
      await filled(".examples-list:not(.open) .said");
      const said = await page.locator(".examples-list:not(.open) .said").allTextContents();
      assert.deepEqual(said, examples.map(([, text]) => native(tag, text)), tag);
      for (const text of said) assert.ok(!/\p{Nd}/u.test(text), `A number is left: ${tag} ${text}`);
      compared += said.length;
    }
    await fits();

    await page.goto(url + "/controls.html");
    for (const tag of ["ko-KR", "en-US", "pt-PT"]) {
      await page.locator("#language").selectOption(tag);
      await filled("#controls .said");
      const written = await page.locator("#controls code").allTextContents();
      const said = await page.locator("#controls .said").allTextContents();
      assert.ok(written.length > 20);
      assert.deepEqual(said, written.map(text => native(tag, text, "--input-format", "annotated", "--invalid-control", "error")), tag);
      compared += said.length;
    }
    await fits();

    // An example opens in the normalizer with its language, mode and annotation.
    const row = page.locator("#controls .row", { hasText: "{@date}" });
    const expected = await row.locator(".said").textContent();
    await row.locator(".try").click();
    await page.waitForFunction(() => document.querySelector("#feedback")?.textContent === "변환 완료");
    assert.equal(await page.locator("#output").inputValue(), expected);
    assert.equal(await page.locator("#language").inputValue(), "pt-PT");
    assert.deepEqual(await page.locator("#language option").evaluateAll(o => o.map(x => x.value)), languages.map(l => l.tag));
    assert.deepEqual(errors, []);
    console.log(`${compared} readings on the language and control pages match the native CLI; links and mobile layout passed.`);
  } finally {
    await browser.close();
  }
})().catch(error => { console.error(error); process.exitCode = 1; });

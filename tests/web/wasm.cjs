// Run against a static HTTP server, with a native CLI built from the same revision.
const assert = require("node:assert/strict");
const { createHash } = require("node:crypto");
const { execFileSync } = require("node:child_process");
const { chromium } = require(process.env.TTF_PLAYWRIGHT_MODULE || "playwright");
const [url, cli] = process.argv.slice(2);
if (!url || !cli) throw new Error("Usage: node tests/web/wasm.cjs SITE_URL NATIVE_TTF");

const cases = [
  ["ko-KR", "Apple은 사과입니다. Please go to the 1st floor.\n₩１２,５００ / 15% 🎧"],
  ["en-US", "US$15, 2.5 kg & 42% on September 17, 2026."],
  ["ja-JP", "鉛筆を3本買った。価格は1,250円です。"],
  ["zh-CN", "仓库里有1005箱货物。温度是23°C。"],
  ["vi-VN", "Lớp có 25 học sinh. USB-C 2.0"],
  ["th-TH", "ราคา 150 บาท เวลา 09:30 น."],
  ["ar", "الساعة 12:30 والسعر ٥٠ دولارًا."],
  ["es-ES", "La Dra. Gómez atiende a 21 pacientes a las 9:30 y cobra 3,50 €."],
  ["pt-BR", "Custa R$ 3,50 e abre às 14h30 no dia 12/03/2025."],
  ["pt-PT", "São 16 pessoas e a reunião é às 18h."],
  ["it-IT", "Costa 1.250,50 € il 3 maggio."],
  ["fr-FR", "Il part à 14h30 avec 71 personnes."],
  ["de-DE", "Das kostet 3,50 € am 12.03.2025."],
  ["pt-PT", "A data é [[2024-10-08]]{@date} e o preço é [[$5]]{@currency}.", { "input-format": "annotated" }],
  ["ko-KR", "--language <script>\n-- 4294967297원과 999999999999원"],
  ["ko-KR", "내 이름은 張勳입니다. ソウル에서 🧑‍💻 ☕️", { hanja: "korean", kana: "korean", decorative: "read" }],
  ["ko-KR", "오늘 [[국물이 맛있다]]{@pronounce}고 했다.", { "input-format": "annotated" }],
  ["ko-KR", "I have 3 apples. 사과 2개.", { "foreign-sentence": "localize", matrix: "declared" }],
];

async function main() {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH });
  try {
    const ctx = await browser.newContext({ permissions: ["clipboard-read", "clipboard-write"] });
    const errors = [];
    const requests = [];
    ctx.on("request", request => requests.push([request.method(), new URL(request.url()).origin]));
    const page = await ctx.newPage();
    page.on("pageerror", e => errors.push(e.message));
    // Returning browsers can still have a fresh copy of the retired /app.js.
    // Check the actual module and stylesheet bytes loaded with this HTML.
    const uiResponses = [];
    page.on("response", response => {
      if (["script", "stylesheet"].includes(response.request().resourceType()))
        uiResponses.push(response);
    });
    await page.goto(url);
    await page.waitForFunction(() => document.querySelector("#feedback").textContent === "변환 완료");
    const uiUrls = await page.locator('script[type="module"][src], link[rel="stylesheet"]').evaluateAll(
      elements => elements.map(element => element.src || element.href)
    );
    assert.equal(uiUrls.length, 2);
    for (const assetUrl of uiUrls) {
      const response = uiResponses.find(item => item.url() === assetUrl);
      assert.ok(response, `Missing UI asset ${assetUrl}`);
      const digest = createHash("sha256").update(await response.body()).digest("hex").slice(0, 16);
      const path = new URL(assetUrl).pathname;
      const ext = path.slice(path.lastIndexOf("."));
      assert.ok(path.endsWith(`.${digest}${ext}`),
        `The page must use a content-versioned URL for ${assetUrl}`);
    }
    assert.ok(requests.every(([method, origin]) => method === "GET" && origin === new URL(url).origin),
      "Startup must only request same-origin static files");
    requests.length = 0;
    await ctx.setOffline(true);
    await page.locator("#advanced summary").click();
    for (const mode of ["text", "speech"]) {
      for (const [lang, text, policies = {}] of cases) {
        await page.locator("#clear").click();
        // Restore defaults without queuing conversions for the previous example.
        await page.evaluate(() => {
          for (const select of document.querySelectorAll("select")) select.selectedIndex = 0;
        });
        await page.locator("#language").selectOption(lang);
        await page.locator(`input[name="mode"][value="${mode === "speech" ? 1 : 0}"] + span`).click();
        const args = ["normalize", "--language", lang, "--output-mode", mode];
        for (const [key, value] of Object.entries(policies)) {
          args.push("--" + key, value);
          const name = key === "input-format" ? "format" : key.replaceAll("-", "_");
          const choice = ["hanja", "kana", "format"].includes(name) ? "1" : value;
          await page.locator(`select[name="${name}"]`).selectOption(choice);
        }
        const native = execFileSync(cli, [...args, "--", text], { encoding: "utf8" }).replace(/\n$/, "");
        await page.locator("#input").fill(text);
        await page.locator("#input").press("Control+Enter");
        await page.waitForFunction(() => document.querySelector("#feedback").textContent === "변환 완료");
        assert.equal(await page.locator("#output").inputValue(), native, `${lang} / ${mode} / ${text}`);
      }
    }
    await page.locator("#copy").click();
    assert.equal(await page.evaluate(() => navigator.clipboard.readText()), await page.locator("#output").inputValue());
    await page.locator("#clear").click();
    assert.equal(await page.locator("#output").inputValue(), "");
    assert.ok(await page.locator("#run").isDisabled());
    await page.locator('[data-sample="symbols"]').click();
    await page.waitForFunction(() => document.querySelector("#feedback").textContent === "변환 완료");
    await page.setViewportSize({ width: 360, height: 800 });
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth));
    assert.deepEqual(errors, []);
    assert.deepEqual(requests, [], "Reading text must not make network requests");
    console.log(`${cases.length * 2} offline browser/native comparisons passed, plus copy, clear, sample and mobile layout.`);
  } finally {
    await browser.close();
  }
}
main().catch(error => { console.error(error); process.exitCode = 1; });

const { chromium } = require("../vendor/browser/node_modules/playwright");
const fs = require("fs");
(async () => {
  const browser = await chromium.launch({
    executablePath: chromium.executablePath(),
    args: ["--no-sandbox"],
  });
  const context = await browser.newContext({
    viewport: { width: 1280, height: 960 },
    recordVideo: {
      dir: "recording/stage2_raw",
      size: { width: 1280, height: 960 },
    },
  });
  const page = await context.newPage();
  page.on("pageerror", (e) => console.log("PAGE ERROR", e.message));
  const wait = (ms) => page.waitForTimeout(ms),
    click = async (id) => {
      await page.locator("#" + id).click();
      await wait(700);
    };
  async function shot(name) {
    await page.screenshot({ path: "stage2/" + name + ".png" });
    console.log("SCREEN", name, await page.locator("#notice").innerText());
  }
  async function move(at, p = page) {
    let b = await p.locator("#board").boundingBox();
    let s = await p.evaluate(() => state);
    let n = s.size,
      c = 660 / (s.kind === "reversi" ? n : n - 1),
      dx = s.kind === "reversi" ? 0.5 : 0;
    await p.mouse.click(
      b.x + ((50 + ((at % n) + dx) * c) * b.width) / 760,
      b.y + ((50 + (n - 1 - Math.floor(at / n) + dx) * c) * b.height) / 760,
    );
    await wait(1000);
  }
  async function confirm(id) {
    await click(id);
    await page.locator("#modal button[value=ok]").click();
    await wait(800);
  }
  async function newGame(kind, black = 0, white = 0) {
    await page.locator("#kind").selectOption(kind);
    await page.locator("#blackAI").selectOption(String(black));
    await page.locator("#whiteAI").selectOption(String(white));
    await click("create");
  }
  await page.goto("http://127.0.0.1:8788");
  await page.evaluate(() => document.fonts.ready);
  await wait(1500);
  const suffix = String(Date.now()).slice(-6);
  const people = ["阿杰" + suffix, "阿伟" + suffix];
  await click("accountTab");
  for (let i = 0; i < 2; i++) {
    await page.locator("#accountSlot").selectOption(String(i));
    await page.locator("#username").fill(people[i]);
    await page.locator("#password").fill("DemoOnly2026!");
    await click("register");
  }
  await shot("01_accounts");
  await click("matchTab");
  await newGame("reversi");
  await shot("02_reversi_start");
  await move(19);
  await shot("03_flip");
  await move(0);
  await shot("04_invalid");
  await click("undo");
  await shot("05_undo");
  await click("pause");
  await move(19);
  await click("save");
  await page.locator("#modalInput").fill("黑白棋翻子与回放");
  await page.locator("#modal button[value=ok]").click();
  await wait(700);
  await click("recordsTab");
  await page
    .locator("#archives button")
    .filter({ hasText: "回放" })
    .first()
    .click();
  await wait(500);
  await click("next");
  await shot("06_replay");
  await click("prev");
  await click("autoplay");
  await wait(1800);
  await click("exitReplay");
  await click("matchTab");
  await confirm("resign");
  await shot("07_statistics");
  await click("recordsTab");
  await page
    .locator("#archives button")
    .filter({ hasText: "继续对局" })
    .first()
    .click();
  await wait(800);
  await shot("08_resume");
  await confirm("resign");
  await newGame("reversi", 0, 3);
  await move(19);
  await page.waitForFunction(() => state?.steps >= 2, {}, { timeout: 20000 });
  await shot("09_mcts");
  await confirm("resign");
  await newGame("reversi", 2, 1);
  await wait(3000);
  await shot("10_ai_match");
  await page.waitForFunction(
    () => state?.frame?.ended,
    {},
    { timeout: 160000 },
  );
  await shot("11_ai_result");
  await page.locator("#mode").selectOption("network");
  await page.locator("#side").selectOption("1");
  await click("create");
  const room = await page.evaluate(() => state.room);
  const secondContext = await browser.newContext({
      viewport: { width: 1280, height: 960 },
    }),
    second = await secondContext.newPage();
  await second.goto("http://127.0.0.1:8788");
  await second.waitForTimeout(1000);
  await second.locator("#mode").selectOption("network");
  await second.locator("#roomInput").fill(room);
  await second.locator("#join").click();
  await wait(1200);
  await move(19);
  await second.waitForTimeout(1000);
  let legal = await second.evaluate(() => state.legal);
  await move(legal[0], second);
  await wait(1000);
  await shot("12_network_black");
  await second.screenshot({ path: "stage2/13_network_white.png" });
  console.log(
    "NETWORK",
    JSON.stringify(
      await page.evaluate(() => ({
        steps: state.steps,
        board: state.frame.board,
      })),
    ),
    JSON.stringify(
      await second.evaluate(() => ({
        steps: state.steps,
        board: state.frame.board,
      })),
    ),
  );
  await click("undo");
  await shot("20_network_request");
  await second
    .locator("#requestBox button")
    .filter({ hasText: "同意" })
    .click();
  await wait(1200);
  await shot("21_network_undo");
  console.log(
    "NETWORK UNDO",
    await page.evaluate(() => state.steps),
    await second.evaluate(() => state.steps),
  );
  await page.reload();
  await wait(1200);
  await shot("14_reconnect");
  await second.locator("#resign").click();
  await second.locator("#modal button[value=ok]").click();
  await wait(1200);
  await secondContext.close();
  await page.locator("#mode").selectOption("local");
  await newGame("gomoku");
  for (const at of [0, 8, 1, 9, 2, 10, 3, 11, 4]) await move(at);
  await shot("15_gomoku");
  await newGame("go");
  await move(8);
  await move(0);
  await move(1);
  await shot("16_go_capture");
  await click("pass");
  await click("pass");
  await shot("17_go_score");
  await click("accountTab");
  await shot("18_final_accounts");
  await page.setViewportSize({ width: 390, height: 844 });
  await page.screenshot({ path: "stage2/19_mobile.png", fullPage: true });
  console.log(
    "MOBILE",
    await page.evaluate(() => ({
      viewport: innerWidth,
      content: document.documentElement.scrollWidth,
    })),
  );
  await page.setViewportSize({ width: 1280, height: 960 });
  await wait(1000);
  const video = page.video();
  await context.close();
  console.log("VIDEO", await video.path());
  fs.writeFileSync(
    "stage2/demo-info.json",
    JSON.stringify({ people, room, video: await video.path() }, null, 2),
  );
  await browser.close();
})().catch((e) => {
  console.error(e);
  process.exit(1);
});

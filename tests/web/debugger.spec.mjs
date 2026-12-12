import { execFileSync } from "node:child_process";
import { resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { expect, test } from "@playwright/test";

const repository = fileURLToPath(new URL("../../", import.meta.url));
const cli = process.env.RISCSIM_NATIVE_CLI ?? resolve(
  repository, "build", "native-release", process.platform === "win32" ? "riscsim.exe" : "riscsim",
);
const status = (page) => page.locator("#execution-state");
const retired = (page) => page.locator("#retired");
const click = (page, name) => page.getByRole("button", { name, exact: true }).click();
const entry = "0x80000000";
const data = "0x80004000";
const loop = "0000006f";
const maximumBudget = "18446744073709551615";

async function openDebugger(page) {
  await page.goto("./");
  await expect(status(page)).toHaveText("Ready");
  await expect(page.locator("#active-program")).toHaveText("Sum loop");
}

async function paste(page, text) {
  const summary = page.getByText("Load your own program", { exact: true });
  if (!(await page.getByLabel("Paste hex instructions").isVisible())) await summary.click();
  await page.getByLabel("Paste hex instructions").fill(text);
  await click(page, "Load hex");
}

async function loadLoop(page) {
  await paste(page, loop);
  await expect(page.locator("#active-program")).toHaveText("Pasted hex");
  await expect(page.locator("#current-instruction")).toHaveText("jal x0, 0x80000000");
}

async function addBreakpoint(page, address) {
  await page.getByLabel("Breakpoint address").fill(address);
  await click(page, "Add breakpoint");
}

async function inspect(page, address) {
  await page.getByLabel("Memory address").fill(address);
  await click(page, "Go");
}

function nativeSnapshot(sample, commands) {
  const output = execFileSync(cli, ["--batch", resolve(repository, "samples", `${sample}.hex`)], {
    input: [...commands, "pc", "regs", `mem ${data} 64`, `mem ${entry} 64`, "quit", ""].join("\n"),
    encoding: "utf8",
    timeout: 10000,
  }).replaceAll("\r\n", "\n");
  const [, pc, count] = output.match(/^pc=(0x[0-9a-f]{8}) retired=(\d+)$/m);
  const registers = [...output.matchAll(/^x\d+=(0x[0-9a-f]{8})$/gm)].map((match) => match[1]);
  const bytes = [...output.matchAll(/^0x[0-9a-f]{8}:((?: [0-9a-f]{2})+)$/gm)]
    .flatMap((match) => match[1].trim().split(" "));
  expect(registers).toHaveLength(32);
  expect(bytes).toHaveLength(128);
  return { pc, count, registers, ram: bytes.slice(0, 64), text: bytes.slice(64) };
}

async function expectParity(page, sample, commands) {
  const native = nativeSnapshot(sample, commands);
  await expect(page.locator("#pc")).toHaveText(native.pc);
  await expect(retired(page)).toHaveText(native.count);
  await expect(page.locator("#registers dd span:nth-child(2)")).toHaveText(native.registers);
  await click(page, "Data");
  await expect(page.locator("#memory td")).toHaveText(native.ram);
  await click(page, "Text");
  await expect(page.locator("#memory td")).toHaveText(native.text);
}

for (const [sample, name, expected] of [
  ["sum_loop", "Sum loop", "x10 = 0x00000037 (55)"],
  ["byte_lanes", "Byte lanes", "01 7f ff 80"],
  ["call_return", "Call and return", "x10 = 0x0000002a (42)"],
]) {
  test(`${name} matches the native CLI at load, step, and halt`, async ({ page }) => {
    await openDebugger(page);
    await page.getByLabel("Sample program").selectOption(sample);
    await expect(page.locator("#sample-expected")).toContainText(expected);
    const download = page.getByRole("link", { name: "Download selected sample (.hex)" });
    await expect(download).toHaveAttribute("href", `./samples/${sample}.hex`);
    await expect(download).toHaveAttribute("download", "");
    await click(page, "Load sample");
    await expect(page.locator("#active-program")).toHaveText(name);
    await expectParity(page, sample, []);
    await click(page, "Step");
    await expect(status(page)).toHaveText("Stepped");
    await expect(page.locator("tr[aria-current=step]")).toContainText("0x80000004");
    await expect(page.locator("#registers .changed")).toHaveCount(1);
    await expectParity(page, sample, ["step"]);
    await click(page, "Run");
    await expect(status(page)).toHaveText("Halted (EBREAK)");
    await expect(page.locator("#current-instruction")).toHaveText("ebreak");
    await expectParity(page, sample, ["step", "run"]);
  });
}

test("subpath assets and keyboard controls work at a narrow viewport", async ({ page, request }) => {
  const wasm = await request.get("./riscsim.wasm");
  expect(wasm.ok()).toBe(true);
  expect(wasm.headers()["content-type"]).toBe("application/wasm");
  expect((await request.get("/")).status()).toBe(404);
  await page.setViewportSize({ width: 320, height: 800 });
  await openDebugger(page);
  await expect(page).toHaveTitle("RISC-V Simulator and Debugger");
  await page.keyboard.press("Tab");
  await expect(page.getByRole("link", { name: "Skip to debugger" })).toBeFocused();
  await page.keyboard.press("Enter");
  await expect(page.locator("main")).toBeFocused();
  await page.keyboard.press("Tab");
  await expect(page.getByLabel("Sample program")).toBeFocused();
  await page.keyboard.press("Tab");
  await expect(page.getByRole("button", { name: "Load sample" })).toBeFocused();
  await page.keyboard.press("Tab");
  await expect(page.getByRole("link", { name: "Download selected sample (.hex)" })).toBeFocused();
  await page.keyboard.press("Tab");
  await page.keyboard.press("Tab");
  const step = page.getByRole("button", { name: "Step", exact: true });
  await expect(step).toBeFocused();
  expect(await step.evaluate((node) => getComputedStyle(node).outlineStyle)).toBe("solid");
  await page.keyboard.press("Enter");
  await expect(step).toBeFocused();
  await expect(retired(page)).toHaveText("1");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Halted (EBREAK)");
  const valuesFit = await page.locator("#registers dd span:nth-child(2)").evaluateAll((values) =>
    values.every((value) => {
      const row = value.closest("dd").parentElement.getBoundingClientRect();
      const lines = value.getClientRects();
      return lines.length === 1 && lines[0].right <= row.right;
    }),
  );
  expect(valuesFit).toBe(true);
  expect(await page.evaluate(() => document.documentElement.scrollWidth)).toBe(320);
});

test("breakpoints preempt EBREAK, survive reset, and can be removed", async ({ page }) => {
  await openDebugger(page);
  await addBreakpoint(page, "0x80000002");
  await expect(page.locator("#breakpoint-error")).toContainText("aligned address");
  await addBreakpoint(page, "0x8000001c");
  await addBreakpoint(page, entry);
  await expect(page.locator("#breakpoint-list li span")).toHaveText([entry, "0x8000001c"]);
  await click(page, "Run");
  await expect(status(page)).toHaveText("Breakpoint");
  await expect(retired(page)).toHaveText("0");
  await click(page, "Step");
  await expect(retired(page)).toHaveText("1");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Breakpoint");
  await expect(page.locator("#pc")).toHaveText("0x8000001c");
  await expect(retired(page)).toHaveText("34");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Halted (EBREAK)");
  await expect(retired(page)).toHaveText("34");
  await click(page, "Reset");
  await expect(status(page)).toHaveText("Ready");
  await expect(page.locator("#pc")).toHaveText(entry);
  await expect(retired(page)).toHaveText("0");
  await expect(page.locator("#memory td").first()).toHaveText("00");
  await expect(page.locator("#breakpoint-list li span")).toHaveText([entry, "0x8000001c"]);
  await click(page, `Remove breakpoint at ${entry}`);
  await expect(page.locator("#breakpoint-list li span")).toHaveText(["0x8000001c"]);
  await click(page, "Run");
  await expect(status(page)).toHaveText("Breakpoint");
  await expect(retired(page)).toHaveText("34");
});

test("Run checks breakpoints in subsequent slices", async ({ page }) => {
  await openDebugger(page);
  await paste(page, "00108093\n".repeat(1025) + "00100073");
  await expect(page.locator("#active-program")).toHaveText("Pasted hex");
  await addBreakpoint(page, "0x80001004");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Breakpoint");
  await expect(retired(page)).toHaveText("1025");
  await expect(page.locator("#pc")).toHaveText("0x80001004");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Halted (EBREAK)");
  await expect(retired(page)).toHaveText("1025");
});

test("invalid input preserves the previous session and valid binary and hex bytes load", async ({ page }) => {
  await openDebugger(page);
  await click(page, "Step");
  await addBreakpoint(page, "0x80000004");
  await paste(page, "00100073\nbad hex\n");
  await expect(page.locator("#error")).toContainText("line 2");
  await expect(page.locator("#active-program")).toHaveText("Sum loop");
  await expect(retired(page)).toHaveText("1");
  await expect(page.locator("#breakpoint-list li span")).toHaveText(["0x80000004"]);
  await page.getByLabel("Upload a .hex or .bin file").setInputFiles({
    name: "partial.bin", mimeType: "application/octet-stream", buffer: Buffer.from([0x73]),
  });
  await click(page, "Load file");
  await expect(page.locator("#error")).toContainText("multiple of four bytes");
  await expect(retired(page)).toHaveText("1");
  await page.getByLabel("Upload a .hex or .bin file").setInputFiles({
    name: "exit.bin", mimeType: "application/octet-stream", buffer: Buffer.from([0x73, 0, 0x10, 0]),
  });
  await click(page, "Load file");
  await expect(page.locator("#active-program")).toHaveText("exit.bin");
  await expect(page.locator("#breakpoint-list li")).toHaveCount(0);
  await expect(retired(page)).toHaveText("0");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Halted (EBREAK)");
  await page.getByLabel("Upload a .hex or .bin file").setInputFiles({
    name: "one.HEX", mimeType: "text/plain", buffer: Buffer.from("0X00100073 # halt\r\n"),
  });
  await click(page, "Load file");
  await expect(page.locator("#active-program")).toHaveText("one.HEX");
  await expect(status(page)).toHaveText("Ready");
});

test("guest faults display their cause and leave memory inspectable", async ({ page }) => {
  await openDebugger(page);
  await paste(page, "00002003\n00100073");
  await expect(page.locator("#current-instruction")).toHaveText("lw x0, 0(x0)");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Guest fault");
  await expect(page.locator("#fault-details")).toHaveText(
    "Load access fault (PC 0x80000000, word 0x00002003, address 0x00000000, width 4 bytes).",
  );
  await expect(retired(page)).toHaveText("0");
  await click(page, "Text");
  await expect(page.locator("#memory tr").first().locator("td")).toHaveText(["03", "20", "00", "00", "73", "00", "10", "00"]);
  await click(page, "Next memory page");
  await expect(page.locator("#memory th").first()).toHaveText("0x80000040");
  await click(page, "Previous memory page");
  await expect(page.locator("#memory th").first()).toHaveText(entry);
  await inspect(page, "0x8000ffff");
  await expect(page.locator("#memory tr")).toHaveCount(1);
  await expect(page.locator("#memory td").first()).toHaveText("00");
  await expect(page.getByRole("button", { name: "Next memory page" })).toBeDisabled();
  await inspect(page, "0x80010000");
  await expect(page.locator("#memory-error")).toContainText("through 0x8000ffff");
  await expect(page.locator("#memory th").first()).toHaveText("0x8000ffff");
});

test("the infinite loop exhausts and resumes its exact budget across slices", async ({ page }) => {
  await openDebugger(page);
  await loadLoop(page);
  const budget = page.getByLabel("Run budget");
  await budget.fill("18446744073709551616");
  await click(page, "Run");
  await expect(page.locator("#budget-error")).toContainText("positive 64-bit");
  await budget.fill("2500");
  await budget.press("Enter");
  await expect(status(page)).toHaveText("Budget exhausted");
  await expect(retired(page)).toHaveText("2500");
  await budget.fill("3");
  await click(page, "Run");
  await expect(status(page)).toHaveText("Budget exhausted");
  await expect(retired(page)).toHaveText("2503");
});

test("a rejected load leaves the current run active", async ({ page }) => {
  await openDebugger(page);
  await loadLoop(page);
  await page.getByLabel("Run budget").fill(maximumBudget);
  await click(page, "Run");
  await expect(status(page)).toHaveText("Running");
  await paste(page, "00100073\nwrong");
  await expect(page.locator("#error")).toContainText("line 2");
  await expect(page.locator("#current-instruction")).toHaveText("jal x0, 0x80000000");
  const previous = await retired(page).textContent();
  await expect(retired(page)).not.toHaveText(previous);
  await click(page, "Pause");
  await expect(status(page)).toHaveText("Paused");
});

test("Pause stops an active infinite run and reports browser response time", async ({ page, browser, browserName }) => {
  await openDebugger(page);
  await loadLoop(page);
  await page.getByLabel("Run budget").fill(maximumBudget);
  await page.bringToFront();
  expect(await page.evaluate(() => document.visibilityState)).toBe("visible");
  const measurements = [];
  for (let attempt = 0; attempt < 8; ++attempt) {
    const previous = await retired(page).textContent();
    await click(page, "Run");
    await expect(status(page)).toHaveText("Running");
    await expect(retired(page)).not.toHaveText(previous);
    const latency = await page.getByRole("button", { name: "Pause", exact: true }).evaluate((button) => {
      return new Promise((resolve, reject) => {
        const state = document.getElementById("execution-state");
        const observer = new MutationObserver(() => {
          if (state.dataset.reason !== "paused") return;
          observer.disconnect();
          clearTimeout(timeout);
          resolve(performance.now() - start);
        });
        const timeout = setTimeout(() => {
          observer.disconnect();
          reject(new Error("The page did not report Paused in 5 seconds"));
        }, 5000);
        observer.observe(state, { attributes: true, attributeFilter: ["data-reason"] });
        const start = performance.now();
        button.click();
      });
    });
    measurements.push(latency);
    expect(BigInt(await retired(page).textContent())).toBeGreaterThan(BigInt(previous));
  }
  console.log(`${browserName} ${browser.version()} visible-tab Pause (ms): ${measurements.map((n) => n.toFixed(1)).join(", ")}`);
});

for (const action of ["Pause", "Reset", "Load"]) {
  test(`a delayed live-run snapshot cannot supersede ${action}`, async ({ page }) => {
    await page.addInitScript(() => {
      const OriginalWorker = window.Worker;
      window.Worker = class extends OriginalWorker {
        constructor(...args) {
          super(...args);
          this.addEventListener("message", (event) => {
            if (event.isTrusted && event.data.state?.reason === "running" && !event.data.reply) {
              window.delayedSnapshot = event.data;
              event.stopImmediatePropagation();
            }
          });
          window.replaySnapshot = () => this.dispatchEvent(new MessageEvent("message", { data: window.delayedSnapshot }));
        }
      };
    });
    await openDebugger(page);
    await loadLoop(page);
    await addBreakpoint(page, entry);
    await click(page, "Run");
    await expect(status(page)).toHaveText("Breakpoint");
    await click(page, `Remove breakpoint at ${entry}`);
    await page.getByLabel("Run budget").fill(maximumBudget);
    await click(page, "Run");
    await expect(status(page)).toHaveText("Running");
    await page.waitForFunction(() => Number(window.delayedSnapshot?.state.retired) > 0);
    if (action !== "Load") {
      await click(page, action);
      await expect(page.locator("#active-program")).toHaveText("Pasted hex");
    } else {
      await page.getByLabel("Sample program").selectOption("call_return");
      await click(page, "Load sample");
      await expect(page.locator("#active-program")).toHaveText("Call and return");
      await expect(page.locator("#current-instruction")).toHaveText("addi x10, x0, 40");
    }
    const expectedStatus = action === "Pause" ? "Paused" : "Ready";
    await expect(status(page)).toHaveText(expectedStatus);
    const count = action === "Pause" ? await retired(page).textContent() : "0";
    await expect(retired(page)).toHaveText(count);
    const oldId = await page.evaluate(() => {
      const id = window.delayedSnapshot.id;
      window.replaySnapshot();
      return id;
    });
    await expect(status(page)).toHaveText(expectedStatus);
    await expect(retired(page)).toHaveText(count);
    await expect(page.locator("#pc")).toHaveText(entry);
    await click(page, "Step");
    await expect(status(page)).toHaveText("Stepped");
    await expect(retired(page)).toHaveText(String(BigInt(count) + 1n));
    expect(await page.evaluate(() => window.delayedSnapshot.id)).toBe(oldId);
  });
}

test("failed Wasm startup shows an actionable error", async ({ page, request }) => {
  // Serve an incomplete site so the Worker receives a real 404 in every browser.
  expect((await request.get("/missing-wasm/riscsim.wasm")).status()).toBe(404);
  await page.goto("/missing-wasm/");
  await expect(status(page)).toHaveText("Debugger unavailable");
  await expect(page.getByRole("alert").filter({ hasText: "complete build/wasm/site directory" })).toBeVisible();
  await expect(page.getByRole("button", { name: "Reload debugger" })).toBeEnabled();
  await expect(page.getByRole("button", { name: "Run", exact: true })).toBeDisabled();
});

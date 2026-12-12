const byId = (id) => document.getElementById(id);
const hex = (value) => `0x${value.toString(16).padStart(8, "0")}`;
const byteHex = (value) => value.toString(16).padStart(2, "0");
const samplePath = (key) => `./samples/${key}.hex`;

const samples = {
  sum_loop: {
    name: "Sum loop",
    description: "Add the integers 1 through 10 and store the sum in RAM.",
    expected: "x10 = 0x00000037 (55). Data starts with 37 00 00 00 (hex).",
  },
  byte_lanes: {
    name: "Byte lanes",
    description: "Store a word, then compare word loads with signed and unsigned byte and halfword loads.",
    expected: "Data starts with 01 7f ff 80 (hex). The signed byte in x10 is 0xffffffff and the unsigned byte in x11 is 0x000000ff.",
  },
  call_return: {
    name: "Call and return",
    description: "Use JAL to call a subroutine that adds two, then JALR to return to the caller.",
    expected: "x10 = 0x0000002a (42) and x1 holds the return address 0x80000008.",
  },
};

const reasons = {
  "no-program": "No program loaded",
  ready: "Ready",
  stepped: "Stepped",
  running: "Running",
  breakpoint: "Breakpoint",
  halted: "Halted (EBREAK)",
  fault: "Guest fault",
  "budget-exhausted": "Budget exhausted",
  paused: "Paused",
  "invalid-budget": "Invalid budget",
};

let worker;
let startupTimer;
let limits;
let memoryWindow;
let state;
let requestId = 0;
let pending = "";
let reading = false;
let changedRegisters = [];

function element(tag, text, className) {
  const node = document.createElement(tag);
  if (text !== undefined) node.textContent = text;
  if (className) node.className = className;
  return node;
}

function updateText(id, text) {
  const node = byId(id);
  if (node.textContent !== text) node.textContent = text;
}

function enable(id, enabled) {
  byId(id).setAttribute("aria-disabled", String(!enabled));
}

function isEnabled(id) {
  return byId(id).getAttribute("aria-disabled") !== "true";
}

function onButton(id, action) {
  byId(id).addEventListener("click", () => {
    if (isEnabled(id)) action();
  });
}

function onSubmit(form, button, action) {
  byId(form).addEventListener("submit", (event) => {
    event.preventDefault();
    if (isEnabled(button)) action();
  });
}

function setControls() {
  const initialized = Boolean(limits);
  const loaded = initialized && state?.reason !== undefined && state.reason !== "no-program";
  const running = pending === "run" || state?.reason === "running";
  const canExecute = loaded && !running && !pending && !["halted", "fault"].includes(state.reason);
  const canLoad = initialized && !reading && !pending;
  enable("load-sample", canLoad);
  enable("load-file", canLoad);
  enable("load-paste", canLoad);
  enable("step", canExecute);
  enable("run", canExecute);
  enable("pause", loaded && running && (!pending || pending === "run"));
  enable("reset", loaded && (!pending || pending === "run"));
  enable("add-breakpoint", loaded && !pending);
  for (const button of byId("breakpoint-list").querySelectorAll("button")) {
    button.setAttribute("aria-disabled", String(!loaded || Boolean(pending)));
  }
  const canInspect = initialized && Boolean(state) && !pending;
  for (const id of ["go-memory", "text-memory", "data-memory"]) enable(id, canInspect);
  enable("prev-memory", canInspect && state.memoryAddress > limits.textBase);
  enable("next-memory", canInspect && state.memoryAddress + memoryWindow < limits.memoryEnd);
}

function post(action, parameters = {}, transfer = []) {
  pending = action;
  worker.postMessage({ id: ++requestId, action, ...parameters }, transfer);
  setControls();
}

function renderInstructions(next) {
  const body = byId("instructions");
  const rows = next.instructions.map(({ address, word, text }) => {
    const row = element("tr");
    const location = element("th", hex(address));
    location.scope = "row";
    if (address === next.pc) {
      row.setAttribute("aria-current", "step");
      location.append(element("span", "PC", "row-marker"));
    }
    row.append(location, element("td", text), element("td", hex(word)));
    return row;
  });
  if (rows.length === 0) {
    const row = element("tr");
    const cell = element("td", "Load a program to view instructions.");
    cell.colSpan = 3;
    row.append(cell);
    rows.push(row);
  }
  body.replaceChildren(...rows);
}

const registerRows = Array.from({ length: 32 }, (_, index) => {
  const row = element("div");
  const value = element("span", "—");
  const mark = element("span", "*", "change-mark");
  mark.setAttribute("aria-hidden", "true");
  const change = element("span", " changed", "sr-only");
  change.hidden = true;
  const definition = element("dd");
  definition.append(mark, value, change);
  row.append(element("dt", `x${index}`), definition);
  byId("registers").append(row);
  return { row, value, change };
});

function renderRegisters(next, clearChanges) {
  if (clearChanges || !state) {
    changedRegisters = [];
  } else if (state.retired !== next.retired) {
    changedRegisters = next.registers.map((value, index) => value !== state.registers[index]);
  }
  for (const [index, { row, value, change }] of registerRows.entries()) {
    const formatted = hex(next.registers[index]);
    if (value.textContent !== formatted) value.textContent = formatted;
    row.classList.toggle("changed", Boolean(changedRegisters[index]));
    change.hidden = !changedRegisters[index];
  }
}

function renderBreakpoints(addresses) {
  byId("no-breakpoints").hidden = addresses.length !== 0;
  const entries = addresses.map((address) => {
    const item = element("li");
    const remove = element("button", "Remove");
    remove.type = "button";
    remove.setAttribute("aria-label", `Remove breakpoint at ${hex(address)}`);
    remove.addEventListener("click", () => {
      if (remove.getAttribute("aria-disabled") === "true") return;
      post("remove-breakpoint", { address });
      byId("breakpoint-address").focus();
    });
    item.append(element("span", hex(address)), remove);
    return item;
  });
  byId("breakpoint-list").replaceChildren(...entries);
}

function renderMemory(next) {
  const { memoryAddress, memory } = next;
  const rows = [];
  if (memory === null) {
    const row = element("tr");
    const cell = element("td", "This memory range is unavailable.");
    cell.colSpan = 9;
    row.append(cell);
    rows.push(row);
  } else {
    const columns = 8;
    for (let offset = 0; offset < memory.length; offset += columns) {
      const row = element("tr");
      const location = element("th", hex(memoryAddress + offset));
      location.scope = "row";
      row.append(location);
      for (let column = 0; column < columns; ++column) {
        const value = memory[offset + column];
        row.append(element("td", value === undefined ? "—" : byteHex(value)));
      }
      rows.push(row);
    }
  }
  byId("memory").replaceChildren(...rows);
}

function faultText(fault) {
  if (!fault) return "";
  const details = [`PC ${hex(fault.pc)}`];
  if (fault.word !== null) details.push(`word ${hex(fault.word)}`);
  if (fault.address !== null) details.push(`address ${hex(fault.address)}`);
  if (fault.width !== null) details.push(`width ${fault.width} bytes`);
  return `${fault.cause} (${details.join(", ")}).`;
}

function renderSnapshot(next, program, fresh) {
  byId("execution-state").dataset.reason = next.reason;
  updateText("execution-state", reasons[next.reason] ?? "Unknown stop");
  updateText("active-program", program || "No program loaded");
  updateText("pc", hex(next.pc));
  updateText("retired", next.retired);
  updateText("fault-details", faultText(next.fault));
  const current = next.instructions.find(({ address }) => address === next.pc);
  updateText("current-instruction", current?.text ?? "No instruction at PC");
  if (fresh || state?.pc !== next.pc) renderInstructions(next);
  renderRegisters(next, fresh);
  if (String(state?.breakpoints) !== String(next.breakpoints)) renderBreakpoints(next.breakpoints);
  if (fresh || state?.memoryAddress !== next.memoryAddress) {
    byId("memory-address").value = hex(next.memoryAddress);
  }
  if (state?.memoryAddress !== next.memoryAddress || String(state?.memory) !== String(next.memory)) {
    renderMemory(next);
  }
  state = next;
  setControls();
}

function fail(detail) {
  clearTimeout(startupTimer);
  worker?.terminate();
  limits = undefined;
  updateText("loading", "");
  byId("execution-state").dataset.reason = "no-program";
  updateText("execution-state", "Debugger unavailable");
  updateText("error", `The debugger could not continue. Serve the complete build/wasm/site directory over HTTP and reload in a current browser. ${detail}`);
  byId("retry").hidden = false;
  setControls();
}

function receive({ data }) {
  if (data.type === "fatal") {
    fail(data.detail);
    return;
  }
  if (data.type === "ready") {
    clearTimeout(startupTimer);
    ({ limits, memoryWindow } = data);
    byId("budget").value = limits.defaultBudget;
    updateText("memory-map", `Text starts at ${hex(limits.textBase)}. Data starts at ${hex(limits.dataBase)} and ends at ${hex(limits.memoryEnd - 1)}.`);
    loadSample("sum_loop");
    return;
  }
  if (data.type !== "snapshot" || data.id !== requestId) return;
  const action = data.reply ? pending : "";
  if (data.reply) pending = "";
  if (action === "load") {
    updateText("loading", "");
    updateText("error", data.error);
    updateText("feedback", data.message);
    if (!data.error) {
      updateText("breakpoint-feedback", "");
      updateText("breakpoint-error", "");
      updateText("memory-error", "");
    }
  } else if (action === "add-breakpoint" || action === "remove-breakpoint") {
    updateText("breakpoint-error", data.error);
    updateText("breakpoint-feedback", data.message);
  }
  renderSnapshot(data.state, data.program, action === "reset" || (action === "load" && !data.error));
}

async function loadProgram(name, binary, readBytes) {
  reading = true;
  updateText("loading", `Loading ${name}…`);
  updateText("error", "");
  updateText("feedback", "");
  setControls();
  try {
    const bytes = await readBytes();
    if (limits) post("load", { bytes, binary, name }, [bytes.buffer]);
  } catch (error) {
    updateText("loading", "");
    if (limits) {
      updateText("error", `Could not load ${name}. ${error.message}`);
      // Initial fetch failure still leaves a usable empty session.
      if (!state && !pending) post("memory", { address: limits.dataBase });
    }
  } finally {
    reading = false;
    setControls();
  }
}

function loadSample(key) {
  loadProgram(samples[key].name, false, async () => {
    const response = await fetch(new URL(samplePath(key), import.meta.url));
    if (!response.ok) throw new Error(`Sample request returned HTTP ${response.status}. Check that the samples directory is staged.`);
    return new Uint8Array(await response.arrayBuffer());
  });
}

byId("sample").addEventListener("change", ({ target }) => {
  const sample = samples[target.value];
  updateText("sample-description", sample.description);
  updateText("sample-expected", sample.expected);
  byId("sample-download").setAttribute("href", samplePath(target.value));
});
onButton("load-sample", () => loadSample(byId("sample").value));

onSubmit("file-form", "load-file", () => {
  const file = byId("program-file").files[0];
  if (!file || !/\.(hex|bin)$/i.test(file.name)) {
    updateText("error", "Choose a file with a .hex or .bin extension.");
    return;
  }
  const binary = /\.bin$/i.test(file.name);
  loadProgram(file.name, binary, async () => {
    const max = binary ? limits.maxBinaryBytes : limits.maxHexBytes;
    if (file.size > max) throw new Error(`The file exceeds the ${max}-byte limit.`);
    return new Uint8Array(await file.arrayBuffer());
  });
});

onSubmit("paste-form", "load-paste", () => {
  loadProgram("Pasted hex", false, () => {
    const source = byId("hex-source").value;
    if (source.length > limits.maxHexBytes) throw new Error("Hex source exceeds 256 KiB.");
    return new TextEncoder().encode(source);
  });
});

function run() {
  const text = byId("budget").value.trim();
  const digits = text.replace(/^0+/, "");
  if (!/^\d{1,20}$/.test(digits) || BigInt(digits) > BigInt(limits.maxBudget)) {
    updateText("budget-error", "Enter a positive 64-bit decimal run budget.");
    return;
  }
  updateText("budget-error", "");
  post("run", { budget: digits });
}

onButton("run", run);
onSubmit("run-form", "run", run);
onButton("step", () => post("step"));
onButton("pause", () => post("pause"));
onButton("reset", () => post("reset"));
onButton("retry", () => location.reload());

function getAddress(id) {
  const text = byId(id).value.trim();
  if (!/^(?:0x[\da-f]+|\d+)$/i.test(text)) return null;
  const address = Number(text);
  return address <= 0xffffffff ? address : null;
}

onSubmit("breakpoint-form", "add-breakpoint", () => {
  const address = getAddress("breakpoint-address");
  if (address === null) {
    updateText("breakpoint-error", "Enter a 32-bit address in decimal or with a 0x prefix.");
    return;
  }
  post("add-breakpoint", { address });
});

function inspect(address) {
  if (address === null || address < limits.textBase || address >= limits.memoryEnd) {
    updateText("memory-error", `Enter an address from ${hex(limits.textBase)} through ${hex(limits.memoryEnd - 1)}.`);
    return;
  }
  updateText("memory-error", "");
  byId("memory-address").value = hex(address);
  post("memory", { address });
}

onSubmit("memory-form", "go-memory", () => inspect(getAddress("memory-address")));
onButton("text-memory", () => inspect(limits.textBase));
onButton("data-memory", () => inspect(limits.dataBase));
onButton("prev-memory", () => inspect(Math.max(limits.textBase, state.memoryAddress - memoryWindow)));
onButton("next-memory", () => inspect(state.memoryAddress + memoryWindow));

try {
  worker = new Worker(new URL("./worker.mjs", import.meta.url), { type: "module" });
  worker.addEventListener("message", receive);
  worker.addEventListener("messageerror", () => fail("The browser could not read the Worker response."));
  worker.addEventListener("error", (event) => {
    event.preventDefault();
    fail(event.message || "The browser could not start the debugger Worker.");
  });
  startupTimer = setTimeout(() => fail("WebAssembly startup timed out."), 20000);
} catch (error) {
  fail(error.message);
}

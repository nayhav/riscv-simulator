const sliceSize = 1024;
const snapshotInterval = 100;
const memoryWindow = 64;

let session;
let limits;
let memoryAddress;
let program = "";
let requestId = 0;
let timer;
let lastSnapshot = 0;

function fail(error) {
  cancelSlice();
  self.postMessage({ type: "fatal", detail: String(error) });
}

function sendSnapshot({ reply = false, message = "", error = "" } = {}) {
  const count = Math.min(memoryWindow, limits.memoryEnd - memoryAddress);
  const state = session.snapshot(memoryAddress, count);
  lastSnapshot = performance.now();
  self.postMessage({ type: "snapshot", id: requestId, state, program, reply, message, error });
}

function cancelSlice() {
  clearTimeout(timer);
  timer = undefined;
}

function scheduleSlice() {
  timer = setTimeout(() => {
    timer = undefined;
    try {
      const running = session.runSlice(sliceSize);
      if (!running || performance.now() - lastSnapshot >= snapshotInterval) sendSnapshot();
      if (running) scheduleSlice();
    } catch (error) {
      fail(error);
    }
  }, 0);
}

const breakpointReplies = {
  added: { message: "Breakpoint added." },
  "already-present": { message: "That address already has a breakpoint." },
  removed: { message: "Breakpoint removed." },
  "not-found": { message: "There is no breakpoint at that address." },
  "invalid-address": { error: "A breakpoint requires an aligned address in the loaded program." },
};

function command({ id, action, address, budget, bytes, binary, name }) {
  // All later snapshots, including run slices after an inspection or a rejected load,
  // belong to this command. Pause, reset, and successful loads cancel the queued slice.
  requestId = id;
  let feedback = {};
  switch (action) {
    case "load": {
      const error = session.load(bytes, binary);
      if (error) {
        const location = error.line === null ? `${error.inputBytes} bytes` : `line ${error.line}`;
        feedback.error = `${name} (${location}). ${error.message}.`;
      } else {
        cancelSlice();
        program = name;
        memoryAddress = limits.dataBase;
        feedback.message = `Loaded ${name}.`;
      }
      break;
    }
    case "step":
      session.step();
      break;
    case "run":
      if (session.beginRun(BigInt(budget)) && timer === undefined) scheduleSlice();
      break;
    case "pause":
      cancelSlice();
      session.pause();
      break;
    case "reset":
      cancelSlice();
      session.reset();
      break;
    case "add-breakpoint":
      feedback = breakpointReplies[session.addBreakpoint(address)];
      break;
    case "remove-breakpoint":
      feedback = breakpointReplies[session.removeBreakpoint(address)];
      break;
    case "memory":
      memoryAddress = address;
      break;
    default:
      throw new Error(`Unsupported debugger command ${action}`);
  }
  sendSnapshot({ reply: true, ...feedback });
}

async function start() {
  try {
    const { default: createModule } = await import("./riscsim.mjs");
    const module = await createModule();
    session = new module.BrowserSession();
    limits = module.limits();
    memoryAddress = limits.dataBase;
    self.addEventListener("message", ({ data }) => {
      try {
        command(data);
      } catch (error) {
        fail(error);
      }
    });
    self.postMessage({ type: "ready", limits, memoryWindow });
  } catch (error) {
    fail(error);
  }
}

start();

import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { extname } from "node:path";

const site = new URL("../../build/wasm/site/", import.meta.url);
const missingWasmPrefix = "/missing-wasm/";
const prefixes = ["/riscsim/", missingWasmPrefix];
const types = {
  ".html": "text/html; charset=utf-8",
  ".css": "text/css; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8",
  ".wasm": "application/wasm",
  ".hex": "text/plain; charset=utf-8",
};

await readFile(new URL("index.html", site));
const server = createServer(async (request, response) => {
  try {
    const { pathname } = new URL(request.url, "http://127.0.0.1");
    const prefix = prefixes.find((path) => pathname.startsWith(path));
    if (prefix) {
      const name = pathname.slice(prefix.length) || "index.html";
      const asset = new URL(name, site);
      const type = types[extname(name)];
      const missingWasm = prefix === missingWasmPrefix && name === "riscsim.wasm";
      if (!missingWasm && /^[\w./-]+$/.test(name) && asset.href.startsWith(site.href) && type) {
        const data = await readFile(asset);
        response.writeHead(200, { "Content-Type": type });
        response.end(data);
        return;
      }
    }
  } catch {
    // A missing asset is a regular HTTP 404.
  }
  response.writeHead(404).end("Not found");
});

server.listen(4179, "127.0.0.1");

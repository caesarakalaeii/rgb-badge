// End-to-end check of the simulator: starts sim/serve.py on a free port,
// builds and runs the badge's mode through it as the page does, and tries
// the server's guards. node sim/test_sim.mjs (from firmware/bringup or
// anywhere); prints "ok" or fails.
import { spawn } from "node:child_process";
import { createServer, request } from "node:http";
import { readFileSync } from "node:fs";
import assert from "node:assert/strict";

const here = new URL(".", import.meta.url).pathname;
const port = await new Promise((done) => {
  const s = createServer().listen(0, "127.0.0.1", () => {
    const { port } = s.address();
    s.close(() => done(port));
  });
});
const server = spawn("python3", [here + "serve.py", String(port)], { stdio: ["ignore", "pipe", "pipe"] });
let serverLog = "";  // its request log, shown only if the check fails
server.stderr.on("data", (d) => (serverLog += d));
await new Promise((done) => server.stdout.once("data", done));
const base = `http://127.0.0.1:${port}`;
const post = (path, body, headers = { "X-Badge-Sim": "1" }) => fetch(base + path, { method: "POST", body, headers });

// fetch() cannot lie about the Host, so this one goes through node:http.
const withHost = (host) =>
  new Promise((done) => request({ host: "127.0.0.1", port, path: "/files", headers: { Host: host } }, (r) => done(r.statusCode)).end());

const original = readFileSync(here + "sim.cpp", "utf8");
try {
  // The badge's mode, as the page runs it.
  const res = await fetch(base + "/sim.wasm");
  assert.equal(res.status, 200, await res.clone().text());
  const WASI = { wasi_snapshot_preview1: new Proxy({}, { get: () => () => 52 }) };  // as the page has it
  const { instance } = await WebAssembly.instantiate(await res.arrayBuffer(), WASI);
  const sim = instance.exports;
  sim._initialize();
  const leds = (buttons = 0, frames = 1, acc = [0, 1, 0]) => {
    let ptr;
    for (let i = 0; i < frames; i++) ptr = sim.frame(1 / 60, buttons, ...acc, 0, 0, 0, 0, i);
    return new Uint8Array(sim.memory.buffer, ptr, 40 * 64 * 3);
  };
  const lit = (px, y0, y1) => {
    let n = 0;
    for (let i = y0 * 40; i < y1 * 40; i++) n += px[3 * i] | px[3 * i + 1] | px[3 * i + 2] ? 1 : 0;
    return n;
  };
  const names = Array.from({ length: sim.app_count() }, (_, i) => {
    const p = sim.app_name(i), bytes = new Uint8Array(sim.memory.buffer, p, 16);
    return new TextDecoder().decode(bytes.subarray(0, bytes.indexOf(0)));
  });
  const MASCOT = names.indexOf("MASCOT"), FLUID = names.indexOf("FLUID");
  assert.ok(MASCOT >= 0 && FLUID >= 0, names.join(" "));
  assert.equal(sim.begin(MASCOT), 1);
  let px = leds(0, 60);
  assert.ok(lit(px, 0, 64) > 300, "the mascot shows");
  assert.ok(Math.max(...px) <= 16, "nothing above level 16");
  leds(2, 5 * 60 + 2);
  leds(0);
  assert.equal(sim.menu_open(), 1, "middle held 5 s opens the menu");
  // Down the menu to the fluid (the cursor skips the headings), and choose it.
  for (let i = 0; i < 40 && sim.menu_line() !== sim.app_line(FLUID); i++) leds(4), leds(0);
  leds(2), leds(0);
  assert.equal(sim.menu_open(), 0);
  assert.equal(sim.app(), FLUID, "the menu chooses the fluid");
  px = leds(0, 300);
  assert.ok(lit(px, 48, 64) > 2 * lit(px, 0, 16), "the water settles at the bottom");
  assert.ok(Math.max(...px) <= 16);

  // The files: the badge's sources, never the Wi-Fi secret.
  const files = await (await fetch(base + "/files")).json();
  assert.ok(files.includes("src/badge.h") && files.includes("sim/sim.cpp"));
  assert.ok(!files.some((f) => f.includes("wifi_secret")));
  assert.equal((await fetch(base + "/file?name=src/wifi_secret.h")).status, 404);
  assert.equal((await fetch(base + "/file?name=../src/badge.h")).status, 404);
  assert.equal((await post("/file?name=src/wifi_secret.h", "x")).status, 404);

  // The guards: a POST without the header, a request for another Host.
  assert.equal((await post("/file?name=sim/sim.cpp", "x", {})).status, 403);
  assert.equal(await withHost("evil.example:80"), 403);
  assert.equal(await withHost(`localhost:${port}`), 200);

  // Saving code that does not compile brings clang's complaint back; saving it right builds again.
  const broken = await post("/file?name=sim/sim.cpp", original + "\nthis is not C++\n");
  assert.equal(broken.status, 500);
  assert.match(await broken.text(), /error/);
} catch (e) {
  console.error(serverLog);
  throw e;
} finally {
  const fixed = await post("/file?name=sim/sim.cpp", original);
  server.kill();
  assert.equal(fixed.status, 200, await fixed.text());
  assert.equal(readFileSync(here + "sim.cpp", "utf8"), original);
}
console.log("ok: simulator builds, runs the menu and the apps, and guards its files");

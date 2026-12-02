#!/usr/bin/env node
/* Schematic Resolve renderer.
   Renders the prototype engine (prototype/engine.js, used as-is) in headless Google Chrome and writes a PNG sequence.

   node render.js --input <image | folder of numbered frames> --out <folder> [--settings <file.json>]
                  [--width 1920] [--height 1080] [--frames N] [--start 0] [--prefix sr_] [--engine <engine.js>] [--chrome <path>]

   Settings JSON uses the prototype's parameter ids, for example
     {"look":"ink","draw":"half","inkSrc":"photo","cell":20,"conn":"both","bStart":0,"bDur":54,"rStart":76,"rDur":44,"rMode":"cell","seed":1928}
   Missing keys keep the prototype defaults. --frames defaults to rStart + rDur + 1 (the first fully resolved frame).
   Output: <out>/<prefix>00000.png ... ; last line on stdout is "SR_OK <frames> <out>" on success. Exit code 1 on failure. */
"use strict";
const fs = require("fs"), path = require("path"), os = require("os"), { spawn } = require("child_process");

const HERE = __dirname;
const die = (msg) => { throw new Error(msg); };

function parseArgs(argv) {
  const a = {};
  for (let i = 0; i < argv.length; i++) {
    const k = argv[i];
    if (!k.startsWith("--")) die("unexpected argument " + k);
    const v = argv[i + 1];
    if (v === undefined || v.startsWith("--")) die("missing value for " + k);
    a[k.slice(2)] = v; i++;
  }
  return a;
}

const IMG = /\.(png|jpe?g|webp|gif|bmp|tiff?|psd)$/i;
const NEEDS_SIPS = /\.(tiff?|psd)$/i;   // formats Chrome cannot decode; converted to PNG with macOS sips
const MIME = { png: "image/png", jpg: "image/jpeg", jpeg: "image/jpeg", webp: "image/webp", gif: "image/gif", bmp: "image/bmp" };
function dataUrl(file, tmp) {
  if (NEEDS_SIPS.test(file)) {
    const png = path.join(tmp, "convert.png");
    const r = require("child_process").spawnSync("/usr/bin/sips", ["-s", "format", "png", file, "--out", png], { encoding: "utf8" });
    if (r.status !== 0 || !fs.existsSync(png)) throw new Error("could not convert " + file + " to PNG: " + (r.stderr || r.stdout));
    file = png;
  }
  return "data:" + MIME[path.extname(file).slice(1).toLowerCase()] + ";base64," + fs.readFileSync(file).toString("base64");
}

function listSource(input) {
  if (!fs.existsSync(input)) die("input not found: " + input);
  if (fs.statSync(input).isFile()) { if (!IMG.test(input)) die("input is not a PNG/JPEG/WebP/TIFF image: " + input); return [input]; }
  const num = (f) => { const m = f.match(/(\d+)(?=\.[^.]+$)/); return m ? +m[1] : -1; };
  const files = fs.readdirSync(input).filter((f) => IMG.test(f) && !f.startsWith(".")).sort((x, y) => num(x) - num(y) || x.localeCompare(y));
  if (!files.length) die("no image frames in folder: " + input);
  return files.map((f) => path.join(input, f));
}

function findEngine(arg) {
  const c = [arg, path.join(HERE, "engine.js"), path.join(HERE, "..", "..", "prototype", "engine.js")].filter(Boolean);
  const hit = c.find((p) => fs.existsSync(p));
  if (!hit) die("engine.js not found (looked in " + c.join(", ") + ")");
  return hit;
}

function findChrome(arg) {
  const c = [arg, process.env.SR_CHROME, "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome",
    path.join(os.homedir(), "Applications/Google Chrome.app/Contents/MacOS/Google Chrome"),
    "/Applications/Chromium.app/Contents/MacOS/Chromium"].filter(Boolean);
  const hit = c.find((p) => fs.existsSync(p));
  if (!hit) die("Google Chrome not found; install it or pass --chrome <path to the Chrome binary>");
  return hit;
}

/* ---- minimal Chrome DevTools Protocol client (no npm dependencies) ---- */
async function launchChrome(bin, profile) {
  const proc = spawn(bin, ["--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check", "--disable-extensions",
    "--disable-background-networking", "--disable-sync", "--mute-audio", "--hide-scrollbars", "--force-color-profile=srgb",
    "--force-device-scale-factor=1", "--remote-debugging-port=0", "--user-data-dir=" + profile, "about:blank"], { stdio: ["ignore", "ignore", "pipe"] });
  let err = ""; proc.stderr.on("data", (d) => { err += d; if (err.length > 20000) err = err.slice(-20000); });
  const portFile = path.join(profile, "DevToolsActivePort");
  for (let i = 0; i < 300; i++) {
    if (proc.exitCode !== null) throw new Error("Chrome exited early: " + err.slice(-800));
    if (fs.existsSync(portFile)) { const [port] = fs.readFileSync(portFile, "utf8").split("\n"); if (port) {
      const list = await (await fetch(`http://127.0.0.1:${port}/json/list`)).json();
      const page = list.find((t) => t.type === "page");
      if (page) return { proc, ws: page.webSocketDebuggerUrl }; } }
    await new Promise((r) => setTimeout(r, 100));
  }
  throw new Error("Chrome did not start within 30 s: " + err.slice(-800));
}
function cdp(wsUrl) {
  return new Promise((resolve, reject) => {
    const ws = new WebSocket(wsUrl); let id = 0; const pending = new Map();
    ws.onmessage = (ev) => { const m = JSON.parse(ev.data); if (m.id && pending.has(m.id)) { const p = pending.get(m.id); pending.delete(m.id); m.error ? p.reject(new Error(m.error.message)) : p.resolve(m.result); } };
    ws.onerror = () => reject(new Error("could not connect to Chrome"));
    ws.onclose = () => { for (const p of pending.values()) p.reject(new Error("Chrome connection closed")); pending.clear(); };
    ws.onopen = () => resolve({
      send: (method, params = {}) => new Promise((ok, bad) => { const i = ++id; pending.set(i, { resolve: ok, reject: bad }); ws.send(JSON.stringify({ id: i, method, params })); }),
      close: () => ws.close()
    });
  });
}
async function evaluate(c, expr) {
  const r = await c.send("Runtime.evaluate", { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error("page error: " + (r.exceptionDetails.exception && r.exceptionDetails.exception.description || r.exceptionDetails.text));
  return r.result.value;
}

function validate(settings, params) {
  const byId = Object.fromEntries(params.map((p) => [p.id, p]));
  for (const [k, v] of Object.entries(settings)) {
    const p = byId[k];
    if (!p || k === "src") die(`unknown setting "${k}" (known: ${params.map((q) => q.id).filter((q) => q !== "src").join(", ")})`);
    if (p.type === "num" && (typeof v !== "number" || !isFinite(v))) die(`setting "${k}" must be a number`);
    if (p.type === "check" && typeof v !== "boolean") die(`setting "${k}" must be true or false`);
    if (p.type === "select" && !p.opts.includes(v)) die(`setting "${k}" must be one of ${p.opts.join(", ")}`);
  }
  if (settings.cell !== undefined && (settings.cell < 2 || settings.cell > 256)) die('setting "cell" must be between 2 and 256 px');
}

async function main() {
  const a = parseArgs(process.argv.slice(2));
  if (!a.input || !a.out) die("usage: render.js --input <image|folder> --out <folder> [--settings file.json] [--width W] [--height H] [--frames N]");
  const W = Math.round(+(a.width || 1920)), H = Math.round(+(a.height || 1080));
  if (!(W >= 16 && H >= 16 && W <= 8192 && H <= 8192)) die("width/height must be 16-8192");
  let settings = {};
  if (a.settings) { try { settings = JSON.parse(fs.readFileSync(a.settings, "utf8")); } catch (e) { die("could not read settings: " + e.message); } }
  const sources = listSource(a.input);
  const engine = fs.readFileSync(findEngine(a.engine), "utf8");
  const font = path.join(HERE, "fonts", "IBMPlexMono-SemiBold.woff2");
  const fontUrl = fs.existsSync(font) ? JSON.stringify("data:font/woff2;base64," + fs.readFileSync(font).toString("base64")) : '""';
  const start = Math.round(+(a.start || 0)), prefix = a.prefix || "sr_";
  fs.mkdirSync(a.out, { recursive: true });

  const profile = fs.mkdtempSync(path.join(os.tmpdir(), "sr-chrome-"));
  let chrome = null, c = null;
  const cleanup = () => { try { c && c.close(); } catch (e) {} try { chrome && chrome.proc.kill("SIGKILL"); } catch (e) {} try { fs.rmSync(profile, { recursive: true, force: true }); } catch (e) {} };
  process.on("SIGINT", () => { cleanup(); process.exit(130); });
  try {
    // LEN only bounds the frame index inside the engine, so give it plenty of room; the real count is decided below.
    const host = JSON.stringify({ W, H, FPS: 24, LEN: 1e6 });
    const html = fs.readFileSync(path.join(HERE, "harness.html"), "utf8")
      .replace("/*SR_HOST*/", () => host).replace("/*SR_FONT*/", () => fontUrl).replace("/*SR_ENGINE*/", () => engine);
    const page = path.join(profile, "harness.html"); fs.writeFileSync(page, html);

    chrome = await launchChrome(findChrome(a.chrome), profile);
    c = await cdp(chrome.ws);
    await c.send("Page.enable"); await c.send("Runtime.enable");
    await c.send("Page.navigate", { url: "file://" + page });
    for (let i = 0; ; i++) {
      const ok = await evaluate(c, `typeof SR==="object"&&SR.ready()&&document.fonts.status==="loaded"`).catch(() => false);
      if (ok) break;
      if (i > 300) throw new Error("engine did not start in the headless page");
      await new Promise((r) => setTimeout(r, 50));
    }
    validate(settings, await evaluate(c, "SR.params()"));
    await evaluate(c, `SR.apply(${JSON.stringify(settings)})`);
    const V = await evaluate(c, "JSON.parse(JSON.stringify(V))");
    const frames = a.frames ? Math.round(+a.frames) : Math.max(1, Math.round(V.rStart + V.rDur + 1));
    if (!(frames >= 1 && frames <= 100000)) die("frames must be 1-100000");

    let loaded = -1;
    const t0 = Date.now();
    for (let f = 0; f < frames; f++) {
      const si = Math.min(f, sources.length - 1);
      if (si !== loaded) { await evaluate(c, `SR.load(${JSON.stringify(dataUrl(sources[si], profile))})`); loaded = si; }
      const png = await evaluate(c, `SR.frame(${f})`);
      fs.writeFileSync(path.join(a.out, prefix + String(start + f).padStart(5, "0") + ".png"), Buffer.from(png.slice(png.indexOf(",") + 1), "base64"));
      if (f === 0) process.stdout.write("SR_INFO " + (await evaluate(c, "SR.info()")) + "\n");
      process.stdout.write(`SR_FRAME ${f + 1}/${frames}\n`);
    }
    process.stdout.write(`SR_TIME ${((Date.now() - t0) / 1000).toFixed(1)} s\n`);
    process.stdout.write(`SR_OK ${frames} ${a.out}\n`);
  } finally { cleanup(); }
}
main().catch((e) => { process.stderr.write("SR_ERROR " + (e && e.message || String(e)) + "\n"); process.exit(1); });

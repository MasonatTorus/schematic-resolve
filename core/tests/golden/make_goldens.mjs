#!/usr/bin/env node
// Generates the golden reference data for the core library from the web
// prototype (prototype/engine.js), run unmodified except for the patches
// below, in headless Chrome over the DevTools protocol.
//
//   node core/tests/golden/make_goldens.mjs [--chrome PATH]
//
// Patches (each must apply exactly once; each is a place the spec overrides
// the prototype, or harness plumbing):
//   P1  randomness: the running xorshift generator becomes the counter-based
//       hash of (seed, cell index, purpose) the spec requires (srhash.js).
//   P2  sampling: mean of every pixel in the cell (spec), not every 4th.
//   P3  resolve: no 0.999 fudge on Overlap (the smoothstep on source alpha
//       is kept: decision 2026-12-01, the prototype fixes the look).
//   P4  harness: record each cell's contour flag; skip the web-font reload.
import { spawn } from "node:child_process";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const root = path.resolve(here, "../../..");
const outDir = here;
const args = process.argv.slice(2);
const chrome = args.includes("--chrome") ? args[args.indexOf("--chrome") + 1]
  : "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";

// ------------------------------------------------------------------ patching
let src = fs.readFileSync(path.join(root, "prototype/engine.js"), "utf8");
src = src.replace(/^<script>\s*/, "").replace(/<\/script>\s*$/, "");
const patches = [
  ["P2", "st=Math.max(1,cs>>2);", "st=1;"],
  ["P1", "const L=LOOKS[V.look], R=rng(V.seed*7919+cs), cells=[];", "const L=LOOKS[V.look], cells=[];"],
  ["P1", "spr=(ranked.length>1&&R()<.35?ranked[1]:ranked[0])[1];", "spr=(ranked.length>1&&SRH(i,1)<.35?ranked[1]:ranked[0])[1];"],
  ["P1", 'V.snap!=="free"&&R()<.3) rot=Math.PI/2;', 'V.snap!=="free"&&SRH(i,2)<.3) rot=Math.PI/2;'],
  ["P1+P4", "v:Math.floor(R()*12),j:R()});", "v:Math.floor(SRH(i,3)*12),j:SRH(i,4),e:isEdge});"],
  ["P1", "const R=rng(V.seed*31+cs*7+3), links=G.links,", "const links=G.links,"],
  ["P1", "const add=(a,b,pts)=>{", "const add=(a,b,pts,kind)=>{"],
  ["P1", '(V.sigStyle==="mixed"?(R()<.5?"elec":"pneu"):V.sigStyle)', '(V.sigStyle==="mixed"?(SRH(ia,20+kind)<.5?"elec":"pneu"):V.sigStyle)'],
  ["P1", 'len>cs*1.5&&R()<.55});', 'len>cs*1.5&&SRH(ia,30+kind)<.55});'],
  ["P1", "for(const a of cells){ if(!a.spr) continue;", "for(const a of cells){ if(!a.spr) continue; const ia0=a.r*cols+a.q;"],
  ["P1", "for(const [dx,dy] of [[1,0],[0,1]]){ if(R()>den) continue;", "for(const [dx,dy] of [[1,0],[0,1]]){ if(SRH(ia0,dx?10:11)>den) continue;"],
  ["P1", "add(a,b,[[a.cx,a.cy],[b.cx,b.cy]]);", "add(a,b,[[a.cx,a.cy],[b.cx,b.cy]],dx?0:1);"],
  ["P1", '&&R()<den*(mode==="both"?.35:.7)){', '&&SRH(ia0,12)<den*(mode==="both"?.35:.7)){'],
  ["P1", "const dx=1+Math.floor(R()*reach), dy=(R()<.5?-1:1)*(1+Math.floor(R()*reach));",
         "const dx=1+Math.floor(SRH(ia0,13)*reach), dy=(SRH(ia0,14)<.5?-1:1)*(1+Math.floor(SRH(ia0,15)*reach));"],
  ["P1", "const bend=R()<.5?", "const bend=SRH(ia0,16)<.5?"],
  ["P1", "add(a,b,[[a.cx,a.cy],bend,[b.cx,b.cy]]);", "add(a,b,[[a.cx,a.cy],bend,[b.cx,b.cy]],2);"],
  ["P3", "const imgA=p=>clamp(p/(1-o*.999)), symA=p=>1-smooth((p-o)/(1-o*.999));", "const imgA=p=>clamp(p/(1-o)), symA=p=>1-smooth((p-o)/(1-o));"],
  ["P4", "if(document.fonts)Promise.race(", "if(false)Promise.race("],
];
for (const [tag, from, to] of patches) {
  const n = src.split(from).length - 1;
  if (n !== 1) throw new Error(`patch ${tag} matched ${n} times: ${from}`);
  src = src.replace(from, () => to);
}
if (/\bR\(\)/.test(src)) throw new Error("unpatched R() call remains");

const b64 = f => fs.readFileSync(path.join(root, "prototype", f)).toString("base64");
const html = `<!doctype html><meta charset="utf-8"><body>
<canvas id="comp" width="1280" height="720"></canvas><span id="tcode"></span><span id="stat"></span>
<button id="play"><span class="tx"></span></button><input type="checkbox" id="loop"><input type="checkbox" id="bypass">
<div><div id="ruler"></div></div><div id="trBuild"></div><div id="trRes"></div><div id="params"></div>
<script>window.SRC={photo:"data:image/jpeg;base64,${b64("photo.jpg")}",pattern:"data:image/png;base64,${b64("pattern.png")}"};</script>
<script>${fs.readFileSync(path.join(here, "srhash.js"), "utf8")}</script>
<script>${src}
window.__h={
  load(key){return new Promise(res=>{const im=new Image();im.onload=()=>{setSource(im,key);res(true);};im.src=window.SRC[key];});},
  set(o){Object.assign(V,o);rebuild();},
  reset(){PRM.forEach(p=>V[p.id]=p.val);},
  layout(){
    const L=[];L.push("grid "+G.cols+" "+G.rows+" "+G.cs);
    for(const s of sprites)L.push("cov "+s.sym.id+" "+s.cov);
    G.cells.forEach((c,i)=>L.push(["cell",i,c.spr?c.spr.sym.id:"-",c.tone,c.lum,c.rot,c.hs,c.v,c.j,c.b,c.rs,c.e?1:0].join(" ")));
    for(const l of G.links)L.push(["link",l.a.r*G.cols+l.a.q,l.b.r*G.cols+l.b.q,l.style,l.arrow?1:0,l.P.length,...l.P.flat()].join(" "));
    return L.join("\\n")+"\\n";
  },
  frame(fi){setPlaying(false);t=fi;render(true);return cv.toDataURL("image/png");},
  src(){return srcC.toDataURL("image/png");}
};
</script>`;

// ------------------------------------------------------------------ Chrome
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "sr-golden-"));
fs.writeFileSync(path.join(tmp, "harness.html"), html);
const port = 9300 + Math.floor(Math.random() * 600);
const proc = spawn(chrome, ["--headless=new", `--remote-debugging-port=${port}`, `--user-data-dir=${path.join(tmp, "profile")}`,
  "--no-first-run", "--no-default-browser-check", "--disable-gpu", "--force-device-scale-factor=1",
  "--allow-file-access-from-files", "about:blank"], { stdio: "ignore" });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let target;
for (let k = 0; k < 100 && !target; k++) {
  try { target = (await (await fetch(`http://127.0.0.1:${port}/json/list`)).json()).find(t => t.type === "page"); } catch { await sleep(100); }
}
if (!target) throw new Error("Chrome did not start");
const ws = new WebSocket(target.webSocketDebuggerUrl);
await new Promise((res, rej) => { ws.onopen = res; ws.onerror = rej; });
let msgId = 0; const pending = new Map();
ws.onmessage = ev => {
  const m = JSON.parse(ev.data);
  if (m.id && pending.has(m.id)) { pending.get(m.id)(m); pending.delete(m.id); }
  else if (m.method === "Runtime.exceptionThrown") console.error("page error:", m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
};
const cdp = (method, params = {}) => new Promise(res => { const id = ++msgId; pending.set(id, res); ws.send(JSON.stringify({ id, method, params })); });
const ev = async expr => {
  const r = await cdp("Runtime.evaluate", { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.result.exceptionDetails) throw new Error(JSON.stringify(r.result.exceptionDetails));
  return r.result.result.value;
};
await cdp("Page.enable");
await cdp("Runtime.enable");
await cdp("Page.navigate", { url: "file://" + path.join(tmp, "harness.html") });
for (let k = 0; k < 100; k++) { if (await ev("typeof window.__h==='object'").catch(() => false)) break; await sleep(100); }
const version = (await (await fetch(`http://127.0.0.1:${port}/json/version`)).json()).Browser;

const writePng = (file, dataUrl) => fs.writeFileSync(path.join(outDir, file), Buffer.from(dataUrl.split(",")[1], "base64"));

// ------------------------------------------------------------------ cases
// Layout cases: prototype parameter ids (see PRM in engine.js).
const LAYOUTS = {
  default: {},
  tone_straight: { draw: "tone", conn: "grid" },
  contour_diag: { draw: "contour", edge: 60, snap: "diag" },
  free_center_luma: { snap: "free", bOrder: "center", rMode: "luma", conn: "routed", seed: 7 },
  blue_dark_cell12: { look: "blue", bOrder: "dark", cell: 12 },
  sparse_random: { f_inst: false, f_equip: false, bOrder: "random", seed: 4242, sigStyle: "elec", cell: 32, reach: 5, linkDen: 80, toneMatch: 20 },
  inst_heavy: { f_valves: false, f_pipes: false, sigStyle: "pneu", reach: 2, linkDen: 100, toneMatch: 0, maxSize: 160, minSize: 10, contrast: 220, blank: 40 },
};
const FRAME_LOOKS = ["ink", "blue", "torus"];
const FRAMES = { build: 30, hold: 65, resolve: 98, end: 143 };

const manifest = [`# Generated by make_goldens.mjs from prototype/engine.js with patches P1-P4. ${version}`];
for (const key of ["photo", "pattern"]) {
  await ev(`__h.load(${JSON.stringify(key)})`);
  writePng(`src_${key}.png`, await ev("__h.src()"));
  for (const [name, o] of Object.entries(LAYOUTS)) {
    await ev(`__h.reset();__h.set(${JSON.stringify(o)});true`);
    const params = Object.entries(o).map(([k, v]) => `param ${k} ${v}`).join("\n");
    fs.writeFileSync(path.join(outDir, `layout_${key}_${name}.txt`), (params ? params + "\n" : "") + await ev("__h.layout()"));
    manifest.push(`layout ${key} ${name}`);
  }
}
await ev(`__h.load("photo")`);
for (const look of FRAME_LOOKS) {
  await ev(`__h.reset();__h.set({look:${JSON.stringify(look)}});true`);
  for (const [phase, fi] of Object.entries(FRAMES)) {
    writePng(`proto_${look}_${phase}.png`, await ev(`__h.frame(${fi})`));
    manifest.push(`frame ${look} ${phase} ${fi}`);
  }
}
fs.writeFileSync(path.join(outDir, "MANIFEST.txt"), manifest.join("\n") + "\n");
ws.close();
const exited = new Promise(r => proc.on("exit", r));
proc.kill();
await exited;
fs.rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
console.log(`wrote ${manifest.length - 1} golden cases with ${version}`);

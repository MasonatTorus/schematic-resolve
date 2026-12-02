// Builds docs/review/symbol-review.pdf: the symbol review sheet for an
// engineer's sign-off before release.
//
//   node docs/review/make_symbol_review.mjs [--chrome PATH] [--keep]
//
// 1. Compiles symbol_review_render.cpp against the core sources (one compiler
//    process, low priority) and runs it: every picture in the sheet is drawn
//    by the real core rasteriser from core/data/symbols.srl.
// 2. Reads the "Symbol library" table from docs/SPEC.md for each symbol's
//    claimed convention.
// 3. Writes the sheet as HTML and prints it to PDF with headless Chrome
//    (A4 landscape, black on white).
//
// The questions on the last pages are in questions.json next to this script,
// written by hand from the drawn symbols; edit that file to change them.
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, writeFileSync, mkdirSync, rmSync, existsSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const root = resolve(here, "../..");
const args = process.argv.slice(2);
const chrome = args.includes("--chrome") ? args[args.indexOf("--chrome") + 1]
  : "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome";
const keep = args.includes("--keep");

const work = mkdtempSync(join(tmpdir(), "sr-review-"));
const img = join(work, "img");
mkdirSync(img);
const nice = (cmd, a, opts = {}) => execFileSync("nice", ["-n", "15", cmd, ...a], { stdio: "inherit", ...opts });

// ---------------------------------------------------------------- render
const srl = join(root, "core/data/symbols.srl");
execFileSync("cmake", [`-DIN=${srl}`, `-DOUT=${join(work, "symbols_data.cpp")}`, "-DVAR=kBuiltinSymbolLibrary",
  "-P", join(root, "core/cmake/EmbedFile.cmake")], { stdio: "inherit" });
const coreSrc = ["atlas", "image", "imageio", "layout", "library", "params", "paramio", "raster", "render", "timing"]
  .map((f) => join(root, "core/src", f + ".cpp"));
const bin = join(work, "symbol_review_render");
nice("c++", ["-std=c++17", "-O2", "-ffp-contract=off", "-I", join(root, "core/include"),
  "-I", join(root, "core/third_party/stb"), ...coreSrc, join(work, "symbols_data.cpp"),
  join(here, "symbol_review_render.cpp"), "-o", bin]);
nice(bin, [srl, img]);
const meta = JSON.parse(readFileSync(join(img, "meta.json"), "utf8"));

// ---------------------------------------------------------------- spec table
const spec = readFileSync(join(root, "docs/SPEC.md"), "utf8");
const section = spec.slice(spec.indexOf("## Symbol library"), spec.indexOf("## Time model"));
const rows = section.split("\n").filter((l) => /^\| (Lines & fittings|Instruments|Valves|Equipment) \|/.test(l))
  .map((l) => l.split("|").slice(1, -1).map((c) => c.trim()));
if (rows.length !== meta.symbols.length) throw new Error(`spec table has ${rows.length} rows, library ${meta.symbols.length} symbols`);
const standardFor = {
  "Instruments": "ISA-5.1",
  "Valves": "ISO 10628-2",
  "Equipment": "ISO 10628-2",
  "Lines & fittings": "Not named in the spec (it names ISA-5.1 for instruments and ISO 10628-2 for equipment and valves); ISO 10628-2 is the nearer one",
};
const symbols = meta.symbols.map((s, i) => {
  const [family, specName, convention, inl] = rows[i];
  if (family !== s.family) throw new Error(`row ${i + 1}: spec family ${family}, library ${s.family}`);
  return { ...s, specName, convention, specInline: inl === "yes" };
});
const questions = JSON.parse(readFileSync(join(here, "questions.json"), "utf8"));
const qFor = (id) => questions.filter((q) => q.refs.includes(id)).map((q) => "Q" + (questions.indexOf(q) + 1));

// ---------------------------------------------------------------- HTML
const esc = (s) => String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
const pic = (name, w, cls = "") => `<img class="${cls}" src="img/${name}.png" style="width:${w}px">`;
const review = (label = "") => `
  <div class="review">
    <div class="ticks"><b>${label || "Your verdict"}</b>
      <span><i class="box"></i> Correct</span><span><i class="box"></i> Acceptable</span><span><i class="box"></i> Wrong</span>
    </div>
    <div class="notes">Notes</div><div class="notes"></div>
  </div>`;
let n = 0;
const entryHead = (s) => {
  n += 1;
  const qs = qFor(s.id);
  return `
    <h2><span class="num">${n}</span> ${esc(s.name)}</h2>
    <table class="meta">
      <tr><th>Family</th><td>${esc(s.family)}</td></tr>
      <tr><th>Standard claimed</th><td>${esc(standardFor[s.family])}</td></tr>
      <tr><th>Convention (spec)</th><td>${esc(s.convention)}</td></tr>
      <tr><th>In-line</th><td>${s.inline ? "Yes: sits on a pipe, may be turned to follow edges" : "No: free-standing, never rotated"}${s.inline !== s.specInline ? " <b>(spec says otherwise)</b>" : ""}</td></tr>
      <tr><th>Variants</th><td>${s.variants > 1 ? `${s.variants}, one per instrument tag (shown below)` : "One"}</td></tr>
      <tr><th>Library id</th><td><code>${esc(s.id)}</code></td></tr>
      ${qs.length ? `<tr><th>My questions</th><td>${qs.join(", ")} (last pages)</td></tr>` : ""}
    </table>`;
};
const views = (s) => `
  <div class="views">
    <figure>${pic(`sym_${s.id}_big`, 200, "cell")}<figcaption>10&times; (a 200 px cell)</figcaption></figure>
    <figure>${pic(`sym_${s.id}_20x10`, 200, "cell px")}<figcaption>The real 20 px cell, each pixel enlarged 10&times;</figcaption></figure>
    <div class="narrow"><figure class="actual">${pic(`sym_${s.id}_20`, 20, "cell px")}<figcaption>Actual size, 20 px</figcaption></figure>
    ${existsSync(join(img, `rot_${s.id}.png`)) ? `<figure>${pic(`rot_${s.id}`, 80, "cell")}<figcaption>Turned 90&deg; (risers, edges)</figcaption></figure>` : ""}</div>
  </div>`;

const pages = [];
// Cover
pages.push(`
<section class="page cover">
  <h1>Schematic Resolve: symbol review sheet</h1>
  <p class="sub">For a process engineer's check before public release &middot; generated ${new Date().toISOString().slice(0, 10)} from <code>core/data/symbols.srl</code> and <code>docs/SPEC.md</code></p>
  <div class="cols">
    <div>
      <h3>What this is</h3>
      <p>Schematic Resolve is a plug-in for Adobe After Effects, the video tool. It redraws a photo or a video clip as a piping and instrumentation diagram (P&amp;ID) made of small symbols on a grid, then dissolves the drawing back into the original picture. Editors use it for title sequences and transitions.</p>
      <p>The symbols are used <b>decoratively</b>: they are chosen by how much ink they put down, so dark parts of the picture get dense symbols and light parts get sparse ones. The drawing does not describe a real plant and nobody will build from it.</p>
      <p>Even so, the audience includes engineers, and a valve, a bubble or a signal line that an engineer would call wrong undermines the piece. We want every symbol and line to <b>read correctly</b> to someone who draws P&amp;IDs for a living. The spec claims ISA-5.1 for instruments and ISO 10628-2 for valves and equipment.</p>
      <h3>How the symbols are drawn</h3>
      <p>Every picture in this sheet is drawn by the plug-in's own rasteriser from its symbol library, not redrawn by hand. In a typical frame each symbol sits in a 20&times;20 pixel cell (about 96 cells across a 1080p frame), so the "actual size" pictures are what a viewer sees; the 10&times; pictures show the geometry. Line weights are the defaults: symbol outlines 1.4 px, process lines 1.3 px and signal lines 0.78 px at a 20 px cell, all scaled up in the large pictures. Symbols can also be drawn from 30% to 125% of the cell.</p>
    </div>
    <div>
      <h3>What we ask you to check</h3>
      <ol>
        <li><b>Each symbol</b> (entries 1&ndash;${meta.symbols.length}): does it read as what its name says, under the convention it claims? Are proportions, orientation and details right? For instruments, are the tag letters plausible in that kind of bubble?</li>
        <li><b>Line conventions</b>: process lines, electrical and pneumatic signal lines, flow arrows, the reducer, and how lines meet symbol outlines.</li>
        <li><b>Instrument tags</b>: the function letters used, the bubble for each mounting type, and how the optional area prefix prints.</li>
        <li><b>My questions</b> on the last pages: points where I suspect the drawing departs from ISA-5.1 or ISO 10628-2. They are questions, not findings; please answer each.</li>
      </ol>
      <p>Tick one box per entry: <b>Correct</b> (as an engineer would draw it), <b>Acceptable</b> (not textbook, but would not bother an engineer in a decorative drawing), or <b>Wrong</b> (an engineer would notice). Please add a note for anything not Correct, saying what you would change.</p>
      <p>The library is one data file, so corrections are cheap. Nothing has been changed for this review.</p>
      <div class="signoff">
        <div>Reviewer</div><div>Date</div><div>Signature</div>
      </div>
    </div>
  </div>
</section>`);

// Symbol entries: instruments one per page with their variants, others two per page.
const plain = symbols.filter((s) => s.variants === 1);
const inst = symbols.filter((s) => s.variants > 1);
const ordered = symbols;  // keep library order for numbering
let pending = [];
const flush = () => {
  if (pending.length) pages.push(`<section class="page entries">${pending.join("")}</section>`);
  pending = [];
};
for (const s of ordered) {
  if (s.variants > 1) {
    flush();
    const tiles = Array.from({ length: s.variants }, (_, v) =>
      `<figure>${pic(`var_${s.id}_${v}`, 120, "cell")}<figcaption>${pic(`var_${s.id}_${v}_20`, 20, "cell px")}</figcaption></figure>`).join("");
    pages.push(`<section class="page entries"><div class="entry">
      <div class="left">${views(s)}</div><div class="right">${entryHead(s)}${review()}</div></div>
      <div class="variants"><h4>All ${s.variants} variants at 6&times; (with each one at actual size beneath)</h4><div class="vgrid">${tiles}</div></div>
    </section>`);
  } else {
    pending.push(`<div class="entry"><div class="left">${views(s)}</div><div class="right">${entryHead(s)}${review()}</div></div>`);
    if (pending.length === 2) flush();
  }
}
flush();

// Line conventions.
const scene = (name, w, cap) => `<figure class="scene">${pic(name, w, "cell")}<figcaption>${cap}</figcaption></figure>`;
pages.push(`<section class="page lines">
  <h2 class="sec">Line conventions</h2>
  <p class="lead">Connecting lines are drawn between symbols up to three cells apart, straight or with one elbow. A line between two non-instrument symbols is a <b>process line</b> (solid, 1.3 px). Any line that touches an instrument is a <b>signal line</b> at 60% of the process weight, either <b>electrical</b> (dashed) or <b>pneumatic</b> (solid with pairs of slashes); the editor picks one or a seeded mix. Some process lines longer than 1.5 cells carry a <b>flow arrow</b> at the middle of their longest leg. Pictures at 7.5&times; (150 px per cell) unless marked.</p>
  <div class="row">
    ${scene("line_process", 735, "A. Process lines between valves: with a flow arrow (left) and without (right).")}
  </div>
  <div class="row">
    ${scene("line_inline_run", 735, "B. In-line symbols in neighbouring cells join through their pipe stubs, with no connecting line: process line, flow arrow, concentric reducer, gate valve, check valve, flow arrow, process line.")}
  </div>
  <div class="row two">
    ${scene("line_signal_electrical", 420, "C. Electrical signal lines (dashed): control-room controller to diaphragm control valve; field transmitter up to the controller.")}
    ${scene("line_signal_pneumatic", 420, "D. Pneumatic signal lines (pairs of slashes), same arrangement.")}
  </div>
  ${review("Process, signal lines and arrows (A, C, D)")}
</section>`);
pages.push(`<section class="page lines">
  <h2 class="sec">Line conventions, continued</h2>
  <div class="row two">
    ${scene("line_elbow", 330, "E. Elbow routes (4.4&times;, 88 px per cell): tank to pump with a flow arrow, pump to a gate valve turned onto a riser.")}
    <div>
      ${scene("line_instrument_to_pipe", 300, "F. An instrument linked to a pipe: the engine makes every line touching an instrument a signal line (here electrical).")}
      ${scene("line_inline_run_20", 140, "B at actual size (20 px cells).")}
      ${scene("line_mini_20", 200, "A small arrangement at actual size, 20 px cells.")}
      ${scene("line_mini_20", 300, "The same, 1.5&times;.")}
    </div>
  </div>
  <h3>G. How lines meet outlines</h3>
  <p class="lead">A line runs from cell centre to cell centre and both ends are pulled back 0.36 of a cell (times the symbol's size), so it stops near the outline of a symbol 0.6 cells across. In-line symbols have pipe stubs to the cell edge, which the line overlaps. Other symbols are met wherever the line arrives, at the cell's centre height. Each picture: a process line from a pipe into the symbol, 3&times; (60 px per cell).</p>
  <div class="meetgrid">
    ${["pump", "compr", "hx", "tank", "column", "packed", "psv", "field", "dcs"].map((id) =>
      scene(`meet_${id}`, 180, { pump: "Pump", compr: "Compressor", hx: "Heat exchanger", tank: "Tank", column: "Tray column", packed: "Packed column", psv: "Relief valve", field: "Field instrument (electrical)", dcs: "DCS (pneumatic)" }[id])).join("")}
  </div>
  ${review("Elbows, reducer and how lines meet outlines (B, E, F, G)")}
</section>`);

// Instrument tags.
const kinds = [["field", "Field mounted"], ["panel", "Control room, accessible"], ["behind", "Behind the panel"],
  ["dcs", "Shared display / DCS"], ["plc", "PLC function"], ["comp", "Computer function"]];
pages.push(`<section class="page tags">
  <h2 class="sec">Instrument tags</h2>
  <div class="cols">
    <div>
      <h3>Function letters and loop numbers used</h3>
      <p class="lead">Each instrument symbol has ${meta.tags.length} variants, one per tag below, and the seed picks one per cell. Any tag can appear in any of the six bubble types. Letters are 0.17 of a cell high (0.15 for three letters), loop numbers 0.13, both shrunk if needed to fit 0.46 of a cell across; single-stroke lettering.</p>
      <table class="taglist"><tr><th>Tag</th><th>Loop no.</th><th>Reads as (ISA-5.1)</th></tr>
      ${meta.tags.map(([l, num]) => `<tr><td><b>${l}</b></td><td>${num}</td><td>${{
        FT: "Flow transmitter", PT: "Pressure transmitter", TIC: "Temperature indicating controller", LIC: "Level indicating controller",
        FIC: "Flow indicating controller", PI: "Pressure indicator (gauge)", TT: "Temperature transmitter", LT: "Level transmitter",
        PIC: "Pressure indicating controller", FY: "Flow relay / compute / convert", TI: "Temperature indicator", LSH: "Level switch, high",
      }[l] || ""}</td></tr>`).join("")}
      </table>
    </div>
    <div>
      <h3>Each mounting type with a tag and loop number, and the Tag Prefix</h3>
      <p class="lead">The editor may set a Tag Prefix of up to 4 characters (an area code). It prints on the number line, joined by a hyphen: prefix <code>12</code> turns <b>TIC 204</b> into <b>TIC</b> over <b>12-204</b>. Shown with no prefix, a 2-character and a 4-character prefix; 3.2&times; (64 px per cell).</p>
      <table class="tagtable"><tr><th></th><th>No prefix</th><th>Prefix "12"</th><th>Prefix "A123"</th></tr>
      ${kinds.map(([id, label]) => `<tr><th>${label}</th>${["none", "12", "A123"].map((p) => `<td>${pic(`tag_${id}_${p}`, 64, "cell")}</td>`).join("")}</tr>`).join("")}
      </table>
    </div>
  </div>
  ${review("Tag letters, bubbles and Tag Prefix")}
</section>`);

// Questions.
const qhtml = questions.map((q, i) => `<li><b>Q${i + 1}. ${esc(q.title)}</b> ${esc(q.text)}
  <span class="qrefs">(${q.refs.map((r) => { const k = symbols.findIndex((s) => s.id === r); return k >= 0 ? `entry ${k + 1}` : r; }).join(", ")})</span>
  <div class="answer"><span><i class="box"></i> Yes, a departure</span><span><i class="box"></i> No / acceptable</span><span class="line">Note</span></div></li>`).join("");
pages.push(`<section class="page questions">
  <h2 class="sec">My questions for the reviewer</h2>
  <p class="lead">Where I compared the drawn symbols with what I know of ISA-5.1 and ISO 10628-2 and suspect a departure. I do not have the standards' text in front of me, so each point is a question for you, not a finding. Please mark each one.</p>
  <ol class="qlist">${qhtml}</ol>
</section>`);

const html = `<!doctype html><html><head><meta charset="utf-8"><title>Schematic Resolve symbol review</title>
<style>
@page { size: A4 landscape; margin: 11mm 13mm; }
* { box-sizing: border-box; }
body { margin: 0; font: 10.5px/1.4 "Helvetica Neue", Helvetica, Arial, sans-serif; color: #000; background: #fff; }
.page { page-break-after: always; break-after: page; }
.page:last-child { page-break-after: auto; break-after: auto; }
h1 { font-size: 24px; margin: 0 0 4px; } h2 { font-size: 15px; margin: 0 0 6px; } h3 { font-size: 12px; margin: 10px 0 4px; }
h4 { font-size: 11px; margin: 6px 0 4px; }
.sub { color: #000; margin: 0 0 12px; font-size: 10px; }
code { font: 9.5px Menlo, monospace; }
.cols { display: grid; grid-template-columns: 1fr 1fr; gap: 26px; }
.cover p, .cover li { font-size: 11.5px; line-height: 1.5; } .cover ol { padding-left: 18px; }
.signoff { display: grid; grid-template-columns: 1fr 1fr 1fr; gap: 14px; margin-top: 22px; }
.signoff div { border-top: 1px solid #000; padding-top: 3px; margin-top: 26px; }
.entry { display: grid; grid-template-columns: 520px 1fr; gap: 18px; border-top: 1.5px solid #000; padding: 10px 0 8px; break-inside: avoid; }
.entries .entry + .entry { margin-top: 6px; }
.views { display: flex; gap: 14px; align-items: flex-start; } .narrow { width: 82px; display: flex; flex-direction: column; gap: 12px; }
figure { margin: 0; } figcaption { font-size: 9px; margin-top: 3px; max-width: 200px; }
img.cell { border: 0.5px dotted #666; display: block; box-sizing: content-box; }
img.px { image-rendering: pixelated; }
.num { display: inline-block; min-width: 22px; padding: 1px 5px; border: 1.5px solid #000; text-align: center; margin-right: 6px; }
table.meta { border-collapse: collapse; width: 100%; margin-bottom: 8px; }
table.meta th { text-align: left; font-weight: 600; width: 125px; vertical-align: top; padding: 2px 8px 2px 0; }
table.meta td { padding: 2px 0; }
.review { border: 1px solid #000; padding: 6px 8px 4px; break-inside: avoid; margin-top: 6px; }
.ticks { display: flex; gap: 20px; align-items: center; flex-wrap: wrap; }
.ticks span, .answer span { display: inline-flex; align-items: center; gap: 5px; }
i.box { display: inline-block; width: 11px; height: 11px; border: 1.2px solid #000; }
.notes { border-bottom: 1px solid #000; height: 20px; font-size: 9px; padding-top: 2px; }
.variants { border-top: 0.5px solid #000; padding-top: 4px; }
.vgrid { display: grid; grid-template-columns: repeat(6, 122px); gap: 10px 40px; }
.vgrid figcaption img { margin-top: 4px; }
.sec { font-size: 17px; border-bottom: 1.5px solid #000; padding-bottom: 3px; }
.lead { margin: 4px 0 8px; }
.row { margin-bottom: 8px; } .row.two { display: flex; gap: 22px; align-items: flex-start; } .row.two > div { display: flex; flex-wrap: wrap; gap: 0 18px; align-content: flex-start; max-width: 640px; }
.scene figcaption { max-width: none; } .scene { margin-bottom: 6px; }
.meetgrid { display: grid; grid-template-columns: repeat(5, 182px); gap: 4px 18px; }
table.taglist, table.tagtable { border-collapse: collapse; }
table.taglist td, table.taglist th { border-bottom: 0.5px solid #000; padding: 2px 10px 2px 0; text-align: left; }
table.tagtable th { text-align: left; padding: 2px 10px 2px 0; font-weight: 600; } table.tagtable td { padding: 2px 8px 2px 0; }
.qlist { padding-left: 0; list-style: none; margin: 0; }
.qlist li { break-inside: avoid; border-top: 0.5px solid #000; padding: 5px 0 4px; }
.qrefs { font-size: 9px; }
.answer { display: flex; gap: 18px; margin-top: 3px; align-items: center; }
.answer .line { flex: 1; border-bottom: 1px solid #000; height: 14px; font-size: 9px; }
</style></head><body>${pages.join("\n")}</body></html>`;
const htmlPath = join(work, "review.html");
writeFileSync(htmlPath, html);

// ---------------------------------------------------------------- PDF
const pdf = join(here, "symbol-review.pdf");
nice(chrome, ["--headless=new", "--disable-gpu", "--no-pdf-header-footer", "--allow-file-access-from-files",
  `--user-data-dir=${join(work, "chrome")}`, `--print-to-pdf=${pdf}`, "file://" + htmlPath], { stdio: "ignore" });
const pagesOut = (readFileSync(pdf, "latin1").match(/\/Type\s*\/Page[^s]/g) || []).length;
console.log(`${pdf}: ${pagesOut} pages`);
if (keep) console.log(`work files kept in ${work}`);
else rmSync(work, { recursive: true, force: true });

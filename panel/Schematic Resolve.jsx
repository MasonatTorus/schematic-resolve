/* Schematic Resolve: ScriptUI panel for After Effects (stopgap for the native effect).
   Window > Schematic Resolve.jsx. Select a layer in the active comp, set the controls, press Render.
   The panel exports the layer at comp size, runs the Schematic Resolve renderer (headless Chrome, installed by
   panel/install.sh in ~/Library/Application Support/Schematic Resolve/renderer), imports the PNG sequence and
   places it directly above the layer at its in point. Rendering again for the same layer replaces the earlier result. */
(function (thisObj) {
  var TOOL = "Schematic Resolve";
  var TAG = "SchematicResolve:";               // prefix of the result layer's comment, followed by the source layer id
  var RENDERER = Folder.userData.fsName + "/Schematic Resolve/renderer/sr-render";
  var RENDER_ROOT = Folder.myDocuments.fsName + "/Schematic Resolve Renders";
  var PROJECT_FOLDER = "Schematic Resolve Renders";

  var LOOKS = [["ink", "Ink on drafting paper"], ["blue", "Blueprint"], ["torus", "Torus orange on ink"], ["red", "Redline on paper"]];
  var DRAWS = [["half", "Halftone: size follows tone"], ["tone", "Symbol choice only"], ["contour", "Contours only"]];
  var INKS = [["photo", "Photo through the stencil"], ["look", "Flat ink colour"]];
  var CONNS = [["off", "Off"], ["grid", "Straight runs"], ["routed", "Routed elbows"], ["both", "Runs + elbows"]];
  var RMODES = [["cell", "Cell dissolve"], ["cross", "Crossfade"], ["luma", "Luma (darkest first)"]];
  var DEFAULTS = { look: "ink", draw: "half", inkSrc: "photo", cell: 20, conn: "both", bStart: 0, bDur: 54, rStart: 76, rDur: 44, rMode: "cell", seed: 1928 };

  /* ---------- helpers ---------- */
  function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'"; }       // POSIX shell quoting
  function toJSON(o) {
    var parts = [];
    for (var k in o) if (o.hasOwnProperty(k)) {
      var v = o[k];
      parts.push('"' + k + '":' + (typeof v === "string" ? '"' + v.replace(/\\/g, "\\\\").replace(/"/g, '\\"') + '"' : String(v)));
    }
    return "{" + parts.join(",") + "}";
  }
  function writeText(path, text) {
    var f = new File(path); f.encoding = "UTF-8";
    if (!f.open("w")) throw new Error("Could not write " + path);
    f.write(text); f.close();
  }
  function removeTree(folder) {
    if (!folder.exists) return;
    var items = folder.getFiles();
    for (var i = 0; i < items.length; i++) { if (items[i] instanceof Folder) removeTree(items[i]); else items[i].remove(); }
    folder.remove();
  }
  function pad(n, w) { var s = String(n); while (s.length < w) s = "0" + s; return s; }
  function stamp() { var d = new Date(); return d.getFullYear() + pad(d.getMonth() + 1, 2) + pad(d.getDate(), 2) + "-" + pad(d.getHours(), 2) + pad(d.getMinutes(), 2) + pad(d.getSeconds(), 2); }
  function safeName(s) { return String(s).replace(/[^A-Za-z0-9 _.-]+/g, "_").substr(0, 40); }
  function layerKey(layer) { try { if (layer.id !== undefined) return "id" + layer.id; } catch (e) {} return "name" + layer.name; }

  function scriptsCanWriteFiles() {
    var keys = [["Main Pref Section v2", "Pref_SCRIPTING_FILE_NETWORK_SECURITY"], ["Main Pref Section", "Pref_SCRIPTING_FILE_NETWORK_SECURITY"]];
    for (var i = 0; i < keys.length; i++) {
      try { var v = app.preferences.getPrefAsLong(keys[i][0], keys[i][1]); if (v === 1) return true; if (v === 0) return false; } catch (e) {}
    }
    // Preference not readable: try a harmless write instead.
    try { var f = new File(Folder.temp.fsName + "/sr-write-test.txt"); if (f.open("w")) { f.write("ok"); f.close(); f.remove(); return true; } } catch (e2) {}
    return false;
  }
  var PREF_MSG = "Schematic Resolve needs permission to write files and run its renderer.\n\n" +
    "Turn on: After Effects > Settings > Scripting & Expressions > \"Allow Scripts to Write Files and Access Network\", then press Render again.";

  /* ---------- the render path (also callable without UI, for tests) ---------- */
  function findResults(comp, key) {
    var out = [];
    for (var i = 1; i <= comp.numLayers; i++) { var l = comp.layer(i); if (l.comment && l.comment.indexOf(TAG + key + "|") === 0) out.push(l); }
    return out;
  }
  function getFolder() {
    for (var i = 1; i <= app.project.numItems; i++) { var it = app.project.item(i); if (it instanceof FolderItem && it.name === PROJECT_FOLDER) return it; }
    return app.project.items.addFolder(PROJECT_FOLDER);
  }

  // Render the layer's pixels (as composited in its comp, at comp size) for frames [inPoint, inPoint + n) to PNGs.
  function exportSource(comp, layer, n, dir) {
    var rq = app.project.renderQueue, dup = null, rqi = null, saved = [];
    try {
      dup = comp.duplicate();
      dup.name = "SR export (temporary)";
      for (var i = 1; i <= dup.numLayers; i++) {
        var l = dup.layer(i);
        try { l.solo = false; } catch (e) {}
        if (i !== layer.index && !(l instanceof CameraLayer) && !(l instanceof LightLayer)) { try { l.enabled = false; } catch (e) {} try { l.audioEnabled = false; } catch (e) {} }
      }
      var dl = dup.layer(layer.index); dl.enabled = true;
      var fd = comp.frameDuration;
      dup.duration = Math.max(dup.duration, layer.inPoint + (n + 1) * fd);
      for (var r = 1; r <= rq.numItems; r++) { var it = rq.item(r); if (it.status === RQItemStatus.QUEUED) { saved.push(it); it.render = false; } }
      rqi = rq.items.add(dup);
      rqi.timeSpanStart = layer.inPoint;
      rqi.timeSpanDuration = n * fd;
      var om = rqi.outputModule(1);
      // AE 2027 does not let scripts set "Format" (not in GetSettingsFormat.STRING_SETTABLE, even with file access on),
      // so this normally uses the stock TIFF template; the renderer converts TIFF with sips. PNG is tried first for other versions.
      var ext = null;
      try { om.setSettings({ "Format": "PNG Sequence" }); ext = "png"; } catch (e) {}
      if (!ext) { try { om.applyTemplate("TIFF Sequence with Alpha"); ext = "tif"; } catch (e) {} }
      if (!ext) throw new Error("Could not set the render queue output to a PNG or TIFF sequence.");
      om.file = new File(dir + "/src_[#####]." + ext);
      rq.render();
      if (rqi.status !== RQItemStatus.DONE) throw new Error("After Effects did not finish exporting the source frames (render status " + rqi.status + ").");
    } finally {
      try { if (rqi) rqi.remove(); } catch (e) {}
      for (var s = 0; s < saved.length; s++) { try { saved[s].render = true; } catch (e) {} }
      try { if (dup) dup.remove(); } catch (e) {}
    }
    var files = new Folder(dir).getFiles(function (f) { return f instanceof File && /\.(png|tif|tiff)$/i.test(f.name); });
    if (!files.length) throw new Error("No source frames were exported to " + dir);
    return files.length;
  }

  // Output length and how many source frames to export: one for a still, else up to the layer's out point.
  function plan(comp, layer, settings) {
    var fd = comp.frameDuration;
    var total = Math.max(settings.bStart + settings.bDur, settings.rStart + settings.rDur) + 1;
    var src = layer.source;
    var still = (src instanceof FootageItem) && (src.mainSource instanceof SolidSource || src.mainSource.isStill);
    var layerFrames = Math.max(1, Math.round((layer.outPoint - layer.inPoint) / fd));
    return { total: total, still: still, nSrc: still ? 1 : Math.min(total, layerFrames) };
  }

  // Import the rendered PNG sequence and put it directly above the layer at its in point, replacing an earlier result.
  function placeResult(comp, layer, outDirPath, settings) {
    var key = layerKey(layer), nl = null;
    app.beginUndoGroup(TOOL);
    try {
      var old = findResults(comp, key), oldItems = [];
      for (var i = 0; i < old.length; i++) { oldItems.push(old[i].source); old[i].remove(); }
      for (var j = 0; j < oldItems.length; j++) {
        var it = oldItems[j];
        if (it && it.usedIn.length === 0) {
          var f = it.mainSource && it.mainSource.file;
          it.remove();
          // Delete the old frames too, but only inside our own render folder.
          try { if (f && f.parent && f.parent.parent && f.parent.parent.fsName.indexOf(RENDER_ROOT + "/") === 0) removeTree(f.parent.parent); } catch (e) {}
        }
      }
      var pngs = new Folder(outDirPath).getFiles("*.png");
      if (!pngs.length) throw new Error("The renderer wrote no frames to " + outDirPath);
      pngs.sort(function (a, b) { return a.name < b.name ? -1 : a.name > b.name ? 1 : 0; });
      var io = new ImportOptions(pngs[0]);
      io.sequence = true;
      try { io.forceAlphabetical = true; } catch (e) {}
      var item = app.project.importFile(io);
      item.mainSource.conformFrameRate = comp.frameRate;
      item.pixelAspect = comp.pixelAspect;
      item.name = TOOL + " - " + layer.name;
      item.parentFolder = getFolder();
      nl = comp.layers.add(item);
      nl.moveBefore(layer);
      nl.startTime = layer.inPoint;
      nl.name = TOOL + " - " + layer.name;
      nl.comment = TAG + key + "|" + toJSON(settings);
      try { nl.label = 11; } catch (e) {}
    } finally { app.endUndoGroup(); }
    return nl;
  }

  function render(comp, layer, settings, log) {
    log = log || function () {};
    if (!(comp instanceof CompItem)) throw new Error("Open a composition and select a layer first.");
    if (!layer) throw new Error("Select a layer in the active composition first.");
    if (layer.comment && layer.comment.indexOf(TAG) === 0) throw new Error("That layer is a Schematic Resolve result. Select the source layer under it instead.");
    if (!scriptsCanWriteFiles()) throw new Error(PREF_MSG);
    if (!new File(RENDERER).exists) throw new Error("The Schematic Resolve renderer is not installed (expected " + RENDERER + "). Run panel/install.sh.");

    var p = plan(comp, layer, settings), total = p.total, nSrc = p.nSrc;

    var root = new Folder(RENDER_ROOT); if (!root.exists) root.create();
    var job = new Folder(RENDER_ROOT + "/" + safeName(comp.name) + "_" + safeName(layer.name) + "_" + stamp());
    if (job.exists) removeTree(job);
    job.create();
    var srcDir = new Folder(job.fsName + "/source"); srcDir.create();
    var outDir = new Folder(job.fsName + "/frames"); outDir.create();

    log("Exporting " + nSrc + " source frame" + (nSrc > 1 ? "s" : "") + "...");
    exportSource(comp, layer, nSrc, srcDir.fsName);

    var settingsPath = job.fsName + "/settings.json";
    writeText(settingsPath, toJSON(settings));
    log("Rendering " + total + " frames (this can take a minute)...");
    var cmd = q(RENDERER) + " --input " + q(srcDir.fsName) + " --settings " + q(settingsPath) + " --out " + q(outDir.fsName) +
      " --width " + comp.width + " --height " + comp.height + " --frames " + total + " > " + q(job.fsName + "/render.log") + " 2>&1; tail -n 3 " + q(job.fsName + "/render.log");
    var res = system.callSystem(cmd);
    if (!res || res.indexOf("SR_OK") < 0) {
      var m = (res || "").match(/SR_ERROR (.*)/);
      throw new Error("The renderer failed: " + (m ? m[1] : (res || "no output")) + "\nLog: " + job.fsName + "/render.log");
    }
    removeTree(srcDir);

    log("Importing...");
    var nl = placeResult(comp, layer, outDir.fsName, settings);
    log("Done: " + total + " frames above \"" + layer.name + "\".");
    return { frames: total, folder: outDir.fsName, layer: nl };
  }

  $.global.SchematicResolve = { render: render, plan: plan, exportSource: exportSource, placeResult: placeResult, findResults: findResults, layerKey: layerKey, defaults: DEFAULTS, renderer: RENDERER, PREF_MSG: PREF_MSG };
  if ($.global.SR_NO_UI) return;

  /* ---------- UI ---------- */
  function build(owner) {
    var w = (owner instanceof Panel) ? owner : new Window("palette", TOOL, undefined, { resizeable: true });
    w.orientation = "column"; w.alignChildren = ["fill", "top"]; w.spacing = 6; w.margins = 10;
    var ctl = {};
    function row(label) { var g = w.add("group"); g.orientation = "row"; g.alignChildren = ["left", "center"]; var t = g.add("statictext", undefined, label); t.preferredSize.width = 112; return g; }
    function popup(id, label, opts) {
      var g = row(label), d = g.add("dropdownlist"); d.alignment = ["fill", "center"]; d.preferredSize.width = 170;
      for (var i = 0; i < opts.length; i++) { d.add("item", opts[i][1]); if (opts[i][0] === DEFAULTS[id]) d.selection = i; }
      ctl[id] = { get: function () { return opts[d.selection ? d.selection.index : 0][0]; } };
    }
    function num(id, label, min, max) {
      var g = row(label), e = g.add("edittext", undefined, String(DEFAULTS[id])); e.characters = 7;
      g.add("statictext", undefined, min + " to " + max);
      ctl[id] = { label: label, get: function () {
        var v = Number(e.text);
        if (e.text === "" || isNaN(v) || Math.round(v) !== v || v < min || v > max) throw new Error(label + " must be a whole number from " + min + " to " + max + ".");
        return v; } };
    }
    popup("look", "Look", LOOKS);
    popup("draw", "Shapes Draw By", DRAWS);
    popup("inkSrc", "Stencil Ink", INKS);
    num("cell", "Cell Size (px)", 4, 96);
    popup("conn", "Connecting Lines", CONNS);
    num("bStart", "Build Start (f)", 0, 600);
    num("bDur", "Build Duration (f)", 1, 600);
    num("rStart", "Resolve Start (f)", 0, 600);
    num("rDur", "Resolve Duration (f)", 1, 600);
    popup("rMode", "Resolve Mode", RMODES);
    num("seed", "Random Seed", 0, 99999);
    var btn = w.add("button", undefined, "Render");
    var status = w.add("statictext", undefined, "Select a layer, then Render.", { multiline: true });
    status.preferredSize.height = 44;
    function say(s) { status.text = s; try { w.update(); } catch (e) {} }

    btn.onClick = function () {
      var settings = {};
      try { for (var k in ctl) if (ctl.hasOwnProperty(k)) settings[k] = ctl[k].get(); }
      catch (e) { alert(e.message, TOOL); return; }
      var comp = app.project.activeItem;
      if (!(comp instanceof CompItem)) { alert("Open a composition and select a layer first.", TOOL); return; }
      if (comp.selectedLayers.length !== 1) { alert(comp.selectedLayers.length ? "Select just one layer." : "Select a layer in the active composition first.", TOOL); return; }
      btn.enabled = false;
      try { render(comp, comp.selectedLayers[0], settings, say); }
      catch (e) { say("Failed. See the message."); alert(e.message, TOOL); }
      finally { btn.enabled = true; }
    };
    w.onResizing = w.onResize = function () { this.layout.resize(); };
    if (w instanceof Window) { w.center(); w.show(); } else { w.layout.layout(true); }
    return w;
  }
  build(thisObj);
})(this);

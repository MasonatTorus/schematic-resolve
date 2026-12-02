// AE test of the panel's real Render path (needs "Allow Scripts to Write Files and Access Network" on).
// Runs SchematicResolve.render() twice on a still in a fresh untitled project: defaults, then Look = Blueprint.
// Needs $.global.SR_TEST_DIR (holds panel.jsx and photo.jpg). Reports via the "SR Report" comp.
#include "report.jsxinc"
(function () {
  var dir = $.global.SR_TEST_DIR, out = [];
  try {
    if (app.project.file !== null) throw new Error("A saved project is open; refusing to touch it.");
    app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES); app.newProject();
    $.global.SR_NO_UI = true; $.evalFile(dir + "/panel.jsx"); $.global.SR_NO_UI = false;
    var SR = $.global.SchematicResolve;
    out.push("pref v2 = " + app.preferences.getPrefAsLong("Main Pref Section v2", "Pref_SCRIPTING_FILE_NETWORK_SECURITY"));
    // PNG output retry
    var probeComp = app.project.items.addComp("SR probe", 64, 64, 1, 1, 24);
    var pi = app.project.renderQueue.items.add(probeComp), pom = pi.outputModule(1);
    try { pom.setSettings({ "Format": "PNG Sequence" }); out.push("setSettings PNG: ok -> " + pom.getSettings(GetSettingsFormat.STRING)["Format"]); }
    catch (e) { out.push("setSettings PNG: FAILED " + e.message); }
    pi.remove(); probeComp.remove();

    var item = app.project.importFile(new ImportOptions(new File(dir + "/photo.jpg")));
    var comp = app.project.items.addComp("SR Test Comp", 1920, 1080, 1, 10, 24);
    var bg = comp.layers.addSolid([0.2, 0.2, 0.2], "Background", 1920, 1080, 1, 10);
    var layer = comp.layers.add(item); layer.startTime = 1; layer.moveBefore(bg);
    var log = [];
    var t0 = new Date().getTime();
    var r1 = SR.render(comp, layer, SR.defaults, function (s) { log.push(s); });
    var t1 = new Date().getTime();
    var f1 = r1.folder;
    out.push("run 1: " + r1.frames + " frames in " + Math.round((t1 - t0) / 1000) + " s -> " + f1);
    var s2 = {}; for (var k in SR.defaults) s2[k] = SR.defaults[k]; s2.look = "blue";
    var r2 = SR.render(comp, layer, s2, function (s) { log.push(s); });
    out.push("run 2: " + r2.frames + " frames in " + Math.round((new Date().getTime() - t1) / 1000) + " s -> " + r2.folder);
    out.push("run 1 folder still exists: " + new Folder(f1).exists + " (expect false)");
    var res = SR.findResults(comp, SR.layerKey(layer));
    out.push("layers " + comp.numLayers + " (expect 3), results for layer " + res.length + " (expect 1)");
    out.push("result index " + r2.layer.index + " / source " + layer.index + ", start " + r2.layer.startTime + " / in " + layer.inPoint);
    out.push("result " + Math.round(r2.layer.source.duration * r2.layer.source.frameRate) + " frames @ " + r2.layer.source.frameRate + " fps, " + r2.layer.source.width + "x" + r2.layer.source.height);
    out.push("comment look: " + (r2.layer.comment.indexOf('"look":"blue"') > 0));
    var foot = 0; for (var j = 1; j <= app.project.numItems; j++) if (app.project.item(j).name.indexOf("Schematic Resolve - ") === 0) foot++;
    out.push("result footage items " + foot + " (expect 1), project items " + app.project.numItems + ", RQ items " + app.project.renderQueue.numItems);
    out.push("source dir removed: " + !new Folder(new Folder(r2.folder).parent.fsName + "/source").exists);
    out.push("log: " + log.join(" / "));
    var rq = app.project.renderQueue, fr = [44, 84, 144];
    for (var m = 0; m < fr.length; m++) {
      var it = rq.items.add(comp); it.timeSpanStart = fr[m] * comp.frameDuration; it.timeSpanDuration = comp.frameDuration;
      var om = it.outputModule(1); om.applyTemplate("TIFF Sequence with Alpha"); om.file = new File(dir + "/check/f" + fr[m] + "_[#####].tif");
      rq.render(); it.remove();
    }
    out.push("check frames: " + new Folder(dir + "/check").getFiles("*.tif").length);
  } catch (err) { out.push("FAILED: " + err.message + " (line " + err.line + ")"); }
  srReport("SR FULL RENDER TEST", out);
})();

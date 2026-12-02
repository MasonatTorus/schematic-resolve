// AE test, phase A: build a test comp in the open (untitled) project, check the preference guard, export the source with the panel's code.
// Needs $.global.SR_TEST_DIR (set by run_ae_test.sh). Reports with alert() because DoScript returns nothing usable.
#include "report.jsxinc"
(function () {
  var dir = $.global.SR_TEST_DIR, out = [];
  try {
  // Start from a fresh untitled project (only ever run this on a scratch session, never on a real project).
  if (app.project.file === null) app.project.close(CloseOptions.DO_NOT_SAVE_CHANGES); else throw new Error("A saved project is open; refusing to touch it.");
  app.newProject();
  $.global.SR_NO_UI = true; $.evalFile(dir + "/panel.jsx"); $.global.SR_NO_UI = false;
  var SR = $.global.SchematicResolve;
  var item = app.project.importFile(new ImportOptions(new File(dir + "/photo.jpg")));
  var comp = app.project.items.addComp("SR Test Comp", 1920, 1080, 1, 10, 24);
  var bg = comp.layers.addSolid([0.2, 0.2, 0.2], "Background", 1920, 1080, 1, 10);
  var layer = comp.layers.add(item);
  layer.startTime = 1;               // in point at 1 s (frame 24)
  layer.moveBefore(bg);
  comp.openInViewer();
  layer.selected = true;
  out.push("comp layers: " + comp.numLayers + ", source layer index " + layer.index + ", inPoint " + layer.inPoint);
  try { SR.render(comp, layer, SR.defaults); out.push("render(): NO ERROR (unexpected while pref is off)"); }
  catch (e) { out.push("render() guard: " + (e.message === SR.PREF_MSG ? "pref message shown" : "other error: " + e.message)); }
  var p = SR.plan(comp, layer, SR.defaults);
  out.push("plan: still=" + p.still + " total=" + p.total + " nSrc=" + p.nSrc);
  try { var n = SR.exportSource(comp, layer, p.nSrc, dir + "/src"); out.push("exportSource: " + n + " PNG(s)"); }
  catch (e) { out.push("exportSource ERROR: " + e.message); }
  out.push("items after export: " + app.project.numItems + ", RQ items: " + app.project.renderQueue.numItems);
  } catch (err) { out.push("UNCAUGHT: " + err.message + " (line " + err.line + ")"); }
  srReport("SR TEST A", out);
})();

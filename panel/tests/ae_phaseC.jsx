// AE test, phase C: place the renderer's output with the panel's code, place it again (must replace), check placement, render a check frame.
#include "report.jsxinc"
(function () {
  var dir = $.global.SR_TEST_DIR, out = [];
  try {
  $.global.SR_NO_UI = true; $.evalFile(dir + "/panel.jsx"); $.global.SR_NO_UI = false;
  var SR = $.global.SchematicResolve, comp = null;
  for (var i = 1; i <= app.project.numItems; i++) if (app.project.item(i).name === "SR Test Comp") comp = app.project.item(i);
  var layer = comp.layer("photo.jpg");
  var r1 = SR.placeResult(comp, layer, dir + "/out1", SR.defaults);
  var s2 = {}; for (var k in SR.defaults) s2[k] = SR.defaults[k]; s2.look = "blue"; s2.seed = 7;
  var r2 = SR.placeResult(comp, layer, dir + "/out2", s2);
  var results = SR.findResults(comp, SR.layerKey(layer));
  out.push("layers: " + comp.numLayers + " (expect 3), results for layer: " + results.length + " (expect 1)");
  out.push("result index " + r2.index + ", source index " + layer.index + " (result directly above: " + (r2.index === layer.index - 1) + ")");
  out.push("result startTime " + r2.startTime + " / layer inPoint " + layer.inPoint);
  out.push("result frames " + Math.round(r2.source.duration * r2.source.frameRate) + " @ " + r2.source.frameRate + " fps, " + r2.source.width + "x" + r2.source.height);
  out.push("comment: " + r2.comment.substr(0, 60));
  var foot = 0; for (var j = 1; j <= app.project.numItems; j++) if (app.project.item(j).name.indexOf("Schematic Resolve - ") === 0) foot++;
  out.push("result footage items: " + foot + " (expect 1)");
  // Render comp frames in+20, in+60, in+120 (one queue item at a time; items sharing a file pattern collide).
  var rq = app.project.renderQueue, f = [44, 84, 144];
  for (var m = 0; m < f.length; m++) {
    var it = rq.items.add(comp); it.timeSpanStart = f[m] * comp.frameDuration; it.timeSpanDuration = comp.frameDuration;
    var om = it.outputModule(1); om.applyTemplate("TIFF Sequence with Alpha"); om.file = new File(dir + "/check/f" + f[m] + "_[#####].tif");
    rq.render(); it.remove();
  }
  out.push("check frames: " + new Folder(dir + "/check").getFiles("*.tif").length);
  } catch (err) { out.push("UNCAUGHT: " + err.message + " (line " + err.line + ")"); }
  srReport("SR TEST C", out);
})();

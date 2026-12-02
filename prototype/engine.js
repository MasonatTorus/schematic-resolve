<script>
// Frame size, rate and length. The page uses these defaults; a host (the panel renderer) may set window.SR_HOST before this script runs.
const {W,H,FPS,LEN}=Object.assign({W:1280,H:720,FPS:24,LEN:144},window.SR_HOST);
const cv=document.getElementById("comp"),ctx=cv.getContext("2d");
const clamp=(v,a=0,b=1)=>Math.max(a,Math.min(b,v)), lerp=(a,b,t)=>a+(b-a)*t;
const eback=t=>{t=clamp(t);const c=1.9;return 1+(c+1)*Math.pow(t-1,3)+c*Math.pow(t-1,2);};
const smooth=t=>{t=clamp(t);return t*t*(3-2*t);};
function rng(seed){let s=seed>>>0||1;return()=>{s^=s<<13;s>>>=0;s^=s>>17;s^=s<<5;s>>>=0;return s/4294967296;};}

/* ---------- P&ID symbol library ----------
   Drawn in a unit cell, centred. In-line items run left→right with pipe stubs to the cell edge (±0.5), so neighbours join up.
   Valves follow ISA-5.1 / ISO 10628 bodies (two triangles tip to tip, about 0.52 long × 0.34 high).
   Instruments follow ISA-5.1 bubbles: plain circle = field mounted; one line = main control room, accessible;
   dashed line = behind the panel; circle in a square = shared display / DCS; diamond in a square = PLC; hexagon = computer function.
   Each draw(c,S,F,T,v) gets stroke S(), fill F(), text T(txt,x,y,size) and a variant index v (used for instrument tags). */
const VH=.17, VL=.26;                         // valve half-height, half-length
const stubs=c=>{c.moveTo(-.5,0);c.lineTo(-VL,0);c.moveTo(VL,0);c.lineTo(.5,0);};
const bow=c=>{c.moveTo(-VL,-VH);c.lineTo(VL,VH);c.lineTo(VL,-VH);c.lineTo(-VL,VH);c.closePath();};
const TAGS=[["FT","101"],["PT","102"],["TIC","204"],["LIC","301"],["FIC","105"],["PI","210"],["TT","206"],["LT","303"],["PIC","110"],["FY","107"],["TI","212"],["LSH","305"]];
const tag=(T,v,line)=>{const [a,b]=TAGS[v%TAGS.length];T(a,0,line?-.1:-.07,a.length>2?.15:.17);T(b,0,line?.12:.1,.13);};
const R_I=.3;
const SYMS=[
 {id:"pipe",name:"Process line",fam:"pipes",inline:true,draw(c,S){c.beginPath();c.moveTo(-.5,0);c.lineTo(.5,0);S();}},
 {id:"flow",name:"Process line, flow arrow",fam:"pipes",inline:true,draw(c,S,F){c.beginPath();c.moveTo(-.5,0);c.lineTo(.5,0);S();c.beginPath();c.moveTo(.13,0);c.lineTo(-.08,-.09);c.lineTo(-.08,.09);c.closePath();F();}},
 {id:"reducer",name:"Concentric reducer",fam:"pipes",inline:true,draw(c,S){c.beginPath();c.moveTo(-.5,0);c.lineTo(-.14,0);c.moveTo(.14,0);c.lineTo(.5,0);c.moveTo(-.14,-.15);c.lineTo(.14,-.08);c.lineTo(.14,.08);c.lineTo(-.14,.15);c.closePath();S();}},
 {id:"field",name:"Instrument, field mounted",fam:"inst",variants:12,draw(c,S,F,T,v){c.beginPath();c.arc(0,0,R_I,0,7);S();tag(T,v,false);}},
 {id:"panel",name:"Instrument, control room",fam:"inst",variants:12,draw(c,S,F,T,v){c.beginPath();c.arc(0,0,R_I,0,7);c.moveTo(-R_I,0);c.lineTo(R_I,0);S();tag(T,v,true);}},
 {id:"behind",name:"Instrument, behind panel",fam:"inst",variants:12,draw(c,S,F,T,v){c.beginPath();c.arc(0,0,R_I,0,7);S();c.save();c.setLineDash([.06,.045]);c.beginPath();c.moveTo(-R_I,0);c.lineTo(R_I,0);S();c.restore();tag(T,v,true);}},
 {id:"dcs",name:"Shared display / DCS",fam:"inst",variants:12,draw(c,S,F,T,v){c.beginPath();c.rect(-R_I,-R_I,2*R_I,2*R_I);c.moveTo(R_I,0);c.arc(0,0,R_I,0,7);c.moveTo(-R_I,0);c.lineTo(R_I,0);S();tag(T,v,true);}},
 {id:"plc",name:"PLC function",fam:"inst",variants:12,draw(c,S,F,T,v){c.beginPath();c.rect(-R_I,-R_I,2*R_I,2*R_I);c.moveTo(0,-R_I);c.lineTo(R_I,0);c.lineTo(0,R_I);c.lineTo(-R_I,0);c.closePath();c.moveTo(-R_I,0);c.lineTo(R_I,0);S();tag(T,v,true);}},
 {id:"comp",name:"Computer function",fam:"inst",variants:12,draw(c,S,F,T,v){c.beginPath();for(let k=0;k<6;k++){const a=k*Math.PI/3;k?c.lineTo(Math.cos(a)*R_I*1.08,Math.sin(a)*R_I*1.08):c.moveTo(Math.cos(a)*R_I*1.08,Math.sin(a)*R_I*1.08);}c.closePath();c.moveTo(-R_I*1.08,0);c.lineTo(R_I*1.08,0);S();tag(T,v,true);}},
 {id:"gate",name:"Gate valve",fam:"valves",inline:true,draw(c,S){c.beginPath();stubs(c);bow(c);S();}},
 {id:"globe",name:"Globe valve",fam:"valves",inline:true,draw(c,S,F){c.beginPath();stubs(c);bow(c);S();c.beginPath();c.arc(0,0,.065,0,7);F();}},
 {id:"ball",name:"Ball valve",fam:"valves",inline:true,draw(c,S){c.beginPath();stubs(c);bow(c);S();c.beginPath();c.arc(0,0,.085,0,7);S();}},
 {id:"check",name:"Check valve",fam:"valves",inline:true,draw(c,S){c.beginPath();c.moveTo(-.5,0);c.lineTo(-.2,0);c.moveTo(.16,0);c.lineTo(.5,0);c.moveTo(-.2,-VH);c.lineTo(.16,0);c.lineTo(-.2,VH);c.closePath();c.moveTo(.16,-VH);c.lineTo(.16,VH);S();}},
 {id:"gateNC",name:"Gate valve, normally closed",fam:"valves",inline:true,draw(c,S,F){c.beginPath();stubs(c);S();c.beginPath();bow(c);F();S();}},
 {id:"cvd",name:"Control valve, diaphragm actuator",fam:"valves",inline:true,draw(c,S){c.beginPath();stubs(c);bow(c);c.moveTo(0,0);c.lineTo(0,-.27);c.moveTo(-.16,-.27);c.lineTo(.16,-.27);c.moveTo(.16,-.27);c.arc(0,-.27,.16,0,Math.PI,true);S();}},
 {id:"cvm",name:"Control valve, motor actuator",fam:"valves",inline:true,draw(c,S,F,T){c.beginPath();stubs(c);bow(c);c.moveTo(0,0);c.lineTo(0,-.2);c.moveTo(.11,-.31);c.arc(0,-.31,.11,0,7);S();T("M",0,-.305,.14);}},
 {id:"psv",name:"Pressure relief valve",fam:"valves",draw(c,S){c.beginPath();c.moveTo(0,.5);c.lineTo(0,.28);c.moveTo(-.15,.28);c.lineTo(.15,.28);c.lineTo(0,0);c.closePath();c.moveTo(.28,-.15);c.lineTo(.28,.15);c.lineTo(0,0);c.closePath();c.moveTo(.28,0);c.lineTo(.5,0);
   c.moveTo(0,0);c.lineTo(0,-.08);for(let k=0;k<4;k++){c.lineTo(k%2?-.08:.08,-.12-k*.065);}c.lineTo(0,-.4);S();}},
 {id:"pump",name:"Centrifugal pump",fam:"equip",draw(c,S){c.beginPath();c.moveTo(-.5,.02);c.lineTo(-.24,.02);c.moveTo(.24,.02);c.arc(0,.02,.24,0,7);c.moveTo(0,-.22);c.lineTo(.42,-.22);c.moveTo(-.16,.2);c.lineTo(-.27,.4);c.lineTo(.27,.4);c.lineTo(.16,.2);S();}},
 {id:"compr",name:"Compressor",fam:"equip",draw(c,S){c.beginPath();c.moveTo(.28,0);c.arc(0,0,.28,0,7);c.moveTo(-.2,-.19);c.lineTo(.2,-.09);c.moveTo(-.2,.19);c.lineTo(.2,.09);c.moveTo(-.5,0);c.lineTo(-.28,0);c.moveTo(.28,0);c.lineTo(.5,0);S();}},
 {id:"hx",name:"Heat exchanger",fam:"equip",draw(c,S){c.beginPath();c.moveTo(.3,0);c.arc(0,0,.3,0,7);c.moveTo(-.5,.1);c.lineTo(-.22,.1);c.lineTo(-.13,-.13);c.lineTo(0,.13);c.lineTo(.13,-.13);c.lineTo(.22,.1);c.lineTo(.5,.1);S();}},
 {id:"tank",name:"Storage tank, cone roof",fam:"equip",draw(c,S){c.beginPath();c.moveTo(-.34,-.16);c.lineTo(0,-.34);c.lineTo(.34,-.16);c.lineTo(.34,.38);c.lineTo(-.34,.38);c.closePath();c.moveTo(-.34,-.16);c.lineTo(.34,-.16);S();}},
 {id:"column",name:"Tray column, 2:1 heads",fam:"equip",draw(c,S){c.beginPath();c.moveTo(-.18,-.3);c.lineTo(-.18,.3);c.ellipse(0,.3,.18,.09,0,Math.PI,0,true);c.lineTo(.18,-.3);c.ellipse(0,-.3,.18,.09,0,0,Math.PI,true);
   [-.2,-.07,.06,.19].forEach((y,k)=>{if(k%2){c.moveTo(.18,y);c.lineTo(-.08,y);c.lineTo(-.08,y+.05);}else{c.moveTo(-.18,y);c.lineTo(.08,y);c.lineTo(.08,y+.05);}});S();}},
 {id:"packed",name:"Packed column",fam:"equip",draw(c,S){c.beginPath();c.moveTo(-.2,-.3);c.lineTo(-.2,.3);c.ellipse(0,.3,.2,.1,0,Math.PI,0,true);c.lineTo(.2,-.3);c.ellipse(0,-.3,.2,.1,0,0,Math.PI,true);
   for(const [y0,y1] of[[-.26,-.03],[.03,.26]]){c.moveTo(-.2,y0);c.lineTo(.2,y0);c.moveTo(-.2,y1);c.lineTo(.2,y1);for(let k=-3;k<=3;k++){const x=k*.1;c.moveTo(clamp(x-.12,-.2,.2),y0);c.lineTo(clamp(x+.12,-.2,.2),y1);c.moveTo(clamp(x+.12,-.2,.2),y0);c.lineTo(clamp(x-.12,-.2,.2),y1);}}S();}}
];
const LOOKS={
 ink:{name:"Ink on drafting paper",bg:"#e9e3d3",ink:"#1f1c17",light:false},
 blue:{name:"Blueprint",bg:"#173a6b",ink:"#e6eefc",light:true},
 torus:{name:"Torus orange on ink",bg:"#141413",ink:"#ff6a26",light:true},
 red:{name:"Redline on paper",bg:"#ece8de",ink:"#b3261e",light:false}
};

/* ---------- parameters (the Effect Controls) ---------- */
const PRM=[
 {g:"Source",id:"src",label:"Source Layer",type:"select",val:"photo",opts:[["photo","St. Francis Dam · 1928 (USGS)"],["pattern","Test pattern"],["upload","Upload an image…"]]},
 {g:"Drawing",id:"draw",label:"Shapes Draw By",type:"select",val:"half",opts:[["half","Halftone: size follows tone"],["tone","Symbol choice only"],["contour","Contours only"]]},
 {g:"Drawing",id:"inkSrc",label:"Stencil Ink",type:"select",val:"photo",opts:[["photo","Photo through the stencil"],["look","Flat ink colour"]]},
 {g:"Drawing",id:"minSize",label:"Smallest Symbol",type:"num",val:30,min:5,max:100,step:1,unit:"%"},
 {g:"Drawing",id:"maxSize",label:"Largest Symbol",type:"num",val:125,min:60,max:180,step:1,unit:"%"},
 {g:"Grid",id:"cell",label:"Cell Size (px)",type:"num",val:20,min:8,max:48,step:1},
 {g:"Grid",id:"snap",label:"Rotation",type:"select",val:"ortho",opts:[["ortho","Orthogonal (P&ID)"],["diag","45° steps"],["free","Follow edges freely"]]},
 {g:"Grid",id:"edge",label:"Edge Sensitivity",type:"num",val:30,min:0,max:100,step:1,unit:"%"},
 {g:"Symbols",id:"f_pipes",label:"Lines & fittings",type:"check",val:true},
 {g:"Symbols",id:"f_inst",label:"Instruments (ISA-5.1)",type:"check",val:true},
 {g:"Symbols",id:"f_valves",label:"Valves",type:"check",val:true},
 {g:"Symbols",id:"f_equip",label:"Equipment",type:"check",val:true},
 {g:"Symbols",id:"contrast",label:"Contrast",type:"num",val:150,min:50,max:250,step:1,unit:"%"},
 {g:"Symbols",id:"blank",label:"Blank Threshold",type:"num",val:16,min:0,max:60,step:1,unit:"%"},
 {g:"Look",id:"look",label:"Look",type:"select",val:"ink",opts:Object.entries(LOOKS).map(([k,v])=>[k,v.name])},
 {g:"Look",id:"lw",label:"Line Weight (px)",type:"num",val:1.4,min:.5,max:4,step:.1},
 {g:"Look",id:"ghost",label:"Source Ghost",type:"num",val:8,min:0,max:60,step:1,unit:"%"},
 {g:"Connections",id:"conn",label:"Connecting Lines",type:"select",val:"both",opts:[["off","Off"],["grid","Straight runs"],["routed","Routed elbows"],["both","Runs + elbows"]]},
 {g:"Connections",id:"reach",label:"Reach (cells)",type:"num",val:3,min:1,max:8,step:1},
 {g:"Connections",id:"linkDen",label:"Density",type:"num",val:45,min:0,max:100,step:1,unit:"%"},
 {g:"Connections",id:"toneMatch",label:"Tone Match",type:"num",val:55,min:0,max:100,step:1,unit:"%"},
 {g:"Connections",id:"connW",label:"Process Line Weight (px)",type:"num",val:1.3,min:.3,max:4,step:.1},
 {g:"Connections",id:"sigStyle",label:"Instrument Signal Lines",type:"select",val:"mixed",opts:[["elec","Electrical (dashed)"],["pneu","Pneumatic (// ticks)"],["mixed","Mixed"]]},
 {g:"Connections",id:"arrows",label:"Flow Arrows",type:"check",val:true},
 {g:"Build-in",id:"bStart",label:"Start (frames)",type:"num",val:0,min:0,max:120,step:1},
 {g:"Build-in",id:"bDur",label:"Duration (frames)",type:"num",val:54,min:6,max:140,step:1},
 {g:"Build-in",id:"bOrder",label:"Order",type:"select",val:"sweep",opts:[["sweep","Sweep left → right"],["center","Centre out"],["dark","Darkest first"],["random","Random"]]},
 {g:"Build-in",id:"pop",label:"Pop Overshoot",type:"num",val:60,min:0,max:100,step:1,unit:"%"},
 {g:"Resolve",id:"rStart",label:"Start (frames)",type:"num",val:76,min:0,max:140,step:1},
 {g:"Resolve",id:"rDur",label:"Duration (frames)",type:"num",val:44,min:4,max:140,step:1},
 {g:"Resolve",id:"rMode",label:"Mode",type:"select",val:"cell",opts:[["cell","Cell dissolve"],["cross","Crossfade"],["luma","Luma (darkest first)"]]},
 {g:"Resolve",id:"overlap",label:"Overlap",type:"num",val:45,min:0,max:90,step:1,unit:"%"},
 {g:"Resolve",id:"seed",label:"Random Seed",type:"num",val:1928,min:0,max:9999,step:1}
];
const V={};PRM.forEach(p=>V[p.id]=p.val);

/* ---------- source images ---------- */
const mk=()=>{const c=document.createElement("canvas");c.width=W;c.height=H;return c;};
const srcC=mk(), sctx=srcC.getContext("2d",{willReadFrequently:true});
const inkC=mk();           // the photo, toned for use as stencil ink
const symC=mk(), symX=symC.getContext("2d"); // offscreen layer the stencils are drawn into
let srcData=null, srcName="St. Francis Dam · 1928";
function setSource(img,name){const s=Math.max(W/img.naturalWidth,H/img.naturalHeight),w=img.naturalWidth*s,h=img.naturalHeight*s;sctx.fillStyle="#000";sctx.fillRect(0,0,W,H);sctx.drawImage(img,(W-w)/2,(H-h)/2,w,h);srcData=sctx.getImageData(0,0,W,H).data;srcName=name;document.querySelectorAll(".tab b").forEach((b,i)=>b.textContent=(i?"Effect Controls: ":"Composition: ")+name);rebuild();}
function loadSrc(key){const im=new Image();im.onload=()=>setSource(im,key==="pattern"?"Test pattern":"St. Francis Dam · 1928");im.src=window.SRC[key];}
const upl=document.createElement("input");upl.type="file";upl.accept="image/*";
upl.addEventListener("change",()=>{const fl=upl.files[0];if(!fl)return;const rd=new FileReader();rd.onload=()=>{const im=new Image();im.onload=()=>setSource(im,fl.name.replace(/\.[^.]+$/,""));im.onerror=()=>{stat.textContent="That file isn't an image this browser can read.";};im.src=rd.result;};rd.readAsDataURL(fl);});
function toneInk(){ // photo pushed toward the drawing's ink so stencils read on the paper
  const L=LOOKS[V.look], x=inkC.getContext("2d"); x.save(); x.clearRect(0,0,W,H);
  x.filter=L.light?"grayscale(.2) brightness(1.35) contrast(1.25)":"contrast(1.45) brightness(.72)"; x.drawImage(srcC,0,0); x.filter="none";
  x.globalCompositeOperation=L.light?"screen":"multiply"; x.globalAlpha=.35; x.fillStyle=L.ink; x.fillRect(0,0,W,H); x.restore();
}

/* ---------- symbol atlas ---------- */
let G=null, sprites=[];
function enabledSyms(){return SYMS.filter(s=>V["f_"+s.fam]);}
function paintSym(x,sym,k,lw,col,v){ // draw a symbol at pixel scale k into context x (already translated to centre)
  x.save();x.scale(k,k);x.lineWidth=lw/k;x.lineCap="round";x.lineJoin="round";x.strokeStyle=col;x.fillStyle=col;
  const T=(txt,tx,ty,sz)=>{x.save();x.scale(1/k,1/k);x.font=`600 ${Math.max(1,sz*k).toFixed(2)}px "IBM Plex Mono",ui-monospace,monospace`;x.textAlign="center";x.textBaseline="middle";x.fillText(txt,tx*k,ty*k);x.restore();};
  sym.draw(x,()=>x.stroke(),()=>x.fill(),T,v||0);x.restore();
}
function buildSprites(){
  const L=LOOKS[V.look], cs=V.cell, scaleMax=Math.max(1,V.maxSize/100)*1.25, sz=Math.ceil(cs*scaleMax)+4;
  const meas=document.createElement("canvas");meas.width=meas.height=64;const mc=meas.getContext("2d",{willReadFrequently:true});
  sprites=enabledSyms().map(sym=>{
    mc.clearRect(0,0,64,64);mc.save();mc.translate(32,32);paintSym(mc,sym,56,V.lw*56/18,"#000",0);mc.restore();
    const d=mc.getImageData(0,0,64,64).data;let a=0;for(let i=3;i<d.length;i+=4)a+=d[i];const cov=a/(255*64*64);
    const n=sym.variants||1, cs2=[];
    for(let v=0;v<n;v++){const c=document.createElement("canvas");c.width=c.height=sz;const x=c.getContext("2d");x.translate(sz/2,sz/2);paintSym(x,sym,cs*scaleMax,V.lw*scaleMax,L.ink,v);cs2.push(c);}
    return{sym,cov,cv:cs2,sz,scaleMax};
  }).sort((a,b)=>a.cov-b.cov);
  drawLegend();
}

/* ---------- analysis ---------- */
function analyse(){
  if(!srcData)return;
  const cs=V.cell, cols=Math.ceil(W/cs), rows=Math.ceil(H/cs), n=cols*rows;
  const lum=new Float32Array(n);
  for(let r=0;r<rows;r++)for(let q=0;q<cols;q++){let s=0,k=0;const x0=q*cs,y0=r*cs,st=Math.max(1,cs>>2);
    for(let y=y0;y<Math.min(H,y0+cs);y+=st)for(let x=x0;x<Math.min(W,x0+cs);x+=st){const i=(y*W+x)*4;s+=(.2126*srcData[i]+.7152*srcData[i+1]+.0722*srcData[i+2])/255;k++;}
    lum[r*cols+q]=k?s/k:0;}
  const L=LOOKS[V.look], R=rng(V.seed*7919+cs), cells=[];
  const at=(q,r)=>lum[clamp(r,0,rows-1)*cols+clamp(q,0,cols-1)];
  const maxCov=sprites.length?sprites[sprites.length-1].cov:1;
  const inl=sprites.filter(s=>s.sym.inline), all=sprites;
  const gxA=new Float32Array(n), gyA=new Float32Array(n), mags=new Float32Array(n);
  for(let r=0;r<rows;r++)for(let q=0;q<cols;q++){const i=r*cols+q;
    gxA[i]=(at(q+1,r-1)+2*at(q+1,r)+at(q+1,r+1))-(at(q-1,r-1)+2*at(q-1,r)+at(q-1,r+1));
    gyA[i]=(at(q-1,r+1)+2*at(q,r+1)+at(q+1,r+1))-(at(q-1,r-1)+2*at(q,r-1)+at(q+1,r-1));
    mags[i]=Math.hypot(gxA[i],gyA[i]);}
  // Edge Sensitivity = share of cells treated as contour cells (up to 50%, or 100% in Contours mode)
  const sorted=Float32Array.from(mags).sort(), share=V.edge/100*(V.draw==="contour"?1:.5);
  const eThr=share<=0?Infinity:sorted[Math.min(n-1,Math.floor(n*(1-share)))];
  for(let r=0;r<rows;r++)for(let q=0;q<cols;q++){
    const i=r*cols+q;
    let tone=L.light?lum[i]:1-lum[i];
    tone=clamp((tone-.5)*V.contrast/100+.5);
    const isEdge=mags[i]>=eThr&&mags[i]>0&&inl.length>0;
    let spr=null, rot=0;
    const want=V.draw==="contour"?isEdge:(tone>V.blank/100||isEdge);
    if(want&&all.length){
      const pool=isEdge?inl:all; const target=Math.max(tone,isEdge?.25:0)*maxCov;
      const ranked=pool.map(s=>[Math.abs(s.cov-target),s]).sort((a,b)=>a[0]-b[0]);
      spr=(ranked.length>1&&R()<.35?ranked[1]:ranked[0])[1];
      if(isEdge){let a=Math.atan2(gyA[i],gxA[i])+Math.PI/2;
        if(V.snap==="ortho")a=Math.round(a/(Math.PI/2))*(Math.PI/2); else if(V.snap==="diag")a=Math.round(a/(Math.PI/4))*(Math.PI/4);
        rot=a;}
      else if(spr.sym.fam==="valves"&&V.snap!=="free"&&R()<.3) rot=Math.PI/2; // vertical valves on risers
    }
    // halftone: symbol size follows how much ink the cell wants
    const hs=V.draw==="half"?lerp(V.minSize/100,V.maxSize/100,Math.pow(tone,.85)):1;
    cells.push({q,r,x:q*cs,y:r*cs,cx:q*cs+cs/2,cy:r*cs+cs/2,lum:lum[i],tone,spr,rot,hs,v:Math.floor(R()*12),j:R()});
  }
  const ord=(c,mode)=>{const cx=c.cx/W, cy=c.cy/H;
    if(mode==="sweep")return clamp(cx*.88+c.j*.12+(cy-.5)*.04);
    if(mode==="center")return clamp(Math.hypot(cx-.5,(cy-.5)*.5625)/.58*.85+c.j*.15);
    if(mode==="dark")return clamp((1-c.tone)*.85+c.j*.15);
    return c.j;};
  cells.forEach(c=>{c.b=ord(c,V.bOrder);c.rs=V.rMode==="luma"?clamp(c.lum*.85+c.j*.15):ord(c,V.bOrder);});
  G={cols,rows,cs,cells};
  buildLinks();
}

/* ---------- connecting lines ----------
   Process lines (solid, heavier, optional flow arrows) join equipment and valves.
   Any line touching an instrument is a signal line, drawn thinner: electrical = dashed, pneumatic = line with // ticks (ISA-5.1). */
function buildLinks(){
  if(!G)return; const {cols,rows,cs,cells}=G; G.links=[]; const mode=V.conn;
  if(mode!=="off"){
    const R=rng(V.seed*31+cs*7+3), links=G.links, deg=new Uint8Array(cols*rows), maxDeg=3;
    const at=(q,r)=>(q>=0&&r>=0&&q<cols&&r<rows&&cells[r*cols+q].spr)?cells[r*cols+q]:null;
    const tol=lerp(1,.06,V.toneMatch/100), okTone=(a,b)=>Math.abs(a.tone-b.tone)<=tol;
    const add=(a,b,pts)=>{
      const ia=a.r*cols+a.q, ib=b.r*cols+b.q; if(deg[ia]>=maxDeg||deg[ib]>=maxDeg)return;
      const ga=cs*.36*(a.hs||1), gb=cs*.36*(b.hs||1);
      const P=pts.map(p=>p.slice()); const pull=(i,j,g)=>{const dx=P[j][0]-P[i][0],dy=P[j][1]-P[i][1],l=Math.hypot(dx,dy)||1;P[i][0]+=dx/l*g;P[i][1]+=dy/l*g;};
      pull(0,1,ga); pull(P.length-1,P.length-2,gb);
      const segs=[];let len=0;for(let k=1;k<P.length;k++){const l=Math.hypot(P[k][0]-P[k-1][0],P[k][1]-P[k-1][1]);segs.push(l);len+=l;}
      if(len<cs*.15)return;
      const sig=a.spr.sym.fam==="inst"||b.spr.sym.fam==="inst";
      const style=!sig?"proc":(V.sigStyle==="mixed"?(R()<.5?"elec":"pneu"):V.sigStyle);
      links.push({a,b,P,segs,len,style,arrow:V.arrows&&style==="proc"&&len>cs*1.5&&R()<.55});deg[ia]++;deg[ib]++;
    };
    const den=V.linkDen/100, reach=Math.round(V.reach);
    for(const a of cells){ if(!a.spr) continue;
      if(mode==="grid"||mode==="both") for(const [dx,dy] of [[1,0],[0,1]]){ if(R()>den) continue;
        for(let k=1;k<=reach;k++){const b=at(a.q+dx*k,a.r+dy*k); if(b){ if(okTone(a,b)) add(a,b,[[a.cx,a.cy],[b.cx,b.cy]]); break; }}}
      if((mode==="routed"||mode==="both")&&R()<den*(mode==="both"?.35:.7)){
        const dx=1+Math.floor(R()*reach), dy=(R()<.5?-1:1)*(1+Math.floor(R()*reach)); const b=at(a.q+dx,a.r+dy);
        if(b&&okTone(a,b)){const bend=R()<.5?[b.cx,a.cy]:[a.cx,b.cy]; add(a,b,[[a.cx,a.cy],bend,[b.cx,b.cy]]);}
      }
    }
  }
  const used=G.cells.filter(c=>c.spr).length, ns=G.links.filter(l=>l.style!=="proc").length;
  stat.textContent=`${G.cols}×${G.rows} grid · ${used.toLocaleString()} symbols · ${G.links.length.toLocaleString()} lines (${ns.toLocaleString()} signal)`;
}
function drawLinks(x,fi,rp,cellMode,fadeLen,popLen,span,symA,L){
  if(!G.links||!G.links.length)return; const cs=G.cs, linkLen=Math.max(4,popLen*1.4);
  x.save();x.strokeStyle=L.ink;x.fillStyle=L.ink;x.lineCap="butt";x.lineJoin="miter";
  let cur=null;
  for(const l of G.links){
    const p=clamp((fi-(V.bStart+Math.max(l.a.b,l.b.b)*span+popLen*.6))/linkLen); if(p<=0)continue;
    let a=1;
    if(rp>0){ if(cellMode){const fa=c=>clamp(symA((rp-c.rs*(1-fadeLen))/fadeLen)); a=Math.min(fa(l.a),fa(l.b));} else a=clamp(symA(rp)); }
    if(a<=.01)continue;
    x.globalAlpha=a;
    if(cur!==l.style){cur=l.style;x.lineWidth=l.style==="proc"?V.connW:Math.max(.4,V.connW*.6);x.setLineDash(l.style==="elec"?[cs*.22,cs*.14]:[]);}
    let left=l.len*p; const pts=[[l.P[0][0],l.P[0][1]]];
    x.beginPath(); x.moveTo(l.P[0][0],l.P[0][1]);
    for(let k=1;k<l.P.length&&left>0;k++){const [x0,y0]=l.P[k-1],[x1,y1]=l.P[k],s=l.segs[k-1],u=Math.min(1,left/s);x.lineTo(x0+(x1-x0)*u,y0+(y1-y0)*u);pts.push([x0+(x1-x0)*u,y0+(y1-y0)*u]);left-=s;}
    x.stroke();
    if(l.style==="pneu"){ // pairs of 45° slashes along the drawn part
      x.save();x.setLineDash([]);x.beginPath();const step=cs*.8,hl=cs*.12;let acc=step*.5;
      for(let k=1;k<pts.length;k++){const [x0,y0]=pts[k-1],[x1,y1]=pts[k],s=Math.hypot(x1-x0,y1-y0);if(!s)continue;const ux=(x1-x0)/s,uy=(y1-y0)/s;
        for(;acc<s;acc+=step){for(const o of[-.07,.07]){const px=x0+ux*(acc+o*cs),py=y0+uy*(acc+o*cs);const ax=(ux+(-uy))*.7071,ay=(uy+ux)*.7071;x.moveTo(px-ax*hl,py-ay*hl);x.lineTo(px+ax*hl,py+ay*hl);}}
        acc-=s;}
      x.stroke();x.restore();
    }
    if(l.arrow&&p>=1){let k=0;l.segs.forEach((s,i)=>{if(s>l.segs[k])k=i;});const [x0,y0]=l.P[k],[x1,y1]=l.P[k+1];const mx=(x0+x1)/2,my=(y0+y1)/2,an=Math.atan2(y1-y0,x1-x0),z=Math.max(3,cs*.2)*.6;
      x.beginPath();x.moveTo(mx+Math.cos(an)*z,my+Math.sin(an)*z);x.lineTo(mx+Math.cos(an+2.5)*z,my+Math.sin(an+2.5)*z);x.lineTo(mx+Math.cos(an-2.5)*z,my+Math.sin(an-2.5)*z);x.closePath();x.fill();}
  }
  x.restore();
}
function rebuild(){buildSprites();toneInk();analyse();drawTracks();render(true);}

/* ---------- render a frame ---------- */
function render(force){
  const fi=clamp(Math.floor(t),0,LEN-1);
  tcode.textContent="0:00:"+String(Math.floor(fi/FPS)).padStart(2,"0")+":"+String(fi%FPS).padStart(2,"0");
  ruler.setAttribute("aria-valuenow",String(fi));cti.style.left=(fi/(LEN-1)*100)+"%";
  if(!force&&fi===drawn)return; drawn=fi;
  ctx.setTransform(1,0,0,1,0,0);ctx.globalAlpha=1;ctx.globalCompositeOperation="source-over";
  if(!srcData||!G){ctx.fillStyle="#000";ctx.fillRect(0,0,W,H);return;}
  if(bypass.checked){ctx.drawImage(srcC,0,0);return;}
  const L=LOOKS[V.look], cs=G.cs;
  ctx.fillStyle=L.bg;ctx.fillRect(0,0,W,H);
  const rp=(fi-V.rStart)/Math.max(1,V.rDur), o=V.overlap/100;
  const imgA=p=>clamp(p/(1-o*.999)), symA=p=>1-smooth((p-o)/(1-o*.999));
  const gA=V.ghost/100*(1-clamp(rp*3));
  if(gA>0){ctx.save();ctx.globalAlpha=gA;ctx.globalCompositeOperation=L.light?"screen":"multiply";ctx.filter="grayscale(1)";ctx.drawImage(srcC,0,0);ctx.restore();}
  const cellMode=V.rMode!=="cross", fadeLen=.38;
  if(rp>0){
    if(!cellMode){ctx.globalAlpha=smooth(imgA(rp));ctx.drawImage(srcC,0,0);ctx.globalAlpha=1;}
    else for(const c of G.cells){const p=(rp-c.rs*(1-fadeLen))/fadeLen;const a=smooth(imgA(p));if(a<=0)continue;ctx.globalAlpha=a;ctx.drawImage(srcC,c.x,c.y,cs,cs,c.x,c.y,cs,cs);}
    ctx.globalAlpha=1;
  }
  // stencils: drawn straight to the frame, or into a layer that the photo is then poured through
  const photo=V.inkSrc==="photo", x=photo?symX:ctx;
  if(photo){symX.setTransform(1,0,0,1,0,0);symX.globalAlpha=1;symX.globalCompositeOperation="source-over";symX.clearRect(0,0,W,H);}
  const popLen=Math.max(3,V.bDur*.22), span=Math.max(0,V.bDur-popLen), ov=V.pop/100;
  drawLinks(x,fi,rp,cellMode,fadeLen,popLen,span,symA,L);
  for(const c of G.cells){
    if(!c.spr)continue;
    const p=(fi-V.bStart-c.b*span)/popLen; if(p<=0)continue;
    let a=clamp(p*2.5); const s=lerp(smooth(p),eback(p),ov)*c.hs/c.spr.scaleMax;
    if(rp>0){const pr=cellMode?(rp-c.rs*(1-fadeLen))/fadeLen:rp;a*=clamp(symA(pr));}
    if(a<=0.01||s<=0.001)continue;
    const sp=c.spr, img=sp.cv[c.v%sp.cv.length];x.globalAlpha=a;
    const co=Math.cos(c.rot)*s, si=Math.sin(c.rot)*s;
    x.setTransform(co,si,-si,co,c.cx,c.cy);x.drawImage(img,-sp.sz/2,-sp.sz/2);
  }
  x.setTransform(1,0,0,1,0,0);x.globalAlpha=1;
  if(photo){symX.globalCompositeOperation="source-in";symX.drawImage(inkC,0,0);symX.globalCompositeOperation="source-over";ctx.drawImage(symC,0,0);}
  ctx.globalAlpha=1;
}

/* ---------- legend of the active symbol set, light → dense ---------- */
let legendC=null, legendLbl=null;
function drawLegend(){
  if(!legendC)return;const L=LOOKS[V.look],n=Math.max(1,sprites.length),cols=Math.min(n,10),rowsN=Math.ceil(n/cols),cw=legendC.width/cols,ch=64;
  legendC.height=rowsN*ch;const x=legendC.getContext("2d");x.fillStyle=L.bg;x.fillRect(0,0,legendC.width,legendC.height);
  sprites.forEach((s,i)=>{x.save();x.translate((i%cols+.5)*cw,(Math.floor(i/cols)+.5)*ch);paintSym(x,s.sym,48,Math.max(1.3,V.lw),L.ink,i);x.restore();});
  legendLbl.textContent="Light → dense: "+sprites.map(s=>s.sym.name).join(", ")+".";
}

/* ---------- Effect Controls UI ---------- */
const params=document.getElementById("params"), stat=document.getElementById("stat"), tcode=document.getElementById("tcode");
function fmt(p,v){const d=p.step<1?1:0;return v.toFixed(d)+(p.unit||"");}
const ONLY_RENDER=["bStart","bDur","rStart","rDur","pop","overlap","ghost","connW","inkSrc"];
const RELINK=["conn","reach","linkDen","toneMatch","sigStyle","arrows"];
const REANALYSE=["bOrder","rMode","edge","contrast","blank","draw","snap","seed","minSize"];
function setParam(p,v){if(p.type==="num")v=clamp(+(Math.round(v/p.step)*p.step).toFixed(2),p.min,p.max);V[p.id]=v;
  if(p.id==="src"){if(v==="upload"){upl.click();return;}loadSrc(v);return;}
  if(ONLY_RENDER.includes(p.id)){drawTracks();render(true);return;}
  if(RELINK.includes(p.id)){buildLinks();render(true);return;}
  if(REANALYSE.includes(p.id)){analyse();render(true);return;}
  rebuild();}
function buildUI(){
  const groups=[...new Set(PRM.map(p=>p.g))];
  groups.forEach(g=>{
    const d=document.createElement("details");d.open=!["Look","Build-in"].includes(g);const s=document.createElement("summary");s.textContent=g;d.append(s);
    PRM.filter(p=>p.g===g).forEach(p=>{
      const row=document.createElement("div");row.className="prm";const lb=document.createElement("span");lb.className="pl";lb.textContent=p.label;
      let ctl;
      if(p.type==="num"){
        ctl=document.createElement("span");ctl.className="scrub";ctl.tabIndex=0;ctl.setAttribute("role","slider");ctl.setAttribute("aria-label",p.label);ctl.setAttribute("aria-valuemin",p.min);ctl.setAttribute("aria-valuemax",p.max);
        const show=()=>{ctl.textContent=fmt(p,V[p.id]);ctl.setAttribute("aria-valuenow",V[p.id]);};show();
        let sx=0,sv=0,moved=false,id=null;
        ctl.addEventListener("pointerdown",e=>{sx=e.clientX;sv=V[p.id];moved=false;id=e.pointerId;ctl.setPointerCapture(id);});
        ctl.addEventListener("pointermove",e=>{if(id===null)return;const dx=e.clientX-sx;if(Math.abs(dx)>2)moved=true;if(!moved)return;const per=(p.max-p.min)/240;setParam(p,sv+dx*Math.max(p.step,per)*(e.shiftKey?5:1));show();});
        const end=()=>{id=null;};ctl.addEventListener("pointerup",end);ctl.addEventListener("pointercancel",end);
        const edit=()=>{const inp=document.createElement("input");inp.className="edit";inp.type="number";inp.min=p.min;inp.max=p.max;inp.step=p.step;inp.value=V[p.id];inp.id="in-"+p.id;inp.setAttribute("aria-label",p.label);
          ctl.replaceWith(inp);inp.focus();inp.select();let fin=false;const done=ok=>{if(fin)return;fin=true;if(ok&&inp.value!=="")setParam(p,+inp.value);inp.replaceWith(ctl);show();ctl.focus();};
          inp.addEventListener("keydown",e=>{if(e.key==="Enter")done(true);if(e.key==="Escape")done(false);});inp.addEventListener("blur",()=>done(true));};
        ctl.addEventListener("dblclick",edit);
        ctl.addEventListener("keydown",e=>{if(e.key==="Enter"){e.preventDefault();edit();}if(e.key==="ArrowUp"||e.key==="ArrowRight"){e.preventDefault();setParam(p,V[p.id]+p.step*(e.shiftKey?10:1));show();}if(e.key==="ArrowDown"||e.key==="ArrowLeft"){e.preventDefault();setParam(p,V[p.id]-p.step*(e.shiftKey?10:1));show();}});
      } else if(p.type==="select"){
        ctl=document.createElement("select");ctl.id="sel-"+p.id;ctl.setAttribute("aria-label",p.label);p.opts.forEach(([v,t])=>{const o=document.createElement("option");o.value=v;o.textContent=t;if(v===V[p.id])o.selected=true;ctl.append(o);});
        ctl.addEventListener("change",()=>{const v=ctl.value;setParam(p,v);if(p.id==="src"){if(v==="upload")ctl.value=V._lastSrc||"photo";else V._lastSrc=v;}});
      } else {
        ctl=document.createElement("input");ctl.type="checkbox";ctl.id="chk-"+p.id;ctl.checked=V[p.id];ctl.setAttribute("aria-label",p.label);ctl.addEventListener("change",()=>setParam(p,ctl.checked));
      }
      row.append(lb,ctl);d.append(row);
    });
    if(g==="Symbols"){const lg=document.createElement("div");lg.className="legend";legendC=document.createElement("canvas");legendC.width=620;legendC.height=128;legendC.setAttribute("aria-label","Active symbol set, from light to dense");legendLbl=document.createElement("p");lg.append(legendC,legendLbl);d.append(lg);}
    params.append(d);
  });
}

/* ---------- timeline + transport ---------- */
const ruler=document.getElementById("ruler"), trB=document.getElementById("trBuild"), trR=document.getElementById("trRes"), playB=document.getElementById("play"), loopC=document.getElementById("loop"), bypass=document.getElementById("bypass");
const cti=document.createElement("div");cti.className="cti";ruler.parentElement.append(cti);
for(let s=0;s<=6;s++){const x=s*FPS/(LEN-1)*100;const sp=document.createElement("span");sp.style.left=Math.min(97,Math.max(2,x))+"%";sp.textContent=s+"s";const tk=document.createElement("i");tk.style.left=Math.min(99.8,x)+"%";ruler.append(sp,tk);}
function drawTracks(){
  const pc=f=>clamp(f/(LEN-1))*100;
  const put=(tr,cls,a,b)=>{tr.replaceChildren();const s=document.createElement("div");s.className="seg "+cls;s.style.left=pc(a)+"%";s.style.width=Math.max(.5,pc(b)-pc(a))+"%";tr.append(s);[a,b].forEach(f=>{const k=document.createElement("div");k.className="kf";k.style.left=pc(f)+"%";tr.append(k);});};
  put(trB,"build",V.bStart,V.bStart+V.bDur);put(trR,"res",V.rStart,V.rStart+V.rDur);
}
let t=0, drawn=-1, playing=true, last=0;
function setPlaying(v){playing=v;last=0;playB.classList.toggle("on",v);playB.querySelector(".tx").textContent=v?"Pause":"Play";playB.setAttribute("aria-label",v?"Pause":"Play");}
playB.addEventListener("click",()=>{if(!playing&&Math.floor(t)>=LEN-1)t=0;setPlaying(!playing);render(true);});
bypass.addEventListener("change",()=>render(true));
const seek=e=>{const r=ruler.getBoundingClientRect();t=clamp((e.clientX-r.left)/r.width)*(LEN-1);render();};
ruler.addEventListener("pointerdown",e=>{setPlaying(false);ruler.setPointerCapture(e.pointerId);seek(e);const mv=ev=>seek(ev);const up=()=>{ruler.removeEventListener("pointermove",mv);ruler.removeEventListener("pointerup",up);};ruler.addEventListener("pointermove",mv);ruler.addEventListener("pointerup",up);});
ruler.addEventListener("keydown",e=>{if(e.key==="ArrowRight"||e.key==="ArrowLeft"){e.preventDefault();setPlaying(false);t=clamp(Math.floor(t)+(e.key==="ArrowRight"?1:-1),0,LEN-1);render();}});
document.addEventListener("keydown",e=>{const tg=e.target.tagName;if(e.key!==" "||tg==="INPUT"||tg==="SELECT"||tg==="BUTTON"||e.target.classList.contains("scrub"))return;e.preventDefault();playB.click();});
document.addEventListener("visibilitychange",()=>{last=0;});
function tick(ts){requestAnimationFrame(tick);if(!playing){last=0;return;}if(!last){last=ts;return;}let dt=(ts-last)/1000;last=ts;if(dt>.25)dt=1/FPS;t+=dt*FPS;if(t>=LEN){if(loopC.checked)t%=LEN;else{t=LEN-1;setPlaying(false);}}try{render();}catch(err){console.error(err);}}

buildUI();drawTracks();
if(matchMedia("(prefers-reduced-motion: reduce)").matches){setPlaying(false);t=60;}
loadSrc("photo");
if(document.fonts)Promise.race([document.fonts.load('600 12px "IBM Plex Mono"'),new Promise(r=>setTimeout(r,2500))]).then(()=>{if(srcData)rebuild();}).catch(()=>{});
requestAnimationFrame(tick);
</script>

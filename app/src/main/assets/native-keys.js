// F03.7C1: physical, touch and original KustomKeys own separate matrix masks.
// No CPU or renderer; native owner applies each complete chord atomically.
"use strict";
window.ZX81NativeKeysInstall=function({keysNode,keyGuide,epoch,onFault}){
 const rows=[["SHIFT","Z","X","C","V"],["A","S","D","F","G"],["Q","W","E","R","T"],["1","2","3","4","5"],["0","9","8","7","6"],["P","O","I","U","Y"],["ENTER","L","K","J","H"],["SPACE",".","M","N","B"]];
 const code=k=>k==="SHIFT"?"ShiftLeft":k==="ENTER"?"Enter":k==="SPACE"?"Space":k==="."?"Period":/^\d$/.test(k)?"Digit"+k:"Key"+k;
 const bits=new Map();rows.flat().forEach((k,i)=>bits.set(code(k),1n<<BigInt(i)));
 const shift=bits.get("ShiftLeft");bits.set("ShiftRight",shift);
 for(const [a,b] of Object.entries({Backspace:"Digit0",Delete:"Digit0",ArrowLeft:"Digit5",ArrowDown:"Digit6",ArrowUp:"Digit7",ArrowRight:"Digit8",Escape:"Space"}))bits.set(a,shift|bits.get(b));
 const physical=new Map(),custom=new Set(),touch=new Map(),pending=[];
 let active=new Set(),gap=null,shiftHeld=false,latch=false,shiftChord=false,shiftPointer=null,controller=null,customFlush=0;
 const sum=values=>{let mask=0n;for(const v of values)mask|=v;return mask;};
 function send(source,mask){
  const e=epoch();if(!e||e==="0")return;
  try{ZX81Video.keys(source,String(mask),e);}catch(e){onFault(e);}
 }
 function touchMask(){send(0,sum([...active].map(x=>x.mask))|(shiftHeld?shift:0n));}
 function physicalMask(){send(1,sum(physical.values()));}
 function customMask(){send(2,sum([...custom].map(c=>bits.get(c)||0n)));}
 function pressHardware(c,down){
  if(!bits.has(c))return;
  if(down)custom.add(c);else custom.delete(c);
  const ticket=++customFlush;queueMicrotask(()=>{if(ticket===customFlush)customMask();});
 }
 function refreshShift(){
  keysNode.querySelector('.key[data-k="SHIFT"]').classList.toggle("latched",latch||shiftHeld);
  keysNode.classList.toggle("shift-mode",latch||shiftHeld);
 }
 function refreshHeld(){
  for(const b of keysNode.querySelectorAll(".key"))b.classList.toggle("held",[...touch.values()].some(v=>v.key===b.dataset.k&&!v.released));
 }
 function pump(){if(!active.size&&gap===null&&pending.length)activate(pending.shift());}
 function activate(v){
  active.add(v);touchMask();
  v.timer=setTimeout(()=>{v.minimum=true;finish(v);},125);
 }
 function finish(v){
  if(!v.minimum||!v.released||!active.has(v))return;
  active.delete(v);touchMask();
  if(!active.size){gap=setTimeout(()=>{gap=null;pump();},65);}
 }
 function start(k,id){
  if(touch.has(id))return;
  const v={key:k,mask:bits.get(code(k))|((latch||shiftHeld)?shift:0n),released:false,minimum:false,timer:null};
  if(shiftHeld)shiftChord=true;latch=false;refreshShift();
  touch.set(id,v);refreshHeld();
  // Concurrent live contacts are chords. Released taps serialize with an inter-key gap.
  if([...active].some(x=>!x.released))activate(v);else{pending.push(v);pump();}
 }
 function end(id){
  const v=touch.get(id);if(!v)return;touch.delete(id);v.released=true;refreshHeld();finish(v);
 }
 function clearKeyQueue(){
  for(const v of active)clearTimeout(v.timer);
  active.clear();pending.length=0;touch.clear();physical.clear();custom.clear();++customFlush;
  if(gap!==null)clearTimeout(gap);gap=null;
  shiftHeld=latch=shiftChord=false;shiftPointer=null;refreshShift();refreshHeld();
  send(0,0n);send(1,0n);send(2,0n);
 }
 function clearAll(){controller?.releaseAll();clearKeyQueue();}
 function modal(){return !!controller?.isProgramming()||["dialog","displayDialog","tapeOverlay","workshopOverlay"].some(id=>{
  const n=document.getElementById(id);return n&&(n.classList.contains("open")||n.classList.contains("show"));
 });}
 for(const b of keysNode.querySelectorAll(".key")){
  const k=b.dataset.k;b.disabled=false;
  b.addEventListener("pointerdown",e=>{
   if(e.button!==0||modal())return;e.preventDefault();
   try{b.setPointerCapture(e.pointerId);}catch(_){}
   if(k==="SHIFT"){
    if(shiftPointer!==null)return;shiftPointer=e.pointerId;shiftHeld=true;shiftChord=false;refreshShift();touchMask();
   }else start(k,e.pointerId);
  });
  const release=(e,cancel)=>{
   if(k==="SHIFT"){
    if(shiftPointer!==e.pointerId)return;
    shiftPointer=null;shiftHeld=false;if(!cancel&&!shiftChord)latch=!latch;refreshShift();touchMask();
   }else end(e.pointerId);
  };
  b.addEventListener("pointerup",e=>release(e,false));
  b.addEventListener("pointercancel",e=>release(e,true));b.addEventListener("lostpointercapture",e=>release(e,true));
  b.addEventListener("click",e=>{
   e.preventDefault();
   if(e.detail===0&&!modal()){
    if(k==="SHIFT"){latch=!latch;refreshShift();}
    else{const id=Symbol();start(k,id);end(id);}
   }
  });
  const describe=()=>{keyGuide.textContent=(k==="ENTER"?"NEW LINE":k)+" · BASIC "+(b.querySelector(".up").textContent||"—")+" · SHIFT "+(b.querySelector(".sh").textContent||"—")+" · FUNCTION "+(b.querySelector(".sub").textContent||"—");};
  b.addEventListener("focus",describe);b.addEventListener("pointerdown",describe);
 }
 // The original controller's programming clone and saved mappings remain unchanged.
 document.getElementById("diag").disabled=false;
 controller=ZX81CustomKeysInstall({pressHardware,clearKeyQueue,keysNode,keyGuide,onProgrammingChange:paused=>{
  clearKeyQueue();
  try{ZX81Video.programmingPause(paused);}catch(e){onFault(e);}
 }});
 window.addEventListener("keydown",e=>{
  if(modal()||controller.isProgramming()||e.ctrlKey||e.metaKey||e.altKey||!bits.has(e.code))return;
  if(e.target?.id==="splitHandle"&&e.code.startsWith("Arrow"))return;
  e.preventDefault();
  if(physical.has(e.code)||e.repeat)return;
  physical.set(e.code,bits.get(e.code));physicalMask();
 });
 window.addEventListener("keyup",e=>{if(physical.delete(e.code)){e.preventDefault();physicalMask();}});
 window.addEventListener("blur",clearAll);
 document.addEventListener("visibilitychange",()=>{if(document.hidden)clearAll();});
 for(const id of ["displayBtn","info","btnTape"])document.getElementById(id)?.addEventListener("click",clearAll,true);
 return Object.freeze({clearAll,controller});
};

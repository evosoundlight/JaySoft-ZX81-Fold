// F03.7W2B.1: ROM token/character decoder; no legacy emulator, no RAM writes.
"use strict";
window.ZX81WorkshopInstall=function({epoch,clearKeys,canOpen,graphicIcon,gfxPatterns}){
 const $=id=>document.getElementById(id),editor=$("workshopText"),status=$("workshopStatus"),overlay=$("workshopOverlay"),shade=$("workshopGfxShade");
 const ZX81_GFX_KEY_TO_CODE=Object.freeze({
 '1':1,'2':2,'3':135,'4':4,'5':5,'6':131,'7':3,'8':133,
 'Q':129,'W':130,'E':7,'R':132,'T':6,'Y':134,
 'A':8,'S':10,'D':9,'F':138,'G':137,'H':136,'SPACE':128
});
const ZX81_GFX_CODE_TO_KEY=Object.freeze(Object.fromEntries(
 Object.entries(ZX81_GFX_KEY_TO_CODE).map(([key,code])=>[code,key])
));

  const alphabet='           "£$:?()><=+-*/;,.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ';
 const tokens=['""','AT','TAB','?','CODE','VAL','LEN','SIN','COS','TAN','ASN','ACS','ATN','LN','EXP','INT',
 'SQR','SGN','ABS','PEEK','USR','STR$','CHR$','NOT','**','OR','AND','<=','>=','<>','THEN','TO',
 'STEP','LPRINT','LLIST','STOP','SLOW','FAST','NEW','SCROLL','CONT','DIM','REM','FOR','GOTO','GOSUB',
 'INPUT','LOAD','LIST','LET','PAUSE','NEXT','POKE','PRINT','PLOT','RUN','SAVE','RAND','IF','CLS',
 'UNPLOT','CLEAR','RETURN','COPY'];

 let request=0,pending=null,writing=null,exporting=null,revision=0,caretStart=0,caretEnd=0,inverseTab=false;
 const say=s=>{status.textContent=s;};
 const opened=()=>overlay.classList.contains("show");
 // Select a rejected source row without changing the editor or machine.
 function selectRejectedLine(number,sourceRow){
  const rows=editor.value.split("\n");let i=Number.isInteger(sourceRow)&&sourceRow>=1&&sourceRow<=rows.length?sourceRow-1:-1;
  if(i<0&&Number.isInteger(number))i=rows.findIndex(raw=>{const m=/^\s*(\d{1,4})(?=\s|$)/.exec(raw);return m&&Number(m[1])===number;});
  if(i<0)return;
  const start=rows.slice(0,i).reduce((n,row)=>n+row.length+1,0),end=start+rows[i].length;
  // Measure wrapped preceding rows using the textarea's actual text width.
  // This avoids estimating scroll position from a fixed character count.
  const style=getComputedStyle(editor),mirror=document.createElement("div");
  Object.assign(mirror.style,{position:"absolute",visibility:"hidden",pointerEvents:"none",whiteSpace:"pre-wrap",overflowWrap:"break-word",boxSizing:"border-box",width:editor.clientWidth+"px",font:style.font,lineHeight:style.lineHeight,letterSpacing:style.letterSpacing,padding:style.padding,margin:"0",border:"0"});
  mirror.textContent=editor.value.slice(0,start)+"\u200b";
  document.body.appendChild(mirror);const top=mirror.getBoundingClientRect().height;mirror.remove();
  editor.focus({preventScroll:true});editor.setSelectionRange(start,end);
  editor.scrollTop=Math.max(0,top-editor.clientHeight/2);
 }
 function stopped(action,reason,number,sourceRow){
  const where=Number.isInteger(number)? " — LINE "+number:Number.isInteger(sourceRow)?" — EDITOR ROW "+sourceRow:"";
  say(action+" stopped"+where+": "+reason+". ZX81 RAM unchanged. Editor preserved.");
  selectRejectedLine(number,sourceRow);
 }
 function compilerStopped(action,result){
  const [,line,code]=result.split(":");
  const number=/^\d{1,4}$/.test(line||"")?Number(line):undefined;
  const reason=({MISSING_EXPRESSION:"Syntax error: expected an expression after =",LINE_LIMIT:"Compiled line exceeds Workshop limit",PROGRAM_LIMIT:"Listing exceeds compiled program capacity",SYNTAX_OR_UNSUPPORTED:"Invalid syntax or unsupported BASIC"})[code]||"Invalid or unsupported BASIC, or listing too large";
  stopped(action,reason,number);
 }
 function decode(data){
  let p=0,prior=-1;const lines=[];
  while(p<data.length){
   if(data.length-p<4)throw Error("Incomplete BASIC line");
   const number=data[p]*256+data[p+1],len=data[p+2]+256*data[p+3],end=p+4+len;
   if(number<=prior||number>9999||!len||end>data.length||data[end-1]!==0x76)throw Error("Invalid BASIC line");
   prior=number;let text="",inString=false,inRem=false;
   for(let i=p+4;i<end-1;i++){
    const ch=data[i];
    const literal=inString||inRem;
    const hex=ch.toString(16).toUpperCase().padStart(2,"0");
    // A token inside a string/REM is a genuine encoded byte, not ordinary
    // spelling. Preserve it as a reversible marker (e.g. D8 = **).
    if(ch===0x7e&&!literal){if(i+5>=end-1)throw Error("Incomplete numeric marker");i+=5;continue;}
    if(Object.prototype.hasOwnProperty.call(ZX81_GFX_CODE_TO_KEY,ch)){text+="{G:"+ZX81_GFX_CODE_TO_KEY[ch]+"}";continue;}
    if(ch>=0x8b&&ch<=0xbf){text+="{I:"+hex+"}";continue;}
    if(ch>=0x40&&ch<=0x42){text+=literal?"{T:"+hex+"}":["RND","INKEY$","PI"][ch-0x40]+" ";continue;}
    if(ch>=0xc0&&tokens[ch-0xc0]!==undefined){
     if(literal||ch===0xc0)text+="{T:"+hex+"}";
     else {const token=tokens[ch-0xc0];text+=(text&&!/\s$/.test(text)?" ":"")+token+" ";if(token==="REM")inRem=true;}
     continue;
    }
    if(ch===0||ch>=11&&ch<=63){const c=alphabet[ch];if(c===undefined)throw Error("Unsupported BASIC character");text+=c;if(c==='"'&&!inRem)inString=!inString;continue;}
    throw Error("Unsupported byte $"+ch.toString(16).toUpperCase()+" in line "+number);
   }
   lines.push(number+" "+text.trim());p=end;
  }
  return lines.join("\n");
 }
 function dismiss(){shade.classList.remove("show");shade.setAttribute("aria-hidden","true");}
 function close(){
  if(writing){cancelWrite();return;}
  if(exporting){exporting=null;lockWrite(false);}
  dismiss();pending=null;$("workshopRead").disabled=false;overlay.classList.remove("show");overlay.setAttribute("aria-hidden","true");editor.blur();
 }
 function lockWrite(active){
  editor.readOnly=active;
  for(const id of ["workshopRead","workshopCopy","workshopPaste","workshopClear","workshopGraphics","workshopImport","workshopExport"])$(id).disabled=active;
  $("workshopClose").textContent=active?"■ CANCEL ENTRY":"✕ CLOSE";
 }
 function cancelWrite(){
  if(!writing||writing.cancelled)return;
  if(!confirm("Stop entering BASIC? The ZX81 may contain an incomplete program. Your editor text will be kept."))return;
  writing.cancelled=true;
  ZX81Video.workshopCancel(writing.generation,writing.id);
  say("Stopping entry...");
 }
 $("workshopOpen").disabled=false;
 $("workshopOpen").addEventListener("click",()=>{
  if(!canOpen())return;
  clearKeys();overlay.classList.add("show");overlay.setAttribute("aria-hidden","false");
  say("READ ZX81 copies numbered BASIC. Editor changes do not alter the machine.");
 });
 $("workshopClose").addEventListener("click",close);
 $("workshopImport").disabled=false;$("workshopExport").disabled=false;
 function compilePlan(){
   const plans=ZX81WorkshopTranslate(editor.value);
   if(plans.reduce((n,p)=>n+p.expected.length+5,0)>16000)throw Error("Listing too large");
   // Only compact .P image plans may cross the production bridge.
   const encoded=plans.map(p=>[p.number,p.expected.map(b=>b.toString(16).padStart(2,"0")).join(""),""].join("\t")).join("\n");
   if(encoded.length>180000)throw Error("Plan too large");
   return {plans,encoded};
 }
 $("workshopExport").addEventListener("click",()=>{
  const generation=epoch();
  if(!opened()||pending||writing||exporting||!generation||generation==="0"||!canOpen())return;
  let plan;try{plan=compilePlan();}catch(e){stopped("SAVE",e.message,e.basicLine,e.sourceRow);return;}
  editor.blur();exporting={generation,id:String(++request),until:performance.now()+10000};
  lockWrite(true);$("workshopClose").textContent="✕ CLOSE";
  say("Preparing .P file...");
  try{ZX81Video.workshopExport(generation,exporting.id,plan.encoded);}
  catch(e){exporting=null;lockWrite(false);say("SAVE unavailable. ZX81 unchanged.");}
 });
 $("workshopImport").addEventListener("click",()=>{
  const generation=epoch();
  if(!opened()||pending||writing||exporting||!generation||generation==="0"||!canOpen())return;
  let plans,encoded;
  try{({plans,encoded}=compilePlan());}
  catch(e){stopped("WRITE",e.message,e.basicLine,e.sourceRow);return;}
  if(!confirm("WRITE TO ZX81 resets the machine and replaces the entire BASIC program and variables. Save anything you need first. Continue?"))return;
  clearKeys();editor.blur();writing={generation,id:String(++request),count:plans.length,cancelled:false,started:false,until:performance.now()+10000};
  lockWrite(true);say("Preparing fast program transfer...");
  try{ZX81Video.workshopFastReplace(generation,writing.id,encoded);}
  catch(e){writing=null;lockWrite(false);say("WRITE unavailable.");}
 });
 editor.addEventListener("input",()=>{revision++;});
 $("workshopRead").addEventListener("click",()=>{
  const generation=epoch();
  if(!opened()||pending||!generation||generation==="0")return;
  if(editor.value&&!confirm("Replace the Workshop editor with the live ZX81 listing? ZX81 RAM is unchanged."))return;
  pending={generation,id:String(++request),revision,until:performance.now()+5000};
  $("workshopRead").disabled=true;say("Reading native BASIC...");
  try{ZX81Video.workshopRead(generation,pending.id);}catch(e){pending=null;$("workshopRead").disabled=false;say("READ unavailable");}
 });
 function update(now){
  if(exporting){
   const q=exporting,prefix=q.generation+":"+q.id+":";
   let m="";try{m=ZX81Video.workshopExportResult();}catch(e){}
   if(epoch()!==q.generation||now>q.until||m.startsWith(prefix)){
    exporting=null;lockWrite(false);
    if(epoch()!==q.generation){say("Machine changed. SAVE cancelled.");return;}
    if(!m.startsWith(prefix)){say("SAVE timed out. ZX81 unchanged.");return;}
    const result=m.slice(prefix.length);
    if(result.startsWith("UNSUPPORTED:")||result.startsWith("INVALID:")){compilerStopped("SAVE",result);return;}
    if(!result.startsWith("OK:")){say("SAVE unavailable for this listing: "+result.split(":")[0]+". ZX81 unchanged.");return;}
    const data=result.slice(3);
    try{
     if(!data||data.length>21840)throw Error("Invalid .P image");
     const size=atob(data).length;if(size<116||size>16375)throw Error("Invalid .P image size");
     ZX81Android.saveFile("zx81_program.p",data);
     say(".P ready ("+size+" bytes). Choose where to save. ZX81 unchanged.");
    }catch(e){say("SAVE unavailable. ZX81 unchanged.");}
   }
   return;
  }
  if(writing){
   const q=writing,prefix=q.generation+":"+q.id+":";
   let m="";try{m=ZX81Video.workshopWriteResult();}catch(e){}
   if(m.startsWith(prefix)){
    const [state,generation,count,total]=m.slice(prefix.length).split(":");
    if(state==="BUSY"){q.started=true;if(!q.cancelled)say("TRANSFERRING "+count+" / "+total+" BASIC lines");return;}
    if(state==="UNSUPPORTED"||state==="INVALID"){
     writing=null;lockWrite(false);
     compilerStopped("WRITE",m.slice(prefix.length));
     return;
    }
    writing=null;lockWrite(false);
    if(state==="OK")say("ROM verified "+count+" / "+total+" lines. Return to ZX81 and RUN.");
    else if(state==="CANCELLED"||state==="FAILED")say("Entry "+state.toLowerCase()+". ZX81 may contain a partial program; editor preserved.");
    else say("WRITE rejected: "+state+". Editor preserved.");
    return;
   }
   if(!q.started&&now>q.until){writing=null;lockWrite(false);say("WRITE acknowledgement unavailable. Check ZX81 before retrying.");}
   return;
  }
  if(opened()&&!canOpen()){close();return;}
  if(!pending)return;
  const q=pending;let m="";
  try{m=ZX81Video.workshopResult();}catch(e){m="";}
  const prefix=q.generation+":"+q.id+":";
  if(epoch()!==q.generation||now>q.until||m.startsWith(prefix)){
   pending=null;$("workshopRead").disabled=false;
   if(epoch()!==q.generation){say("Machine changed. Read again.");return;}
   if(!m.startsWith(prefix)){say("READ timed out. Try again.");return;}
   if(revision!==q.revision){say("Editor changed during READ. Listing preserved.");return;}
   const result=m.slice(prefix.length);
   if(!result.startsWith("OK:")){say("READ unavailable — stop the transport or return to BASIC.");return;}
   try{
    const b=result.slice(3);if(b.length>21848)throw Error("Listing too large");
    const listing=decode(Uint8Array.from(atob(b),c=>c.charCodeAt(0)));
    editor.value=listing;revision++;
    say(listing?"Read "+listing.split("\n").length+" BASIC line(s).":"No numbered BASIC program in RAM.");
   }catch(e){say("READ stopped: "+e.message+". Editor preserved.");}
  }
 }
 $("workshopClear").addEventListener("click",()=>{
  if(editor.value&&!confirm("Clear the editor? ZX81 RAM and cassette are unchanged."))return;
  editor.value="";revision++;say("Editor cleared. ZX81 RAM unchanged.");
 });
 $("workshopCopy").addEventListener("click",()=>{
  if(!editor.value){say("No listing to copy.");return;}
  try{if(editor.value.length>30000)throw Error("Clipboard limit");ZX81Android.writeClipboard(editor.value);say("Listing copied to Android clipboard.");}catch(e){editor.focus();editor.select();say("Text selected — use Android Copy.");}
 });
 $("workshopPaste").addEventListener("click",()=>{
  let value="";try{value=ZX81Android.readClipboard()||"";}catch(e){}
  if(!value){editor.focus();say("Clipboard empty/unavailable — long press to Paste.");return;}
  editor.setRangeText(value.replace(/\r\n?/g,"\n"),editor.selectionStart,editor.selectionEnd,"end");revision++;say("Pasted into editor. ZX81 RAM unchanged.");
 });
 $("workshopGraphics").addEventListener("click",()=>{
  caretStart=editor.selectionStart;caretEnd=editor.selectionEnd;editor.blur();
  shade.classList.add("show");shade.setAttribute("aria-hidden","false");
 });
 function paletteTab(inverse){
  inverseTab=inverse;
  $("workshopGfxGrid").hidden=inverse;
  $("workshopInverseGrid").hidden=!inverse;
  $("workshopGfxBlocks").setAttribute("aria-pressed",String(!inverse));
  $("workshopGfxInverse").setAttribute("aria-pressed",String(inverse));
  $("workshopGfxHelp").textContent=inverse?"Tap successive inverse characters, then CLOSE. BLACK SPACE inserts the original solid black character.":"20 original keycap graphics + solid black. READ ZX81 and COPY preserve these references.";
 }
 $("workshopGfxBlocks").addEventListener("click",()=>paletteTab(false));
 $("workshopGfxInverse").addEventListener("click",()=>paletteTab(true));
 for(const c of "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 "){
  const marker=c===" "?"{G:SPACE}":"{I:"+(alphabet.indexOf(c)+128).toString(16).toUpperCase().padStart(2,"0")+"}";
  const b=document.createElement("button");b.type="button";b.className="workshop-gfx-tile";
  const icon=document.createElement("span");icon.className="workshop-gfx-inverse";icon.textContent=c===" "?"\u00a0":c;
  const label=document.createElement("span");label.textContent=c===" "?"SPACE":c;
  b.append(icon,label);b.setAttribute("aria-label","Insert ZX81 inverse "+(c===" "?"SPACE":c));
  b.addEventListener("click",()=>{
   if(writing||!inverseTab||!shade.classList.contains("show"))return;
   editor.setRangeText(marker,caretStart,caretEnd,"end");
   caretStart=caretEnd=editor.selectionEnd;revision++;
   say("Inverse character inserted. Continue choosing letters or CLOSE.");
  });
  $("workshopInverseGrid").append(b);
 }
 $("workshopGfxClose").addEventListener("click",dismiss);
 shade.addEventListener("click",e=>{if(e.target===shade)dismiss();});
 for(const key of Object.keys(ZX81_GFX_KEY_TO_CODE)){
  const b=document.createElement("button");b.type="button";b.className="workshop-gfx-tile";
  const icon=document.createElement("span");icon.className="workshop-gfx-icon";icon.innerHTML=graphicIcon(key==="SPACE"?"1111":gfxPatterns[key]);
  const label=document.createElement("span");label.textContent=key;b.append(icon,label);b.setAttribute("aria-label","Insert ZX81 graphics "+key);
  b.addEventListener("click",()=>{editor.setRangeText("{G:"+key+"}",caretStart,caretEnd,"end");revision++;dismiss();say("Graphics reference inserted. Use inside quotation marks.");});
  $("workshopGfxGrid").append(b);
 }
 window.addEventListener("keydown",e=>{if(opened()&&e.key==="Escape"){e.preventDefault();e.stopImmediatePropagation();if(shade.classList.contains("show"))dismiss();else close();}},true);
 return Object.freeze({update,close});
};

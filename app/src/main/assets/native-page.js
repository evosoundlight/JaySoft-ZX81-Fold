// F03.7B: native video-only page. Visual shell from signed v129; no legacy core.
(()=>{
"use strict";
const $=id=>document.getElementById(id);
let hinge=0;
try{hinge=Math.max(-55,Math.min(55,Number(localStorage.getItem('zx81-fold-core-hinge')||0)||0));}catch(e){}
$('app').style.setProperty('--hinge',hinge+'px');
function setHinge(n){hinge=Math.max(-55,Math.min(55,n));$('app').style.setProperty('--hinge',hinge+'px');try{localStorage.setItem('zx81-fold-core-hinge',String(hinge));}catch(e){}}
$('up').onclick=()=>setHinge(hinge-4);$('down').onclick=()=>setHinge(hinge+4);$('hingereset').onclick=()=>setHinge(0);

// v0.7e: interactive height split; two saved ratios so folding doesn't make keys tiny.
// A real drag only changes CSS layout. Neither CPU nor the emulated screen pixels change.
const splitHandle=$('splitHandle');
function splitPortrait(){return matchMedia('(orientation:portrait) and (max-width:650px)').matches;}
function splitDefault(){return splitPortrait()?35:50;}
function splitLimits(){return splitPortrait()?[25,53]:[28,65];}
function splitStorageKey(){return splitPortrait()?'zx81-fold-split-portrait':'zx81-fold-split-wide';}
function setScreenShare(value,save=true){
 const [lo,hi]=splitLimits();const n=Math.max(lo,Math.min(hi,Math.round(value*10)/10));
 $('app').style.setProperty('--screen-share',n+'%');
 splitHandle.setAttribute('aria-valuemin',String(lo));
 splitHandle.setAttribute('aria-valuemax',String(hi));
 splitHandle.setAttribute('aria-valuenow',String(Math.round(n)));
 splitHandle.setAttribute('aria-valuetext',Math.round(n)+'% screen height');
 if(save)try{localStorage.setItem(splitStorageKey(),String(n));}catch(e){}
 requestAnimationFrame(()=>fitKeyLegends());
}
function restoreScreenShare(){
 let value=splitDefault();
 try{const saved=Number(localStorage.getItem(splitStorageKey()));if(Number.isFinite(saved)&&saved>=20&&saved<=75)value=saved;}catch(e){}
 setScreenShare(value,false);
}
let draggingSplit=false,lastSplitMode=splitPortrait();
function pointerSplitMove(e){
 if(!draggingSplit)return;
 e.preventDefault();
 const bounds=$('app').getBoundingClientRect();
 const pct=100*(e.clientY-bounds.top)/bounds.height;
 setScreenShare(pct);
}
splitHandle.addEventListener('pointerdown',e=>{
 if(e.button!==0)return;
 e.preventDefault();draggingSplit=true;splitHandle.classList.add('dragging');
 try{splitHandle.setPointerCapture(e.pointerId);}catch(_e){}
 pointerSplitMove(e);
});
splitHandle.addEventListener('pointermove',pointerSplitMove);
function endSplit(){draggingSplit=false;splitHandle.classList.remove('dragging');}
splitHandle.addEventListener('pointerup',endSplit);
splitHandle.addEventListener('pointercancel',endSplit);
splitHandle.addEventListener('lostpointercapture',endSplit);
splitHandle.addEventListener('dblclick',()=>setScreenShare(splitDefault()));
splitHandle.addEventListener('keydown',e=>{
 if(!['ArrowUp','ArrowDown','Home'].includes(e.key))return;
 e.preventDefault();
 if(e.key==='Home')return setScreenShare(splitDefault());
 const current=parseFloat($('app').style.getPropertyValue('--screen-share'))||splitDefault();
 setScreenShare(current+(e.key==='ArrowDown'?2:-2));
});
function updateSplitMode(){
 const mode=splitPortrait();if(mode===lastSplitMode)return;
 lastSplitMode=mode;restoreScreenShare();
}
window.addEventListener('resize',updateSplitMode);
window.addEventListener('orientationchange',()=>setTimeout(updateSplitMode,120));
restoreScreenShare();


const rows=[
[['1','', 'EDIT'],['2','','AND'],['3','','THEN'],['4','','TO'],['5','','←'],['6','','↓'],['7','','↑'],['8','','→'],['9','','GRAPHICS'],['0','','RUBOUT']],
[['Q','PLOT','""'],['W','UNPLOT','OR'],['E','REM','STEP'],['R','RUN','<='],['T','RAND','<>'],['Y','RETURN','>='],['U','IF','$'],['I','INPUT','('],['O','POKE',')'],['P','PRINT','"']],
[['A','NEW','STOP'],['S','SAVE','LPRINT'],['D','DIM','SLOW'],['F','FOR','FAST'],['G','GOTO','LLIST'],['H','GOSUB','**'],['J','LOAD','-'],['K','LIST','+'],['L','LET','='],['ENTER','','FUNCTION']],
[['SHIFT','',''],['Z','COPY',':'],['X','CLEAR',';'],['C','CONT','?'],['V','CLS','/'],['B','SCROLL','*'],['N','NEXT','<'],['M','PAUSE','>'],['.','',','],['SPACE','BREAK','£']]
];
const subs={Q:'SIN',W:'COS',E:'TAN',R:'INT',T:'RND',Y:'STR$',U:'CHR$',I:'CODE',O:'PEEK',P:'TAB',A:'ARCSIN',S:'ARCCOS',D:'ARCTAN',F:'SGN',G:'ABS',H:'SQR',J:'VAL',K:'LEN',L:'USR',Z:'LN',X:'EXP',C:'AT',B:'INKEY$',N:'NOT',M:'π'};

const gfxPatterns = {
 '1':'1000','2':'0100','7':'1100','4':'0010','5':'1010',
 'T':'0110','E':'1110','A':'checkAll','D':'checkBottom','S':'checkTop',
 'Q':'0111','W':'1011','6':'0011','R':'1101','8':'0101',
 'Y':'1001','3':'0001','H':'checkInverse','G':'blackTopCheckBottom','F':'checkTopBlackBottom'
};
function graphicIcon(which){
 const black=[];
 const cells=[[0,0],[16,0],[0,16],[16,16]];
 if (/^[01]{4}$/.test(which))which.split('').forEach((v,i)=>{if(v==='1')black.push(`<rect x="${cells[i][0]}" y="${cells[i][1]}" width="16" height="16"/>`)});
 const checker=(x0,y0,w,h,flip=false)=>{
   for(let y=y0;y<y0+h;y+=4)for(let x=x0;x<x0+w;x+=4){
     const even=(((x-x0)/4+(y-y0)/4)%2===0);
     if(even!==flip)black.push(`<rect x="${x}" y="${y}" width="4" height="4"/>`);
   }
 };
 if(which==='checkAll')checker(0,0,32,32);
 if(which==='checkInverse')checker(0,0,32,32,true);
 if(which==='checkTop')checker(0,0,32,16);
 if(which==='checkBottom')checker(0,16,32,16);
 if(which==='blackTopCheckBottom'){black.push('<rect x="0" y="0" width="32" height="16"/>');checker(0,16,32,16)}
 if(which==='checkTopBlackBottom'){checker(0,0,32,16);black.push('<rect x="0" y="16" width="32" height="16"/>')}
 return '<svg viewBox="0 0 32 32" width="100%" height="100%" aria-hidden="true"><rect x="0.7" y="0.7" width="30.6" height="30.6" fill="#fff" stroke="#444" stroke-width="1.4"/>'+
    '<g fill="#151515">'+black.join('')+'</g></svg>';
}


function addKey(k,up,sh){const b=document.createElement('button');b.className='key';b.type='button';b.dataset.k=k;b.setAttribute('aria-label',(k==='ENTER'?'NEW LINE':k)+' '+up);let name=k==='ENTER'?'NEW LINE':k==='SPACE'?'SPACE':k;
const cap=document.createElement('span');cap.className='cap';cap.innerHTML='<span class="big"></span><span class="up"></span><span class="sh"></span><span class="sub"></span>';cap.querySelector('.big').textContent=name;cap.querySelector('.up').textContent=up;cap.querySelector('.sh').textContent=sh;cap.querySelector('.sub').textContent=subs[k]||'';
if(k==='Q'){cap.querySelector('.sh').innerHTML='<span class="q-pair"><span class="q-mark">&quot;</span><span class="q-mark">&quot;</span></span>';cap.querySelector('.sh').setAttribute('aria-label','two separated quotation marks — ZX81 quote image');}
if(gfxPatterns[k]){b.classList.add('has-gfx');const g=document.createElement('span');g.className='gfx';g.innerHTML=graphicIcon(gfxPatterns[k]);cap.appendChild(g)}
if(k==='0')b.classList.add('slash-zero');
if(k==='Q')b.title='SHIFT+Q is a quote image, NOT a string quotation mark. Use SHIFT+P for BASIC string quotes.';
b.appendChild(cap);$('keyboard').appendChild(b);
b.disabled=true;
}
rows.flat().forEach(x=>addKey(...x));

function fitKeyLegends(){
 const ctx=document.createElement('canvas').getContext('2d');
 const portrait=matchMedia('(orientation:portrait) and (max-width:650px)').matches;
 document.querySelectorAll('.key').forEach(b=>{
  const cap=b.querySelector('.cap'),up=b.querySelector('.up'),sh=b.querySelector('.sh'),sub=b.querySelector('.sub');
  up.style.fontSize='';sh.style.fontSize='';sub.style.fontSize='';
  const w=cap.getBoundingClientRect().width;if(!w)return;
  const measure=(el,size)=>{
   if(!el.textContent)return 0;
   ctx.font='900 '+size+'px Arial';
   return ctx.measureText(el.textContent).width+(b.dataset.k==='Q'&&el===sh?(portrait?6:10):0);
  };
  if(portrait){
   // Portrait stacks the keyword and shifted marking on separate lines.
   // Fitting each independently makes their maximum possible size readable.
   const available=Math.max(20,w-3);
   for(const el of [up,sh]){
    let size=parseFloat(getComputedStyle(el).fontSize);
    while(size>6.3&&measure(el,size)>available)size-=.25;
    el.style.fontSize=size+'px';
   }
   let subSize=parseFloat(getComputedStyle(sub).fontSize);
   while(subSize>6.3&&measure(sub,subSize)>available)subSize-=.25;
   sub.style.fontSize=subSize+'px';
  }else{
   // Landscape keeps the existing paired-key legend arrangement.
   const available=Math.max(16,w-13);
   let size=Math.min(parseFloat(getComputedStyle(up).fontSize),parseFloat(getComputedStyle(sh).fontSize));
   while(size>7&&(measure(up,size)+measure(sh,size)+(up.textContent&&sh.textContent?5:0)>available))size-=.25;
   up.style.fontSize=size+'px';sh.style.fontSize=size+'px';
  }
 });
}
window.addEventListener('resize',fitKeyLegends);window.addEventListener('orientationchange',()=>setTimeout(fitKeyLegends,180));document.addEventListener('fullscreenchange',()=>setTimeout(fitKeyLegends,80));
fitKeyLegends();

const crt=ZX81NativeCRT($('screen'),$('crtBloom'));
// Product presentation is the qualified TV aperture, including upgrades from FULL RASTER.
crt.setAperture('tv');
let version="",epoch="",stopped=false;
const input=ZX81NativeKeysInstall({keysNode:$('keyboard'),keyGuide:$('keyGuide'),epoch:()=>stopped?"":epoch,onFault:()=>fail()});
const deck=ZX81DataKorderInstall({epoch:()=>stopped?"":epoch,clearKeys:()=>input.clearAll()});
const workshop=ZX81WorkshopInstall({epoch:()=>stopped?"":epoch,clearKeys:()=>input.clearAll(),canOpen:()=>deck.workshopAvailable(),graphicIcon,gfxPatterns});
let deckPollAt=0;
function fail(){
 if(stopped)return;
 stopped=true;deck.stopClip();input.clearAll();crt.reset();$('status').textContent='NATIVE VIDEO FAULT';
}
function poll(now){
 if(stopped)return;
 try{
  if(now>=deckPollAt){deck.update();deckPollAt=now+100;}
  deck.audioUpdate(now);workshop.update(now);
  const msg=ZX81Video.poll(version);
  if(msg){
   const a=msg.indexOf(':'),b=msg.indexOf(':',a+1);
   if(a<1||b<=a)throw Error("invalid mailbox");
   const nextVersion=msg.slice(0,a),nextEpoch=msg.slice(a+1,b),data=msg.slice(b+1);
   if(!/^\d+$/.test(nextVersion)||!/^\d+$/.test(nextEpoch))throw Error("invalid generation");
   if(epoch!==nextEpoch){input.clearAll();epoch=nextEpoch;crt.reset();}
   if(data==="!"){fail();return;}
   if(data==="-"){
    crt.paint(new Uint8Array(0));$('status').textContent='NATIVE · WAITING FOR SYNC';
   }else{
    if(data.length>700000)throw Error("oversize packet");
    crt.paint(Uint8Array.from(atob(data),c=>c.charCodeAt(0)));
    $('status').textContent='ZX81 READY · 16K RAM';
   }
   version=nextVersion;
  }
  requestAnimationFrame(poll);
 }catch(e){fail();console.error(e);}
}
new MutationObserver(()=>crt.refreshBloom()).observe(document.documentElement,{attributes:true,attributeFilter:['data-crt']});
$('reset').onclick=()=>{if(confirm('Power off and restart? All ZX81 RAM will be lost.')){deck.stopClip();input.clearAll();ZX81Video.reset();}};
$('full').onclick=async()=>{try{if(document.fullscreenElement)await document.exitFullscreen();else await document.documentElement.requestFullscreen({navigationUI:'hide'});}catch(e){console.error(e);}};
document.addEventListener('fullscreenchange',()=>{$('full').textContent=document.fullscreenElement?'↙ EXIT':'⛶ FULL';});
$('info').onclick=()=>{$('dialog').classList.add('open');};$('close').onclick=()=>{$('dialog').classList.remove('open');};
$('status').textContent='NATIVE · WAITING FOR SYNC';
requestAnimationFrame(poll);
})();

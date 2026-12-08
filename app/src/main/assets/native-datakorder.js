"use strict";
// F03.7C2: original DataKorder presentation with genuine native EAR transport.
// The HMI stages external cassette bytes only. No RAM access or CPU clock.
window.ZX81DataKorderInstall=function({epoch,clearKeys}){
 const $=id=>document.getElementById(id);
 function selectZipProgram(candidates){
 return new Promise(resolve=>{
  const dialog=document.createElement('dialog');
  dialog.className='tape-zip-picker';
  dialog.setAttribute('aria-label','Choose cassette program');
  const title=document.createElement('h3');title.textContent='SELECT CASSETTE PROGRAM';dialog.append(title);
  const list=document.createElement('div');list.className='tape-zip-list';dialog.append(list);
  let done=false;
  const finish=index=>{if(done)return;done=true;dialog.close();dialog.remove();resolve(index)};
  candidates.forEach((entry,index)=>{
   const button=document.createElement('button');button.type='button';
   const format=document.createElement('strong');format.textContent=entry.name.match(/\.[^.]+$/)?.[0].toUpperCase()||'PROGRAM';
   const label=document.createElement('span');label.textContent=entry.name.split('/').pop();
   button.append(format,label);button.addEventListener('click',()=>finish(index));list.append(button);
  });
  const cancel=document.createElement('button');cancel.type='button';cancel.textContent='CANCEL';cancel.addEventListener('click',()=>finish(null));dialog.append(cancel);
  dialog.addEventListener('cancel',e=>{e.preventDefault();finish(null)});
  dialog.addEventListener('close',()=>finish(null));
  document.body.append(dialog);dialog.showModal();
 });
}
async function programBytes(data, filename){
 if(!/\.zip$/i.test(filename))return {bytes:data,name:filename};
 const view=new DataView(data.buffer,data.byteOffset,data.byteLength);
 const at=(offset,n)=>offset>=0&&offset+n<=data.length;
 let end=-1;
 for(let p=data.length-22;p>=Math.max(0,data.length-65557);p--){
   if(at(p,22)&&view.getUint32(p,true)===0x06054b50){end=p;break}
 }
 if(end<0)throw Error('This does not appear to be a complete ZIP archive.');
 const count=view.getUint16(end+10,true), central=view.getUint32(end+16,true);
 if(count>4096)throw Error('ZIP directory too large');
 const decoder=new TextDecoder('utf-8');
 let ptr=central,candidates=[];
 for(let i=0;i<count;i++){
   if(!at(ptr,46)||view.getUint32(ptr,true)!==0x02014b50)throw Error('Invalid ZIP file directory.');
   const method=view.getUint16(ptr+10,true), packed=view.getUint32(ptr+20,true),
     unpacked=view.getUint32(ptr+24,true), nameLen=view.getUint16(ptr+28,true),
     extraLen=view.getUint16(ptr+30,true), commentLen=view.getUint16(ptr+32,true),
     local=view.getUint32(ptr+42,true);
   if(!at(ptr+46,nameLen))throw Error('ZIP file name is damaged.');
   const name=decoder.decode(data.subarray(ptr+46,ptr+46+nameLen));
   if(/\.(p|81|p81)$/i.test(name)&&!name.startsWith('__MACOSX/')&&unpacked<=16503&&unpacked>=13){
     candidates.push({name,method,packed,unpacked,local});
   }
   ptr+=46+nameLen+extraLen+commentLen;
 }
 if(!candidates.length)throw Error('No ZX81 .P, .81 or .P81 file found in this ZIP.');
 let item=candidates[0];
 if(candidates.length>1){
   const index=await selectZipProgram(candidates);
   if(index===null)throw Error('File selection cancelled.');
   item=candidates[index];
   if(!item)throw Error('No matching program selected.');
 }
 if(!at(item.local,30)||view.getUint32(item.local,true)!==0x04034b50)throw Error('ZIP program header is missing.');
 const filenameLen=view.getUint16(item.local+26,true),extraLen=view.getUint16(item.local+28,true);
 const start=item.local+30+filenameLen+extraLen;
 if(!at(start,item.packed))throw Error('ZIP program data is incomplete.');
 const packed=data.subarray(start,start+item.packed);
 let payload;
 if(item.method===0)payload=packed.slice();
 else if(item.method===8){
   if(!window.DecompressionStream)throw Error('Your browser cannot decompress ZIP. Extract the .P file in My Files first.');
   const stream=new Blob([packed]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
   const reader=stream.getReader(),chunks=[];let size=0;
   try{while(true){const {value,done}=await reader.read();if(done)break;size+=value.length;if(size>item.unpacked||size>16503){await reader.cancel();throw Error('ZIP program exceeds size bound');}chunks.push(value);}}finally{reader.releaseLock();}
   payload=new Uint8Array(size);let offset=0;for(const chunk of chunks){payload.set(chunk,offset);offset+=chunk.length;}
 }else throw Error('Unsupported ZIP compression method '+item.method+'. Extract the .P file first.');
 if(payload.length!==item.unpacked)throw Error('ZIP program length does not match its directory.');
 return {bytes:payload,name:item.name.split('/').pop()};
}


 let source=null,busy=false,waiting=false,hold=false,status=0,selecting=false,request=0,activeRequest=0;
 let rec=null,recSeen="",recPending=false,recStopping=false,recBackup=null,recReturn=false;
 const recordingBusy=()=>rec&&[1,2,6].includes(rec.state);
 const recId=()=>rec?-rec.request:0;
 function decodeName(name){
  return Array.from(name,b=>{
   const n=b&127,c=n&63;
   return c===0?" ":c>=28&&c<=37?String(c-28):c>=38?String.fromCharCode(65+c-38):({11:'"',12:'£',13:String.fromCharCode(36),14:':',15:'?',16:'(',17:')',18:'>',19:'<',20:'=',21:'+',22:'-',23:'*',24:'/',25:';',26:',',27:'.'}[c]||'□');
  }).join("").trim()||"PROGRAM";
 }
 function restoreSource(){
  source=recBackup;recBackup=null;
  $('tapeLabel').textContent=source?.label||"NO CASSETTE";
  counter(0);
 }
 function unlockRecorder(){
  for(const id of ["tapeChoose","tapePlay","tapeRew","tapeSpeed"])$(id).disabled=false;
  $('tapePause').disabled=true;$('tapeRecord').disabled=true;
  spinning(false);transport("");$('tapeLed').classList.remove("on");
 }
 function recordUpdate(){
  const v=ZX81Video.recordStatus().split(":");
  if(v.length!==10)throw Error("native record status");
  const [state,generation,id,rate,arm,time,finish,pulses]=v.slice(0,8).map(Number);
  const held=v[9]==="1";
  if([state,generation,id,rate,arm,time,finish,pulses].some(n=>!Number.isSafeInteger(n)||n<0)||state>6)throw Error("native record values");
  if(!generation||String(generation)!==epoch())return false;
  const key=generation+":"+id;
  if(state===0){
   if(recordingBusy()){stopAudio();restoreSource();rec=null;recPending=recStopping=false;unlockRecorder();}
   return false;
  }
  if(state===1&&recSeen!==key){
   stopAudio();recBackup=source;source=null;activeRequest=0;busy=waiting=hold=false;
   recSeen=key;recPending=recStopping=recReturn=false;
   const name=Uint8Array.from(atob(v[8]),c=>c.charCodeAt(0));
   if(!name.length||name.length>128||!(name.at(-1)&128))throw Error("record name");
   rec={state,generation,request:id,rate,held,name,label:decodeName(name)};
   $('tapeLabel').textContent=rec.label;counter(0);show();
  }
  if(!rec||recSeen!==key)return false;
  const prior=rec.state;
  rec.state=state;rec.rate=rate;rec.held=held;
  if(state===1||state===2||state===6){
   if(state!==1)recPending=false;
   if(state===6)recStopping=false;
   $('tapeChoose').disabled=$('tapePlay').disabled=$('tapeRew').disabled=true;
   $('tapeSpeed').disabled=state!==1||recPending||recStopping;
   $('tapeRecord').disabled=state!==1||recPending||recStopping;
   $('tapePause').disabled=state!==2||recStopping;
   spinning(state===2&&!held&&!recStopping);transport(held?"tapePause":state===2?"tapeRecord":"");
   $('tapeLed').classList.toggle("on",state===2&&!held&&!recStopping);
   counter(Math.max(0,(time-arm)/13000000));
   syncClip();if(held||state===6)stopEar();
   if(state===1)say("READY TO RECORD",recPending?"STARTING RECORDING":"PRESS REC TO SAVE");
   else if(state===6||recStopping)say("STOPPING","ROM BREAK");
   else if(held)say("PAUSED","MACHINE TIME HELD");
   else say("RECORDING",rate===0?"TURBO · GENUINE MIC":"NORMAL · GENUINE MIC");
   return true;
  }
  if(prior===1||prior===2||prior===6){
   stopAudio();recPending=recStopping=false;
   if(state===3){
    const f=ZX81Video.recordedFile().split(":");
    if(f.length!==4||f[0]!==String(generation)||f[1]!==String(id))throw Error("recorded file identity");
    const name=Uint8Array.from(atob(f[2]),c=>c.charCodeAt(0));
    if(encode(name)!==encode(rec.name))throw Error("recorded file name");
    const data=Uint8Array.from(atob(f[3]),c=>c.charCodeAt(0));
    if(data.length<13||data.length>16375||0x4009+data.length!==(data[11]|data[12]<<8))throw Error("recorded P length");
    source={data,name,label:rec.label,recorded:true};recBackup=null;
    $('tapeLabel').textContent=source.label;counter((finish-arm)/13000000);
    say("COMPLETE","CHOOSE WHERE TO SAVE");
   }else{
    restoreSource();say(state===4?"STOPPED":"ERROR",state===4?"RECORDING DISCARDED":"ROM SAVE NOT VERIFIED");
   }
   unlockRecorder();
   // Terminal transition only: repeated mailbox polls never reopen Save As.
   if(state===3)exportRecording();
   if(recReturn&&state===4){recReturn=false;hide();}
   return true;
  }
  return false;
 }
 function record(){
  if(!rec||rec.state!==1||recPending||recStopping)return;
  clearKeys();speed();recPending=true;$('tapeRecord').disabled=$('tapeSpeed').disabled=true;
  // Audio starts only on the user's REC gesture. Separate negative local
  // audio IDs cannot collide with positive playback request IDs.
  if(Number($('tapeSpeed').value)===1){stopEar();earRequest=0;startClip(recId());}
  else{stopClip();prepareEar(recId());}
  ZX81Video.recordStart(String(rec.generation),String(rec.request));
 }
 function exportRecording(){
  if(!source?.recorded||recordingBusy()||busy||waiting)return;
  const filename=(source.label.replace(/[^A-Z0-9 _.-]/gi,"_").trim().slice(0,64)||"ZX81_PROGRAM")+".p";
  if(window.ZX81Android?.saveFile)ZX81Android.saveFile(filename,encode(source.data));
  else say("COMPLETE","ANDROID SAVE AS UNAVAILABLE");
 }
 const labels=["NORMAL","TURBO"],speeds=[1,0];
 // Original owner-supplied 5.09s recording from signed v129. Cosmetic only:
 // never feed these samples to EAR, delay LOAD completion or loop the clip.
 const authenticTapeAudio="data:audio/mpeg;base64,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6/KelQ9WNLyUG/xVA4BUvmRf7B37baU/5HlwVBFiBcBdg0yfI9RFj5j48G4QhC7DQukyTJOmXygMI3FcAPcJ0UYkBJojS5+T//NExOsWKwbOSJjkBEB+uHTkqBhgPBOFIQsRchpBRjv8gJsbjPjgNy4Rp6XVIorpK/6YrYiSArK1DUHlMzeY68yUl//zUgTGA7SumMMVSZBRYm21GSTmJRPOkdNVTEFN//NExOUTYkcmX0uIAkUzLjEwMSAoYmV0YSAzKVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVV//NExOok4uq8AZmYAFVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVV//NExKkAAANIAcAAAFVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVVV";
 let clip=null,clipRequest=0,clipPaused=false,clipEnded=false;
 // NORMAL is a read-only monitor of real native transport samples. A short
 // bounded host audio buffer is disposable; never back-pressure machine time.
 let earContext=null,earGain=null,earFilter=null,earNext=0,earRequest=0,earPoll=0;
 const earNodes=new Set();
 function stopEar(){
  for(const node of earNodes){try{node.stop();node.disconnect();}catch(e){}}
  earNodes.clear();earNext=0;$('tapeLevel').style.width='0%';
 }
 function prepareEar(id){
  stopEar();earRequest=id;
  try{
   const AC=window.AudioContext||window.webkitAudioContext;
   if(!AC)return;
   if(!earContext){
    earContext=new AC();earFilter=earContext.createBiquadFilter();
    earFilter.type='highpass';earFilter.frequency.value=120;
    earGain=earContext.createGain();earFilter.connect(earGain);earGain.connect(earContext.destination);
   }
   volume();
   if(earContext.state==='suspended'){const p=earContext.resume();if(p&&p.catch)p.catch(()=>{});}
  }catch(e){}
 }
 function audioUpdate(now){
  if(now<earPoll)return;earPoll=now+40;
  const recording=earRequest<0;
  if(!earRequest||document.hidden||!earContext)return;
  if(recording){if(!rec||earRequest!==recId()||rec.state!==2||rec.held||recStopping)return;}
  else if(earRequest!==activeRequest||hold||!busy||status!==1)return;
  try{
   const encoded=recording?ZX81Video.micAudio(String(rec.request)):ZX81Video.earAudio(String(earRequest));
   if(!encoded||earContext.state!=='running')return;
   // Keep at most a quarter second of queued monitor sound. Drop excess
   // instead of allowing UI/audio stalls to accumulate or slow the CPU.
   const bytes=atob(encoded);
   if(bytes.length>5760||earNext-earContext.currentTime>.22)return;
   const buffer=earContext.createBuffer(1,bytes.length,24000),samples=buffer.getChannelData(0);
   let peak=0;
   for(let i=0;i<bytes.length;i++){samples[i]=bytes.charCodeAt(i)/255*.35;peak=Math.max(peak,samples[i]);}
   const node=earContext.createBufferSource();node.buffer=buffer;node.connect(earFilter);
   earNodes.add(node);node.onended=()=>{earNodes.delete(node);node.disconnect();};
   const at=Math.max(earNext,earContext.currentTime+.025);node.start(at);earNext=at+buffer.duration;
   $('tapeLevel').style.width=peak?'70%':'0%';
  }catch(e){stopEar();}
 }
 function stopAudio(){stopClip();stopEar();earRequest=0;}
 function volume(){
  const value=Math.max(0,Math.min(100,Number($('tapeVolume').value)||0));
  $('tapeVolumeReadout').textContent=String(value);
  if(clip)clip.volume=value/100;
  if(earGain)earGain.gain.value=value/100;
 }
 function stopClip(){
  clipRequest=0;clipPaused=false;clipEnded=false;
  if(clip){try{clip.pause();clip.currentTime=0;}catch(e){}}
 }
 function playClip(){
  if(!clip||clipEnded||!clipRequest||document.hidden)return;
  try{const result=clip.play();if(result&&typeof result.catch==='function')result.catch(()=>{});}catch(e){}
 }
 function startClip(id){
  stopClip();
  try{
   if(!clip){
    clip=new Audio(authenticTapeAudio);clip.preload='auto';clip.loop=false;
    clip.addEventListener('ended',()=>{clipEnded=true;});
   }
   clipRequest=id;volume();playClip();
  }catch(e){stopClip();}
 }
 function syncClip(){
  if(!clipRequest)return;
  const recording=clipRequest<0;
  if(recording){if(!rec||clipRequest!==recId()||recStopping||!(rec.state===2||recPending)){stopClip();return;}}
  else if(clipRequest!==activeRequest||(!busy&&!waiting)){stopClip();return;}
  const pause=(recording?rec.held:hold)||document.hidden;
  if(pause&&!clipPaused){clipPaused=true;try{clip.pause();}catch(e){}}
  else if(!pause&&clipPaused){clipPaused=false;playClip();}
 }
 function say(s,p){$('recStatus').textContent=s;if(p!==undefined)$('recPrompt').textContent=p;}
 function counter(n){$('tapeCounter').textContent=String(Math.max(0,Math.min(999,Math.floor(n)))).padStart(3,"0");}
 function spinning(on){for(const id of ["leftReel","rightReel"])$(id).classList.toggle("spinning",on);}
 function transport(id){for(const k of ["tapePlay","tapePause","tapeRew","tapeRecord"])$(k).classList.toggle("active",k===id);}
 function encode(bytes){let s="";for(const b of bytes)s+=String.fromCharCode(b);return btoa(s);}
 function normalise(bytes,filename){
  let data=bytes,name=null;
  if(/\.p81$/i.test(filename)){
   const end=bytes.subarray(0,128).findIndex(v=>v&128);
   if(end<0||end+1>=bytes.length)throw Error("P81 filename missing");
   name=bytes.slice(0,end+1);data=bytes.slice(end+1);
  }
  if(data.length<13||data.length>16375||0x4009+data.length!==(data[11]|data[12]<<8))throw Error("Invalid ZX81 .P image / E_LINE");
  const label=filename.replace(/^.*[\\/]/,"").replace(/\.(p|81|p81)$/i,"").replace(/[_-]+/g," ").trim().toUpperCase().slice(0,48)||"PROGRAM";
  if(!name){
   name=Uint8Array.from(label.replace(/[^A-Z0-9 ]/g," ").trim()||"PROGRAM",c=>c===" "?0:/[0-9]/.test(c)?28+Number(c):38+c.charCodeAt(0)-65);
   name[name.length-1]|=128;
  }
  return {data,name,label};
 }
 async function insert(file){
  if(busy||waiting||selecting||recordingBusy())return;
  if(file.size>16*1024*1024)throw Error("Cassette archive too large");
  if(!/\.(p|81|p81|zip)$/i.test(file.name))throw Error("Choose a .P, .81, .P81 or ZIP");
  selecting=true;
  try{
   const item=await programBytes(new Uint8Array(await file.arrayBuffer()),file.name);
   if(recordingBusy())return;
   source=normalise(item.bytes,item.name);activeRequest=0;status=0;
   $('tapeLabel').textContent=source.label;counter(0);say("READY","PRESS PLAY TO LOAD");
  }finally{selecting=false;}
 }
 function speed(){
  const i=Math.max(0,Math.min(1,Number($('tapeSpeed').value)||0));
  $('tapeSpeed').setAttribute("aria-valuetext",labels[i]);ZX81Video.tapeSpeed(speeds[i]);
 }
 function play(){
  if(busy||waiting||selecting||recordingBusy())return;
  if(!source){say("NO TAPE","INSERT A ZX81 PROGRAM FIRST");return;}
  const generation=epoch();if(!generation||generation==="0"){say("NOT READY","MACHINE NOT READY");return;}
  // PLAY uses the current machine. The owner accepts a waiting ROM LOAD
  // or an empty keyword editor; other states time out without a reset.
  const automatic=true;
  clearKeys();speed();waiting=true;activeRequest=++request;counter(0);
  say("LOADING",Number($('tapeSpeed').value)===1?"TURBO · DIRECT TRANSFER":"NORMAL · GENUINE EAR TRANSPORT");
  $('tapeSpeed').disabled=true;
  if(Number($('tapeSpeed').value)===1){stopEar();earRequest=0;startClip(activeRequest);}else{stopClip();prepareEar(activeRequest);}
  ZX81Video.playTape(encode(source.data),encode(source.name),automatic,generation,String(activeRequest));
 }
 function stop(){
  stopAudio();
  if(recordingBusy()){
   if(rec.state!==6&&!recStopping){recStopping=true;recPending=false;ZX81Video.recordCancel(String(rec.generation),String(rec.request));say("STOPPING","ROM BREAK");}
   return;
  }
  if(busy||waiting){ZX81Video.stopTape();return;}
  source=null;activeRequest=0;$('tapeLabel').textContent="NO CASSETTE";counter(0);say("NO TAPE","INSERT A PROGRAM");
 }
 function show(){clearKeys();$('tapeOverlay').classList.add("show");$('tapeOverlay').setAttribute("aria-hidden","false");document.body.classList.add("tape-open");}
 function hide(){if(recordingBusy()){if(rec.state===1&&!recPending){recReturn=true;stop();return;}if(rec.state===6||recStopping){recReturn=true;return;}say("RECORDING","STOP OR FINISH SAVE BEFORE RETURNING");return;}if(busy||waiting){say("LOADING","STOP OR FINISH LOAD BEFORE RETURNING");return;}$('tapeOverlay').classList.remove("show");$('tapeOverlay').setAttribute("aria-hidden","true");document.body.classList.remove("tape-open");}
 function update(){
  if(recordUpdate())return;
  const v=ZX81Video.tapeStatus().split(":").map(Number);
  if(v.length!==10||v.some(n=>!Number.isFinite(n)))throw Error("native tape status");
  const [state,start,end,time,finish,writes,rate,generation,ack,direct]=v;
  if(!activeRequest||ack!==activeRequest)return;
  if(waiting&&state===0)return;
  if(waiting)waiting=false;
  status=state;busy=[1,5,6].includes(state);hold=state===6;syncClip();
  if(hold||!busy||state!==1){stopEar();if(!busy)earRequest=0;}
  $('tapeChoose').disabled=busy||waiting;
  $('tapePlay').disabled=busy||waiting;
  $('tapeRew').disabled=busy||waiting;
  $('tapePause').disabled=!busy;
  $('tapeSpeed').disabled=busy||waiting;
  spinning(busy&&!hold);transport(hold?"tapePause":busy?"tapePlay":"");
  $('tapeLed').classList.toggle("on",busy&&!hold);
  if(start&&end>start)counter(Math.max(0,Math.min(finish||time,end)-start)/13000000);
  if(state===5)say("LOADING","REAL KEY MATRIX · "+(rate===0?"TURBO":"NORMAL"));
  else if(state===1)say("LOADING",(writes+direct)+" / "+(source?.data.length||"?")+" BYTES");
  else if(state===6)say("PAUSED","MACHINE TIME HELD");
  else if(state===2)say("COMPLETE",rate===0&&direct===0?"EAR FALLBACK COMPLETE · RETURN TO ZX81":"RETURN TO ZX81 · TYPE RUN IF NEEDED");
  else if(state===3)say("STOPPED","RETURN TO ZX81 · CHECK ROM STATE BEFORE RETRY");
  else if(state===4)say("ERROR","ROM COMPLETION NOT VERIFIED · CHECK ZX81");
  else if(state===7)say("NOT READY","RETURN TO ZX81 · EMPTY K CURSOR OR ROM LOAD");
  else if(state===0){activeRequest=0;say(source?"READY":"NO TAPE","PRESS PLAY TO LOAD");}
 }
 $('btnTape').disabled=false;$('btnTape').addEventListener("click",show);
 $('tapeClose').addEventListener("click",hide);
 $('tapeChoose').addEventListener("click",()=>$('tapeFile').click());
 $('tapeFile').addEventListener("change",async e=>{const f=e.target.files?.[0];e.target.value="";if(f)try{await insert(f);}catch(err){say("ERROR",err.message);}});
 $('tapePlay').addEventListener("click",play);$('tapeStop').addEventListener("click",stop);
 $('tapePause').addEventListener("click",()=>{if(rec?.state===2)ZX81Video.recordHold(!rec.held,String(rec.generation),String(rec.request));else if(busy)ZX81Video.holdTape(!hold);});
 $('tapeRew').addEventListener("click",()=>{if(!busy&&!waiting&&!recordingBusy()&&source){counter(0);say("READY","PRESS PLAY TO LOAD");}});
 $('tapeSpeed').addEventListener("input",speed);
 // REC is enabled by the actual ROM's accepted SAVE mailbox only.
 $('tapeRecord').disabled=true;$('tapeRecord').addEventListener("click",record);
 $('tapeVolume').disabled=false;$('tapeVolume').addEventListener("input",volume);volume();
 document.addEventListener("visibilitychange",()=>{syncClip();if(document.hidden)stopEar();});
 window.addEventListener("pagehide",stopAudio);
 window.addEventListener("keydown",e=>{if($('tapeOverlay').classList.contains("show")&&!$('workshopOverlay').classList.contains("show")&&e.key==="Escape"&&!document.querySelector('.tape-zip-picker[open]')){e.preventDefault();e.stopImmediatePropagation();hide();}},true);
 return Object.freeze({update,insert,normalise,stopClip:stopAudio,audioUpdate,workshopAvailable:()=>!busy&&!waiting&&!selecting&&!recordingBusy()});
};

// F03.7E.2: television presentation aperture over completed native pictures.
// The complete acquired raster remains authoritative; never edit its pixels.
// No game detection, memory access, timing correction or alternate renderer.
(function(){
 "use strict";
 const TV=Object.freeze({x:78,y:31,width:320,height:240});
 const storage="zx81-fold-native-aperture-v1";
 window.ZX81NativeCRT=function(screen,bloom){
  const ctx=screen.getContext("2d",{alpha:false}),bctx=bloom.getContext("2d",{alpha:false});
  let last=0n,full=null,valid=false,mode="tv";
  try{if(localStorage.getItem(storage)==="full")mode="full";}catch(e){}
  function clear(){
   full=null;
   for(const [canvas,c] of [[screen,ctx],[bloom,bctx]]){
    c.fillStyle="#fff";c.fillRect(0,0,canvas.width,canvas.height);
   }
   valid=false;
  }
  function present(){
   if(!full)return;
   const w=full.width,h=full.height;
   // Fixed receiver coordinates measured from the composite acquisition
   // origin; no centring on content, no per-software dimensions/offsets.
   // An unusual raster that cannot contain the aperture is shown whole.
   const a=mode==="tv"&&w>=TV.x+TV.width&&h>=TV.y+TV.height
    ?TV:{x:0,y:0,width:w,height:h};
   if(screen.width!==a.width||screen.height!==a.height){screen.width=a.width;screen.height=a.height;}
   if(bloom.width!==a.width||bloom.height!==a.height){bloom.width=a.width;bloom.height=a.height;}
   ctx.putImageData(full,-a.x,-a.y,a.x,a.y,a.width,a.height);
   if(document.documentElement.getAttribute("data-crt")!=="original")bctx.drawImage(screen,0,0);
   valid=true;
  }
  function paint(packet){
   if(packet===null)return false;
   if(!(packet instanceof Uint8Array))throw Error("picture packet type");
   if(packet.length===0){if(valid)clear();return false;}
   if(packet.length<32)throw Error("picture header");
   const d=new DataView(packet.buffer,packet.byteOffset,packet.byteLength);
   const seq=d.getBigUint64(0,true),first=d.getBigUint64(8,true),end=d.getBigUint64(16,true);
   const w=d.getUint32(24,true),h=d.getUint32(28,true);
   if(seq<=last||end<=first||w<256||w>1024||h<192||h>512||packet.length!==32+w*h)throw Error("picture metadata");
   const image=ctx.createImageData(w,h);
   for(let i=0;i<w*h;i++){
    const raw=packet[32+i];if(raw!==0&&raw!==255&&raw!==127)throw Error("picture pixel");
    const g=raw===127?127:255-raw,j=i*4;
    image.data[j]=image.data[j+1]=image.data[j+2]=g;image.data[j+3]=255;
   }
   full=image;last=seq;present();return true;
  }
  function setAperture(value){
   if(value!=="tv"&&value!=="full")throw Error("aperture");
   mode=value;try{localStorage.setItem(storage,mode);}catch(e){}
   present();
  }
  function refreshBloom(){if(valid&&document.documentElement.getAttribute("data-crt")!=="original")bctx.drawImage(screen,0,0);}
  function reset(){last=0n;clear();}
  clear();
  return Object.freeze({paint,reset,refreshBloom,setAperture,get aperture(){return mode;}});
 };
})();

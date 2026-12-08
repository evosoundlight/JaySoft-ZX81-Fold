(()=>{
// W3B experimental pure text-to-keyboard translation, no machine access.
"use strict";
 const keywords={
  PRINT:['KeyP',false],GOTO:['KeyG',false],LET:['KeyL',false],INPUT:['KeyI',false],
  FOR:['KeyF',false],NEXT:['KeyN',false],CLS:['KeyV',false],REM:['KeyE',false],
  PLOT:['KeyQ',false],UNPLOT:['KeyW',false],GOSUB:['KeyH',false],RETURN:['KeyY',false],
  IF:['KeyU',false],DIM:['KeyD',false],POKE:['KeyO',false],PAUSE:['KeyM',false],
  RAND:['KeyT',false],SCROLL:['KeyB',false],RUN:['KeyR',false],LIST:['KeyK',false],
  LOAD:['KeyJ',false],SAVE:['KeyS',false],NEW:['KeyA',false],CLEAR:['KeyX',false],
  CONT:['KeyC',false],COPY:['KeyZ',false],
  STOP:['KeyA',true],SLOW:['KeyD',true],FAST:['KeyF',true],
  LPRINT:['KeyS',true],LLIST:['KeyG',true]
 };
 // Red legends are SHIFT combinations, and function legends use
 // SHIFT+NEW LINE followed by the function's key.
 const redTokens={THEN:'Digit3',TO:'Digit4',STEP:'KeyE',AND:'Digit2',OR:'KeyW',
   '<=':'KeyR','<>':'KeyT','>=':'KeyY','**':'KeyH'};
 const functionTokens={SIN:'KeyQ',COS:'KeyW',TAN:'KeyE',INT:'KeyR',RND:'KeyT',
  'STR$':'KeyY','CHR$':'KeyU',CODE:'KeyI',PEEK:'KeyO',TAB:'KeyP',
  ASN:'KeyA',ACS:'KeyS',ATN:'KeyD',SGN:'KeyF',ABS:'KeyG',SQR:'KeyH',
  VAL:'KeyJ',LEN:'KeyK',USR:'KeyL',LN:'KeyZ',EXP:'KeyX',AT:'KeyC',
  'INKEY$':'KeyB',NOT:'KeyN',PI:'KeyM'};
 const statementTokens=Object.keys(keywords);
 // Try longer tokens first; avoid partially matching inside variable names.
 const inlineTokens=[...new Set([...Object.keys(redTokens),...Object.keys(functionTokens),
  ...statementTokens.filter(x=>x!=='REM')])].sort((a,b)=>b.length-a.length);
 const noArgument=new Set(['CLS','RETURN','STOP','SLOW','FAST','SCROLL','CLEAR','CONT','COPY','NEW']);

 const charmap={
  ' ':['Space',false], '"':['KeyP',true], '=':['KeyL',true], '+':['KeyK',true],
  '-':['KeyJ',true], '*':['KeyB',true], '/':['KeyV',true],
  '(':['KeyI',true],')':['KeyO',true], ':':['KeyZ',true],';':['KeyX',true],
  ',':['Period',true],'.':['Period',false],'<':['KeyN',true],'>':['KeyM',true],
  '?':['KeyC',true], '£':['Space',true]
 };
 const alphabet='           "£$:?()><=+-*/;,.0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ';
 const tokens=['""','AT','TAB','?','CODE','VAL','LEN','SIN','COS','TAN','ASN','ACS','ATN','LN','EXP','INT',
 'SQR','SGN','ABS','PEEK','USR','STR$','CHR$','NOT','**','OR','AND','<=','>=','<>','THEN','TO',
 'STEP','LPRINT','LLIST','STOP','SLOW','FAST','NEW','SCROLL','CONT','DIM','REM','FOR','GOTO','GOSUB',
 'INPUT','LOAD','LIST','LET','PAUSE','NEXT','POKE','PRINT','PLOT','RUN','SAVE','RAND','IF','CLS',
 'UNPLOT','CLEAR','RETURN','COPY'];

const rows=[["ShiftLeft","KeyZ","KeyX","KeyC","KeyV"],["KeyA","KeyS","KeyD","KeyF","KeyG"],["KeyQ","KeyW","KeyE","KeyR","KeyT"],["Digit1","Digit2","Digit3","Digit4","Digit5"],["Digit0","Digit9","Digit8","Digit7","Digit6"],["KeyP","KeyO","KeyI","KeyU","KeyY"],["Enter","KeyL","KeyK","KeyJ","KeyH"],["Space","Period","KeyM","KeyN","KeyB"]];
const bits=new Map(rows.flat().map((k,i)=>[k,2**i]));
const mask=(k,s=false)=>{if(!bits.has(k))throw Error("Unknown key "+k);return bits.get(k)+(s?1:0);};
const gfx={"1":1,"2":2,"3":135,"4":4,"5":5,"6":131,"7":3,"8":133,"Q":129,"W":130,"E":7,"R":132,"T":6,"Y":134,"A":8,"S":10,"D":9,"F":138,"G":137,"H":136,"SPACE":128};
const code=t=>({"RND":64,"INKEY$":65,"PI":66}[t]??(192+tokens.indexOf(t)));
const words=[...new Set([...Object.keys(redTokens),...Object.keys(functionTokens),...Object.keys(keywords)])].sort((a,b)=>b.length-a.length);
function translate(source){
 const lines=source.replace(/\r/g,"").split("\n").map((raw,index)=>({raw,sourceRow:index+1})).filter(row=>row.raw.trim());
 // A compact program may contain up to 15000/6 minimum-sized records.
 if(!lines.length||lines.length>2500)throw Error("Listing line count");
 let prior=-1;
 return lines.map(({raw,sourceRow})=>{
  const prefix=/^\s*(\d{1,4})(?=\s|$)/.exec(raw);
  try{
  const m=/^\s*(\d{1,4})\s+([A-Z]+)\b(.*)$/i.exec(raw);
  if(!m)throw Error("Numbered statement required");
  const number=Number(m[1]),kw=m[2].toUpperCase(),body=m[3].trim().toUpperCase();
  // Encoded graphics references represent one Sinclair character, not six or more.
  // Keep the existing decoded text bound and the independent key-plan bound.
  if(number<=prior||!keywords[kw]||raw.length>1500||raw.replace(/\{[GTI]:[A-Z0-9]+\}/gi,"X").length>210)throw Error("Invalid/unsupported line "+number);
  prior=number;
  const keys=[],expected=[];
  const press=(k,s=false)=>keys.push(mask(k,s));
  const graphics=()=>press("Digit9",true);
  function normal(c){
   if(/^[A-Z]$/.test(c))press("Key"+c);
   else if(/^\d$/.test(c))press("Digit"+c);
   else if(c==="$")press("KeyU",true);
   else if(charmap[c])press(...charmap[c]);
   else throw Error("Unsupported character "+c+" on line "+number);
  }
  function token(t){
   if(t in redTokens)press(redTokens[t],true);
   else if(t in functionTokens){press("Enter",true);press(functionTokens[t]);}
   else if(t in keywords)press(...keywords[t]);
   else throw Error("Unknown token "+t);
   const n=code(t);if(n<192&&![64,65,66].includes(n))throw Error("Token absent in ROM");
   expected.push(n);
  }
  for(const digit of String(number))normal(digit);
  token(kw);
  let inString=false,inRem=kw==="REM";
  for(let j=0;j<body.length;){
   const rest=body.slice(j),c=body[j],literal=inString||inRem;
   if(c==="{"){
    const tag=/^\{([GTI]):([A-Z0-9]+)\}/.exec(rest);
    if(!tag||!literal)throw Error("Unsupported marker on line "+number);
    const [,kind,value]=tag;
    if(kind==="G"&&Object.hasOwn(gfx,value)){
     graphics();press(value==="SPACE"?"Space":/^\d$/.test(value)?"Digit"+value:"Key"+value,value!=="SPACE");graphics();expected.push(gfx[value]);
    }else if(kind==="I"&&/^[0-9A-F]{2}$/.test(value)){
     const b=parseInt(value,16),plain=alphabet[b-128];
     if(b<0x8b||b>0xbf||!plain||plain===" ")throw Error("Inverse marker out of character range: "+value);
     graphics();normal(plain);graphics();expected.push(b);
    }else if(kind==="T"&&/^[0-9A-F]{2}$/.test(value)){
     const b=parseInt(value,16);
     if(b===0xc0){press("KeyQ",true);expected.push(b);} // original quote-image key
     else{
      const name=Object.keys(redTokens).concat(Object.keys(functionTokens)).find(t=>code(t)===b);
      if(!name)throw Error("Literal token has no qualified key sequence: "+value);
      token(name);
     }
    }else throw Error("Marker not yet qualified: "+tag[0]);
    j+=tag[0].length;continue;
   }
   if(c==='"'){normal(c);expected.push(11);if(!inRem)inString=!inString;j++;continue;}
   if(!literal){
    if(/\s/.test(c)){j++;continue;}
    if(c===":")throw Error("Multi-statement line unsupported");
    const t=words.find(t=>rest.startsWith(t)&&(!/^[A-Z]/.test(t)||j===0||!/[A-Z0-9$]/.test(body[j-1]))&&(!/[A-Z$]$/.test(t)||!/[A-Z0-9$]/.test(body[j+t.length]||"")));
    if(t){token(t);if(t==="REM")inRem=true;j+=t.length;continue;}
   }
   normal(c);const b=c===" "?0:alphabet.indexOf(c);
   if(b<0)throw Error("Character absent in ROM");expected.push(b);j++;
  }
  if(inString)throw Error("Unclosed string");
  press("Enter");if(keys.length>500)throw Error("Key plan bound");
  return {number,keys,expected};
  }catch(e){
   // Keep all prior acceptance decisions; annotate only an existing rejection.
   e.sourceRow=sourceRow;
   if(prefix)e.basicLine=Number(prefix[1]);
   throw e;
  }
 });
}
if(typeof window!=="undefined")window.ZX81WorkshopTranslate=translate;
if(typeof module!=="undefined")module.exports={translate};

})();

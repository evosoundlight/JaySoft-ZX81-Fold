'use strict';
/* ZX81 Fold — HMI-1.3 visual polish ONLY.
 * Zoom / phosphor modulation / footer visibility are HTML presentation features.
 * No Z80, ROM, RAM, timing, keyboard or H7.2 source-renderer edits.
 */
(function installDisplayPolish(){
  const bezel=document.querySelector('.bezel');
  const screen=document.getElementById('screen');
  const bloom=document.getElementById('crtBloom');
  const panel=document.querySelector('#displayDialog .crt-options');
  if(!bezel||!screen||!bloom||!panel){
    console.warn('HMI-1.3: native CRT display unavailable; no visual changes');return;
  }
  // Keep the existing live CRT canvases and their 4:3 CSS aspect ratio intact.
  // Scaling one common stage also preserves perfect bloom registration.
  const stage=document.createElement('div');
  stage.id='hmi13-stage';
  bezel.insertBefore(stage,screen);
  stage.appendChild(screen);
  stage.appendChild(bloom);
  const veil=document.createElement('div');
  veil.id='hmi13-flicker-veil';veil.setAttribute('aria-hidden','true');
  stage.appendChild(veil);

  const style=document.createElement('style');
  style.id='hmi13-style';
  style.textContent=`
    #hmi13-stage {position:relative;width:100%;height:100%;min-width:0;min-height:0;
      flex:0 0 100%;display:flex;align-items:center;justify-content:center;
      transform:scale(var(--hmi13-zoom,1));transform-origin:center center;}
    #hmi13-stage #screen{flex:none;}
    #hmi13-stage #crtBloom{position:absolute;left:50%;top:50%;}
    #hmi13-flicker-veil{position:absolute;inset:0;background:#000;opacity:0;
      z-index:2;pointer-events:none;visibility:hidden;will-change:opacity;}
    .bottom > .footer{display:none!important;}
    #hmi13-options{margin:10px 0 0;padding:10px 11px;border:1px solid #57514a;
      border-radius:7px;background:#211f1c;color:#eee;}
    #hmi13-options .hmi13-row{display:flex;align-items:center;justify-content:space-between;
      gap:9px;font:bold 12px/1.4 Arial,sans-serif;}
    #hmi13-options output{color:#ffbe85;font:bold 13px/1 ui-monospace,Consolas,monospace;min-width:44px;text-align:right}
    #hmi13-zoom{width:100%;accent-color:#e98130;min-height:34px;touch-action:pan-x;cursor:pointer;margin:6px 0 0;}
    #hmi13-options .hmi13-note{display:block;color:#bcb7ad;font:11px/1.4 Arial,sans-serif;margin:1px 0 7px;}
    #hmi13-options button{margin:0;padding:5px 10px;color:#eee;background:#48443d;
      border:1px solid #82786c;border-radius:4px;font:700 11px/1.4 Arial;}
    #hmi13-options button[aria-pressed='true']{background:#895a28;border-color:#e2a464;color:#fff;}
    #hmi13-options .hmi13-zoom-foot{display:flex;align-items:center;justify-content:space-between;gap:8px;margin:0 0 10px;}
    #hmi13-options .hmi13-flicker-row{padding-top:9px;border-top:1px solid #55504a;flex-wrap:wrap}
    #hmi13-options .hmi13-flicker-modes{display:flex;gap:4px;flex-wrap:wrap}
    #hmi13-options .hmi13-flicker-modes button{min-width:60px;min-height:36px}
    #hmi13-options .hmi13-flicker-modes button:focus-visible{outline:2px solid #f8b85a;outline-offset:2px}
    #hmi13-options .hmi13-reduce-motion{color:#ffbe85;}
    #displayDialog .display-dialog{max-height:80dvh;overflow-y:auto;overscroll-behavior:contain;}
    @media(prefers-reduced-motion:reduce){#hmi13-stage{transition:none!important}}
  `;
  document.head.appendChild(style);

  const options=document.createElement('section');
  options.id='hmi13-options';
  options.setAttribute('aria-label','Zoom and soft flicker');
  options.innerHTML=`
    <div class="hmi13-row"><label for="hmi13-zoom">SCREEN ZOOM · 4:3</label><output id="hmi13-zoom-val" for="hmi13-zoom">100%</output></div>
    <input id="hmi13-zoom" type="range" min="100" max="160" step="5" value="100" aria-label="Zoom the CRT without changing aspect ratio">
    <div class="hmi13-zoom-foot"><span class="hmi13-note">100% original · above 100% crops the borders</span><button type="button" id="hmi13-reset">RESET</button></div>
    <div class="hmi13-row hmi13-flicker-row"><span id="hmi13-flicker-label">50 Hz-STYLE CRT FLICKER</span>
      <div class="hmi13-flicker-modes" role="group" aria-labelledby="hmi13-flicker-label">
        <button type="button" data-flicker-mode="off" aria-pressed="true">OFF</button>
        <button type="button" data-flicker-mode="soft" aria-pressed="false">SOFT</button>
        <button type="button" data-flicker-mode="vintage" aria-pressed="false">VINTAGE</button>
      </div>
    </div>
    <span class="hmi13-note" id="hmi13-flicker-note">OFF by default · gentle CRT-style field shimmer</span>
  `;
  panel.appendChild(options);
  const slider=options.querySelector('#hmi13-zoom'),val=options.querySelector('#hmi13-zoom-val');
  const reset=options.querySelector('#hmi13-reset'),flickerButtons=[...options.querySelectorAll('[data-flicker-mode]')];
  const flickerNote=options.querySelector('#hmi13-flicker-note');
  const storageZoom='zx81-fold-hmi13-zoom-v1';
  const storageFlicker='zx81-fold-hmi13-flicker-v1';
  const storageFlickerMode='zx81-fold-hmi13a-flicker-mode-v2';
  function stored(key){try{return localStorage.getItem(key);}catch(e){return null;}}
  function save(key,value){try{localStorage.setItem(key,String(value));}catch(e){}}
  function clampZoom(value){const n=Number(value);return Number.isFinite(n)?Math.max(100,Math.min(160,Math.round(n/5)*5)):100;}
  let zoom=clampZoom(stored(storageZoom));
  function setZoom(n,persist=true){
    zoom=clampZoom(n);slider.value=String(zoom);val.textContent=zoom+'%';
    stage.style.setProperty('--hmi13-zoom',String(zoom/100));
    if(persist)save(storageZoom,zoom);
  }
  slider.addEventListener('input',()=>setZoom(slider.value));
  reset.addEventListener('click',()=>setZoom(100));
  setZoom(zoom,false);

  // Presentation only: never alter the 320x240 ZX81 framebuffer, Z80, or
  // CRT mode. A browser samples the effect at its own 60/90/120 Hz cadence,
  // so this is a 50 Hz-*style* shimmer, not a literal CRT field oscillator.
  const strength={
    soft:   {min:0.012,span:0.030,smoothing:0.68},
    vintage:{min:0.026,span:0.054,smoothing:0.72}
  };
  let flickerMode='off',raf=0,filtered=0;
  const reduceMotion=window.matchMedia('(prefers-reduced-motion: reduce)');
  function frame(t){
    if(flickerMode==='off'||reduceMotion.matches||document.hidden){
      raf=0;veil.style.opacity='0';return;
    }
    const p=strength[flickerMode];
    // Sample a very low-contrast 50 Hz waveform. Phase is time-based, rather
    // than frame-count-based, so it cannot slow the emulated 50 fps engine.
    // On a 60 Hz physical display the shimmer can alias gently; intensity is
    // bounded to <= 8% and is disabled for Reduced Motion users.
    const field=(1+Math.sin((2*Math.PI*50*t/1000)-0.7))*0.5;
    const target=p.min+p.span*field;
    filtered+=p.smoothing*(target-filtered);
    veil.style.opacity=filtered.toFixed(4);
    raf=requestAnimationFrame(frame);
  }
  function resetFlickerLoop(){
    if(raf){cancelAnimationFrame(raf);raf=0;}
    veil.style.opacity='0';
    const live=flickerMode!=='off'&&!reduceMotion.matches&&!document.hidden;
    veil.style.visibility=live?'visible':'hidden';
    flickerButtons.forEach(b=>b.setAttribute('aria-pressed',String(b.dataset.flickerMode===flickerMode)));
    if(live){
      const p=strength[flickerMode];filtered=p.min+p.span*0.5;
      raf=requestAnimationFrame(frame);
    }
    if(reduceMotion.matches&&flickerMode!=='off'){
      flickerNote.textContent='Effect paused by your Reduced Motion setting';
      flickerNote.classList.add('hmi13-reduce-motion');
    }else if(flickerMode==='off'){
      flickerNote.textContent='Steady picture · no flicker';
      flickerNote.classList.remove('hmi13-reduce-motion');
    }else{
      flickerNote.textContent=(flickerMode==='soft'?'Gentle':'More visible')+' phosphor shimmer · cosmetic only';
      flickerNote.classList.remove('hmi13-reduce-motion');
    }
  }
  function setFlickerMode(mode,persist=true){
    flickerMode=Object.prototype.hasOwnProperty.call(strength,mode)?mode:'off';
    if(persist)save(storageFlickerMode,flickerMode);
    resetFlickerLoop();
  }
  // Keep a Boolean API for any older diagnostic caller, without letting it
  // toggle the emulated Z80 or introducing game-specific profiles.
  function setFlicker(value,persist=true){
    setFlickerMode(value===true?'soft':value===false?'off':value,persist);
  }
  flickerButtons.forEach(b=>b.addEventListener('click',()=>setFlickerMode(b.dataset.flickerMode)));
  document.addEventListener('visibilitychange',resetFlickerLoop);
  if(typeof reduceMotion.addEventListener==='function')reduceMotion.addEventListener('change',resetFlickerLoop);
  else if(typeof reduceMotion.addListener==='function')reduceMotion.addListener(resetFlickerLoop);
  // Migrate the previous ON/OFF setting once; retain the existing zoom key.
  const restored=stored(storageFlickerMode);
  setFlickerMode(restored|| (stored(storageFlicker)==='on'?'soft':'off'),false);
  window.ZX81DisplayPolish={version:'HMI-1.3a',get zoom(){return zoom;},
    get flicker(){return flickerMode!=='off';},get flickerMode(){return flickerMode;},
    setZoom,setFlicker,setFlickerMode,get stage(){return stage;},get veil(){return veil;}};

})();

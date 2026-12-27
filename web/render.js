// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
'use strict';
// Shared between the local preview and the clean, read-only OBS page.
(() => {
  const stage = document.getElementById('stage'), backdrop = document.getElementById('backdrop');
  const subject = document.getElementById('subject');
  const output = subject.getContext('2d');
  const mask = document.createElement('canvas');
  mask.width = 960;
  mask.height = 540;
  const pen = mask.getContext('2d');
  const alpha = pen.createImageData(mask.width, mask.height);
  const size = mask.width * mask.height;
  const table = new Uint8ClampedArray(256);
  const nap = ms => new Promise(resolve => setTimeout(resolve, ms));
  let after = '0', edge, version, lastFrameTime = 0;
  function clear() {
    output.clearRect(0,0,subject.width,subject.height);
    lastFrameTime = 0;
  }
  // The Path of Exile 2 artwork is built in. Others are dashboard pages without their text.
  const pages = {rochester:'TwitchRochesterDashboard.html', traveller:'TravellerLivestreamDashboard.html'};
  function setBackground(name) {
    if (stage.dataset.background === name || !stage.dataset.pages) return;
    stage.dataset.background = name;
    document.getElementById('weather').hidden = name !== 'poe2';
    backdrop.hidden = !pages[name];
    backdrop.src = pages[name] ? stage.dataset.pages + pages[name] + '?backdrop' : 'about:blank';
  }
  function apply(settings) {
    const {mirror,zoom,x,y,weather,lightning,background} = settings;
    setBackground(background);
    window.setWeather(background === 'poe2' ? weather : 'off',lightning);
    const scale = zoom / 100;
    subject.style.transform = 'translate(' + x + '%,' + -y + '%) scale(' + (mirror ? -scale : scale) + ',' + scale + ')';
    if (edge !== settings.edge) {
      edge = settings.edge;
      const cut = edge * 2.55;
      for (let i=0; i<256; ++i) table[i] = (i-cut)*255 / (255 - 2*cut);
    }
  }

  async function draw(buffer) {
    const data = new Uint8Array(buffer);
    if (data.length <= size || data[size] !== 255 || data[size+1] !== 216)
      throw new Error('Invalid frame');
    const decoding = createImageBitmap(new Blob([data.subarray(size)], {type:'image/jpeg'}));
    for (let i=0; i<size; ++i) alpha.data[4*i+3] = table[data[i]];
    pen.putImageData(alpha,0,0);
    const frame = await decoding;
    if (document.hidden) { frame.close(); return; }
    // Put the matte down first. Only pixels inside it can become visible.
    output.globalCompositeOperation = 'copy';
    output.drawImage(mask, 0,0,subject.width,subject.height);
    output.globalCompositeOperation = 'source-in';
    output.drawImage(frame, 0,0);
    frame.close();
    lastFrameTime = performance.now();
  }

  setInterval(() => {
    if (lastFrameTime && performance.now() - lastFrameTime > 1100) clear();
  }, 300);
  window.addEventListener('pagehide', clear);
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) clear();
    after = '0';
  });
  async function readFrames() {
    for (;;) {
      // The desktop app hides this canvas while its Pre/Post tab is open.
      if (document.hidden || !subject.offsetParent) { after = '0'; await nap(300); continue; }
      try {
        const res = await fetch('frame?after=' + after, {cache:'no-store',signal:AbortSignal.timeout(2500)});
        if (!res.ok && res.status !== 304) throw new Error('Source offline');
        // OBS keeps this page open while the app is updated.
        version ??= res.headers.get('X-Version');
        if (version !== res.headers.get('X-Version')) { location.reload(); return; }
        apply(JSON.parse(res.headers.get('X-Scene')));
        after = res.headers.get('X-Sequence');
        if (res.status === 204) { if (lastFrameTime) clear(); }
        else if (res.status === 200) await draw(await res.arrayBuffer());
      } catch {
        clear();
        after = '0';
        await nap(700);
      }
    }
  }
  readFrames();
})();

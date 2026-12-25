// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
'use strict';
// The OBS pages that follow the app: /dashboard for the Pre/Post Stream tab and /brb for the BRB tab.
(() => {
  const clock = new Worker('/clock.js');
  const nap = ms => new Promise(resolve => { clock.onmessage = resolve; clock.postMessage(ms); });
  const feed = location.pathname.split('/').pop();
  let shown = '', ends = 0, version;
  // Be right back screens ask for the break timer once they load. See brb-timer.js.
  const tell = page => page.postMessage({type:'break', ends}, location.origin);
  window.addEventListener('message', event => {
    if (event.origin === location.origin && event.data === 'break?') tell(event.source);
  });
  function show(file) {
    shown = file;
    // Drop a page that was still loading. Keep the current one until the next is ready.
    for (const waiting of document.querySelectorAll('iframe:not(.ready)')) waiting.remove();
    const frame = document.createElement('iframe');
    frame.title = 'Dashboard';
    frame.scrolling = 'no';
    frame.src = 'dashboards/' + encodeURIComponent(file);
    const reveal = () => {
      if (!frame.isConnected || frame.className) return;
      frame.className = 'ready';
      // The old page stays underneath until the fade ends. Fades stop while OBS shows another scene.
      const settle = () => { while (frame.isConnected && frame.previousSibling) frame.previousSibling.remove(); };
      frame.ontransitionend = settle;
      setTimeout(settle, 2500);
    };
    frame.onload = reveal;
    // Do not wait for a slow web font or QR code.
    setTimeout(reveal, 3000);
    document.body.append(frame);
  }
  async function follow() {
    for (;;) {
      try {
        // This keeps running while OBS shows another scene, so the right page is ready before
        // the switch back.
        const res = await fetch('current?feed=' + feed, {cache:'no-store',signal:AbortSignal.timeout(2500)});
        if (!res.ok) throw new Error('App closed');
        const current = await res.json();
        version ??= current.version;
        if (version !== current.version) { location.reload(); return; }
        if (ends !== current.ends) {
          ends = current.ends;
          for (const frame of document.querySelectorAll('iframe')) tell(frame.contentWindow);
        }
        if (current.page && current.page !== shown) show(current.page);
        await nap(250);
      } catch {
        // The dashboard on screen keeps running until the app is back.
        await nap(700);
      }
    }
  }
  follow();
})();

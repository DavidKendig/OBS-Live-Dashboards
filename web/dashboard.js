// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
'use strict';
// The OBS page that follows the dashboard picked in the app.
(() => {
  const nap = ms => new Promise(resolve => setTimeout(resolve, ms));
  let shown = '', version;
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
        // The app answers at once after a change. This keeps running while OBS shows another
        // scene, so the right dashboard is ready before the switch back.
        const res = await fetch('current?shown=' + encodeURIComponent(shown), {cache:'no-store',signal:AbortSignal.timeout(2500)});
        if (!res.ok) throw new Error('App closed');
        const current = await res.json();
        version ??= current.version;
        if (version !== current.version) { location.reload(); return; }
        if (current.dashboard && current.dashboard !== shown) show(current.dashboard);
      } catch {
        // The dashboard on screen keeps running until the app is back.
        await nap(700);
      }
    }
  }
  follow();
})();

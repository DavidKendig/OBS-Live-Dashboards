// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
// The countdown for be right back screens. In the app and its OBS source the BRB tab
// controls it. A page opened on its own, such as an OBS local file, counts down 10 minutes.
const BreakTimer = (() => {
  'use strict';
  const minute = 60000;
  const pad = value => String(value).padStart(2, '0');
  // `ends` is the time the break is over, or 0 without a timer.
  function view(ends) {
    const left = Math.ceil((ends - Date.now()) / 1000);
    // Forget a finished break after a while, so the next one does not open with it.
    if (left <= -600) return {state:'idle', time:''};
    if (left <= 0) return {state:'done', time:'00:00'};
    return {state:'running', time:pad(Math.floor(left / 60)) + ':' + pad(left % 60)};
  }
  // Calls draw({state, time}) on every change. The states are idle, running and done.
  function watch(draw) {
    let ends = null, shown = '';
    function tick() {
      if (ends === null) return;
      const next = view(ends), text = JSON.stringify(next);
      if (text === shown) return;
      shown = text;
      draw(next);
    }
    if (window.parent === window) ends = Date.now() + 10 * minute;
    else {
      window.addEventListener('message', event => {
        if (event.source !== window.parent || event.origin !== location.origin || event.data?.type !== 'break') return;
        ends = event.data.ends;
        tick();
      });
      window.parent.postMessage('break?', location.origin);
    }
    tick();
    setInterval(tick, 200);
    document.addEventListener('visibilitychange', tick);
  }
  return {view, watch};
})();

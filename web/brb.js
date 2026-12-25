// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
'use strict';
// BRB tab. Pick a be right back screen and run its timer.
(() => {
  const frame = el('brbFrame'), stage = el('brbStage'), picker = el('brbScreens'), custom = el('customTime');
  const quick = [...document.querySelectorAll('[data-minutes]')];
  let screens = [], pages, feedUrl, ends = 0, seconds = 0, sending = 0, sentAt = 0;

  new ResizeObserver(() => {
    frame.style.transform = 'scale(' + stage.clientWidth / 1920 + ')';
  }).observe(stage);

  function preview() {
    // Release the page while another tab is open.
    if (!screens.length || el('brb').hidden) {
      if (frame.src) frame.src = 'about:blank';
      return;
    }
    frame.src = pages + encodeURIComponent(picker.value);
  }
  const tell = () => frame.contentWindow.postMessage({type:'break', ends}, location.origin);
  window.addEventListener('message', event => {
    if (event.source === frame.contentWindow && event.data === 'break?') tell();
  });

  function update() {
    const {state, time} = BreakTimer.view(ends);
    el('brbStatus').textContent = state === 'idle' ? 'No timer running' : state === 'done' ? 'Time is up' :
      time + ' left, back at ' + new Date(ends).toLocaleTimeString([], {hour:'numeric', minute:'2-digit'});
    el('brbStatus').className = 'status ' + {idle:'', running:'on', done:'pending'}[state];
    el('stopBreak').disabled = state === 'idle';
    for (const button of quick)
      button.setAttribute('aria-pressed', state === 'running' && seconds === button.dataset.minutes * 60);
  }
  // The app keeps the screen and the timer. OBS and this tab both follow it.
  async function change(data) {
    ++sending;
    let failed = false;
    try { await send({action:'brb', ...data}); }
    catch { failed = true; }
    --sending;
    sentAt = performance.now();
    el('brbWarning').hidden = !failed;
    if (failed) el('brbWarning').textContent = 'Could not update the BRB screen. Try again.';
    await poll();
  }
  window.addEventListener('state', ({detail:{asked, state}}) => {
    if (sending || asked < sentAt) return;
    if (ends !== state.brb.ends) {
      ends = state.brb.ends;
      tell();
    }
    seconds = state.brb.seconds;
    update();
    const index = screens.indexOf(state.brb.screen);
    if (index < 0 || index === picker.selectedIndex) return;
    picker.selectedIndex = index;
    preview();
  });

  for (const button of quick) button.onclick = () => change({seconds:button.dataset.minutes * 60});
  el('stopBreak').onclick = () => change({seconds:0});
  custom.oninput = () => custom.setCustomValidity('');
  el('customForm').onsubmit = event => {
    event.preventDefault();
    const match = /^(\d{1,3})(?::([0-5]\d))?$/.exec(custom.value.trim());
    const total = match ? match[1] * 60 + Number(match[2] || 0) : 0;
    if (total < 1 || total > 180 * 60) {
      custom.setCustomValidity('Enter minutes, such as 12 or 7:30, up to 180.');
      custom.reportValidity();
      return;
    }
    change({seconds:total});
  };
  picker.onchange = () => { preview(); change({file:picker.value}); };
  el('copyBrb').onclick = () => copy(el('copyBrb'), feedUrl);
  el('brbInfo').onclick = () => el('brbHelp').showModal();
  window.addEventListener('tabchange', preview);
  setInterval(update, 250);

  // BRBSpaceStation.html is listed as Space Station.
  const title = file => file.replace(/^BRB|[.]html$/g, '').replace(/([a-z])(?=[A-Z0-9])/g, '$1 ').replace(/[_-]/g, ' ').trim() || file;
  async function find() {
    let state;
    try {
      const responses = await Promise.all([fetch('dashboards'), fetch('state')]);
      if (responses.some(res => !res.ok)) throw new Error();
      const [list, current] = await Promise.all(responses.map(res => res.json()));
      state = current;
      screens = list.filter(page => page.brb).map(page => page.file).sort((a, b) => title(a).localeCompare(title(b)));
    } catch {
      el('brbWarning').textContent = 'Could not load the BRB screens. Reopen the app to try again.';
      el('brbWarning').hidden = false;
      return;
    }
    if (!screens.length) {
      picker.options[0].text = 'No BRB screens found';
      return;
    }
    pages = state.url.replace(/obs$/, 'dashboards/');
    feedUrl = state.brbUrl;
    picker.replaceChildren(...screens.map(file => new Option(title(file), file)));
    const saved = screens.indexOf(state.brb.screen);
    picker.selectedIndex = Math.max(0, saved);
    for (const control of [picker, el('copyBrb'), custom, el('startCustom'), ...quick]) control.disabled = false;
    preview();
    if (saved < 0) change({file:picker.value});
  }
  update();
  find();
})();

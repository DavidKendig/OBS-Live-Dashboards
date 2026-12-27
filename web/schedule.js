// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
'use strict';
// Pre/Post Stream tab. Pick a dashboard, preview each phase and save the shared schedule.
(() => {
  const names = {
    PathOfExile2LivestreamDashboard: 'Path of Exile 2', GW2LivestreamDashboard: 'Guild Wars 2',
    HitmanLivestreamDashboard: 'HITMAN', CrimsonSkiesLivestreamDashboard: 'Crimson Skies',
    TwitchRochesterDashboard: 'Twitch Rochester Skyline', TravellerLivestreamDashboard: 'Traveller'
  };
  // A dashboard added to the folder later gets a readable name from its file.
  const title = file => {
    const name = file.replace(/[.]html$/, '');
    return names[name] || name.replace(/Livestream|Dashboard/g, '').replace(/([a-z])(?=[A-Z0-9])/g, '$1 ').trim() || name;
  };
  const minute = 60000;
  const eastern = options => new Intl.DateTimeFormat('en-US', {timeZone:'America/New_York', ...options});
  const dayText = eastern({weekday:'short', month:'short', day:'numeric'});
  const timeText = eastern({hour:'numeric', minute:'2-digit'});
  const when = ms => dayText.format(ms) + ', ' + timeText.format(ms);

  const frame = el('dashboardFrame'), stage = el('dashboardStage'), picker = el('dashboards');
  const start = el('startAt'), next = el('nextAt'), length = el('length');
  const phases = [...document.querySelectorAll('[data-phase]')];
  let dashboards = [], phase = 'countdown', stored = null, seen = '', initial = '', saving = false, failure = '';
  let feedUrl, picking = 0, pickedAt = 0;

  new ResizeObserver(() => {
    frame.style.transform = 'scale(' + stage.clientWidth / 1920 + ')';
  }).observe(stage);

  const selected = () => dashboards[picker.selectedIndex];
  const pageUrl = () => url.replace(/obs$/, 'dashboards/') + encodeURIComponent(selected().file);
  function preview() {
    const page = selected();
    // Release the animated page while the camera tab is open.
    if (!page || !url || el('prepost').hidden) {
      if (frame.src) frame.src = 'about:blank';
      return;
    }
    el('phases').hidden = !page.scheduled;
    el('independent').hidden = page.scheduled;
    for (const button of phases) button.setAttribute('aria-pressed', button.dataset.phase === phase);
    frame.src = pageUrl() + '?preview=' + phase;
    el('copyDashboard').disabled = false;
  }

  function lengthLabel(total) {
    const hours = Math.floor(total / 60), rest = total % 60;
    return [hours && hours + (hours === 1 ? ' hour' : ' hours'), rest && rest + ' min'].filter(Boolean).join(' ');
  }
  for (let total = 15; total <= 720; total += 15) length.add(new Option(lengthLabel(total), total));

  // The form uses 2026-12-24T19:45. The file keeps the friendlier 2026-12-24 7:45 PM.
  function toFile(value) {
    if (!value) return '';
    const [date, time] = value.split('T'), [hour, minutes] = time.split(':');
    return date + ' ' + (hour % 12 || 12) + ':' + minutes + (hour < 12 ? ' AM' : ' PM');
  }
  const toInput = (day, minutes) => new Date(day + minutes * minute).toISOString().slice(0, 16);
  const values = () => ({Start:toFile(start.value), Next:toFile(next.value), LiveMinutes:Number(length.value)});

  function check() {
    if (start.validity.badInput || !start.value) throw new Error('Choose a date and time for the current stream.');
    if (next.validity.badInput) throw new Error('Finish the date and time for the next stream, or clear it.');
    if (next.value && next.value <= start.value) throw new Error('The next stream must be later than the current stream.');
    let plan;
    try { plan = StreamSchedule.makePlan(values(), Date.now()); }
    catch { throw new Error('That time is skipped when the clocks change. Choose another time.'); }
    if (plan.second !== null && plan.second < plan.first + plan.duration)
      throw new Error('The next stream starts before the current one ends. Shorten the stream or move the next one.');
    return plan;
  }
  function update() {
    let plan, problem = '';
    try { plan = check(); } catch (error) { problem = error.message; }
    el('phasesList').hidden = !plan;
    if (plan) {
      const {first, second, duration} = plan, end = first + duration;
      el('preText').textContent = 'until ' + when(first);
      el('liveText').textContent = 'until ' + (dayText.format(end) === dayText.format(first) ? timeText.format(end) : when(end));
      el('postText').textContent = second ? 'counts down to ' + when(second) : 'next stream to be announced';
      const now = Date.now();
      const state = now < first ? 'countdown' : now < end ? 'live' : 'after';
      for (const row of document.querySelectorAll('[data-state]')) row.classList.toggle('now', row.dataset.state === state);
    }
    el('scheduleError').hidden = !(failure || problem);
    el('scheduleError').textContent = failure || problem;
    const dirty = JSON.stringify(values()) !== stored;
    el('saveSchedule').disabled = saving || !plan || !dirty;
    el('saveSchedule').textContent = saving ? 'Saving…' : dirty || !plan ? 'Save schedule' : 'Schedule saved';
  }

  function fill(settings) {
    try {
      stored = null;
      const now = Date.now(), first = StreamSchedule.parseTime(settings.Start);
      const day = first.day ?? StreamSchedule.easternDay(now);
      start.value = toInput(day, first.minutes);
      const second = settings.Next.trim() ? StreamSchedule.parseTime(settings.Next) : null;
      next.value = second ? toInput(second.day ?? day + 24 * 60 * minute, second.minutes) : '';
      // Keep a length typed into the file by hand, such as 20 minutes.
      if (![...length.options].some(option => Number(option.value) === settings.LiveMinutes))
        length.add(new Option(lengthLabel(settings.LiveMinutes), settings.LiveMinutes), 0);
      length.value = settings.LiveMinutes;
      // A time without a date moves with the calendar. Saving pins the dates shown.
      if (first.day !== null && (!second || second.day !== null)) stored = JSON.stringify(values());
    } catch (error) {
      console.error(error);
      if (!length.value) length.value = 180;
    }
    update();
  }
  // Follow changes made by an AI assistant or in a text editor. Keep unsaved edits.
  async function load() {
    if (saving) return;
    const shown = JSON.stringify(values());
    let settings;
    try { settings = await StreamSchedule.readSettings(); }
    catch (error) { if (!seen) fill({}); return; }
    const text = JSON.stringify(settings);
    if (saving || text === seen || shown !== JSON.stringify(values())) return;
    const edited = seen && shown !== (stored ?? initial);
    seen = text;
    if (edited) { stored = null; return; }
    failure = '';
    fill(settings);
    initial = JSON.stringify(values());
  }
  el('scheduleForm').onsubmit = async event => {
    event.preventDefault();
    if (el('saveSchedule').disabled) return;
    const data = values();
    saving = true;
    failure = '';
    update();
    try {
      await send(data, 'schedule');
      stored = JSON.stringify(data);
      preview();
    } catch {
      failure = 'Could not save the schedule. Check write access to StreamSchedule.txt and try again.';
    }
    saving = false;
    update();
  };
  for (const input of [start, next, length]) input.oninput = () => { failure = ''; update(); };
  setInterval(update, 15000);
  setInterval(load, 2000);

  for (const button of phases) button.onclick = () => { phase = button.dataset.phase; preview(); };
  // OBS follows the picked dashboard. Both use the choice stored by the app.
  async function pick() {
    preview();
    ++picking;
    let failed = false;
    try { await send({action:'dashboard', file:selected().file}); }
    catch { failed = true; }
    --picking;
    pickedAt = performance.now();
    el('dashboardWarning').hidden = !failed;
    if (failed) el('dashboardWarning').textContent = 'Could not switch the dashboard in OBS. Pick it again.';
  }
  picker.onchange = pick;
  // An AI assistant can pick one too. Ignore answers from before the latest pick here.
  window.addEventListener('state', ({detail:{asked, state}}) => {
    const index = dashboards.findIndex(page => page.file === state.dashboard);
    if (picking || asked < pickedAt || index < 0 || index === picker.selectedIndex) return;
    picker.selectedIndex = index;
    preview();
  });
  el('copyDashboard').onclick = () => copy(el('copyDashboard'), feedUrl);
  el('dashboardInfo').onclick = () => el('dashboardHelp').showModal();
  window.addEventListener('tabchange', preview);

  async function find() {
    let chosen;
    try {
      const responses = await Promise.all([fetch('dashboards'), fetch('state')]);
      if (responses.some(res => !res.ok)) throw new Error();
      const [list, state] = await Promise.all(responses.map(res => res.json()));
      url = state.url;
      feedUrl = state.dashboardUrl;
      chosen = state.dashboard;
      const order = Object.keys(names), rank = file => (order.indexOf(file.replace(/[.]html$/, '')) + 1) || 99;
      dashboards = list.filter(page => !page.brb).sort((a, b) => rank(a.file) - rank(b.file) || a.file.localeCompare(b.file));
    } catch {
      el('dashboardWarning').textContent = 'Could not load the dashboards. Reopen the app to try again.';
      el('dashboardWarning').hidden = false;
      return;
    }
    if (!dashboards.length) {
      picker.options[0].text = 'No dashboards found';
      return;
    }
    picker.replaceChildren(...dashboards.map(page => new Option(title(page.file), page.file)));
    const saved = dashboards.findIndex(page => page.file === chosen);
    picker.selectedIndex = Math.max(0, saved);
    picker.disabled = false;
    if (saved < 0) pick(); else preview();
  }
  load();
  find();
})();

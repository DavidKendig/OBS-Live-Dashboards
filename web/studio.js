// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
'use strict';
const el = id => document.getElementById(id);
const modes = [...document.querySelectorAll('[data-mode]')];
const sliders = ['zoom','x','y','edge'];
const toggles = ['mirror','lightning','head'];
const defaults = {zoom:100,x:0,y:0,edge:10,weather:'auto',mirror:false,lightning:true,head:true};
let initialized = false, running = false, changing = false;
let weather = 'auto', listKey = '', url, message = '', shownScene = '', edits = 0;
const copyTimers = new Map();

function status(id, text, state = '') {
  el(id).className = 'status ' + state;
  el(id).querySelector('span').textContent = text;
}
function warn(text) {
  el('warning').hidden = !text;
  el('warning').textContent = text;
}

function source(id, connected) {
  if (connected) status(id,'Source connected','on');
  else status(id,'Waiting for source');
}

function show(state) {
  if (!initialized) {
    initialized = true;
    url = state.url;
    el('stage').dataset.pages = url.replace(/obs$/, 'dashboards/');
    for (const [id, text] of Object.entries(setupText(state.program)))
      el(id).onclick = () => copy(el(id), text);
    el('copyBtn').disabled = false;
  }
  const signature = JSON.stringify([state.cameras, state.scanning]);
  if (signature !== listKey) {
    listKey = signature;
    const names = state.cameras.length ? state.cameras : [state.scanning ? 'Finding cameras…' : 'No cameras found'];
    el('cameras').replaceChildren(...names.map((name,i) => new Option(name,i)));
    el('cameras').selectedIndex = state.selected;
  }
  running = state.active;
  el('toggle').classList.toggle('stop', running);
  el('toggle').querySelector('span').textContent = running ? 'Stop camera' : 'Start camera';
  el('toggle').disabled = changing || state.scanning || !state.cameras.length;
  el('cameras').disabled = changing || running || state.scanning || !state.cameras.length;
  el('scan').disabled = changing || running || state.scanning;
  el('cameras').title = running ? 'Stop the camera to change devices' : 'Choose your camera';
  if (state.ready) status('status','Camera on','on');
  else if (running) status('status','Starting…','pending');
  else status('status','Camera off');
  source('connection', state.connected);
  source('dashboardConnection', state.dashboardConnected);
  source('brbConnection', state.brb.connected);
  const fps = state.ready && state.fps ? state.fps.toFixed(1) : '30';
  el('format').innerHTML = '1920 × 1080 <b>·</b> ' + fps + ' fps';
  el('engine').textContent = state.ready ?
    'Background removal  ·  ' + state.backend : 'Video only  ·  Manage audio in OBS';
  warn(message || state.error || state.notice);
}
async function poll() {
  const before = edits, asked = performance.now();
  try {
    const res = await fetch('state', {cache:'no-store',signal:AbortSignal.timeout(2000)});
    if (!res.ok) throw new Error();
    const state = await res.json();
    show(state);
    window.dispatchEvent(new CustomEvent('state', {detail:{asked, state}}));
    // An AI assistant can adjust the picture too. Never replace edits in progress.
    const scene = JSON.stringify(state.scene);
    if (before === edits && !saving && scene !== shownScene) {
      shownScene = scene;
      load(state.scene);
    }
  } catch {
    status('status','Disconnected','pending');
    warn('Unable to reach OBS Live Dashboard. Reopen the app to reconnect.');
  }
}
async function send(data, endpoint = 'control') {
  const res = await fetch(endpoint, {
    method:'POST', headers:{'Content-Type':'application/json'},
    body:JSON.stringify(data), signal:AbortSignal.timeout(2500)
  });
  if (!res.ok) throw new Error();
}
async function command(action) {
  changing = true;
  el('toggle').disabled = true;
  try {
    await send({action,camera:el('cameras').selectedIndex});
    message = '';
  } catch {
    message = 'Camera command failed. Refresh the device list and try again.';
  }
  changing = false;
  await poll();
}
function labels() {
  for (const key of sliders) {
    const control = el(key), value = control.valueAsNumber;
    const pos = (value - Number(control.min))/(Number(control.max) - Number(control.min));
    control.style.setProperty('--progress', pos*100 + '%');
    const directions = {x:['left','right'], y:['down','up']}[key];
    el(key+'Value').textContent = !directions ? value + '%' :
      value ? Math.abs(value) + '% ' + directions[Number(value > 0)] : 'Center';
  }
  for (const button of modes) button.setAttribute('aria-pressed',button.dataset.mode === weather);
  el('lightning').disabled = weather === 'off';
  const background = el('background').value;
  for (const item of document.querySelectorAll('[data-for]')) item.hidden = item.dataset.for !== background;
  el('backgroundNote').hidden = background === 'poe2';
  el('backgroundNote').textContent = background === 'none' ?
    'OBS receives only you, over any other source.' :
    'Plays behind you without the countdown.';
}
function load(scene) {
  for (const key of sliders) el(key).value = scene[key];
  for (const key of toggles) el(key).checked = scene[key];
  weather = scene.weather;
  el('background').value = scene.background;
  labels();
}
let pending, saving = false;
async function save() {
  ++edits;
  shownScene = '';
  labels();
  pending = {weather, background:el('background').value};
  for (const key of sliders) pending[key] = el(key).valueAsNumber;
  for (const key of toggles) pending[key] = el(key).checked;
  if (saving) return;
  saving = true;
  while (pending) {
    const scene = pending;
    pending = null;
    try {
      await send({action:'scene',scene});
      message = '';
    } catch {
      message = 'Could not save the adjustments. Check write access to the app folder.';
    }
  }
  saving = false;
}

el('toggle').onclick = () => command(running ? 'stop' : 'start');
el('scan').onclick = () => command('refresh');
for (const key of [...sliders,...toggles,'background']) el(key).oninput = save;
for (const button of modes) button.onclick = () => { weather = button.dataset.mode; save(); };
// Resetting the picture keeps the chosen dashboard.
el('resetBtn').onclick = () => { load({...defaults, background:el('background').value}); save(); };
el('info').onclick = () => el('instructions').showModal();
for (const button of document.querySelectorAll('[data-close]'))
  button.onclick = () => button.closest('dialog').close();
el('expandBtn').onclick = () => el('screen').classList.add('large');
el('collapse').onclick = () => el('screen').classList.remove('large');
el('stage').ondblclick = () => el('screen').classList.toggle('large');
window.addEventListener('keydown', event => {
  if (event.key === 'Escape') el('screen').classList.remove('large');
});
async function copy(button, text) {
  const span = button.querySelector('span');
  button.dataset.label ??= span.textContent;
  try {
    await navigator.clipboard.writeText(text);
    span.textContent = 'Copied';
  } catch {
    span.textContent = 'Copy failed';
  }
  clearTimeout(copyTimers.get(button));
  copyTimers.set(button, setTimeout(() => span.textContent = button.dataset.label,2000));
}
el('copyBtn').onclick = () => copy(el('copyBtn'), url);
function setupText(program) {
  return {
    copyClaude: 'claude mcp add --scope user obs-live-dashboard -- "' + program + '" --mcp',
    copyConfig: JSON.stringify({mcpServers:{'obs-live-dashboard':{command:program, args:['--mcp']}}}, null, 2)
  };
}
el('assistantBtn').onclick = () => el('assistant').showModal();

const tabs = [...document.querySelectorAll('[role=tab]')];
function openTab(tab) {
  for (const item of tabs) {
    const selected = item === tab;
    item.setAttribute('aria-selected', selected);
    item.tabIndex = selected ? 0 : -1;
    el(item.getAttribute('aria-controls')).hidden = !selected;
  }
  const camera = tab.id === 'tab-livestream';
  el('toggle').hidden = !camera;
  el('engine').hidden = !camera;
  window.dispatchEvent(new Event('tabchange'));
}
for (const tab of tabs) {
  tab.onclick = () => openTab(tab);
  tab.onkeydown = event => {
    if (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight') return;
    const other = tabs.at((tabs.indexOf(tab) + (event.key === 'ArrowLeft' ? -1 : 1)) % tabs.length);
    openTab(other);
    other.focus();
  };
}
el('engine').hidden = true;
labels();
poll();
setInterval(poll,700);

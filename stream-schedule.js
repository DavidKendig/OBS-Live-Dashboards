// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
// Shared by the livestream pages and the OBS Live Dashboard app.
// Pages read the schedule on load. In OBS they also pick up later changes.
const StreamSchedule = (() => {
  'use strict';

  const file = 'StreamSchedule.txt';
  const dayMs = 86400000;
  // The post-stream message stays up for the rest of the day and at least this long.
  const wrapUpMs = 6 * 3600000;
  // The app's preview adds ?preview=countdown, live or after.
  const preview = new URLSearchParams(location.search).get('preview');
  const eastern = options => new Intl.DateTimeFormat('en-US', {
    timeZone: 'America/New_York', ...options
  });
  const clock = eastern({
    year: 'numeric', month: 'numeric', day: 'numeric',
    hour: 'numeric', minute: 'numeric', hourCycle: 'h23'
  });
  const dateLabel = eastern({ weekday: 'long', month: 'long', day: 'numeric' });
  const timeLabel = eastern({ hour: 'numeric', minute: '2-digit' });
  const shortDate = eastern({ weekday: 'short', month: 'short', day: 'numeric' });
  const pad = value => String(value).padStart(2, '0');

  async function readSettings() {
    if (location.protocol === 'file:') {
      // Direct desktop browser previews block fetch(file:). The three quoted
      // settings are also valid classic-script assignments in a trusted folder.
      return new Promise((resolve, reject) => {
        const source = document.createElement('script');
        source.src = file;
        source.onload = () => resolve({
          Start: window.Start, Next: window.Next, LiveMinutes: window.LiveMinutes
        });
        source.onerror = () => reject(new Error('Cannot open ' + file));
        document.head.append(source);
      });
    }
    // OBS local Browser Sources and web hosts serve sibling files over HTTP.
    const response = await fetch(file, { cache: 'no-store' });
    if (!response.ok) throw new Error(file + ' returned ' + response.status);
    const settings = {};
    for (const line of (await response.text()).split(/\r?\n/)) {
      const text = line.trim();
      if (!text || text.startsWith('//')) continue;
      const match = /^(Start|Next|LiveMinutes)\s*=\s*(?:"([^"]*)"|(\d+))\s*;?$/.exec(text);
      if (!match) throw new Error('Check the settings in ' + file);
      settings[match[1]] = match[2] ?? Number(match[3]);
    }
    return settings;
  }

  // Use UTC arithmetic on calendar fields, then resolve the Eastern offset
  // on the target date. Tomorrow can be 23 or 25 real hours away.
  function easternWall(ms) {
    const fields = {};
    for (const p of clock.formatToParts(ms)) {
      if (p.type !== 'literal') fields[p.type] = Number(p.value);
    }
    return Date.UTC(fields.year, fields.month - 1, fields.day, fields.hour, fields.minute);
  }
  const easternDay = ms => Math.floor(easternWall(ms) / dayMs) * dayMs;

  function instant(day, minutes, daily = false) {
    const wall = day + minutes * 60000;
    const first = wall + (wall - easternWall(wall));
    const actual = easternWall(first);
    if (actual === wall) return first;
    const second = first + (wall - actual);
    if (easternWall(second) === wall) return second;
    // On the spring-forward gap, advance a recurring time by one hour.
    if (daily) return first;
    throw new Error('This time does not exist in Eastern time');
  }

  function parseTime(text) {
    if (typeof text !== 'string') throw new Error('Use quoted times in ' + file);
    const parts = /^(?:(\d{4})-(\d{1,2})-(\d{1,2})\s+)?(\d{1,2})(?::(\d{2}))?\s*(am|pm)?$/i.exec(text.trim());
    if (!parts) throw new Error('Expected YYYY-MM-DD h:mm AM/PM or HH:mm');
    const [, year, month, date, hours, minutes = '0', period] = parts;
    let hour = Number(hours);
    if (+minutes > 59 || (period ? hour < 1 || hour > 12 : hour > 23)) {
      throw new Error('Invalid time in ' + file);
    }
    if (period) hour = hour % 12 + (period.toLowerCase() === 'pm' ? 12 : 0);
    let day = null;
    if (year) {
      day = Date.UTC(+year, +month - 1, +date);
      const check = new Date(day);
      if (check.getUTCFullYear() !== +year || check.getUTCMonth() !== +month - 1 || check.getUTCDate() !== +date) {
        throw new Error('Invalid date in ' + file);
      }
    }
    return { day, minutes: hour * 60 + Number(minutes) };
  }

  function makePlan({ Start, Next, LiveMinutes }, now) {
    if (typeof Next !== 'string' || !Number.isInteger(LiveMinutes) || LiveMinutes < 1 || LiveMinutes > 1440) {
      throw new Error('Check Next and LiveMinutes in ' + file);
    }
    const duration = LiveMinutes * 60000;
    const start = parseTime(Start);
    const next = Next.trim() ? parseTime(Next) : null;
    if (start.day === null && !next) {
      return { daily: start.minutes, duration };
    }
    const day = start.day ?? easternDay(now);
    const first = instant(day, start.minutes);
    const second = next && instant(next.day ?? day + dayMs, next.minutes);
    if (second !== null && second <= first) throw new Error('Next must be later than Start');
    return { first, second, duration };
  }

  function current(plan, now, day) {
    if (!plan) return { state: 'unavailable' };
    const { duration, daily } = plan;
    let { first, second } = plan;
    if (daily !== undefined) {
      if (plan.day !== day) {
        plan.day = day;
        plan.yesterday = instant(day - dayMs, daily, true);
        plan.today = instant(day, daily, true);
        plan.tomorrow = instant(day + dayMs, daily, true);
      }
      if (now < plan.today) {
        const ended = plan.yesterday + duration;
        if (now < ended) return { state: 'live', target: plan.yesterday };
        // Yesterday's stream ran past midnight.
        if (easternDay(ended) === day && now < ended + wrapUpMs) return { state: 'after', target: plan.today };
      }
      first = plan.today;
      second = plan.tomorrow;
    }
    if (now < first) return { state: 'countdown', target: first, projected: plan.second };
    if (second != null && now >= second) {
      return now < second + duration ? { state: 'live', target: second } : { state: 'ended' };
    }
    if (now < first + duration) return { state: 'live', target: first, projected: plan.second };
    if (second == null) return { state: 'ended' };
    const ended = first + duration;
    const state = now < ended + wrapUpMs || day === easternDay(ended) ? 'after' : 'countdown';
    return { state, target: second };
  }

  // Show one phase of the real schedule, whatever time it is now.
  function previewTime(plan, now) {
    const first = plan.first ?? instant(easternDay(now), plan.daily, true);
    if (preview === 'live') return first;
    if (preview === 'after') return first + plan.duration + now % 600000;
    return now < first ? now : first - 600000 + now % 600000;
  }

  function describe({ state, target, projected }) {
    const date = target == null ? '' : dateLabel.format(target);
    const time = target == null ? '' : timeLabel.format(target) + ' Eastern';
    const upcoming = projected == null ? '' :
      'Next broadcast · ' + shortDate.format(projected) + ' · ' + timeLabel.format(projected) + ' ET';
    return { state, target, date, time, upcoming, finished: state === 'ended' || state === 'unavailable' };
  }

  async function watch(render, sceneMinutes = 0) {
    let plan, loaded;
    async function load() {
      const settings = await readSettings();
      const key = JSON.stringify(settings);
      if (key === loaded) return false;
      plan = makePlan(settings, Date.now());
      loaded = key;
      return true;
    }
    try {
      if (sceneMinutes > 0) plan = { first: Date.now() + sceneMinutes * 60000, duration: Infinity };
      else await load();
    } catch (error) {
      console.error('Stream schedule unavailable.', error);
    }
    let timer, display;
    function tick() {
      clearTimeout(timer);
      const now = preview && plan ? previewTime(plan, Date.now()) : Date.now();
      const day = easternDay(now);
      const slot = current(plan, now, day);
      const { target, state } = slot;
      const changed = !display || display.state !== state || display.target !== target;
      if (changed) {
        document.body.dataset.state = state;
        document.body.dataset.target = target == null ? '' : new Date(target).toISOString();
        display = describe(slot);
      }
      const left = target == null ? 0 : Math.max(0, Math.ceil((target - now) / 1000));
      render({
        ...display, changed, day,
        days: Math.floor(left / 86400), hours: Math.floor(left / 3600) % 24,
        minutes: Math.floor(left / 60) % 60, seconds: left % 60
      });
      if (display.finished) return;
      const phase = ((now - target) % 1000 + 1000) % 1000;
      timer = setTimeout(tick, 1000 - phase);
    }
    tick();
    document.addEventListener('visibilitychange', tick);
    window.addEventListener('pageshow', tick);
    // Follow edits when served by the app or as an OBS local file. Keep the last
    // good schedule if the app closes or the file is being edited.
    if (!(sceneMinutes > 0) && ['127.0.0.1', 'absolute'].includes(location.hostname)) {
      setInterval(async () => {
        if (document.hidden) return;
        try {
          if (!await load()) return;
        } catch { return; }
        display = null;
        tick();
      }, 3000);
    }
  }

  // Update only changed digits. HITMAN animates those with its existing flip.
  function digits(view, flip = false) {
    for (const name of ['days', 'hours', 'minutes', 'seconds']) {
      const el = document.getElementById(name);
      const text = pad(view[name]);
      if (el.textContent === text) continue;
      el.textContent = text;
      if (flip) {
        el.classList.remove('flip');
        void el.offsetWidth;
        el.classList.add('flip');
      }
    }
  }

  // Guild Wars 2 and Game Night use the same countdown and live indicator.
  function standard(title, color) {
    watch(view => {
      const live = view.state === 'live';
      if (view.changed) {
        const caption = document.querySelector('[data-schedule]');
        caption.textContent = view.finished ? 'Next stream to be announced' : view.date + ' · ' + view.time;
        const upcoming = document.querySelector('.stream-info');
        upcoming.textContent = view.upcoming;
        upcoming.hidden = !view.upcoming;
        document.querySelector('.countdown-title').textContent = {
          countdown: title, after: 'Next broadcast', live: 'Now livestreaming',
          ended: 'Stream ended', unavailable: 'Schedule pending'
        }[view.state];
        document.getElementById('countdown').classList.toggle('hidden', live || view.finished);
        document.getElementById('live-indicator').classList.toggle('active',
          live || view.state === 'after' || view.state === 'ended');
        document.querySelector('.live-dot').style.display = live ? 'block' : 'none';
        const label = document.querySelector('.live-text');
        label.textContent = live ? 'Let the Fun Begin!' : 'Thanks for Watching!';
        label.style.color = live ? '#ff4444' : color;
      }
      if (!live && !view.finished) digits(view);
    });
  }
  return {
    watch, digits, standard, preview: Boolean(preview),
    // The app's schedule form uses the same reader and rules as the pages.
    readSettings, parseTime, makePlan, easternDay,
    current: (plan, now) => current(plan, now, easternDay(now))
  };
})();

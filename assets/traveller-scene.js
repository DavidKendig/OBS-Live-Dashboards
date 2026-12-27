// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
// Both scenes share one time base. A hidden preview costs no animation frames.
function runScene(draw) {
  const canvas = document.querySelector('.art canvas');
  const ctx = canvas.getContext('2d');
  if (!ctx) return;
  const reduce = matchMedia('(prefers-reduced-motion: reduce)');
  let id, last, next, time = 0, visible = true;
  function animate(now) {
    if (now >= next - 1) {
      time += Math.min(.1, Math.max(0, now-last)/1000);
      last = now;
      next = Math.max(now + 1000/60, next + 1000/30);
      ctx.clearRect(0,0,canvas.width,canvas.height);
      draw(ctx,time);
    }
    id = requestAnimationFrame(animate);
  }
  function sync() {
    cancelAnimationFrame(id);
    if (reduce.matches) {
      ctx.clearRect(0,0,canvas.width,canvas.height);
      draw(ctx,0);
    } else if (visible && !document.hidden) {
      last = next = performance.now();
      id = requestAnimationFrame(animate);
    }
  }
  new IntersectionObserver(([entry]) => {
    visible = entry.isIntersecting;
    sync();
  }).observe(canvas);
  reduce.addEventListener('change',sync);
  document.addEventListener('visibilitychange',sync);
  sync();
}

// Standalone audition mode uses the same scene code and never changes the app's selections.
(() => {
  const params = new URLSearchParams(location.search);
  if (!params.has('showcase')) return;
  const page = 'TravellerLivestreamDashboard.html?showcase&';
  const tabs = [
    ['Pre-show',page+'preview=countdown'], ['On air',page+'preview=live'],
    ['Post-show',page+'preview=after'], ['Camera',page+'backdrop'], ['Space bar','BRBSpaceBar.html?showcase']
  ];
  const index = document.body.classList.contains('lounge') ? 4 : params.has('backdrop') ? 3 :
    ({live:1,after:2}[params.get('preview')] || 0);
  document.body.classList.add('showcase');
  const nav = document.createElement('nav');
  nav.className = 'views';
  nav.setAttribute('aria-label','Scene previews');
  for (const [i,[label,path]] of tabs.entries()) {
    const link = document.createElement('a');
    link.href = path;
    link.textContent = label;
    link.title = 'Press ' + (i+1);
    if (i===index) link.setAttribute('aria-current','page');
    nav.append(link);
  }
  document.body.append(nav);
  document.addEventListener('keydown',event => {
    if (event.ctrlKey || event.altKey || event.metaKey) return;
    const i = event.key === 'ArrowRight' ? (index+1)%tabs.length :
              event.key === 'ArrowLeft' ? (index+tabs.length-1)%tabs.length : Number(event.key)-1;
    if (tabs[i]) location.href = tabs[i][1];
  });
})();

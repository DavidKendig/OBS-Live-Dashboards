// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
// Coordinates are native to space-bar-stage.webp. The page owns the animation clock.
window.SpaceBar = (() => {
  const {sin, cos, PI} = Math;
  const circle = 2 * PI;
  const clamp = x => Math.min(1, Math.max(0, x));
  const ramp = x => {
    x = clamp(x);
    return x * x * (3 - 2 * x);
  };
  const beat = (t, start, end, edge) => ramp((t - start) / edge) * ramp((end - t) / edge);

  // Draw the soft light falloff once per color, including the narrow hot core.
  function bulb(color) {
    const tile = document.createElement('canvas');
    tile.width = tile.height = 96;
    const c = tile.getContext('2d');
    const g = c.createRadialGradient(48, 48, 0, 48, 48, 48);
    for (const [stop, alpha] of [[0,'ff'], [.08,'dd'], [.3,'71'], [.6,'23'], [1,'00']])
      g.addColorStop(stop, color + alpha);
    c.fillStyle = g;
    c.fillRect(0, 0, 96, 96);
    return tile;
  }
  const amber = bulb('#ff993c'), red = bulb('#ff3823'), white = bulb('#fff3c2');
  const blue = bulb('#88e5ff');
  function glow(c, light, x, y, rx, ry, power) {
    if (power <= .003) return;
    c.globalAlpha = clamp(power);
    c.drawImage(light, x - rx, y - ry, rx * 2, ry * 2);
  }
  function glint(c, x, y, r, power) {
    glow(c, white, x, y, r * 1.6, 1.8, power);
    glow(c, white, x, y, 1.8, r, power);
    glow(c, white, x, y, r * .37, r * .37, power);
  }
  function disc(c, x, y, radius, color) {
    c.fillStyle = color;
    c.beginPath();
    c.arc(x, y, radius, 0, circle);
    c.fill();
  }

  const windowGlass = new Path2D(
    'M507 295 L586 193 H1361 L1421 265 V423 L1369 489 H546 L507 434 Z');
  const barTop = new Path2D('M0 0 H1672 V565 Q900 550 0 571Z');
  const hull = new Path2D('M-19 -5 L-7 -5 L-3 -9 L7 -9 L12 -5 L22 -2 L24 1 L16 4 L-10 4 L-19 2 Z');
  const panels = new Path2D('M-19 -5 L-7 -5 L-3 -9 L7 -9 L12 -5 L22 -2 L-12 -2 Z');
  const cockpit = new Path2D('M1 -8H6L10 -5H2Z');
  const stars = [[663,304],[737,225],[730,265],[829,314],[1010,255],[1186,274],[1240,240],[1128,361],[1303,428],[899,294],[814,217],[660,221]];
  function traffic(c, t, direction, size) {
    // The edge of the hull stays behind the window frame as it enters and exits.
    const u = t / 12.8;
    if (u > 1) return;
    const x = direction > 0 ? 450 + 1040 * u : 1480 - 1040 * u;
    const y = direction > 0 ? 345 - 142 * u : 217 + 119 * u;
    c.save();
    c.clip(windowGlass);
    c.translate(x, y);
    c.rotate(direction > 0 ? -.136 : -.114);
    c.scale(size * direction, size);
    glow(c, blue, -33, -1.6, 39, 4, .63 + .1 * sin(t * 29));
    c.globalAlpha = 1;
    c.fillStyle = '#0a182b';
    c.fill(hull);
    c.fillStyle = '#879eac';
    c.fill(panels);
    c.fillStyle = '#ffcc87';
    c.fill(cockpit);
    c.fillRect(5, 0, 9, .85);
    c.fillStyle = '#cdf9ff';
    c.fillRect(-21, -3, 3, 3);
    glow(c, blue, -21, -1.5, 12, 6, .92);
    glow(c, red, -6, -5, 7, 6, sin(t * 3.22) ** 16);
    c.restore();
  }


  const lamps = [570, 986, 1374];
  const shelf = [[1517,257],[1539,243],[1564,234],[1597,225],[1630,203],
                 [1514,370],[1543,364],[1571,363],[1605,346],[1632,343],
                 [1515,489],[1554,487],[1582,487],[1606,489],[1634,482]];
  function room(c,t) {
    c.save();
    c.globalCompositeOperation = 'lighter';
    glow(c, blue, 1069, 357, 148, 108, .17 + .09 * sin(t*.94));
    for (let i=0; i<stars.length; i++) {
      const [x,y] = stars[i];
      glint(c,x,y,i%3===1 ? 13 : 7,.82*Math.max(0,cos(t*1.65+i*3.7))**10);
    }
    for (let i=0; i<lamps.length; i++) {
      const x=lamps[i];
      const intensity=.27+.085*sin(t*2.7+i*3.3)+.04*cos(t*5.4-i);
      glow(c,amber,x,152,180,93,intensity);
      glow(c,white,x,147,87,19,intensity);
      glow(c,amber,x,580,73,28,intensity*.8);
    }
    for (let i=0; i<shelf.length; i++) {
      const [x,y]=shelf[i];
      const s=Math.max(0,cos(t*2.3-i*.65));
      glow(c,i%3 ? blue:amber,x,y,20,46,.36*s*s);
      if (i%3) glint(c,x-6,y-26,8,s**25*.66);
    }
    for(const dt of [0,3.9]){
      const u=((t+dt)%7.8)/7.8;
      const x=367+1260*u;
      const y=x<460 ? x-340 : x<1195 ? 113 : x<1240 ? 113-(x-1195)*.62 :
              x<1477 ? 85 : 85-(x-1477)*.577;
      const w=beat(u,0,1,.09);
      glow(c,red,x,y,87,30,.6*w);
      glint(c,x,y,12,.62*w);
    }
    c.restore();
    traffic(c,(t+3.4)%28,1,.93);
    traffic(c,(t+17.8)%28,-1,.68);
  }

  function dust(c,t) {
    for (let i=0;i<62;i++) {
      const u=(i*.821+t/(15+i%10))%1;
      const x=393+i*137%1260 + 18*cos(u*7+i);
      const y=790-u*726;
      const r=1.6+i%4;
      glow(c,white,x,y,r,r,(.18+.12*cos(i+1.6*t))*sin(PI*u));
    }
  }
  // All positions are authored in 1672x941 stage coordinates. Within each
  // transparent sheet the arm and torso occupy opposite sides of the split.
  // Socket and shoulder coincide. The hand pivots independently at the cuff.
  const cast = [
    { name:'bartender', split:764, side:-1, scale:.49, at:[952,389],
      socket:[981,393], shoulder:[511,379], wrist:[176,323,-118,237,430],
      rim:[215,87], drink:[230,164,33,77], tint:'#66eaff', delay:0, rest:13, up:-6 },
    { name:'wolf', split:850, side:1, scale:.788, at:[493,592],
      socket:[329,408], shoulder:[1128,381], wrist:[1420,306,-58,315,492],
      rim:[1620,92], drink:[1645,203,73,130], tint:'#ffb12f', delay:.3, rest:13, up:-5 },
    { name:'pilot', split:810, side:-1, scale:.727, at:[1435,579],
      socket:[950,456], shoulder:[636,505], wrist:[182,446,-116,218,373],
      rim:[160,166], drink:[147,251,45,67], tint:'#ffac41', delay:.44, rest:6, up:-9 },
    { name:'elf', split:813, side:1, scale:.63, at:[553,731],
      socket:[394,438], shoulder:[1080,438], wrist:[1420,370,-66,159,326],
      rim:[1530,141], drink:[1522,197,44,40], tint:'#da87ff', delay:.62, rest:11, up:-5 },
    { name:'scout', split:751, side:-1, scale:.704, at:[1415,728],
      socket:[1176,464], shoulder:[644,477], wrist:[326,468,-114,193,354],
      rim:[244,216], drink:[240,264,39,37], tint:'#ff6eac', delay:.75, rest:7, up:-13 },
    { name:'otter',split:810, side:1, scale:.492, at:[907,881],
      socket:[288,475], shoulder:[1017,473], wrist:[1366,371,-49,181,334],
      rim:[1488,143], drink:[1495,209,44,34], tint:'#ffb53c', delay:.85, rest:16, up:-5 }
  ];
  const deg = PI / 180;
  const cycle = 11.8;

  function loadPerson(actor) {
    const img = new Image();
    img.src = 'assets/crew-' + actor.name + '.webp';
    actor.glow = bulb(actor.tint);
    return img.decode().then(() => {
      actor.sprite = img;
      const w = img.naturalWidth, h = img.naturalHeight;
      const cut = actor.split;
      const left = [0,0,cut,h], right = [cut,0,w-cut,h];
      actor.body = actor.side>0 ? left : right;
      actor.arm = actor.side>0 ? right : left;

      // A band through the cuff lets the glass stay upright as the elbow rises.
      // The small overlap is inside the glove, hiding the joint on both poses.
      const [x,y,angle,r,len] = actor.wrist;
      const matrix = new DOMMatrix().translate(x,y).rotate(angle);
      const rectangle = (start) => {
        const box = new Path2D(), part = new Path2D();
        box.rect(start,-r,len,r*2);
        part.addPath(box, matrix);
        return part;
      };
      actor.hand = rectangle(-3);
      const sleeve = rectangle(16);
      sleeve.rect(...actor.arm);
      actor.sleeve = sleeve;
    }).catch(() => console.warn('Missing character layer',actor.name));
  }

  function paint(c,actor,crop) {
    c.drawImage(actor.sprite,...crop,...crop);
  }

  function lights(c,t,amount) {
    c.save();
    c.globalCompositeOperation='lighter';
    const shine = .48+.2*sin(t*2.9)+amount*.27;
    for(const [x,y] of [[1089,143],[1167,112],[1150,186]]) {
      glow(c,blue,x,y,36,24,shine*.75);
    }
    for(const [x,y] of [[1027,183],[1234,110],[1248,436]]) {
      glow(c,blue,x,y,73,75,shine*.82);
    }
    glint(c,1246,433,43,shine**4);
    c.restore();
  }

  function fizz(c,actor,t,amount) {
    const [x,y,w,h] = actor.drink;
    const [rx,ry] = actor.rim;
    c.save();
    c.globalCompositeOperation = 'lighter';
    glow(c,actor.glow,x,y,1.85*w,1.35*h,.16+.07*sin(4*t)+amount*.11);
    for(let j=0;j<14;j++) {
      const u=(j*.61+t/(1.1+j*.09))%1;
      const dx=w*(.82*sin(j*3.87)+.06*sin(j+u*9));
      c.globalAlpha = (.3+.5*amount)*sin(PI*u);
      disc(c,x+dx,y+h*(.5-u),1.35+j%3*.35,'#fff9d3');
    }
    const flash = Math.max(0,cos(t*2.4-1.5))**18;
    glint(c,rx-w,ry,29,flash*(.24+.76*amount));
    c.restore();
  }

  function player(c,actor,t) {
    if (!actor.sprite) return;
    const host = actor.name==='bartender';
    const phase = (t+1.2-actor.delay)%cycle;
    // The otter lowers first so the tumbler clears the stem of the pink cocktail.
    const holdEnd = actor.name === 'otter' ? 3.93 : 4.18;
    const lift = ramp((phase-1.2)/1.14) * (1-ramp((phase-holdEnd)/1.65));
    const cheers = Math.sin(PI*ramp((phase-2.24)/.53));
    const offset=t+actor.delay*5.1;
    // A slow breath between toasts keeps the motion concentrated in the arms.
    const breath = sin(offset*1.24);
    const bodyAngle = actor.side * (.22*breath + .8*lift);
    const [sx,sy] = actor.socket;
    const [ax,ay] = actor.shoulder;
    const [wx,wy] = actor.wrist;
    const [x,y]=actor.at;
    const hip = actor.body[3] - sy;
    const armSwing = actor.rest + (actor.up-actor.rest)*lift - cheers*1.6;
    const raise = actor.side*(armSwing + .22*breath);
    c.save();
    if (host) c.clip(barTop);
    // Keep the base of the body planted while the shoulders tilt into the toast.
    c.translate(x, y+hip*actor.scale + 1.15*breath - 4*lift);
    c.scale(actor.scale,actor.scale);
    c.rotate(bodyAngle*deg);
    c.translate(-sx,-sy-hip);
    c.globalAlpha=1;
    paint(c,actor,actor.body);
    if(host) lights(c,t,lift);

    c.translate(sx,sy);
    if (actor.name==='pilot') c.scale(.83,.83);
    c.rotate(raise*deg);
    c.translate(-ax,-ay);
    c.save();
    c.clip(actor.sleeve,'evenodd');
    paint(c,actor,actor.arm);
    c.restore();
    c.translate(wx,wy);
    c.rotate(-.82*(raise+bodyAngle)*deg);
    c.translate(-wx,-wy);
    c.save();
    c.clip(actor.hand);
    paint(c,actor,actor.arm);
    c.restore();
    fizz(c,actor,offset,lift);
    c.restore();
  }

  function draw(c,t) {
    c.save();
    room(c,t);
    for (const actor of cast) player(c,actor,t);
    dust(c,t);
    c.restore();
  }
  return {draw, ready:Promise.all(cast.map(loadPerson))};
})();

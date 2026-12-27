// SPDX-FileCopyrightText: 2026 David Kendig
// SPDX-License-Identifier: AGPL-3.0-only
(() => {
  const ship = document.getElementById('flight');
  const camera = document.body.classList.contains('backdrop');
  const {sin,cos,PI,random} = Math;
  const turn = 2*PI;
  const unit = n => n - Math.floor(n);
  const light = color => {
    const sprite = document.createElement('canvas');
    sprite.width = sprite.height = 128;
    const c = sprite.getContext('2d');
    const glow=c.createRadialGradient(64,64,0,64,64,64);
    for (const [offset,a] of [[0,'ff'],[.13,'aa'],[.38,'4a'],[.65,'17'],[1,'00']])
      glow.addColorStop(offset,color+a);
    c.fillStyle=glow;
    c.fillRect(0,0,128,128);
    return sprite;
  };
  const blue=light('#b4eaff'), white=light('#fffbee'), sun=light('#ff9c44'), gold=light('#ffc475');
  function glow(c, sprite,x,y,w,h,a) {
    if (a<.009) return;
    c.globalAlpha = Math.min(1,a);
    c.drawImage(sprite,x-w,y-h,2*w,2*h);
  }
  const stars = Array.from({length:365},()=>[random()*1672,random()*835,random(),random()]);
  const ice = Array.from({length:115},()=>[random(),random(),random()]);
  const cities = [[1407,839],[1618,795],[1563,560],[1556,740],[1486,781],[1665,660],[1311,760],[1238,867],[951,713],[1064,659],[1502,469],[765,904]];
  // A hand-traced sky mask keeps meteors and the distant traffic behind the atmospheric limb.
  const sky=new Path2D('M0 0H1672V201 C1050 318 502 569 348 941H0Z');
  function skyLight(c,t) {
    c.save();
    c.clip(sky);
    c.fillStyle='#e5f6ff';
    for (const [x,y,z,phase] of stars) {
      const a=.3+.55*(.5+.5*sin(phase*30+t*(.5+z)));
      c.globalAlpha=a;
      c.fillRect(x,y,.55+z*1.1,.55+z);
      if(z>.91) {
        glow(c,blue,x,y,10,10,.44*a);
        const wink=Math.max(0,sin(phase*33+t*.82))**16;
        glow(c,white,x,y,18,1.4,wink);
        glow(c,white,x,y,1.2,10,wink);
      }
    }
    // A pair of tiny orbital ferries and their drive plumes crossing the high sky.
    for (let i=0;i<2;i++) {
      const u=unit(t/(22+9*i)+i*.57+.1);
      const x= (i ? 1-u : u)*1860-94;
      const y= i ? 284-156*u : 117+67*u+26*sin(PI*u);
      const r= i? 2.4:3.5;
      glow(c,blue,x+(i?14:-14),y,34,1.5,.45);
      glow(c,white,x,y,r*3,r*2,.86);
      glow(c,sun,x,y,r*6,r*5,.67*Math.max(0,sin(t*4+i))**11);
    }
    for(let i=0;i<2;i++){
      const u=unit(t/(8.2+i*3.3)+i*.37+.04)*6;
      if(u>=1) continue;
      c.save();
      const x=i?1600-400*u:976-524*u;
      c.translate(x,i?22+143*u:10+195*u);
      c.rotate(-.357);
      const tail=c.createLinearGradient(0,0,178,0);
      tail.addColorStop(0,'#e6ffff');
      tail.addColorStop(.12,'#aecbffba');
      tail.addColorStop(1,'#7accff00');
      c.fillStyle=tail;
      c.globalAlpha=sin(PI*u)**2;
      c.fillRect(0,-.85,178,1.7);
      glow(c,white,0,0,15,4,c.globalAlpha);
      c.restore();
    }
    c.restore();
  }

  function draw(c,t) {
    // Offset the camera framing so the pilot can stay centered in front of the planet.
    const driftX = 3.3*sin(t*.23)+1.35*sin(t*.48);
    const driftY = 4.4*sin(t*.37+.31)+1.3*cos(t*.55);
    const bank = 1.6*sin(t*.34)-.8*cos(t*.18);
    const size = (camera ? .76 : 1) + .026*sin(t*.22);
    ship.style.transform = 'translate(' + (driftX+(camera?12:0)) + '%,' +
      (driftY-(camera?22:0)) + '%) rotate(' + bank + 'deg) scale('+size+')';
    c.save();
    c.globalCompositeOperation='lighter';
    skyLight(c,t);
    const wave=.5+.5*sin(t*1.37);
    glow(c,sun,1394,269,225,130,.25+.16*wave);
    glow(c,white,1394,269,385,3,.37+.48*wave);
    glow(c,gold,1394,269,7,87,.43*wave);
    for (const [x,y] of cities) {
      const intensity=Math.max(0,sin(.68*t+x))**5;
      glow(c,sun,x,y,59,32,.58*intensity);
      glow(c,gold,x,y,27,3,.9*intensity);
    }
    // Small sunlit particles drift past the tracking camera at different depths.
    for (const [u,v,z] of ice) {
      const progress=unit(u+t*(.027+.135*z**4));
      const x=progress*1760-50;
      const y=v*1140 - 290*progress;
      const strength=sin(PI*progress)*(.15+.63*z)*(.35+.65*sin(t+v*39)**2);
      glow(c,z>.72?white:blue,x,y,1.8+z**5*9,1+z*1.35,strength);
    }
    c.restore();
  }
  runScene(draw);
})();

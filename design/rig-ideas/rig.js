/* Rig redesign mock-ups. ?v=<view>  (see VIEWS at the bottom). All design px on a 1200 x 880 grid. Original artwork only. */
const ART = '../../Source/UI/art_mix/';
const q = new URLSearchParams(location.search);
const view = q.get('v') || 'A-main';
const win = document.getElementById('win');
const add = (html, parent = win) => { parent.insertAdjacentHTML('beforeend', html); return parent.lastElementChild; };
const ico = (k, s = 26, extra = '') => `<svg viewBox="0 0 24 24" width="${s}" height="${s}" fill="none" stroke="currentColor" stroke-width="1.6" stroke-linecap="round" stroke-linejoin="round" ${extra}>${ICONS[k] || ''}</svg>`;
const plus = (s = 22) => `<svg viewBox="0 0 24 24" width="${s}" height="${s}" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 5v14M5 12h14"/></svg>`;

const BL = {
  gate: { n: 'Gate', c: '#5b797d', i: 'gate', d: 'Silences hiss between notes and palm mutes' },
  comp: { n: 'Comp', c: '#2a739d', i: 'comp', d: 'Evens out the picking, adds sustain' },
  boost: { n: 'Boost', c: '#b73c27', i: 'boost', d: 'Clean push that tightens the low end' },
  drive: { n: 'Drive', c: '#f1d300', i: 'drive', d: 'Overdrive, from warm to crunchy' },
  dist: { n: 'Dist', c: '#8a8f98', i: 'drive', d: 'Harder, tighter clipping than Drive', soon: 1 },
  amp: { n: 'Amp', c: '#d6b25e', i: 'amp' }, cab: { n: 'Cab', c: '#d6b25e', i: 'cab' }, eq: { n: 'EQ', c: '#d6b25e', i: 'eq' },
  trem: { n: 'Trem', c: '#9d2a50', i: 'trem', d: 'Volume pulses with the tempo' },
  mod: { n: 'Mod', c: '#2a9d99', i: 'mod', d: 'Chorus, flanger or phaser (one at a time)' },
  delay: { n: 'Delay', c: '#2c875b', i: 'delay', d: 'Echoes, free or tempo-synced' },
  reverb: { n: 'Reverb', c: '#7353b9', i: 'reverb', d: 'Room and hall space' },
};

/* ---------- knobs (SVG group centred on 0,0) ---------- */
function knobG(d, v, o = {}) {
  const r = d / 2, ang = a => a * Math.PI / 180, P = (a, rad) => [rad * Math.cos(ang(a)), rad * Math.sin(ang(a))];
  const arc = (s, e, rad) => { const [x0, y0] = P(s, rad), [x1, y1] = P(e, rad); return `M${x0.toFixed(2)} ${y0.toFixed(2)}A${rad} ${rad} 0 ${(e - s) > 180 ? 1 : 0} 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`; };
  const col = o.arc || '#17100a', pa = 135 + 270 * v, img = d * 336 / 256;
  let s = '';
  if (o.ticks) for (let i = 0; i <= 10; i++) {
    const a = 135 + 27 * i, [x0, y0] = P(a, r + 6), [x1, y1] = P(a, r + 10), [tx, ty] = P(a, r + 20);
    s += `<line x1="${x0}" y1="${y0}" x2="${x1}" y2="${y1}" stroke="#17100a" stroke-width="1.4"/>` +
      (i % 5 === 0 ? `<text x="${tx}" y="${ty + 3}" text-anchor="middle" font-family="Archivo" font-weight="700" font-size="11" fill="#17100a">${o.labels ? o.labels[i / 5] : i}</text>` : '');
  }
  s += `<path d="${arc(135, 405, r + 3)}" stroke="${col}" stroke-opacity=".22" stroke-width="3" fill="none" stroke-linecap="round"/>`;
  if (v > 0.001) s += `<path d="${arc(135, pa, r + 3)}" stroke="${col}" stroke-width="3" fill="none" stroke-linecap="round"/>`;
  s += `<image href="${ART}knob_body.png" x="${-img / 2}" y="${-img / 2}" width="${img}" height="${img}"/>`;
  const [px0, py0] = P(pa, r * 0.40), [px1, py1] = P(pa, r * 0.96);
  s += `<line x1="${px0}" y1="${py0}" x2="${px1}" y2="${py1}" stroke="${o.ptr || '#f6ecd0'}" stroke-width="${Math.max(3, d * 0.058)}" stroke-linecap="round"/>`;
  return s;
}
const knobDiv = (cx, cy, d, v, o = {}) => { const s = d + 60; return add(`<svg class="abs" style="left:${cx - s / 2}px;top:${cy - s / 2}px" width="${s}" height="${s}" viewBox="${-s / 2} ${-s / 2} ${s} ${s}">${knobG(d, v, o)}</svg>`); };

/* ---------- top bar, tools bar, preset bar ---------- */
function topBar() {
  add(`<img class="abs" src="${ART}wordmark.png" style="left:12px;top:2px;width:226px;height:80px">`);
  const lad = (x, n) => { let h = ''; for (let i = 0; i < 14; i++) h += `<i style="display:inline-block;width:7px;height:16px;margin-right:2px;border-radius:2px;background:${i < n ? (i > 11 ? '#e8321c' : '#f1dc9c') : '#2a2218'}"></i>`; return add(`<div class="abs" style="left:${x}px;top:30px;white-space:nowrap">${h}</div>`); };
  const io = (x, name, v, db, n) => {
    add(`<div class="abs" style="left:${x}px;top:30px;font:700 12px Archivo;color:var(--dim)">${name}</div>`);
    knobDiv(x + 42, 42, 36, v, { arc: '#f6ecd0' });
    add(`<div class="pill" style="left:${x + 74}px;top:30px;width:66px;height:22px;color:var(--goldhi)">${db}</div>`);
    lad(x + 148, n);
  };
  io(400, 'In', .5, '0.0 dB', 8); io(690, 'Out', .46, '-1.2 dB', 7);
  add(`<div class="btn" style="left:978px;top:24px;height:28px;width:70px;font-size:12px">Doubler</div>`);
  knobDiv(1078, 38, 34, .4, { arc: '#f6ecd0' });
  add(`<div class="pill" style="left:1108px;top:30px;width:58px;height:22px;color:var(--goldhi)">20 ms</div>`);
}
function toolsBar(y = 70) {
  add(`<div class="bar" style="left:28px;top:${y}px;width:1144px;height:44px"></div>`);
  add(`<div class="cap" style="left:42px;top:${y + 14}px;font-size:11px">Tools</div>`);
  const b = (x, w, t, on, dot) => add(`<div class="btn ${on ? 'on' : ''}" style="left:${x}px;top:${y + 5}px;width:${w}px;height:34px">${dot ? '<i class="dot"></i>' : ''}${t}</div>`);
  b(112, 92, 'Record', 0, 1); b(212, 70, 'Tuner'); b(290, 106, 'Metronome'); b(404, 52, 'Tab');
  add(`<div class="abs" style="left:472px;top:${y + 9}px;width:1px;height:26px;background:#3d3322"></div>`);
  b(488, 74, 'Chords'); b(570, 62, 'Song');
  add(`<div class="abs" style="left:880px;top:${y + 9}px;width:1px;height:26px;background:#3d3322"></div>`);
  b(900, 66, 'Undo'); b(974, 66, 'Redo'); b(1056, 48, 'A', 1); b(1110, 48, 'B');
}
function presetBar(name = 'Amp') {
  add(`<div class="bar" style="left:28px;top:814px;width:1144px;height:50px;background:repeating-linear-gradient(45deg,#16130f 0 2px,#0c0a08 2px 4px)"></div>`);
  add(`<div class="cap" style="left:44px;top:830px">${name}</div>`);
  add(`<div class="sel" style="left:112px;top:823px;width:280px;color:#6f6a5a">Presets</div>`);
  add(`<div class="btn" style="left:404px;top:823px;width:56px;height:32px">Save</div><div class="btn" style="left:468px;top:823px;width:64px;height:32px;opacity:.4">Delete</div>`);
  add(`<div class="cap" style="left:650px;top:830px">Whole rig</div>`);
  add(`<div class="sel" style="left:740px;top:823px;width:280px">Scott</div>`);
  add(`<div class="btn" style="left:1032px;top:823px;width:56px;height:32px">Save</div><div class="btn" style="left:1096px;top:823px;width:64px;height:32px">Delete</div>`);
}

/* ---------- slots ---------- */
const lampH = on => `<u style="position:absolute;right:6px;top:7px;width:12px;height:12px;border-radius:50%;background:${on ? 'radial-gradient(circle at 35% 30%,#ffd0c0,#ff4a2a 55%,#8a1a08)' : '#14100c'};border:1.5px solid ${on ? '#ff9a80' : '#4a4030'};box-shadow:${on ? '0 0 8px var(--lamp)' : 'none'}"></u>`;
function slot(x, y, w, h, k, st = {}) { // st: on, sel, name, sub, big, tag
  if (!k) return add(`<div class="abs" style="left:${x}px;top:${y}px;width:${w}px;height:${h}px;border:1.5px dashed rgba(214,178,94,${st.open ? .95 : .5});border-radius:9px;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:4px;color:${st.open ? '#f1dc9c' : 'rgba(214,178,94,.7)'};${st.open ? 'background:rgba(214,178,94,.12);box-shadow:0 0 14px rgba(214,178,94,.35)' : ''}">${plus(24)}<span style="font:700 10px Archivo;letter-spacing:.06em">ADD</span></div>`);
  const b = BL[k], on = st.on !== false;
  return add(`<div class="abs" style="left:${x}px;top:${y - (st.sel ? 3 : 0)}px;width:${w}px;height:${h}px;border-radius:9px;background:${on ? 'linear-gradient(#2e2a25,#14110e)' : 'linear-gradient(#171512,#0c0b09)'};border:${st.sel ? '2px solid #f1dc9c' : '1px solid ' + (on ? '#5a4c34' : '#2c261c')};box-shadow:${st.sel ? '0 0 0 1px #000,0 0 18px rgba(241,220,156,.6)' : '0 2px 0 #000'};color:${on ? 'var(--cream)' : '#5e5748'};display:flex;flex-direction:column;align-items:center;justify-content:center;gap:2px;overflow:hidden">
    <i style="position:absolute;left:0;right:0;top:0;height:5px;background:${b.c};opacity:${on ? 1 : .28}"></i>
    <span style="position:absolute;left:6px;top:9px;width:10px;height:12px;background:radial-gradient(circle,#6c6454 1.2px,transparent 1.6px) 0 0/5px 5px"></span>${lampH(on)}
    <span style="margin-top:10px;color:${on ? '#f1dc9c' : '#5e5748'}">${ico(b.i, st.big ? 34 : 28)}</span>
    <b class="gr" style="font-size:${st.big ? 19 : 16}px;line-height:1.05;${on ? '' : 'text-decoration:line-through;text-decoration-thickness:1px'}">${st.name || b.n}</b>
    <span style="font:600 10.5px/1 Archivo;color:${on ? 'var(--dim)' : '#6c6454'};height:11px">${st.sub ?? (on ? '' : 'off')}</span>
    ${st.tag ? `<span style="position:absolute;left:0;right:0;bottom:0;text-align:center;font:800 8.5px/13px Archivo;letter-spacing:.1em;background:${st.tagc || '#d6b25e'};color:#17100a">${st.tag}</span>` : ''}</div>`);
}
function group(x, y, w, h, title) {
  add(`<div class="abs" style="left:${x}px;top:${y}px;width:${w}px;height:${h}px;border-radius:11px;background:rgba(0,0,0,.38);border:1px solid rgba(214,178,94,.38);box-shadow:inset 0 0 12px rgba(0,0,0,.6)"></div>`);
  add(`<div class="abs gr" style="left:${x + 12}px;top:${y - 9}px;padding:0 7px;background:#1a130c;border-radius:4px;font-size:15px;line-height:19px;color:#f1dc9c;letter-spacing:.06em">${title}</div>`);
}
function wire(x0, x1, y) { add(`<div class="abs" style="left:${x0}px;top:${y - 1}px;width:${x1 - x0}px;height:3px;background:linear-gradient(90deg,#8a6a2a,#d6b25e,#8a6a2a);border-radius:2px;box-shadow:0 0 6px rgba(214,178,94,.4)"></div>`); }

/* ---------- direction A: tile rail ---------- */
function railA(S, sel, y0 = 118) {
  const H = 118, sw = 68, sh = 82, gap = 6, gy = y0 + 14, gh = 96;
  add(`<img class="abs" src="${ART}chain_bg.png" style="left:${28 - 24}px;top:${y0 - 24}px;width:${1144 + 48}px;height:${H + 48}px">`);
  const gw = n => n * sw + (n - 1) * gap + 24;
  const widths = [gw(S.pre.length), 100, 88, 78, gw(S.post.length)];
  const free = 1144 - 56 - widths.reduce((a, b) => a + b, 0), g = free / 4;
  let x = 28 + 28;
  const xs = widths.map(w => { const r = x; x += w + g; return r; });
  // one continuous signal wire with an In and an Out jack
  add(`<div class="abs" style="left:${28 + 12}px;top:${gy + gh / 2 - 1}px;width:${1144 - 24}px;height:3px;background:linear-gradient(90deg,#8a6a2a,#d6b25e,#8a6a2a);border-radius:2px;box-shadow:0 0 6px rgba(214,178,94,.4)"></div>`);
  [[28 + 8, 'IN'], [28 + 1144 - 42, 'OUT']].forEach(([jx, t]) => add(`<div class="abs" style="left:${jx}px;top:${gy + gh / 2 - 9}px;width:18px;height:18px;border-radius:50%;background:radial-gradient(circle,#050505 30%,#c8cacd 34%,#6a6d72 100%);border:1px solid #000"></div><div class="abs" style="left:${jx - 4}px;top:${gy + gh / 2 + 12}px;width:26px;text-align:center;font:800 8px Archivo;letter-spacing:.08em;color:#d6b25e">${t}</div>`));
  [['Before the amp', 0], ['Amp', 1], ['Cab', 2], ['EQ', 3], ['After the cab', 4]].forEach(([t, i]) => group(xs[i], gy, widths[i], gh, t));
  const sy = gy + (gh - sh) / 2 + 3;
  const put = (arr, gx) => arr.forEach((it, j) => { const px = gx + 12 + j * (sw + gap); if (!it) return slot(px, sy, sw, sh, null, { open: it === 0 }); slot(px, sy, sw, sh, it.k, { ...it, sel: it.k === sel }); });
  put(S.pre, xs[0]);
  slot(xs[1] + 10, sy, 80, sh, 'amp', { ...S.amp, big: 1, sel: sel === 'amp' });
  slot(xs[2] + 10, sy, 68, sh, 'cab', { ...S.cab, sel: sel === 'cab' });
  slot(xs[3] + 7, sy, 64, sh, 'eq', { ...S.eq, sel: sel === 'eq' });
  put(S.post, xs[4]);
  return { xs, widths, gy, gh, sy, sw, sh, gap };
}

/* ---------- direction B: pedalboard strip ---------- */
function miniPedal(x, y, k, st = {}) {
  const b = BL[k], on = st.on !== false, s = 62 / 400;
  return add(`<div class="abs" style="left:${x}px;top:${y - (st.sel ? 4 : 0)}px;width:62px;height:96px;opacity:${on ? 1 : .55}">
    <img src="${ART}pedal_${k === 'dist' ? 'drive' : k}.png" style="position:absolute;left:${-120 * s}px;top:${-120 * s}px;width:${640 * s}px;height:${818 * s}px;${on ? '' : 'filter:saturate(.35) brightness(.7)'}">
    <div class="abs gr" style="left:0;right:0;top:9px;text-align:center;font-size:12px;line-height:1;color:${k === 'drive' ? '#b5121b' : '#fff'};font-family:Fraktur">${st.name || b.n}</div>
    <div class="abs" style="left:8px;right:8px;top:30px;height:20px;border-radius:50%;background:radial-gradient(circle at 40% 35%,#555,#111);border:1px solid #000"></div>
    <i class="abs" style="left:27px;top:58px;width:8px;height:8px;border-radius:50%;background:${on ? 'var(--led)' : '#244'};box-shadow:${on ? '0 0 8px var(--led)' : 'none'}"></i>
    <div class="abs" style="left:19px;top:70px;width:24px;height:22px;border-radius:50%;background:radial-gradient(circle at 40% 30%,#ddd,#777 60%,#444);border:1px solid #222"></div>
    ${st.sel ? '<div class="abs" style="inset:-3px;border:2px solid #f1dc9c;border-radius:9px;box-shadow:0 0 14px rgba(241,220,156,.6)"></div>' : ''}</div>`);
}
function emptyPedal(x, y, open) { return add(`<div class="abs" style="left:${x}px;top:${y}px;width:62px;height:96px;border:1.5px dashed rgba(214,178,94,${open ? .95 : .38});border-radius:9px;display:flex;align-items:center;justify-content:center;color:${open ? '#f1dc9c' : 'rgba(214,178,94,.55)'};${open ? 'background:rgba(214,178,94,.12);box-shadow:0 0 14px rgba(214,178,94,.35)' : ''}">${plus(24)}</div>`); }
function railB(S, sel, y0 = 118) {
  const H = 134, pw = 62, gap = 8, gy = y0 + 4, gh = 126;
  add(`<img class="abs" src="${ART}chain_bg.png" style="left:${28 - 24}px;top:${y0 - 24}px;width:${1144 + 48}px;height:${H + 48}px">`);
  const gw = n => n * pw + (n - 1) * gap + 24;
  const widths = [gw(5), 150, 120, 80, gw(5)];
  const free = 1144 - 32 - widths.reduce((a, b) => a + b, 0), g = free / 4;
  let x = 44; const xs = widths.map(w => { const r = x; x += w + g; return r; });
  [['Pre-FX', 0], ['Amp', 1], ['Cab', 2], ['EQ', 3], ['Post-FX', 4]].forEach(([t, i]) => group(xs[i], gy + 4, widths[i], gh - 8, t));
  for (let i = 0; i < 4; i++) wire(xs[i] + widths[i], xs[i + 1], gy + gh / 2);
  const py = gy + 18;
  const put = (arr, gx) => arr.forEach((it, j) => { const px = gx + 12 + j * (pw + gap); it ? miniPedal(px, py, it.k, { ...it, sel: it.k === sel }) : emptyPedal(px, py, false); });
  put(S.pre, xs[0]); put(S.post, xs[4]);
  // mini amp head
  const ax = xs[1] + 10, sa = sel === 'amp';
  add(`<div class="abs" style="left:${ax}px;top:${py - (sa ? 4 : 0)}px;width:130px;height:96px;border-radius:7px;background:#0b0a09;border:1px solid #333;box-shadow:0 3px 0 #000;${sa ? 'outline:2px solid #f1dc9c;box-shadow:0 0 14px rgba(241,220,156,.6)' : ''}">
    <div class="abs" style="left:10px;top:7px;width:110px;height:24px;background:radial-gradient(circle at 20% 100%,#ff8a2a 0,#4a1a06 40%,#120905 80%);border-radius:5px;border:1px solid #333">
      ${[0, 1, 2, 3, 4].map(i => `<i class="abs" style="left:${14 + i * 19}px;top:3px;width:8px;height:19px;border-radius:4px 4px 1px 1px;background:linear-gradient(90deg,rgba(255,255,255,.25),rgba(255,170,70,.6),rgba(255,255,255,.1))"></i>`).join('')}</div>
    <div class="abs goldp" style="left:6px;top:38px;width:118px;height:50px;border-radius:4px;box-shadow:0 0 0 1px #000">${[0, 1, 2, 3, 4, 5].map(i => `<i class="abs" style="left:${10 + i * 17}px;top:15px;width:13px;height:13px;border-radius:50%;background:radial-gradient(circle at 40% 35%,#555,#000);border:1px solid #f1dc9c"></i>`).join('')}</div>
    <b class="abs gr" style="left:0;right:0;bottom:-18px;text-align:center;font-size:14px;color:#f1dc9c">Amp</b></div>`);
  const cx = xs[2] + 10, sc = sel === 'cab';
  add(`<div class="abs" style="left:${cx}px;top:${py + 8 - (sc ? 4 : 0)}px;width:100px;height:80px;border-radius:6px;background:#0b0a09;border:1px solid #333;${sc ? 'outline:2px solid #f1dc9c;box-shadow:0 0 14px rgba(241,220,156,.6)' : ''}">
    <div class="abs" style="left:8px;top:8px;width:84px;height:64px;border-radius:4px;background:repeating-linear-gradient(45deg,#2c2924 0 2px,#16140f 2px 4px);border:1px solid #444"></div>
    <i class="abs" style="left:30px;top:20px;width:40px;height:40px;border-radius:50%;background:radial-gradient(circle,#050505 25%,#2b2b2b 28%,#0a0a0a 60%,#444 62%);"></i>
    <b class="abs gr" style="left:0;right:0;bottom:-26px;text-align:center;font-size:14px;color:#f1dc9c">Cab</b></div>`);
  const ex = xs[3] + 8, se = sel === 'eq';
  add(`<div class="abs" style="left:${ex}px;top:${py + 14 - (se ? 4 : 0)}px;width:64px;height:68px;border-radius:6px;background:linear-gradient(#26231f,#100e0c);border:1px solid #4a4030;${se ? 'outline:2px solid #f1dc9c;box-shadow:0 0 14px rgba(241,220,156,.6)' : ''}">
    ${[8, 5, 3, 6, 9, 4].map((h, i) => `<i class="abs" style="left:${8 + i * 9}px;top:8px;width:2px;height:52px;background:#000"></i><i class="abs" style="left:${5 + i * 9}px;top:${10 + h * 4}px;width:8px;height:5px;background:#d6b25e;border-radius:1px"></i>`).join('')}
    <b class="abs gr" style="left:0;right:0;bottom:-30px;text-align:center;font-size:14px;color:#f1dc9c">EQ</b></div>`);
  return { xs, widths, gy, gh, py, pw, gap };
}

/* ---------- direction C: one choice per section ---------- */
function railC(S, sel, y0 = 118) {
  const H = 118, w = 208, gap = 18;
  add(`<img class="abs" src="${ART}chain_bg.png" style="left:${28 - 24}px;top:${y0 - 24}px;width:${1144 + 48}px;height:${H + 48}px">`);
  const cards = [['Pre-FX', 'drive', 'Drive', true, 'Comp, Boost, Drive, Gate'], ['Amp', 'amp', 'Amp', true, 'Channel 2 · gain'], ['Cab', 'cab', 'Cab', true, '2 IRs loaded'], ['EQ', 'eq', 'EQ', true, '10 bands'], ['Post-FX', 'delay', 'Delay', true, 'Trem, Mod, Delay, Reverb']];
  cards.forEach((c, i) => {
    const x = 44 + i * (w + gap), y = y0 + 12, s = sel === c[1], b = BL[c[1]];
    add(`<div class="abs" style="left:${x}px;top:${y - (s ? 3 : 0)}px;width:${w}px;height:92px;border-radius:11px;background:linear-gradient(#2a2622,#12100d);border:1px solid ${s ? '#f1dc9c' : '#4a4030'};box-shadow:${s ? '0 0 16px rgba(241,220,156,.45)' : '0 2px 0 #000'}">
      <i class="abs" style="left:0;right:0;top:0;height:4px;border-radius:11px 11px 0 0;background:${b.c}"></i>
      <div class="abs gr" style="left:14px;top:12px;font-size:12px;letter-spacing:.1em;color:#d6b25e">${c[0].toUpperCase()}</div>${lampH(true)}
      <div class="abs" style="left:14px;top:32px;color:#f1dc9c">${ico(b.i, 30)}</div>
      <div class="abs gr" style="left:54px;top:30px;font-size:24px;line-height:1">${c[2]}</div>
      <div class="abs" style="left:54px;top:58px;font:600 10.5px Archivo;color:var(--dim)">${c[4]}</div>
      ${i == 0 || i == 4 ? `<div class="abs" style="right:12px;top:34px;border:6px solid transparent;border-top:8px solid #d6b25e"></div>` : ''}</div>`);
    if (i < 4) wire(x + w, x + w + gap, y0 + 58);
  });
}

/* ---------- the amp head ---------- */
function tube(x, base, w, h, glow, col = '#ffb060') {
  const r = w / 2, id = 't' + Math.round(x);
  return `<g transform="translate(${x},${base})">
    <circle cx="0" cy="${-h * .5}" r="${w * 2.1}" fill="url(#tg)" opacity="${glow}"/>
    <path d="M${-r} 0V${-h + r}A${r} ${r} 0 0 1 ${r} ${-h + r}V0Z" fill="url(#gl)" stroke="rgba(255,255,255,.18)" stroke-width="1"/>
    <rect x="${-r * .56}" y="${-h * .8}" width="${r * 1.12}" height="${h * .6}" rx="3" fill="#15100c" stroke="#7a6a4c" stroke-width="1"/>
    <rect x="${-r * .56}" y="${-h * .8}" width="${r * 1.12}" height="${h * .6}" rx="3" fill="#ff6a20" opacity="${glow * .5}"/>
    <rect x="${-1.5}" y="${-h * .74}" width="3" height="${h * .48}" fill="${col}" opacity="${.25 + glow * .75}" filter="url(#bl)"/>
    <rect x="${-1}" y="${-h * .74}" width="2" height="${h * .48}" fill="#fff4d8" opacity="${.2 + glow * .7}"/>
    <ellipse cx="0" cy="${-h + r * .55}" rx="${r * .5}" ry="${r * .2}" fill="#9aa0a8" opacity=".55"/>
    <rect x="${-r + 3}" y="${-h + r}" width="3" height="${h - r - 6}" fill="#fff" opacity=".22"/>
    <rect x="${-r - 2}" y="-2" width="${w + 4}" height="12" rx="2" fill="#0d0d0e" stroke="#d6b25e" stroke-width="1"/></g>`;
}
function ampHead(o = {}) {
  const W = 1144, nam = o.nam, gl = nam ? .16 : (o.glow ?? .85);
  const dim = nam ? .5 : 1;
  const kv = (x, y, t) => `<g transform="translate(${x},${y})"><rect x="-27" y="-10" width="54" height="20" rx="5" fill="#050403" stroke="#3a2f18"/><text y="5" text-anchor="middle" font-family="Archivo" font-weight="700" font-size="12.5" fill="#f1dc9c">${t}</text></g>`;
  const lab = (x, y, t) => `<text x="${x}" y="${y}" text-anchor="middle" font-family="Archivo" font-weight="800" font-size="11" letter-spacing="1.1" fill="#17100a">${t}</text>`;
  const K = (x, y, d, v, lbl, val, lb) => `<g transform="translate(${x},${y})">${knobG(d, v, { ticks: 1, labels: lb })}</g>${lab(x, y + d / 2 + 30, lbl)}${kv(x, y + d / 2 + 46, val)}`;
  const g1 = o.ch1gain ?? ['Gain', '3.0', .3], g2 = o.ch2gain ?? ['Gain', '6.0', .6];
  const p = 262; // knob row y
  let tubes = ''; [150, 236, 322].forEach(x => tubes += tube(x, 112, 26, 62, gl * .9)); [560, 668, 776, 884, 992].forEach(x => tubes += tube(x, 112, 34, 76, gl));
  const bars = '<rect x="38" y="34" width="' + (W - 76) + '" height="84" rx="8" fill="url(#mesh)"/>';
  const svg = `<svg class="abs" style="left:28px;top:${o.y ?? 244}px" width="${W}" height="338" viewBox="0 0 ${W} 338">
  <defs>
   <radialGradient id="tg"><stop offset="0" stop-color="#ff9a3a" stop-opacity=".9"/><stop offset=".45" stop-color="#ff5a14" stop-opacity=".35"/><stop offset="1" stop-color="#ff3a00" stop-opacity="0"/></radialGradient>
   <linearGradient id="gl" x1="0" x2="1"><stop offset="0" stop-color="#6a7078" stop-opacity=".55"/><stop offset=".35" stop-color="#1a1d22" stop-opacity=".25"/><stop offset=".7" stop-color="#0d0f12" stop-opacity=".35"/><stop offset="1" stop-color="#8a9098" stop-opacity=".5"/></linearGradient>
   <linearGradient id="gold" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f3dd98"/><stop offset=".5" stop-color="#d6b25e"/><stop offset="1" stop-color="#b3893a"/></linearGradient>
   <pattern id="brush" width="3" height="3" patternUnits="userSpaceOnUse"><rect width="1" height="3" fill="#fff" opacity=".07"/><rect x="2" width="1" height="3" fill="#000" opacity=".06"/></pattern>
   <pattern id="mesh" width="7" height="7" patternUnits="userSpaceOnUse"><path d="M0 0H7M0 0V7" stroke="#000" stroke-width="1" opacity=".55"/><path d="M1 1H7M1 1V7" stroke="#fff" stroke-width=".6" opacity=".07"/></pattern>
   <filter id="bl"><feGaussianBlur stdDeviation="2.2"/></filter>
   <filter id="tol"><feTurbulence type="fractalNoise" baseFrequency=".85" numOctaves="2" seed="4"/><feColorMatrix values="0 0 0 0 .55  0 0 0 0 .55  0 0 0 0 .55  0 0 0 .55 -.12"/></filter>
   <linearGradient id="chr" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f4f4f4"/><stop offset=".4" stop-color="#8a8d92"/><stop offset=".6" stop-color="#d6d8dc"/><stop offset="1" stop-color="#55585d"/></linearGradient>
   <radialGradient id="jw" cx=".35" cy=".3"><stop offset="0" stop-color="#ffb3a0"/><stop offset=".4" stop-color="#ff3a1a"/><stop offset="1" stop-color="#6a0c00"/></radialGradient>
  </defs>
  <!-- handle -->
  <rect x="380" y="0" width="384" height="30" rx="14" fill="#0b0a09" stroke="#2a2724"/><rect x="392" y="6" width="360" height="9" rx="4" fill="#1d1a17"/>
  <circle cx="400" cy="16" r="5" fill="url(#gold)"/><circle cx="744" cy="16" r="5" fill="url(#gold)"/>
  <!-- body -->
  <rect x="0" y="18" width="${W}" height="318" rx="16" fill="#0c0b0a"/><rect x="0" y="18" width="${W}" height="318" rx="16" filter="url(#tol)" opacity=".55"/>
  <rect x="1" y="19" width="${W - 2}" height="316" rx="15" fill="none" stroke="#2c2a27"/>
  <!-- tube bay -->
  <rect x="34" y="30" width="${W - 68}" height="92" rx="10" fill="#070605" stroke="#3a3226"/>
  <rect x="38" y="34" width="${W - 76}" height="84" rx="8" fill="#0e0a07"/>
  <rect x="38" y="104" width="${W - 76}" height="14" fill="url(#chr)" opacity=".28"/>
  <g opacity="${dim}">${tubes}</g>
  ${nam ? `<g transform="translate(${W / 2},86)"><rect x="-150" y="-14" width="300" height="28" rx="7" fill="#070605" stroke="#d6b25e"/><text y="5" text-anchor="middle" font-family="Archivo" font-weight="700" font-size="12" fill="#f1dc9c" letter-spacing=".6">NAM profile on channel ${o.nam}: the tubes idle</text></g>` : ''}
  ${bars}
  <text x="56" y="48" text-anchor="start" font-family="Archivo" font-weight="800" font-size="9.5" fill="#d6b25e" letter-spacing="1.6" opacity=".9">PREAMP TUBES</text>
  <text x="470" y="48" text-anchor="start" font-family="Archivo" font-weight="800" font-size="9.5" fill="#d6b25e" letter-spacing="1.6" opacity=".9">POWER TUBES</text>
  <g transform="translate(0,-34)">
  <!-- faceplate -->
  <rect x="22" y="166" width="${W - 44}" height="190" rx="6" fill="#000"/>
  <rect x="26" y="170" width="${W - 52}" height="182" rx="4" fill="url(#gold)"/><rect x="26" y="170" width="${W - 52}" height="182" rx="4" fill="url(#brush)"/>
  <rect x="26" y="170" width="${W - 52}" height="182" rx="4" fill="none" stroke="#f9ecb4" stroke-width="2"/>
  <rect x="12" y="160" width="${W - 24}" height="202" rx="9" fill="none" stroke="#d6b25e" stroke-width="3"/>
  <!-- headings -->
  <text x="150" y="196" font-family="Grenze" font-weight="700" font-size="22" fill="#17100a">Channel 1</text><text x="248" y="196" font-family="Archivo" font-weight="600" font-size="11" fill="#3a2a10">${o.ch1src ?? 'clean'}</text>
  <text x="470" y="196" font-family="Grenze" font-weight="700" font-size="22" fill="#17100a">Channel 2</text><text x="568" y="196" font-family="Archivo" font-weight="600" font-size="11" fill="#3a2a10">${o.ch2src ?? 'gain'}</text>
  <text x="706" y="196" font-family="Grenze" font-weight="700" font-size="22" fill="#17100a">Tone</text><text x="750" y="196" font-family="Archivo" font-weight="600" font-size="11" fill="#3a2a10">${nam ? 'after the profile' : 'shared by both channels'}</text>
  <line x1="150" y1="204" x2="372" y2="204" stroke="#17100a" stroke-opacity=".4"/><line x1="470" y1="204" x2="690" y2="204" stroke="#17100a" stroke-opacity=".4"/><line x1="706" y1="204" x2="1086" y2="204" stroke="#17100a" stroke-opacity=".4"/>
  <!-- brand -->
  <text x="78" y="200" text-anchor="middle" font-family="Fraktur" font-weight="700" font-size="21" fill="#17100a">shred-meOff</text><text x="78" y="214" text-anchor="middle" font-family="Archivo" font-weight="800" font-size="7.5" letter-spacing="1.4" fill="#3a2a10">TWO CHANNEL</text>
  <!-- input jack -->
  <g transform="translate(78,${p})"><circle r="22" fill="url(#chr)" stroke="#000" stroke-width="2"/><circle r="12" fill="#000"/><circle r="8" fill="#222" stroke="#777"/></g>${lab(78, p + 40, 'INPUT')}
  ${K(170, p, 66, g1[2], g1[0].toUpperCase(), g1[1], g1[3])}${K(290, p, 66, o.v1 ?? .75, 'VOLUME', o.v1s ?? '7.5')}
  <!-- channel switch -->
  <g transform="translate(405,${p - 14})">
    <rect x="-30" y="-44" width="60" height="96" rx="9" fill="#17100a" stroke="#000"/>
    <rect x="-24" y="-38" width="48" height="84" rx="6" fill="#0a0806" stroke="#3a2f18"/>
    <rect x="-24" y="${o.ch === 1 ? -38 : -3}" width="48" height="40" rx="6" fill="none" stroke="#f1dc9c" stroke-width="2"/><circle cx="0" cy="-22" r="6" fill="${o.ch === 1 ? 'url(#jw)' : '#2a0c08'}"/><text x="0" y="-8" text-anchor="middle" font-family="Archivo" font-weight="800" font-size="10" fill="#d6b25e">1</text>
    <circle cx="0" cy="12" r="6" fill="${o.ch === 1 ? '#2a0c08' : 'url(#jw)'}"/><text x="0" y="31" text-anchor="middle" font-family="Archivo" font-weight="800" font-size="10" fill="#d6b25e">2</text>
    ${o.ch === 1 ? '' : ''}</g>${lab(405, p + 58, 'CHANNEL')}
  ${K(490, p, 66, g2[2], g2[0].toUpperCase(), g2[1], g2[3])}${K(610, p, 66, o.v2 ?? .6, 'VOLUME', o.v2s ?? '6.0')}
  <line x1="672" y1="214" x2="672" y2="338" stroke="#17100a" stroke-opacity=".35"/>
  ${K(730, p, 62, .65, 'BASS', '6.5')}${K(830, p, 62, .4, 'MID', '4.0')}${K(930, p, 62, .65, 'TREBLE', '6.5')}${K(1030, p, 62, .5, 'PRESENCE', '5.0')}
  <!-- power lamp -->
  <g transform="translate(1082,${p - 22})"><circle r="12" fill="#17100a"/><circle r="8.5" fill="url(#jw)"/><circle r="8.5" fill="#ff3a1a" opacity=".35" filter="url(#bl)"/></g>${lab(1082, p + 4, 'ON')}
  </g>
  <!-- feet -->
  <rect x="60" y="330" width="70" height="8" rx="3" fill="#050505"/><rect x="${W - 130}" y="330" width="70" height="8" rx="3" fill="#050505"/>
  </svg>`;
  add(svg);
  // wordmark on the plate (original lettering, same as the app's logo)
  add(`<div class="abs fr" style="left:${28 + 872}px;top:${(o.y ?? 244) + 172}px;width:200px;text-align:right;font-size:0">&nbsp;</div>`);
}
function ampBottom(o = {}) { // model bar + tone curve, under the head
  const y = (o.y ?? 244) + 350, nam = o.nam;
  add(`<div class="bar" style="left:28px;top:${y}px;width:820px;height:${o.h ?? 180}px"></div>`);
  add(`<div class="abs gr" style="left:46px;top:${y + 10}px;font-size:19px;color:#f1dc9c">Voicing</div><div class="abs" style="left:122px;top:${y + 15}px;font:600 11px Archivo;color:var(--dim)">where each channel's sound comes from</div>`);
  const seg = (x, yy, a, b, first) => add(`<div class="abs" style="left:${x}px;top:${yy}px;width:150px;height:32px;border-radius:7px;background:#070605;border:1px solid #3a3226;display:flex;overflow:hidden">
     <div style="flex:1;text-align:center;font:700 12px/30px Archivo;${first ? 'background:linear-gradient(#f1dc9c,#c9a24c);color:#17100a' : 'color:#a8986f'}">${a}</div>
     <div style="flex:1;text-align:center;font:700 12px/30px Archivo;${first ? 'color:#a8986f' : 'background:linear-gradient(#f1dc9c,#c9a24c);color:#17100a'}">${b}</div></div>`);
  const row = (i, yy, isNam, name, tags, active) => {
    add(`<div class="abs" style="left:46px;top:${yy + 7}px;font:800 12px Archivo;letter-spacing:.08em;color:${active ? '#f1dc9c' : '#a8986f'}">CH ${i}</div>${active ? `<i class="dot abs" style="left:34px;top:${yy + 12}px;width:7px;height:7px"></i>` : ''}`);
    seg(92, yy, 'Built-in', 'NAM', !isNam);
    add(`<div class="sel" style="left:252px;top:${yy}px;width:262px;${isNam ? '' : 'color:#8a8272'}">${name}</div>`);
    add(`<div class="btn" style="left:524px;top:${yy}px;width:76px;height:32px;${isNam ? '' : 'opacity:.35'}">Load…</div>`);
    if (tags) add(`<div class="abs" style="left:612px;top:${yy + 8}px;display:flex;gap:6px">${tags.map(t => `<span style="font:700 10px/1 Archivo;letter-spacing:.06em;padding:5px 7px;border-radius:4px;background:${t[1] || '#2a2418'};color:${t[2] || '#d6b25e'};border:1px solid #4a3c20">${t[0]}</span>`).join('')}</div>`);
  };
  if (nam) {
    row(1, y + 44, 1, 'Fender-style clean · Studio rig.nam', [['INCLUDES CAB ☑'], ['48 kHz']], o.nam === 1);
    row(2, y + 88, 1, 'Plexi-style crunch · load box.nam', [['INCLUDES CAB ☐'], ['44.1 → 48 kHz', '#2a1a08', '#ffb08a']], o.nam === 2);
    add(`<div class="abs" style="left:46px;top:${y + 134}px;display:flex;gap:10px;align-items:center;font:600 11.5px Archivo;color:#cdbf94">
      <span style="font:700 12px Archivo;padding:6px 10px;border-radius:6px;background:linear-gradient(#f1dc9c,#c9a24c);color:#17100a">Match level ✓ −3.1 dB</span>
      <span style="line-height:1.4">Gain becomes <b style="color:#f1dc9c">Input</b> (−12 to +12 dB into the profile).<br>“Includes cab” is read from the file; tick it yourself if the file is silent.</span></div>`);
  } else {
    row(1, y + 44, 0, 'Built-in clean voice', null, false);
    row(2, y + 88, 0, 'Built-in gain voice', null, true);
    add(`<div class="abs" style="left:46px;top:${y + 128}px;font:600 11.5px Archivo;color:#cdbf94">Switch a channel to NAM to run a captured amp (.nam file) there instead of the built-in tubes. Each channel can use a different profile.</div>`);
  }
  // tone response
  add(`<div class="glass" style="left:864px;top:${y}px;width:308px;height:${o.h ?? 180}px"></div>`);
  add(`<div class="abs" style="left:880px;top:${y + 10}px;font:700 11px Archivo;color:#a8986f">Tone response</div>`);
  add(`<svg class="abs" style="left:870px;top:${y + 8}px" width="296" height="${(o.h ?? 180) - 16}" viewBox="0 0 296 134"><defs><linearGradient id="cg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ff6a2b" stop-opacity=".35"/><stop offset="1" stop-color="#ff6a2b" stop-opacity="0"/></linearGradient></defs>
    ${Array.from({ length: 28 }, (_, i) => `<rect x="${12 + i * 10}" y="${60 + 40 * Math.abs(Math.sin(i * 1.7))}" width="6" height="${130 - 60 - 40 * Math.abs(Math.sin(i * 1.7))}" fill="#fff" opacity=".05"/>`).join('')}
    <path d="M6 52C50 50 80 94 150 94S240 56 290 50V134H6Z" fill="url(#cg)"/><path d="M6 52C50 50 80 94 150 94S240 56 290 50" stroke="#ff6a2b" stroke-width="2.4" fill="none"/></svg>`);
}
function ampPage(o = {}) { ampHead(o); ampBottom(o); }

/* ---------- page: pedal (for the picker background) ---------- */
function pedalPage(k, y0, dim) {
  const b = BL[k], h = 540, s = h / 578, w = 400 * s, x = 28 + (1144 - w) / 2;
  add(`<div class="abs" style="left:28px;top:${y0}px;width:1144px;height:${h}px">
    <img class="abs" src="${ART}pedal_${k}.png" style="left:${(1144 - w) / 2 - 120 * s}px;top:${-120 * s}px;width:${640 * s}px;height:${818 * s}px">
    <div class="abs fr" style="left:${(1144 - w) / 2 + w / 2 - 70}px;top:22px;width:140px;height:44px;border:3px solid #b5121b;border-radius:10px;text-align:center;font-size:30px;line-height:38px;color:#b5121b">${b.n}</div>
    <svg class="abs" style="left:${(1144 - w) / 2 + w / 2 - 80}px;top:90px" width="160" height="160" viewBox="-80 -80 160 160">${knobG(120, .45, { ptr: '#fff', arc: '#b5121b' })}</svg>
    <div class="abs" style="left:28px;top:20px;font:700 22px Grenze;color:#f1dc9c">${b.n}</div>
    <div class="glass" style="right:12px;top:10px;width:330px;height:240px"></div></div>`);
  if (dim) add(`<div class="abs" style="left:0;top:${y0}px;width:1200px;height:${h + 4}px;background:rgba(0,0,0,${dim})"></div>`);
}

/* ---------- cab page ---------- */
function cabPage(y0, o = {}) {
  const X = 28, off = o.bypass ? .42 : 1;
  const wrap = add(`<div class="abs" style="left:${X}px;top:${y0}px;width:1144px;height:556px;${o.bypass ? 'filter:saturate(.25) brightness(.55)' : ''}"></div>`);
  add(`<div class="abs" style="left:0;top:0;width:1144px;height:156px;border-radius:12px;background:url(${ART}cab_front.png) 0 0/100% 100%"></div>
    <img class="abs" src="${ART}speaker.png" style="left:${380 - 108}px;top:${78 - 108}px;width:216px;height:216px"><img class="abs" src="${ART}speaker.png" style="left:${790 - 108}px;top:${78 - 108}px;width:216px;height:216px">
    <div class="cap" style="left:450px;top:68px;background:#050403;color:#f1dc9c;border:1px solid #d6b25e;font-size:11px">IR 1</div><div class="cap" style="left:860px;top:68px;background:#050403;color:#f1dc9c;border:1px solid #d6b25e;font-size:11px">IR 2</div>
    <div class="btn on" style="left:1040px;top:18px;width:64px;height:32px">On</div>`, wrap);
  // IR panel
  add(`<div class="goldp" style="left:0;top:168px;width:1144px;height:190px"></div>
    <div class="abs gr" style="left:24px;top:178px;font-size:22px;color:#17100a">Impulse responses</div>
    <div class="abs" style="left:236px;top:187px;font:600 12px Archivo;color:#3a2a10">IR 1 always plays. IR 2 is optional and blends with it. The built-in cab is just IR 1 until you load your own.</div>`, wrap);
  const ir = (yy, n, name, info, thumb, clear) => add(`
    <div class="abs" style="left:24px;top:${yy + 8}px;font:800 12px Archivo;color:#17100a;letter-spacing:.06em">IR ${n}</div>
    <div class="sel" style="left:74px;top:${yy}px;width:340px;height:36px;line-height:36px;background:#050403">${name}</div>
    <div class="glass" style="left:426px;top:${yy}px;width:150px;height:36px;border-width:1px"><svg width="148" height="34" viewBox="0 0 148 34"><path d="M2 20C20 18 30 10 50 10S90 14 110 16 140 26 146 30" stroke="#ff6a2b" stroke-width="2" fill="none"/></svg></div>
    <div class="abs" style="left:588px;top:${yy + 3}px;display:flex;gap:6px">${info.map(t => `<span style="font:700 10.5px/1 Archivo;padding:7px 8px;border-radius:5px;background:#17100a;color:${t[1] || '#f1dc9c'}">${t[0]}</span>`).join('')}</div>
    <div class="btn" style="left:830px;top:${yy}px;width:84px;height:36px">Load…</div><div class="btn" style="left:922px;top:${yy}px;width:96px;height:36px">Library…</div><div class="btn" style="left:1026px;top:${yy}px;width:78px;height:36px">${clear}</div>`, wrap);
  ir(214, 1, 'MRSH 1968 4x12 G12M25 75Hz Pulsonic', [['mono'], ['48 kHz'], ['43 ms']], 1, 'Clear');
  ir(260, 2, 'Studio room 57 close.wav', [['stereo → mono'], ['44.1 → 48 kHz', '#ffb08a'], ['75 ms']], 1, 'Clear');
  add(`<div class="abs" style="left:24px;top:306px;width:1096px;height:44px;border:2px dashed #17100a;border-radius:10px;background:rgba(23,16,10,.08);text-align:center;font:700 13px/40px Archivo;color:#17100a;letter-spacing:.03em">Drop .wav impulse responses here · loads into IR 1, hold Shift for IR 2 · over 2 s is trimmed (you see a warning first)</div>`, wrap);
  // voicing
  add(`<div class="goldp" style="left:0;top:370px;width:1144px;height:186px"></div>
    <div class="abs gr" style="left:24px;top:380px;font-size:22px;color:#17100a">Mix and voicing</div><div class="abs" style="left:190px;top:386px;font:600 11.5px Archivo;color:#3a2a10">Position and Distance shape the tone; they do not move a real mic</div>
    <div class="glass" style="left:20px;top:410px;width:340px;height:134px"></div><div class="abs" style="left:34px;top:418px;font:700 11px Archivo;color:#a8986f">Cabinet response</div>
    <svg class="abs" style="left:24px;top:414px" width="332" height="126" viewBox="0 0 332 126"><path d="M4 90C30 88 50 56 100 52S200 58 250 54 310 80 328 112V126H4Z" fill="#ff6a2b" opacity=".18"/><path d="M4 90C30 88 50 56 100 52S200 58 250 54 310 80 328 112" stroke="#ff6a2b" stroke-width="2.4" fill="none"/></svg>`, wrap);
  const kn = [['IR 2 BLEND', .33, '33%'], ['LEVEL', .6, '+1.4 dB'], ['ALIGN', .55, '+0.12 ms'], ['POSITION', .5, '5.0'], ['DISTANCE', .5, '5.0'], ['LOW CUT', .12, '38 Hz'], ['HIGH CUT', .9, '12.8 kHz']];
  kn.forEach((k, i) => {
    const cx = 420 + i * 104, cy = 470;
    add(`<svg class="abs" style="left:${cx - 50}px;top:${cy - 50}px" width="100" height="100" viewBox="-50 -50 100 100">${knobG(54, k[1])}</svg>`, wrap);
    add(`<div class="lbl" style="left:${cx - 50}px;width:100px;top:${cy + 36}px">${k[0]}</div><div class="kv" style="left:${cx - 30}px;width:60px;top:${cy + 54}px">${k[2]}</div>`, wrap);
  });
  if (o.bypass) {
    add(`<div class="abs" style="left:${X + 40}px;top:${y0 + 10}px;width:1064px;height:52px;border-radius:12px;background:#0b0907;border:2px solid #d6b25e;box-shadow:0 0 0 3px #000,0 8px 24px #000;display:flex;align-items:center;gap:16px;padding:0 18px">
      <span class="gr" style="font-size:22px;color:#f1dc9c;white-space:nowrap">Cab is bypassed</span>
      <span style="flex:1;font:500 13px/1.35 Archivo;color:#e8dcb8">The NAM profile on channel 1 already includes a cabinet. Channel 2's profile does not, so the cab comes back when you switch to it.</span>
      <span class="btn" style="position:static;display:flex;width:156px;flex:none">Use the cab anyway</span></div>`);
  }
}

/* ---------- pickers ---------- */
function picker(x, y, o) {
  const rows = o.rows.map(r => `<div style="position:relative;display:flex;align-items:center;gap:11px;padding:9px 12px;border-radius:9px;${r.dim ? 'opacity:.5;' : ''}${r.hl ? 'background:rgba(214,178,94,.14);border:1px solid #d6b25e;' : 'border:1px solid transparent;'}">
     <span style="width:6px;align-self:stretch;border-radius:3px;background:${BL[r.k].c};${r.soon ? 'opacity:.4' : ''}"></span>
     <span style="color:#f1dc9c">${ico(BL[r.k].i, 26)}</span>
     <span style="flex:1"><b class="gr" style="font-size:18px">${r.n || BL[r.k].n}</b><br><span style="font:500 11.5px Archivo;color:#a8986f">${r.d || BL[r.k].d}</span>${r.extra || ''}</span>
     ${r.tag ? `<span class="tag" style="position:static;background:${r.tagc || '#2a2418'};color:#d6b25e;border:1px solid #4a3c20">${r.tag}</span>` : `<span style="font:700 12px Archivo;color:#17100a;background:linear-gradient(#f1dc9c,#c9a24c);border-radius:6px;padding:6px 12px">${r.btn || 'Add'}</span>`}</div>`).join('');
  add(`<div class="abs" style="left:${x}px;top:${y}px;width:${o.w || 420}px;border-radius:14px;background:#0d0b08;border:2px solid #d6b25e;box-shadow:0 0 0 3px #000,0 18px 40px rgba(0,0,0,.8);padding:14px 12px 12px;z-index:5">
    <i style="position:absolute;left:${o.notch ?? 40}px;top:-11px;border:10px solid transparent;border-top:0;border-bottom:10px solid #d6b25e"></i>
    <div class="gr" style="font-size:20px;color:#f1dc9c;padding:0 6px 8px">${o.title}</div>${rows}
    ${o.sep ? `<div style="font:700 10px Archivo;letter-spacing:.12em;color:#6f6a5a;padding:10px 6px 2px">${o.sep}</div>` : ''}${o.rows2 || ''}
    <div style="border-top:1px solid #2a2418;margin-top:10px;padding:10px 6px 2px;font:500 11.5px/1.45 Archivo;color:#a8986f">${o.foot}</div></div>`);
}

/* ---------- shared states ---------- */
const S_FULL = {
  pre: [{ k: 'gate', on: false }, { k: 'comp' }, { k: 'boost', on: false }, { k: 'drive' }, null],
  amp: { sub: 'ch 2' }, cab: { sub: 'on' }, eq: { sub: 'on' },
  post: [{ k: 'trem', on: false }, { k: 'mod', name: 'Chorus', sub: 'mod' }, { k: 'delay' }, { k: 'reverb' }, null],
};

const VIEWS = {
  'A-main'() { topBar(); toolsBar(); railA(S_FULL, 'amp'); ampPage({ ch: 2 }); presetBar('Amp'); },
  'B-main'() { topBar(); toolsBar(); railB(S_FULL, 'amp'); ampPage({ ch: 2, y: 262, h: 138 }); presetBar('Amp'); },
  'C-main'() { topBar(); toolsBar(); railC(S_FULL, 'amp'); ampPage({ ch: 2 }); presetBar('Amp'); },
  'A-cab'() { topBar(); toolsBar(); railA(S_FULL, 'cab'); cabPage(244); presetBar('Cab'); },
  'A-cab-bypassed'() { const S = { ...S_FULL, cab: { sub: 'NAM', on: false } }; topBar(); toolsBar(); railA(S, 'cab'); cabPage(244, { bypass: 1 }); presetBar('Cab'); },
  'A-pre-picker'() {
    const S = { ...S_FULL, pre: [{ k: 'comp' }, { k: 'drive' }, null, null, null], post: [{ k: 'mod', name: 'Chorus', sub: 'mod' }, { k: 'delay' }, { k: 'reverb' }, null, null] };
    topBar(); toolsBar(); const g = railA(S, 'drive'); pedalPage('drive', 244, .55); presetBar('Drive');
    // re-draw the open slot on top
    const px = g.xs[0] + 12 + 2 * (g.sw + g.gap); slot(px, g.sy, g.sw, g.sh, null, { open: 1 });
    picker(g.xs[0] - 4, g.gy + g.gh + 14, {
      title: 'Add to Pre-FX', notch: 188, w: 430,
      rows: [{ k: 'gate' }, { k: 'boost' }, { k: 'dist', soon: 1, tag: 'Coming', n: 'Distortion', d: 'Harder, tighter clipping than Drive' }],
      sep: 'ALREADY IN THIS SECTION',
      rows2: [{ k: 'comp', tag: 'Slot 1' }, { k: 'drive', tag: 'Slot 2' }].map(r => `<div style="display:flex;align-items:center;gap:11px;padding:6px 12px;opacity:.55"><span style="color:#f1dc9c">${ico(BL[r.k].i, 20)}</span><b class="gr" style="font-size:16px;flex:1">${BL[r.k].n}</b><span style="font:700 10px Archivo;color:#d6b25e;letter-spacing:.06em">${r.tag.toUpperCase()}</span></div>`).join(''),
      foot: 'Remove an effect any time; its knob settings are kept for when you add it back.<br>▢ <b style="color:#cdbf94">Show every effect</b> (for a delay or chorus before the amp).'
    });
  },
  'A-post-picker'() {
    const S = { ...S_FULL, pre: [{ k: 'gate' }, { k: 'comp' }, { k: 'boost', on: false }, { k: 'drive' }, null], post: [{ k: 'mod', name: 'Chorus', sub: 'mod' }, { k: 'delay' }, { k: 'reverb' }, null, null] };
    topBar(); toolsBar(); const g = railA(S, 'mod'); pedalPage('mod', 244, .55); presetBar('Mod');
    const px = g.xs[4] + 12 + 3 * (g.sw + g.gap); slot(px, g.sy, g.sw, g.sh, null, { open: 1 });
    const chip = (t, on) => `<span style="display:inline-block;margin-right:6px;font:700 12px Archivo;padding:6px 12px;border-radius:6px;${on ? 'background:linear-gradient(#f1dc9c,#c9a24c);color:#17100a' : 'background:#17130d;color:#a8986f;border:1px solid #4a3c20'}">${t}</span>`;
    picker(g.xs[4] - 176, g.gy + g.gh + 14, {
      title: 'Add to Post-FX', notch: 434, w: 470,
      rows: [{ k: 'trem' }, {
        k: 'mod', n: 'Modulation', hl: 1, tag: 'Slot 1', d: 'One unit with three modes. It sits in slot 1 and runs one mode at a time.',
        extra: `<div style="margin-top:8px">${chip('Chorus', 1)}${chip('Flanger')}${chip('Phaser')}</div>`
      }],
      sep: 'ALREADY IN THIS SECTION',
      rows2: [{ k: 'delay', tag: 'Slot 2' }, { k: 'reverb', tag: 'Slot 3' }].map(r => `<div style="display:flex;align-items:center;gap:11px;padding:6px 12px;opacity:.55"><span style="color:#f1dc9c">${ico(BL[r.k].i, 20)}</span><b class="gr" style="font-size:16px;flex:1">${BL[r.k].n}</b><span style="font:700 10px Archivo;color:#d6b25e;letter-spacing:.06em">${r.tag.toUpperCase()}</span></div>`).join(''),
      foot: 'Picking Flanger here just switches slot 1\'s mode. Want a chorus <i>and</i> a flanger together? That needs a second modulation unit (planned, small).'
    });
  },
  'A-legacy'() {
    const S = { ...S_FULL, pre: [{ k: 'gate' }, { k: 'comp' }, { k: 'drive' }, { k: 'delay', tag: 'CUSTOM', tagc: '#ffb08a' }, { k: 'mod', name: 'Chorus', tag: 'CUSTOM', tagc: '#ffb08a' }], post: [{ k: 'trem', on: false }, { k: 'reverb' }, null] };
    topBar(); toolsBar(); const g = railA(S, 'amp'); ampPage({ ch: 2 }); presetBar('Amp');
    add(`<div class="abs" style="left:48px;top:236px;width:520px;padding:10px 14px;border-radius:10px;background:#0b0907;border:2px solid #ffb08a;box-shadow:0 8px 20px #000;z-index:4;font:500 12.5px/1.4 Archivo;color:#e8dcb8"><b class="gr" style="font-size:17px;color:#f1dc9c">An older rig, kept exactly as it sounds.</b><br>Delay and Chorus sit before the amp in this rig, so they stay there and are marked Custom. <span style="display:inline-block;margin-left:6px;font:700 12px Archivo;padding:5px 10px;border-radius:6px;background:linear-gradient(#f1dc9c,#c9a24c);color:#17100a">Tidy up</span> moves them after the cab (you hear the difference).<i style="position:absolute;left:230px;top:-9px;border:8px solid transparent;border-top:0;border-bottom:8px solid #ffb08a"></i></div>`);
  },
  'A-nam'() {
    const S = { ...S_FULL, amp: { sub: 'NAM' }, cab: { sub: 'bypassed', on: false } };
    topBar(); toolsBar(); railA(S, 'amp');
    ampPage({ ch: 1, nam: 1, ch1gain: ['Input', '+2.0 dB', .58, ['-12', '0', '+12']], ch2gain: ['Input', '0.0 dB', .5, ['-12', '0', '+12']], v1: .7, v1s: '7.0', ch1src: 'NAM · amp + cab', ch2src: 'NAM · amp only' });
    presetBar('Amp');
    // callout pointing at the Cab slot
    add(`<div class="abs" style="left:560px;top:236px;width:236px;padding:8px 10px;border-radius:8px;background:#0b0907;border:1.5px solid #d6b25e;font:600 11.5px/1.35 Archivo;color:#f1dc9c;z-index:4;box-shadow:0 6px 16px #000">This profile includes a cab, so Cab is bypassed. Channel 2 brings it back.<i style="position:absolute;left:78px;top:-8px;border:8px solid transparent;border-top:0;border-bottom:8px solid #d6b25e"></i></div>`);
  },
};
(VIEWS[view] || VIEWS['A-main'])();
document.title = view;

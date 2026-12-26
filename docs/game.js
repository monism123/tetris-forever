import { TURNS, FULL, key } from './engine.js';
const $ = id => document.getElementById(id), COLOR = ['#3cc6e0', '#f7cf3a', '#b765ea', '#46cf6e', '#ee3f4c', '#4b74ff', '#ff9430'];
const NAMES = 'IOTSZJL', FACE = [0, 2, 3, 7, 9, 11, 15], calm = matchMedia('(prefers-reduced-motion: reduce)').matches;
const left = (bag, p) => bag & ~(1 << p) || FULL, clock = () => performance.now();

// ---- the game. board: what the bot sees. rows: the same, with colours. UP/RIGHT/DOWN/LEFT: joined to that neighbour.
const UP = 1, RIGHT = 2, DOWN = 4, LEFT = 8;
let board = Array(10).fill(0), bag = FULL, rows = [], pieces = 0, lines = 0, over = false, broken = '', ready = false;
let auto = false, autoFrom = 0, due = 0, wish = FULL, queue = [], fall = null, since = 0, nudged = false, readyAt = 0; const GIVE_UP = 30000;
const answers = new Map(), times = globalThis.replyTimes = { count: 0, waited: 0, total: 0, worst: 0 };

const bot = new Worker(new URL('bot.js', import.meta.url), { type: 'module' });
const tell = need => bot.postMessage({ board, bag, auto, need });
bot.onmessage = ({ data: m }) => {
  if (m.type === 'answers') answers.set(m.key, m);
  if (m.type === 'progress') $('load').firstChild.style.transform = `scaleX(${m.part || .5})`;
  if (m.type === 'ready') { ready = true; readyAt = clock(); $('load').hidden = true; globalThis.loaded = m; }
  if (m.type === 'broken') { broken = m.why; }
  wake();
};
bot.onerror = x => { broken = x.message || 'the bot\'s thread did not start'; wake(); };
tell();

function say(text) { $('end').textContent = text; $('end').hidden = false; }
function stop(text) { if (over) return; over = true; $('share').hidden = true; queue = []; setAuto(false); say(text); $('load').hidden = true; buttons(); bot.terminate(); }

// Send p as the next piece. The bot has never seen the queue: it is asked about one piece at a time.
function send(p) { if (over || !(wish >> p & 1)) return; if (auto) setAuto(false); wish = left(wish, p); queue.push(p); buttons(); wake(); }
function sendNasty() { if (over || queue.length > 6) return; if (auto) setAuto(false); queue.push(-1); wake(); } // -1: chosen when its turn comes
function rewish() { wish = queue.reduce((b, p) => p < 0 ? b : left(b, p), fall ? left(fall.bag, fall.a.p) : bag); }
function setAuto(on) {
  if (on === auto || on && over) return; auto = on; $('auto').setAttribute('aria-pressed', on);
  if (on) { autoFrom = clock(); due = 0; queue = []; } rewish();
  tell(); buttons(); wake();
}
const pace = t => Math.max(9, 150 * Math.exp(-(t - autoFrom) / 1100)); // ms from one piece to the next in autoplay

// One step of the game. Returns true when a drop began or landed.
function step(t) {
  if (over) return false;
  if (fall) { if (t < fall.t0 + fall.ms) return false; land(t); return true; }
  if (!auto && !queue.length || auto && t < due) return false;
  const k = key(board, bag), m = answers.get(k);
  if (!m) {
    if (broken) { stop(`The bot could not load (${broken}). Reload the page to try again.`); return false; }
    since ||= t; if (ready && !nudged && t - since > 200) { nudged = true; tell(true); }
    if (!ready) { if (t - since > 250) $('load').hidden = false; }
    else if (t - readyAt > GIVE_UP && t - since > GIVE_UP) stop(`The bot found no safe drop in ${GIVE_UP / 1000} seconds. It lost after ${pieces.toLocaleString('en')} pieces.`);
    else if (t - readyAt > 2000 && t - since > 2000) say(`The bot is looking for a safe drop: ${Math.floor((t - since) / 1000)} s`);
    return false;
  }
  let p = auto ? m.nasty : queue.shift(); if (p < 0) p = m.nasty;
  if (!(bag >> p & 1)) { rewish(); buttons(); return true; } // clicked after a "nastiest" that took the same piece
  const a = m.answers[p], wait = since ? t - since : 0;
  since = 0; nudged = false; times.count++; times.total += wait; if (wait) times.waited++; times.worst = Math.max(times.worst, wait);
  $('end').hidden = true;
  if (!a) { stop(`The bot found no safe drop for this ${NAMES[p]}. It lost after ${pieces.toLocaleString('en')} pieces.`); return false; }
  $('load').hidden = true;
  const fast = auto && pace(t) < 90, far = 20 - a.y;
  fall = { a, bag, t0: t, fast, ms: fast || calm ? 0 : (70 + 34 * Math.sqrt(far) * 1.500) * (queue.length || auto ? .55 : 1) };
  if (auto) { due = Math.max(due, t - 40) + pace(t); if (fall.ms) due = Math.max(due, t + fall.ms); }
  rewish(); look(a.x + 1, a.y); if (!auto) buttons(); if (!fall.ms) land(t); return true;
}
function land(t) {
  const { a, fast } = fall, shape = TURNS[a.turn], hue = COLOR[a.p]; fall = null;
  const has = (x, y) => y >= 0 && y < shape.length && x >= 0 && x < 4 && shape[y] >> x & 1;
  shape.forEach((r, y) => { const row = rows[a.y + y] ||= { cells: Array(10).fill(null), from: 0, t0: 0, ms: 1 };
    for (let x = 0; x < 4; x++) if (r >> x & 1) { if (row.cells[a.x + x]) stop('This page has a bug: the drop shown is not the drop played.');
      row.cells[a.x + x] = { hue, join: (has(x, y + 1) ? UP : 0) | (has(x + 1, y) ? RIGHT : 0) | (has(x, y - 1) ? DOWN : 0) | (has(x - 1, y) ? LEFT : 0) }; } });
  for (let y = 0; y < rows.length; y++) rows[y] ||= { cells: Array(10).fill(null), from: 0, t0: 0, ms: 1 };
  fx.streaks.push({ a, t, hue, ms: fast ? 90 : 200, soft: fast ? .16 : .34 }); if (fx.streaks.length > 12) fx.streaks.shift();
  if (!fast) { fx.bump = { t, by: Math.min(1, (20 - a.y) / 14) }; if (!calm) dust(a, shape, t); }
  const mid = a.x + 1, kept = []; let gone = 0;
  rows.forEach((row, y) => {
    if (row.cells.every(c => c)) { gone++; if (!fast && !calm) fx.gone.push({ y, t, mid, cells: row.cells }); for (const [r, side] of [[rows[y - 1], UP], [rows[y + 1], DOWN]]) r?.cells.forEach(c => { if (c) c.join &= ~side; }); return; }
    if (gone && !fast && !calm) { row.from = gone + drift(row, t); row.t0 = t + 130; row.ms = 170 + 25 * gone; } kept.push(row);
  });
  if (gone && !fast && !calm) { for (const g of fx.gone) if (g.t === t) burst(g, t); fx.bump = { t, by: 1 + gone * .35 }; navigator.vibrate?.(8 * gone); smile(); }
  rows = kept; bag = left(bag, a.p); board = a.board; pieces++; lines += gone;
  // the picture and the bot's board must be the same thing
  for (let x = 0; x < 10; x++) { let c = 0; rows.forEach((r, y) => { if (r.cells[x]) c |= 1 << y; }); if (c !== board[x]) { stop('This page has a bug: the picture and the bot\'s board differ.'); break; } }
  if (gone !== a.lines && !over) stop('This page has a bug: the number of lines differs.');
  if (answers.size > 6000) for (const old of answers.keys()) { answers.delete(old); if (answers.size <= 4000) break; } // the oldest go first
  rewish(); tell(!answers.has(key(board, bag))); count(); buttons(bag === FULL);
}
const drift = (row, t) => row.from * (1 - fell(Math.max(0, Math.min(1, (t - row.t0) / row.ms))));
const fell = u => u < .7 ? (u / .7) ** 2 : 1 - .09 * Math.sin((u - .7) / .3 * Math.PI);

// ---- the picture
const fx = { streaks: [], gone: [], bits: [], bump: null }, cv = $('board'), g = cv.getContext('2d'); let U = 20;
function burst(row, t) { row.cells.forEach((c, x) => { for (let i = 0; i < 3; i++) fx.bits.push({ x: x + Math.random(), y: row.y + Math.random(), vx: (x - row.mid) * 1.300 + (Math.random() - .5) * 9, vy: 3 + Math.random() * 9, t: t + Math.abs(x - row.mid) * 13, ms: 480, s: .16 + Math.random() * .16, hue: c.hue }); }); }
function dust(a, shape, t) { for (let x = 0; x < 4; x++) { const y = shape.findIndex(r => r >> x & 1); if (y < 0) continue; for (let i = 0; i < 2; i++) fx.bits.push({ x: a.x + x + Math.random(), y: a.y + y + .05, vx: (Math.random() - .5) * 8, vy: 1 + Math.random() * 3, t, ms: 260, s: .11, hue: '#f6ecd9' }); } }
function cell(x, y, join, hue, grow = 1) { // x, y in cells, y from the bottom
  const i = U * .045, r = U * .24, X = x * U, Y = Math.round((19 - y) * U), l = join & LEFT ? 0 : i, t = join & UP ? 0 : i, b = join & DOWN ? 0 : i, R = join & RIGHT ? 0 : i;
  const w = U - l - R, h = U - t - b, c = (p, q) => join & p || join & q ? 0 : r;
  g.fillStyle = hue; g.beginPath();
  if (grow < 1) { const s = U * grow; g.roundRect(X + (U - s) / 2, Y + (U - s) / 2, s, s, r * grow); g.fill(); return; }
  g.roundRect(X + l, Y + t, w, h, [c(UP, LEFT), c(UP, RIGHT), c(DOWN, RIGHT), c(DOWN, LEFT)]); g.fill();
  if (!(join & UP)) { g.fillStyle = '#ffffff59'; g.beginPath(); const e = c(UP, LEFT) * .7, f = c(UP, RIGHT) * .7; g.rect(X + l + e, Y + t, w - e - f, U * .09); g.fill(); }
  if (!(join & DOWN)) { g.fillStyle = '#0000003d'; g.beginPath(); g.roundRect(X + l, Y + U - b - U * .15, w, U * .15, [0, 0, c(DOWN, RIGHT), c(DOWN, LEFT)]); g.fill(); }
}
function piece(p, turn, x, y) { const s = TURNS[turn], at = (i, j) => s[j] >> i & 1; s.forEach((r, j) => { for (let i = 0; i < 4; i++) if (r >> i & 1) cell(x + i, y + j, (at(i, j + 1) ? UP : 0) | (at(i + 1, j) ? RIGHT : 0) | (at(i, j - 1) ? DOWN : 0) | (i && at(i - 1, j) ? LEFT : 0), COLOR[p]); }); }
function size() { const d = Math.min(devicePixelRatio || 1, 2.500), w = Math.max(10, Math.round(cv.clientWidth * d / 10) * 10); if (cv.width !== w) { cv.width = w; cv.height = w * 2; } U = w / 10; }
function draw(t) { // returns true while something still moves
  g.setTransform(1, 0, 0, 1, 0, 0); g.clearRect(0, 0, cv.width, cv.height);
  g.fillStyle = '#ffffff0b'; for (let x = 1; x < 10; x++) for (let y = 1; y < 20; y++) g.fillRect(x * U - U * .05, y * U - U * .05, U * .1, U * .1);
  let busy = false;
  if (fx.bump) { const u = (t - fx.bump.t) / 190; if (u >= 1) fx.bump = null; else { busy = true; g.translate(0, Math.sin(u * Math.PI) * (1 - u) * U * .22 * fx.bump.by); } }
  fx.streaks = fx.streaks.filter(s => t - s.t < s.ms);
  for (const s of fx.streaks) { busy = true; const f = (1 - (t - s.t) / s.ms) * s.soft, sh = TURNS[s.a.turn];
    for (let x = 0; x < 4; x++) { let y = -1; sh.forEach((r, j) => { if (r >> x & 1) y = j; }); if (y < 0) continue; const b = (19 - s.a.y - y) * U, k = g.createLinearGradient(0, 0, 0, b); k.addColorStop(0, '#0000'); k.addColorStop(1, s.hue); g.globalAlpha = f; g.fillStyle = k; g.fillRect((s.a.x + x) * U, 0, U, b); } g.globalAlpha = 1; }
  rows.forEach((row, y) => { let o = 0; if (row.from) { if (t < row.t0 + row.ms) { o = drift(row, t); busy = true; } else row.from = 0; } row.cells.forEach((c, x) => { if (c) cell(x, y + o, c.join, c.hue); }); });
  fx.gone = fx.gone.filter(r => t - r.t < 300);
  for (const r of fx.gone) { busy = true; r.cells.forEach((c, x) => { const u = (t - r.t - Math.abs(x - r.mid) * 13) / 130; if (u < 1) cell(x, r.y, 0, '#fff6e6', u < 0 ? 1 : .99 * (1 - u * u)); }); }
  fx.bits = fx.bits.filter(b => t - b.t < b.ms).slice(-400);
  for (const b of fx.bits) { busy = true; const s = (t - b.t) / 1000; if (s < 0) continue; const z = b.s * U * (1 - (t - b.t) / b.ms); g.fillStyle = b.hue; g.fillRect((b.x + b.vx * s) * U - z / 2, (20 - b.y - b.vy * s + 16 * s * s) * U - z / 2, z, z); }
  if (fall) { busy = true; const u = Math.min(1, (t - fall.t0) / fall.ms), top = 20 - TURNS[fall.a.turn].length + 1; piece(fall.a.p, fall.a.turn, fall.a.x, top + (fall.a.y - top) * u ** 1.900); }
  return busy;
}
let frame = 0; const wake = () => { frame ||= requestAnimationFrame(tick); };
function tick() {
  frame = 0; const t = clock(); let n = 0; while (step(t) && n++ < 6);
  const busy = draw(t); if (busy || auto || !over && queue.length) wake();
}

// ---- eyes, counters, buttons
function look(x, y) { const dx = Math.max(-1, Math.min(1, (x - 4.500) / 4)), dy = Math.max(.2, 1 - y / 22); $('pupils').style.transform = `translate(${dx * 5}px,${dy * 6}px)`; }
let smiling = 0; function smile() { $('eyes').classList.add('happy'); clearTimeout(smiling); smiling = setTimeout(() => $('eyes').classList.remove('happy'), 420); }
addEventListener('pointermove', e => { if (auto || fall || e.pointerType !== 'mouse') return; const r = cv.getBoundingClientRect(); look(4.500 + (e.clientX - r.left - r.width / 2) / innerWidth * 10, 20 - (e.clientY - r.top) / r.height * 20); });
function count() { $('pieces').textContent = pieces.toLocaleString('en'); $('lines').textContent = lines.toLocaleString('en'); if (pieces >= 50) $('share').hidden = over; }
// ---- share: phones open their own menu, computers copy the line
const link = () => new URL('.', document.querySelector('meta[property="og:image"]').content).href, handheld = matchMedia('(pointer: coarse)').matches; let told = 0;
const boast = () => `i sent this tetris bot ${pieces.toLocaleString('en')} pieces and it's still alive`;
$('share').onclick = async () => {
  const note = t => { $('share').textContent = t; clearTimeout(told); told = setTimeout(() => { $('share').textContent = 'Share'; }, 1600); };
  try {
    if (handheld && navigator.share) await navigator.share({ text: boast(), url: link() });
    else { await navigator.clipboard.writeText(`${boast()} ${link()}`); note('Copied'); }
  } catch (x) { if (x.name !== 'AbortError') note("Couldn't share"); }
};
$('bag').innerHTML = [...NAMES].map((n, p) => { const s = TURNS[FACE[p]], w = Math.max(...s).toString(2).length, on = (x, y) => s[y] >> x & 1; let d = '';
  s.forEach((r, y) => { for (let x = 0; x < 4; x++) if (r >> x & 1) { d += `M${x + .5} ${1.500 - y}h0`; if (on(x + 1, y)) d += `h1`; if (on(x, y + 1)) d += `M${x + .5} ${1.500 - y}v-1`; } });
  if (p === 1) d += 'M1 1h0';
  return `<button aria-label="Send ${n}"><kbd>${p + 1}</kbd><svg viewBox="${w / 2 - 2} ${s.length === 1 ? .5 : 0} 4 2" fill="none" stroke="${COLOR[p]}" stroke-width=".94" stroke-linecap="round" stroke-linejoin="round"><path d="${d}"/></svg></button>`; }).join('');
const keys = [...$('bag').children]; let shown = -1;
function buttons(fresh) {
  const m = over ? 0 : wish; if (m !== shown) { shown = m; keys.forEach((b, p) => { b.disabled = !(m >> p & 1); }); }
  $('nasty').disabled = $('auto').disabled = over;
  if (fresh && !auto) { $('bag').classList.remove('new'); void $('bag').offsetWidth; $('bag').classList.add('new'); }
}
const press = (el, act) => { el.addEventListener('pointerdown', e => { if (e.button === 0) act(); }); el.addEventListener('click', e => { if (!e.detail) act(); }); };
keys.forEach((b, p) => press(b, () => send(p))); press($('nasty'), sendNasty); press($('auto'), () => setAuto(!auto));
addEventListener('keydown', e => { if (e.ctrlKey || e.metaKey || e.altKey || e.repeat) return;
  if (e.key >= '1' && e.key <= '7') send(e.key - 1); else if (e.key === '8' || e.key === ' ' && e.target === document.body) { e.preventDefault(); sendNasty(); } else if (e.key.toLowerCase() === 'a') setAuto(!auto); });
document.addEventListener('visibilitychange', () => { due = 0; if (!document.hidden) wake(); });
new ResizeObserver(() => { size(); wake(); }).observe(cv);
size(); look(4.500, 0); wake();

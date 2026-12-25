// The bot's thread. It is told the position, answers every piece that could come next, then thinks ahead.
import { engine, walkFirstBag, key, FULL } from './engine.js';
let e, ready = false, now = null, turn = 0, running = false;
const known = new Map(), told = new Map(), chan = new MessageChannel(), waiting = [];
chan.port1.onmessage = () => waiting.shift()();
const breathe = () => new Promise(r => { waiting.push(r); chan.port2.postMessage(0); });
const left = (bag, p) => bag & ~(1 << p) || FULL;

// The drop for piece p: from memory, or searched in small slices so that a new message is seen at once.
// undefined: can't know yet (the set is still loading) or the visitor moved on.
async function reply(s, p, mine) {
  const k = key(s.board, s.bag) + p;
  if (known.has(k)) return known.get(k);
  if (!ready) return undefined;
  for (;;) {
    const r = e.reply(s.board, s.bag, p, 3000);
    if (r !== undefined) { if (r) r.ugly = e.ugly(r.board); known.set(k, r); return r; }
    await breathe(); if (mine !== turn) return undefined;
  }
}
// All answers for a position, and the nastiest piece: the one after which the board can look worst within two pieces.
async function tell(s, mine) {
  const k = key(s.board, s.bag); if (told.has(k)) return told.get(k);
  const answers = {}; let nasty = -1, worst = -Infinity;
  for (let p = 0; p < 7; p++) if (s.bag >> p & 1) {
    const r = answers[p] = await reply(s, p, mine); if (r === undefined) return null;
    let v = r ? r.ugly : Infinity; const bag = s.bag & ~(1 << p);
    if (r && bag) for (let q = 0; q < 7; q++) if (bag >> q & 1) { const t = await reply({ board: r.board, bag }, q, mine); if (t === undefined) return null; v = Math.max(v, t ? t.ugly : Infinity); }
    v += Math.random() * 25;
    if (v > worst) { worst = v; nasty = p; }
  }
  const m = { type: 'answers', key: k, answers, nasty }; told.set(k, m); postMessage(m);
  return m;
}
const after = (s, m, p) => m.answers[p] && { board: m.answers[p].board, bag: left(s.bag, p) };

async function think() {
  if (running) return; running = true;
  while (now) {
    const mine = turn, s0 = now;
    if (known.size > 60000) known.clear();
    if (told.size > 20000) told.clear();
    if (s0.auto) { // follow the villain's line
      let s = s0;
      for (let i = 0; i < 24 && s && mine === turn; i++) { const m = await tell(s, mine); s = m && after(s, m, m.nasty); }
    } else { // look at every order of the next three pieces
      const todo = [{ ...s0, depth: 0 }], met = new Set();
      for (const s of todo) {
        const m = await tell(s, mine); if (mine !== turn) break;
        if (m && s.depth < 3) for (const p in m.answers) { const t = after(s, m, +p), k = t && key(t.board, t.bag); if (t && !met.has(k)) { met.add(k); todo.push({ ...t, depth: s.depth + 1 }); } }
        await breathe(); if (mine !== turn) break;
      }
    }
    if (mine === turn) now = null;
  }
  running = false;
}
let last = null;
onmessage = ({ data }) => { now = last = data; turn++; if (data.need) told.delete(key(now.board, now.bag)); think(); };

function openBook(bytes) {
  let i = 0;
  walkFirstBag((board, bag, p) => { const c = bytes[i++], r = e.drop(board, Math.floor(c / 10), c % 10);
    const a = { p, turn: Math.floor(c / 10), x: c % 10, y: r.y, lines: r.lines, board: r.board }; a.ugly = e.ugly(a.board); known.set(key(board, bag) + p, a); return a; });
  postMessage({ type: 'book' }); again();
}
const again = () => { if (last) { now = last; turn++; think(); } };

async function start() {
  const t0 = performance.now(), got = async u => { const r = await fetch(u); if (!r.ok) throw Error(`${u}: HTTP ${r.status}`); return r; };
  const set = got('set.bin'); set.catch(() => 0);
  e = await engine(await (await got('bot.wasm')).arrayBuffer(), 20);
  const r = await set, size = +r.headers.get('content-length') || 0; let n = 0;
  const count = new TransformStream({ transform(c, t) { n += c.length; postMessage({ type: 'progress', part: size ? Math.min(1, n / size) : 0 }); t.enqueue(c); } });
  const from = r.body.pipeThrough(count).pipeThrough(new DecompressionStream('gzip')).getReader();
  const total = await e.load((async function* () { for (;;) { const { done, value } = await from.read(); if (done) return; yield value; await breathe(); } })(), openBook);
  ready = true; postMessage({ type: 'ready', boards: total, ms: performance.now() - t0, memory: e.w.memory.buffer.byteLength }); again();
}
start().catch(x => postMessage({ type: 'broken', why: String(x.message || x) }));

// Thin layer over bot.wasm, used by the worker (bot.js), the encoder and the tests.
// set.bin, gunzipped: "TK2\n", number of boards (u32), length of the book (u32), the book, then the boards (see tools/encode.mjs).
export const FULL = 127, key = (board, bag) => board.join() + '/' + bag;

// Every turn of I O T S Z J L, as rows from the bottom up, leftmost cell = 1 (same table and order as core.rs).
export const TURNS = [[15], [1, 1, 1, 1], [3, 3], [7, 2], [1, 3, 1], [2, 7], [2, 3, 2], [3, 6], [2, 3, 1], [6, 3], [1, 3, 2],
  [7, 1], [1, 1, 3], [4, 7], [3, 2, 2], [7, 4], [3, 1, 1], [1, 7], [2, 2, 3]];

// The book: the bot's drops for every order of the first bag, one byte (turn * 10 + column) per question, so play can start
// before the set has arrived. ask(board, bag, p) gives {turn, x, board}; the walk visits the questions in a fixed order.
export function walkFirstBag(ask) {
  const todo = [{ board: Array(10).fill(0), bag: FULL }], seen = new Set();
  for (const s of todo) for (let p = 0; p < 7; p++) if (s.bag >> p & 1) {
    const r = ask(s.board, s.bag, p), bag = s.bag & ~(1 << p), k = r && key(r.board, bag);
    if (r && bag && !seen.has(k)) { seen.add(k); todo.push({ board: r.board, bag }); }
  }
}

export async function engine(wasm, memoBits = 19) {
  const { instance: { exports: w } } = await WebAssembly.instantiate(wasm, {});
  w.init(memoBits);
  const put = b => new Uint32Array(w.memory.buffer, w.board(), 10).set(b);
  const get = () => Array.from(new Uint32Array(w.memory.buffer, w.board(), 10));
  const move = (r, p) => r < 0 ? null : { p, turn: r & 255, x: r >> 8 & 255, y: r >> 16 & 255, lines: r >> 24, board: get() };
  return {
    w, put, get,
    // chunks: async iterable of Uint8Array, already gunzipped. onBook(bytes) is called as soon as the book is in.
    async load(chunks, onBook) {
      let head = new Uint8Array(0), total = -1;
      for await (let c of chunks) {
        if (total < 0) {
          const all = new Uint8Array(head.length + c.length); all.set(head); all.set(c, head.length); head = all;
          if (head.length < 12) continue;
          if (String.fromCharCode(...head.subarray(0, 4)) !== 'TK2\n') throw Error('not a set file');
          const v = new DataView(head.buffer), end = 12 + v.getUint32(8, true); if (head.length < end) continue;
          total = v.getUint32(4, true); onBook?.(head.slice(12, end)); w.set_begin(total); c = head.subarray(end);
        }
        for (let i = 0; i < c.length; i += 65536) { const d = c.subarray(i, i + 65536); new Uint8Array(w.memory.buffer, w.input(), 65536).set(d); w.set_feed(d.length); }
      }
      if (total < 0 || w.set_size() !== total) throw Error('the set file is damaged');
      return total;
    },
    // 1 good, 0 not good, -1 ran out of budget: call again, it goes on where it was
    solve(board, bag, budget = 1e9) { put(board); return w.solve(bag, budget); },
    // {p, turn, x, y, lines, board}, null when there is no good drop, undefined when out of budget
    reply(board, bag, p, budget = 1e9) { put(board); const r = w.reply(bag, p, budget); return r === -2 ? undefined : move(r, p); },
    drop(board, turn, x) { put(board); const r = w.drop_at(turn, x); return r < 0 ? null : { y: r & 255, lines: r >> 8, board: get() }; },
    listed(board) { put(board); return !!w.listed(); },
    ugly(board) { put(board); return w.ugly(); },
  };
}

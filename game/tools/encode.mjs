// node tools/encode.mjs SET.txt[.gz]   ->  web/set.bin
// SET: one board per line, 10 column masks, bit 0 = bottom row; one of each mirror pair is enough.
// set.bin: gzip of ["TK2\n", number of boards (u32), length of the book (u32), the book (see web/engine.js), differences of the sorted names, 7 bits a byte, low bits first].
// Name: gaps * 2^40 + heights (4 bits each, leftmost column on top); of a board and its mirror image the smaller name.
import fs from 'fs'; import zlib from 'zlib'; import { engine, walkFirstBag } from '../web/engine.js';
const src = process.argv[2], out = process.argv[3] || new URL('../web/set.bin', import.meta.url);
let raw = fs.readFileSync(src); if (raw[0] === 31 && raw[1] === 139) raw = zlib.gunzipSync(raw);
function name(r) { let k = 0, g = 0, n = 0;
  for (let c = 0; c < 10; c++) { const h = 32 - Math.clz32(r[c]); if (h > 15) throw Error('column higher than 15'); k = k * 16 + h;
    for (let y = 0; y < h; y++) if (!(r[c] >> y & 1)) { if (++n > 3) throw Error('more than 3 gaps'); g = g * 256 + (c + 1) * 16 + y; } }
  return BigInt(g) << 40n | BigInt(k); }
const names = []; let row = [], v = 0, digit = false;
for (let i = 0; i <= raw.length; i++) { const c = i < raw.length ? raw[i] : 10;
  if (c >= 48 && c <= 57) { v = v * 10 + c - 48; digit = true; continue; }
  if (digit) { row.push(v); v = 0; digit = false; }
  if (c === 10 && row.length) { if (row.length !== 10) throw Error('line without 10 numbers: ' + row); const a = name(row), b = name(row.reverse()); names.push(a < b ? a : b); row = []; } }
const all = BigUint64Array.from(names).sort(), o = Buffer.alloc(all.length * 10); let z = 0, n = 0, last = 0n;
if (all[0] !== 0n) throw Error('the empty board is not in the set');
for (const x of all) { if (n && x === last) continue; const D = x - last; last = x; n++;
  if (D < 2n ** 53n) { let d = Number(D); while (d >= 128) { o[z++] = d % 128 + 128; d = Math.floor(d / 128); } o[z++] = d; }
  else { let d = D; while (d >= 128n) { o[z++] = Number(d & 127n) + 128; d >>= 7n; } o[z++] = Number(d); } }
const pack = book => { const h = Buffer.alloc(12); h.write('TK2\n'); h.writeUInt32LE(n, 4); h.writeUInt32LE(book.length, 8); return Buffer.concat([h, Buffer.from(book), o.subarray(0, z)]); };
const e = await engine(fs.readFileSync(new URL('../web/bot.wasm', import.meta.url)), 20); await e.load([pack([])]);
const book = []; walkFirstBag((b, bag, p) => { const r = e.reply(b, bag, p); if (!r) throw Error('no good drop in the first bag: this set does not hold the empty board'); book.push(r.turn * 10 + r.x); return r; });
const gz = zlib.gzipSync(pack(book), { level: 9, memLevel: 9 }); fs.writeFileSync(out, gz);
console.log(`${names.length} lines, ${n} boards; ${z} bytes of differences, book of ${book.length} drops, ${gz.length} bytes in set.bin (${(gz.length * 8 / n).toFixed(2)} bits a board)`);

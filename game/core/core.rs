// The bot. No crates, no std; one file, compiled to WebAssembly (tools/build.sh).
// Board: 10 columns, bit 0 = bottom row. Pieces I O T S Z J L = 0..6, a bag is a 7-bit mask of the pieces left.
// Name of a board (as in fullcheck.cpp): 10 heights of 4 bits, leftmost column on top, then up to 3 gaps of 8 bits above them.
#![no_std]
#![no_main]
#![allow(static_mut_refs)]
use core::arch::wasm32::{memory_grow, memory_size};
#[panic_handler]
fn panic(_: &core::panic::PanicInfo) -> ! { core::arch::wasm32::unreachable() }

// Turns of each piece as rows from the bottom up, leftmost cell = 1. web/game.js has the same table.
static TURNS: [(u8, [u8; 4]); 19] = [
  (0, [15, 0, 0, 0]), (0, [1, 1, 1, 1]), (1, [3, 3, 0, 0]),
  (2, [7, 2, 0, 0]), (2, [1, 3, 1, 0]), (2, [2, 7, 0, 0]), (2, [2, 3, 2, 0]),
  (3, [3, 6, 0, 0]), (3, [2, 3, 1, 0]), (4, [6, 3, 0, 0]), (4, [1, 3, 2, 0]),
  (5, [7, 1, 0, 0]), (5, [1, 1, 3, 0]), (5, [4, 7, 0, 0]), (5, [3, 2, 2, 0]),
  (6, [7, 4, 0, 0]), (6, [3, 1, 1, 0]), (6, [1, 7, 0, 0]), (6, [2, 2, 3, 0]),
];
const FIRST: [usize; 8] = [0, 2, 3, 7, 9, 11, 15, 19];
#[derive(Clone, Copy)]
struct Shape { w: usize, tall: i32, col: [u32; 4], bot: [i32; 4], len: [i32; 4] }
static mut SHAPE: [Shape; 19] = [Shape { w: 0, tall: 0, col: [0; 4], bot: [0; 4], len: [0; 4] }; 19];

#[derive(Clone, Copy)]
struct Board { c: [u32; 10], h: [i32; 10], gaps: i32 }
const EMPTY: Board = Board { c: [0; 10], h: [0; 10], gaps: 0 };
#[derive(Clone, Copy)]
struct Kid { b: Board, score: i32, turn: u8, x: u8, y: u8, lines: u8, name: u64 }
const NOKID: Kid = Kid { b: EMPTY, score: 0, turn: 0, x: 0, y: 0, lines: 0, name: 0 };
const NONAME: u64 = u64::MAX;

fn measure(b: &mut Board) {
  b.gaps = 0;
  for i in 0..10 { b.h[i] = 32 - b.c[i].leading_zeros() as i32; b.gaps += b.h[i] - b.c[i].count_ones() as i32; }
}
fn drop_piece(b: &Board, turn: usize, x: usize, o: &mut Kid) -> bool {
  let s = unsafe { &SHAPE[turn] };
  if x + s.w > 10 { return false; }
  let mut y = 0;
  for i in 0..s.w { y = y.max(b.h[x + i] - s.bot[i]); }
  if y + s.tall > 20 { return false; }
  o.b = *b; o.turn = turn as u8; o.x = x as u8; o.y = y as u8; o.lines = 0;
  for i in 0..s.w {
    let j = x + i;
    o.b.gaps += y + s.bot[i] - b.h[j];
    o.b.c[j] |= s.col[i] << y; o.b.h[j] = y + s.bot[i] + s.len[i];
  }
  let mut full = u32::MAX;
  for i in 0..10 { full &= o.b.c[i]; }
  if full != 0 {
    while full != 0 {
      let r = 31 - full.leading_zeros(); let low = (1u32 << r) - 1;
      for i in 0..10 { let v = o.b.c[i]; o.b.c[i] = v & low | (v >> 1) & !low; }
      full ^= 1 << r; o.lines += 1;
    }
    measure(&mut o.b);
  }
  true
}
fn name_dir(b: &Board, rev: bool) -> u64 {
  let (mut k, mut g, mut n) = (0u64, 0u64, 0);
  for i in 0..10 {
    let j = if rev { 9 - i } else { i };
    let h = b.h[j];
    if h > 15 { return NONAME; }
    k = k << 4 | h as u64;
    let mut m = !b.c[j] & ((1u32 << h) - 1);
    while m != 0 {
      if n == 3 { return NONAME; }
      g = g << 8 | ((i + 1) * 16) as u64 + m.trailing_zeros() as u64; n += 1; m &= m - 1;
    }
  }
  g << 40 | k
}
// One name for a board and its mirror image.
fn name_either(b: &Board) -> u64 { let (a, c) = (name_dir(b, false), name_dir(b, true)); if a < c { a } else { c } }

// ---- memory
unsafe fn grab(bytes: usize) -> usize {
  let pages = (bytes + 65535) / 65536; let p = memory_grow(0, pages);
  if p == usize::MAX { core::arch::wasm32::unreachable() } p * 65536
}
fn mix(mut x: u64) -> u64 { x ^= x >> 32; x = x.wrapping_mul(0xD6E8FEB86659FD93); x ^= x >> 32; x = x.wrapping_mul(0xD6E8FEB86659FD93); x ^ x >> 32 }

// ---- the set K: a hash table of names (0 = free slot; the empty board, whose name is 0, has its own flag)
static mut KT: usize = 0; static mut KMASK: usize = 0; static mut KZERO: bool = false; static mut KN: u32 = 0;
static mut KTALL: i32 = 0; static mut KGAPS: i32 = 0;
static mut IN: [u8; 65536] = [0; 65536];
static mut ACC: u64 = 0; static mut SHIFT: u32 = 0; static mut LAST: u64 = 0;
#[no_mangle] pub unsafe extern "C" fn input() -> *mut u8 { IN.as_mut_ptr() }
#[no_mangle] pub unsafe extern "C" fn set_begin(n: u32) {
  let mut z = 1024usize; while (z as u64) * 7 < n as u64 * 8 { z *= 2; }
  KT = grab(z * 8); KMASK = z - 1; KZERO = false; KN = 0; KTALL = 0; KGAPS = 0; ACC = 0; SHIFT = 0; LAST = 0;
}
// n bytes of differences between sorted names, 7 bits at a time, low bits first
#[no_mangle] pub unsafe extern "C" fn set_feed(n: usize) {
  let t = KT as *mut u64;
  for i in 0..n {
    let v = IN[i]; ACC |= ((v & 127) as u64) << SHIFT; SHIFT += 7;
    if v < 128 {
      LAST = LAST.wrapping_add(ACC); ACC = 0; SHIFT = 0; KN += 1;
      let k = LAST;
      if k == 0 { KZERO = true; continue; }
      let mut i = mix(k) as usize & KMASK;
      while *t.add(i) != 0 { i = (i + 1) & KMASK; }
      *t.add(i) = k;
      let mut h = k; for _ in 0..10 { KTALL = KTALL.max((h & 15) as i32); h >>= 4; }
      let g = k >> 40; KGAPS = KGAPS.max((g != 0) as i32 + (g > 255) as i32 + (g > 65535) as i32);
    }
  }
}
#[no_mangle] pub unsafe extern "C" fn set_size() -> u32 { KN }
fn in_set(b: &Board) -> bool { unsafe {
  if b.gaps > KGAPS { return false; }
  for i in 0..10 { if b.h[i] > KTALL { return false; } }
  let k = name_either(b);
  if k == 0 { return KZERO; }
  if k == NONAME { return false; }
  let t = KT as *const u64; let mut i = mix(k) as usize & KMASK;
  loop { let v = *t.add(i); if v == k { return true; } if v == 0 { return false; } i = (i + 1) & KMASK; }
} }

// ---- memory of the search: name -> pieces left (bits 0-6), good (bit 7); 0 = free
static mut MK: usize = 0; static mut MV: usize = 0; static mut MMASK: usize = 0; static mut MUSED: usize = 0;
static mut MCAP: usize = 0; // slots there is memory for
static mut FULL: bool = false; static mut WIPED: bool = false; static mut GAPCAP: i32 = 2;
static mut NODES: u64 = 0; static mut LEFT: i32 = 0;
#[no_mangle] pub unsafe extern "C" fn memo(bits: u32) {
  let z = 1usize << bits; if z > MCAP { MK = grab(z * 9); MCAP = z; }
  MV = MK + z * 8; MMASK = z - 1; wipe();
}
unsafe fn wipe() { core::ptr::write_bytes(MV as *mut u8, 0, MMASK + 1); MUSED = 0; FULL = false; }
unsafe fn seen(k: u64, m: u32) -> (usize, u8) {
  let mut i = mix(k ^ (m as u64) << 57 ^ (m as u64) * 0x9E3779B97F4A7C15) as usize & MMASK;
  loop {
    let v = *(MV as *const u8).add(i);
    if v == 0 { return (i, 0); }
    if (v & 127) as u32 == m && *(MK as *const u64).add(i) == k { return (i, v); }
    i = (i + 1) & MMASK;
  }
}
unsafe fn note(k: u64, m: u32, good: bool) {
  let (i, v) = seen(k, m); if v != 0 { return; }
  *(MK as *mut u64).add(i) = k; *(MV as *mut u8).add(i) = m as u8 | (good as u8) << 7;
  MUSED += 1; if MUSED * 4 > (MMASK + 1) * 3 { FULL = true; }
}

// ---- the search
static mut W: [i32; 6] = [60, 0, 1, 1, 0, 3];
static mut ORDER: [u8; 7] = [3, 4, 1, 2, 6, 5, 0];
#[no_mangle] pub unsafe extern "C" fn tune(i: usize, v: i32) { if i < 6 { W[i] = v } else { ORDER[i - 6] = v as u8 } }
fn score(b: &Board) -> i32 { unsafe {
  let (mut sum, mut top, mut bump, mut sq, mut wells) = (0, 0, 0, 0, 0);
  for i in 0..10 {
    let h = b.h[i]; sum += h; top = top.max(h);
    let l = if i > 0 { b.h[i - 1] } else { 99 }; let r = if i < 9 { b.h[i + 1] } else { 99 };
    if i > 0 { let d = (h - l).abs(); bump += d; sq += d * d; }
    let d = l.min(r) - h; if d > 1 { wells += d; }
  }
  W[0] * b.gaps + W[1] * sum + W[2] * bump + W[3] * sq + W[4] * top + W[5] * wells
} }
// Every drop of piece p, best looking first. last: only the boards of K are wanted.
fn kids(b: &Board, p: usize, last: bool, out: &mut [Kid; 34], ix: &mut [u8; 34]) -> usize { unsafe {
  let mut n = 0;
  for t in FIRST[p]..FIRST[p + 1] { for x in 0..=10 - SHAPE[t].w {
    let o = &mut out[n];
    if !drop_piece(b, t, x, o) { continue; }
    if last { if !in_set(&o.b) { continue; } } else { if o.b.gaps > GAPCAP { continue; } o.name = name_dir(&o.b, false); if o.name == NONAME { continue; } }
    o.score = score(&o.b);
    let mut j = n; while j > 0 && out[ix[j - 1] as usize].score > out[n].score { ix[j] = ix[j - 1]; j -= 1; }
    ix[j] = n as u8; n += 1;
  } }
  n
} }
// 1 good, 0 bad, -1 out of time
unsafe fn good(b: &Board, k: u64, m: u32) -> i32 {
  let (_, v) = seen(k, m); if v != 0 { return (v >> 7) as i32; }
  if LEFT <= 0 || FULL { return -1; }
  LEFT -= 1; NODES += 1;
  for i in 0..7 { let p = ORDER[i] as usize; if m >> p & 1 != 0 {
    let r = answer(b, m & !(1 << p), p, None);
    if r == 0 { note(k, m, false); } if r != 1 { return r; }
  } }
  note(k, m, true); 1
}
// Is there a good drop of p, when m is what is left after it?
unsafe fn answer(b: &Board, m: u32, p: usize, out: Option<&mut Kid>) -> i32 {
  if m == 0 && out.is_none() {
    let mut o = NOKID;
    for t in FIRST[p]..FIRST[p + 1] { for x in 0..=10 - SHAPE[t].w { if drop_piece(b, t, x, &mut o) && in_set(&o.b) { return 1; } } }
    return 0;
  }
  let mut o = [NOKID; 34]; let mut ix = [0u8; 34]; let n = kids(b, p, m == 0, &mut o, &mut ix);
  let mut pick = usize::MAX;
  if m == 0 { if n > 0 { pick = ix[0] as usize; } }
  else {
    let mut dead = 0u64;
    for i in 0..n { let j = ix[i] as usize; let (_, v) = seen(o[j].name, m); if v > 127 { pick = j; break; } if v != 0 { dead |= 1 << j; } }
    if pick == usize::MAX { for i in 0..n { let j = ix[i] as usize; if dead >> j & 1 != 0 { continue; }
      let r = good(&o[j].b, o[j].name, m); if r < 0 { return r; } if r == 1 { pick = j; break; } } }
  }
  if pick == usize::MAX { return 0; }
  if let Some(q) = out { *q = o[pick]; }
  1
}

// ---- what JavaScript calls. The board goes in and comes out as 10 column masks at board().
static mut CELLS: [u32; 10] = [0; 10]; static mut KID: Kid = NOKID;
#[no_mangle] pub unsafe extern "C" fn board() -> *mut u32 { CELLS.as_mut_ptr() }
unsafe fn get() -> Board { let mut b = EMPTY; b.c = CELLS; measure(&mut b); b }
#[no_mangle] pub unsafe extern "C" fn init(memo_bits: u32) {
  let _ = memory_size(0);
  for t in 0..19 {
    let s = &mut SHAPE[t]; *s = Shape { w: 0, tall: 0, col: [0; 4], bot: [0; 4], len: [0; 4] };
    for y in 0..4 { for x in 0..4 { if TURNS[t].1[y] >> x & 1 != 0 { s.w = s.w.max(x + 1); s.tall = y as i32 + 1; s.col[x] |= 1 << y; } } }
    for x in 0..s.w { s.bot[x] = s.col[x].trailing_zeros() as i32; s.len[x] = s.col[x].count_ones() as i32; }
  }
  memo(memo_bits);
}
unsafe fn started(budget: i32) { LEFT = budget; if FULL { if WIPED && MMASK + 1 < 1 << 23 { memo((MMASK + 1).trailing_zeros() + 1); } else { wipe(); } WIPED = true; } }
// Is the board good with these pieces left? 1 yes, 0 no, -1 not finished: call again
#[no_mangle] pub unsafe extern "C" fn solve(m: u32, budget: i32) -> i32 {
  started(budget); let b = get(); let k = name_dir(&b, false); if k == NONAME { return 0; }
  let r = good(&b, k, m);
  if r == 0 && GAPCAP == 2 { GAPCAP = 3; wipe(); return -1; }
  if r >= 0 { WIPED = false; GAPCAP = 2; } r
}
// The bot's drop: turn | x<<8 | y<<16 | lines<<24, and the new board at board(). -1 no good drop, -2 not finished: call again
#[no_mangle] pub unsafe extern "C" fn reply(m: u32, p: usize, budget: i32) -> i32 {
  started(budget); let b = get(); let r = answer(&b, m & !(1 << p), p, Some(&mut KID));
  if r < 0 { return -2; }
  if r == 0 { if GAPCAP == 2 { GAPCAP = 3; wipe(); return -2; } GAPCAP = 2; return -1; }
  WIPED = false; GAPCAP = 2; CELLS = KID.b.c; KID.turn as i32 | (KID.x as i32) << 8 | (KID.y as i32) << 16 | (KID.lines as i32) << 24
}
#[no_mangle] pub unsafe extern "C" fn drop_at(turn: usize, x: usize) -> i32 {
  let b = get(); if !drop_piece(&b, turn, x, &mut KID) { return -1; }
  CELLS = KID.b.c; KID.y as i32 | (KID.lines as i32) << 8
}
#[no_mangle] pub unsafe extern "C" fn listed() -> i32 { in_set(&get()) as i32 }
#[no_mangle] pub unsafe extern "C" fn ugly() -> i32 { score(&get()) }
#[no_mangle] pub unsafe extern "C" fn nodes() -> f64 { let n = NODES; NODES = 0; n as f64 }
#[no_mangle] pub unsafe extern "C" fn name_part(hi: i32) -> u32 { let k = name_either(&get()); if hi != 0 { (k >> 32) as u32 } else { k as u32 } }
#[no_mangle] pub unsafe extern "C" fn used() -> usize { MUSED }

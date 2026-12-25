// convert IN OUT [options]: turns a list of positions into a table for `nohold`. Nobody has to trust this: `nohold` checks the table.
//   IN: records of 16 bytes: u64 board name, u8 pieces left (bits 0..6 = I O T S Z J L), 7 bytes that are ignored.
//     Board name: column heights, 4 bits each from the left (bit 0 up); from bit 40 up to 3 gaps of 8 bits, (column+1)*16+row, 0 = none.
//   OUT: places of 32 bytes: u64 low (rows 1-6, 10 bits each, lowest first), u64 middle (rows 7-12),
//     u64 high (rows 13-15, pieces left from bit 32, number of rows from bit 40), u64 hints (a byte per piece, I first: turn*10+column).
//     An unused place is all zeros. Places are found by hash, the same one as in `find` in never/src/lib.rt.
// Every mirror image is added (S/Z and J/L swapped). Replies are searched here: any straight drop that lands on a listed position.
// Options: --load PERCENT (default 85: how full the table gets), --threads N (default 8),
//   --records FILE (also write all positions, with mirror images, as 16-byte records with a name; for tests),
//   --no-start (leave out the empty board with a full bag), --without N (leave out the N-th occupied place). The last two are for tests that must fail.
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
typedef uint64_t u64;
struct Slot { u64 low, middle, high, hints; };
struct Board { int n; int row[24]; };
static const int SHAPES[7][4][5] = { // number of rows, rows from the bottom, leftmost cell = 1; as `shape` in Rules.antt
    {{1, 15}, {4, 1, 1, 1, 1}, {0}, {0}},                       // I
    {{2, 3, 3}, {0}, {0}, {0}},                                 // O
    {{2, 7, 2}, {3, 1, 3, 1}, {2, 2, 7}, {3, 2, 3, 2}},         // T
    {{2, 3, 6}, {3, 2, 3, 1}, {0}, {0}},                        // S
    {{2, 6, 3}, {3, 1, 3, 2}, {0}, {0}},                        // Z
    {{2, 7, 1}, {3, 1, 1, 3}, {2, 4, 7}, {3, 3, 2, 2}},         // J
    {{2, 7, 4}, {3, 3, 1, 1}, {2, 1, 7}, {3, 2, 2, 3}},         // L
};
static Slot *slots;
static u64 places;

static u64 place_of(const Slot &s) {
    u64 mix = s.low * 11400714819323198485ull ^ s.middle;
    mix = (mix ^ mix >> 32) * 15485907490157362579ull ^ s.high;
    mix = (mix ^ mix >> 29) * 11400714819323198485ull;
    return (mix ^ mix >> 32) % places;
}
static bool same(const Slot &a, const Slot &b) { return a.high == b.high && a.low == b.low && a.middle == b.middle; }
static bool listed(const Slot &s) {
    for (u64 at = place_of(s);; at = at + 1 == places ? 0 : at + 1) {
        if (same(slots[at], s)) return true;
        if (!slots[at].high) return false;
    }
}
static bool insert(const Slot &s) {
    for (u64 at = place_of(s);; at = at + 1 == places ? 0 : at + 1) {
        if (same(slots[at], s)) return false;
        if (!slots[at].high) { slots[at] = s; return true; }
    }
}
static bool pack(const Board &b, int left, Slot &s) {
    if (b.n > 15) return false;
    u64 w[3] = {0, 0, 0};
    for (int y = 0; y < b.n; y++) w[y / 6] |= (u64)b.row[y] << 10 * (y % 6);
    s = {w[0], w[1], w[2] | (u64)left << 32 | (u64)b.n << 40, 0};
    return true;
}
static Board unpack(const Slot &s) {
    Board b{};
    b.n = (int)(s.high >> 40);
    const u64 w[3] = {s.low, s.middle, s.high};
    for (int y = 0; y < b.n; y++) b.row[y] = (int)(w[y / 6] >> 10 * (y % 6) & 1023);
    return b;
}
static Board from_name(u64 k) {
    Board b{};
    for (int c = 0; c < 10; c++) {
        int h = (int)(k >> 4 * c & 15);
        b.n = std::max(b.n, h);
        for (int y = 0; y < h; y++) b.row[y] |= 1 << c;
    }
    for (u64 g = k >> 40; g; g >>= 8) {
        int c = (int)(g >> 4 & 15) - 1;
        if (c < 0 || c > 9 || !(b.row[g & 15] >> c & 1)) { fprintf(stderr, "convert: bad board name %llx\n", (unsigned long long)k); exit(2); }
        b.row[g & 15] &= ~(1 << c);
    }
    return b;
}
static bool to_name(const Board &b, u64 &k) {
    k = 0;
    int gaps = 0;
    for (int c = 0; c < 10; c++) {
        int h = 0;
        for (int y = 0; y < b.n; y++) if (b.row[y] >> c & 1) h = y + 1;
        k |= (u64)h << 4 * c;
        for (int y = 0; y < h; y++) if (!(b.row[y] >> c & 1)) {
            if (gaps == 3) return false;
            k |= (u64)((c + 1) * 16 + y) << (40 + 8 * gaps++);
        }
    }
    return true;
}
static Board mirror(const Board &b) {
    Board o{};
    o.n = b.n;
    for (int y = 0; y < b.n; y++) for (int c = 0; c < 10; c++) if (b.row[y] >> c & 1) o.row[y] |= 1 << (9 - c);
    return o;
}
static int mirror_left(int m) { return (m & 7) | (m & 8) << 1 | (m & 16) >> 1 | (m & 32) << 1 | (m & 64) >> 1; }
static bool drop(const Board &b, const int *shape, int column, Board &o) {
    int n = shape[0], g[4];
    if (!n) return false;
    for (int i = 0; i < n; i++) { g[i] = shape[1 + i] << column; if (g[i] > 1023) return false; }
    int y = b.n;
    auto fits = [&](int at) { for (int i = 0; i < n && at + i < b.n; i++) if (b.row[at + i] & g[i]) return false; return true; };
    while (y > 0 && fits(y - 1)) y--;
    if (y + n > 20) return false;
    o = Board{};
    int top = std::max(b.n, y + n);
    for (int i = 0; i < top; i++) {
        int row = (i < b.n ? b.row[i] : 0) | (i >= y && i < y + n ? g[i - y] : 0);
        if (row != 1023) o.row[o.n++] = row;
    }
    return true;
}
static u64 load(const char *name, u64 &distinct) {
    FILE *f = fopen(name, "rb");
    if (!f) { perror(name); exit(2); }
    std::vector<unsigned char> chunk(16 << 16);
    u64 records = 0;
    size_t got;
    distinct = 0;
    while ((got = fread(chunk.data(), 16, 1 << 16, f)) > 0) {
        for (size_t i = 0; i < got; i++) {
            u64 k;
            memcpy(&k, &chunk[16 * i], 8);
            int left = chunk[16 * i + 8];
            if (left > 127) { fprintf(stderr, "convert: bad record\n"); exit(2); }
            if (!left) left = 127;
            Board b = from_name(k);
            Slot s;
            pack(b, left, s);
            distinct += insert(s);
            pack(mirror(b), mirror_left(left), s);
            distinct += insert(s);
        }
        records += got;
    }
    fclose(f);
    return records;
}
int main(int argc, char **argv) {
    const char *in = nullptr, *out = nullptr, *record_file = nullptr;
    u64 percent = 85, without = 0;
    int threads = 8;
    bool no_start = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--no-start") no_start = true;
        else if (a[0] == '-' && i + 1 < argc) {
            if (a == "--load") percent = strtoull(argv[++i], 0, 10);
            else if (a == "--threads") threads = atoi(argv[++i]);
            else if (a == "--records") record_file = argv[++i];
            else if (a == "--without") without = strtoull(argv[++i], 0, 10);
            else { fprintf(stderr, "convert: unknown option %s\n", argv[i]); return 2; }
        }
        else if (!in) in = argv[i];
        else out = argv[i];
    }
    if (!out || percent < 1 || percent > 99) { fprintf(stderr, "usage: convert IN OUT [--load PERCENT] [--threads N] ...\n"); return 2; }
    FILE *f = fopen(in, "rb");
    if (!f) { perror(in); return 2; }
    fseeko(f, 0, SEEK_END);
    u64 n = (u64)ftello(f) / 16, distinct = 0, records;
    if (ftello(f) % 16) { fprintf(stderr, "convert: the size isn't a multiple of 16\n"); return 2; }
    fclose(f);
    // Mirror images can double the number of positions. If many were there already, start again with a smaller table.
    for (u64 room = 2 * n;; room = distinct) {
        places = room * 100 / percent + 1;
        slots = (Slot *)calloc(places, sizeof(Slot));
        if (!slots) { fprintf(stderr, "convert: out of memory\n"); return 2; }
        records = load(in, distinct);
        if (distinct * 10 >= room * 9) break;
        free(slots);
    }
    if (no_start || without) { // Rebuild without one position, so that no other position gets lost.
        std::vector<Slot> all;
        u64 seen = 0;
        for (u64 i = 0; i < places; i++) if (slots[i].high) {
            bool start = slots[i].high == (u64)127 << 32;
            if (++seen == without || (no_start && start)) continue;
            all.push_back(slots[i]);
        }
        memset(slots, 0, places * sizeof(Slot));
        distinct = all.size();
        for (auto &s : all) insert(s);
    }
    std::atomic<u64> next{0}, asked{0}, holes{0};
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; t++) pool.emplace_back([&] {
        for (;;) {
            u64 a = next.fetch_add(4096), q = 0, h = 0;
            if (a >= places) break;
            for (u64 i = a; i < std::min(places, a + 4096); i++) {
                if (!slots[i].high) continue;
                Board b = unpack(slots[i]), o;
                int left = (int)(slots[i].high >> 32 & 127);
                u64 hints = 0;
                for (int p = 0; p < 7; p++) if (left >> p & 1) {
                    int then = left & ~(1 << p) ? left & ~(1 << p) : 127;
                    bool ok = false;
                    q++;
                    for (int turn = 0; turn < 4 && !ok; turn++) for (int c = 0; c < 10 && !ok; c++) {
                        Slot s;
                        if (drop(b, SHAPES[p][turn], c, o) && pack(o, then, s) && listed(s)) { ok = true; hints |= (u64)(turn * 10 + c) << 8 * p; }
                    }
                    h += !ok;
                }
                slots[i].hints = hints;
            }
            asked += q;
            holes += h;
        }
    });
    for (auto &t : pool) t.join();
    f = fopen(out, "wb");
    if (!f || fwrite(slots, sizeof(Slot), places, f) != places || fclose(f)) { perror(out); return 2; }
    if (record_file) {
        f = fopen(record_file, "wb");
        for (u64 i = 0; i < places; i++) if (slots[i].high) {
            unsigned char r[16] = {0};
            u64 k;
            if (!to_name(unpack(slots[i]), k)) { fprintf(stderr, "convert: a board without a name\n"); return 2; }
            memcpy(r, &k, 8);
            r[8] = (unsigned char)(slots[i].high >> 32 & 127);
            if (fwrite(r, 16, 1, f) != 1) { perror(record_file); return 2; }
        }
        if (fclose(f)) { perror(record_file); return 2; }
    }
    printf("records %llu, positions with mirror images %llu, places %llu, questions %llu, without an answer %llu\n", (unsigned long long)records,
        (unsigned long long)distinct, (unsigned long long)places, (unsigned long long)asked, (unsigned long long)holes);
}

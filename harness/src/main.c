/* Differential test + benchmark harness for the gcc-ez80 port.
   Every benchmark function exists twice: c_* (ez80-clang, reference) and
   g_* (gcc-ez80, under test).  main() feeds both the same random inputs
   and compares every output and side effect, then times both versions.
   The host driver reads `result` and the cycle counter at breakpoints on
   bench_begin/bench_end/done.  */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

struct Decoded {
  unsigned key;
  uint8_t img[16][16];
  uint8_t first[17];
  uint8_t run[128][3];
};

#define DECL(p)                                                              \
  int p##add3(int, int, int);                                                \
  int p##sum(const int *, int);                                              \
  void p##copy(unsigned char *, const unsigned char *, unsigned);            \
  int p##clamp(int, int, int);                                               \
  unsigned p##my_strlen(const char *);                                       \
  int p##dot(const int *, const int *, int);                                 \
  void p##twocalls(int);                                                     \
  void p##bump(void);                                                        \
  extern int p##g_counter;                                                   \
  uint8_t p##mix8(unsigned, unsigned);                                       \
  void p##unpack(uint8_t *, const uint8_t *);                                \
  void p##find_runs(struct Decoded *, uint8_t);                              \
  uint16_t p##dim1555(uint16_t, unsigned);                                   \
  uint16_t p##ops16(uint16_t, uint16_t, uint8_t);
DECL(c_)
DECL(g_)

enum { T_ADD3, T_SUM, T_COPY, T_CLAMP, T_STRLEN, T_DOT, T_TWOCALLS, T_BUMP,
       T_MIX8, T_UNPACK, T_FINDRUNS, T_DIM1555, T_OPS16, T_COUNT };

int sink_log[8];
int sink_n;
void sink(int a, int b) {
  if (sink_n < 8)
    sink_log[sink_n] = a * 7 + b;
  sink_n++;
}

struct Result {
  int magic;
  int checks;
  int fails;
  int first_fail;
  int fail_count[T_COUNT];
};
volatile struct Result result;

static uint32_t seed = 12345;
static unsigned rnd(void) {
  seed = seed * 1103515245u + 12345u;
  return (unsigned)(seed >> 7);
}
static int rnd_int(void) { return (int)rnd(); }

static void check(int id, bool ok) {
  result.checks++;
  if (!ok) {
    if (!result.fails)
      result.first_fail = id;
    result.fails++;
    result.fail_count[id]++;
  }
}

__attribute__((noinline)) void bench_begin(int id) { __asm__ volatile("" ::"r"(id)); }
__attribute__((noinline)) void bench_end(int id) { __asm__ volatile("" ::"r"(id)); }
__attribute__((noinline)) void done(void) { __asm__ volatile(""); }

static int arr_a[24], arr_b[24];
static unsigned char src_buf[80], dst_c[80], dst_g[80];
static char str_buf[48];
static uint8_t packed[128], img_c[260], img_g[260];
static struct Decoded dec_c, dec_g;
static int log_c[8], log_g[8], n_c, n_g;

static void fill_ints(int *a, int n) {
  for (int i = 0; i < n; i++)
    a[i] = rnd_int();
}

static void make_decoded(void) {
  static const uint8_t pal[4] = {0, 0, 5, 9};
  uint8_t cur = 0;
  for (int r = 0; r < 16; r++)
    for (int c = 0; c < 16; c++) {
      if ((rnd() & 3) == 0)
        cur = pal[rnd() & 3];
      dec_c.img[r][c] = cur;
    }
  dec_c.key = rnd();
  memset(dec_c.first, 0xAA, sizeof dec_c.first);
  memset(dec_c.run, 0x55, sizeof dec_c.run);
  dec_g = dec_c;
}

static void test_all(int rounds) {
  for (int it = 0; it < rounds; it++) {
    int a = rnd_int(), b = rnd_int(), c = rnd_int();

    check(T_ADD3, c_add3(a, b, c) == g_add3(a, b, c));

    {
      int n = (int)(rnd() % 23) - 2;
      fill_ints(arr_a, 24);
      check(T_SUM, c_sum(arr_a, n) == g_sum(arr_a, n));
    }

    {
      unsigned n = rnd() % 64;
      for (int i = 0; i < 80; i++)
        src_buf[i] = rnd(), dst_c[i] = dst_g[i] = i;
      c_copy(dst_c + 4, src_buf, n);
      g_copy(dst_g + 4, src_buf, n);
      check(T_COPY, !memcmp(dst_c, dst_g, sizeof dst_c));
    }

    {
      int lo = rnd_int() >> (rnd() & 15), hi = rnd_int() >> (rnd() & 15);
      int v = rnd_int() >> (rnd() & 15);
      if (rnd() & 1)
        v = lo;
      check(T_CLAMP, c_clamp(v, lo, hi) == g_clamp(v, lo, hi));
    }

    {
      unsigned n = rnd() % 45;
      for (unsigned i = 0; i < n; i++)
        str_buf[i] = 1 + rnd() % 200;
      str_buf[n] = 0;
      check(T_STRLEN, c_my_strlen(str_buf) == g_my_strlen(str_buf) &&
                          g_my_strlen(str_buf) == n);
    }

    {
      int n = (int)(rnd() % 14) - 1;
      fill_ints(arr_a, 24);
      fill_ints(arr_b, 24);
      check(T_DOT, c_dot(arr_a, arr_b, n) == g_dot(arr_a, arr_b, n));
    }

    {
      sink_n = 0;
      c_twocalls(a);
      memcpy(log_c, sink_log, sizeof log_c);
      n_c = sink_n;
      sink_n = 0;
      g_twocalls(a);
      memcpy(log_g, sink_log, sizeof log_g);
      n_g = sink_n;
      check(T_TWOCALLS, n_c == n_g && !memcmp(log_c, log_g, sizeof log_c));
    }

    {
      c_g_counter = g_g_counter = a;
      c_bump();
      g_bump();
      check(T_BUMP, c_g_counter == g_g_counter);
    }

    check(T_MIX8, c_mix8(a, b) == g_mix8(a, b));

    {
      for (int i = 0; i < 128; i++)
        packed[i] = rnd();
      memset(img_c, 0xEE, sizeof img_c);
      memset(img_g, 0xEE, sizeof img_g);
      c_unpack(img_c + 2, packed);
      g_unpack(img_g + 2, packed);
      check(T_UNPACK, !memcmp(img_c, img_g, sizeof img_c));
    }

    {
      make_decoded();
      uint8_t size = 1 + rnd() % 16;
      c_find_runs(&dec_c, size);
      g_find_runs(&dec_g, size);
      check(T_FINDRUNS, !memcmp(&dec_c, &dec_g, sizeof dec_c));
    }

    {
      uint16_t col = rnd();
      unsigned light = rnd() % 65;
      check(T_DIM1555, c_dim1555(col, light) == g_dim1555(col, light));
    }

    {
      static const uint16_t edge[] = { 0, 1, 0x7FFF, 0x8000, 0xFFFF, 0x1234,
                                       300, 0xFF00 };
      uint16_t x = rnd(), y = rnd();
      uint8_t s = rnd();
      if (!(s & 3)) x = edge[(s >> 2) & 7];
      if (!(s & 12)) y = edge[(s >> 4) & 7];
      if ((s & 0x70) == 0x70) y = x;
      check(T_OPS16, c_ops16(x, y, s) == g_ops16(x, y, s));
    }
  }
}

#define REPS 8
volatile int vsink;
/* Calls go through volatile pointers so neither version can be inlined,
   specialised or dropped by the caller.  */
#define BENCH(id, fn, ...)                                                   \
  do {                                                                       \
    __typeof__(&c_##fn) volatile pc = c_##fn, pg = g_##fn;                   \
    bench_begin(id * 2);                                                     \
    for (int r = 0; r < REPS; r++)                                           \
      vsink = (int)(pc(__VA_ARGS__), 0);                                     \
    bench_end(id * 2);                                                       \
    bench_begin(id * 2 + 1);                                                 \
    for (int r = 0; r < REPS; r++)                                           \
      vsink = (int)(pg(__VA_ARGS__), 0);                                     \
    bench_end(id * 2 + 1);                                                   \
  } while (0)

static void bench_all(void) {
  fill_ints(arr_a, 24);
  fill_ints(arr_b, 24);
  for (int i = 0; i < 40; i++)
    str_buf[i] = 'a';
  str_buf[40] = 0;
  for (int i = 0; i < 128; i++)
    packed[i] = rnd();
  make_decoded();
  dec_g = dec_c;

  BENCH(T_ADD3, add3, 1, 2, 3);
  BENCH(T_SUM, sum, arr_a, 20);
  BENCH(T_COPY, copy, dst_c, src_buf, 64);
  BENCH(T_CLAMP, clamp, 5000, -100, 100);
  BENCH(T_STRLEN, my_strlen, str_buf);
  BENCH(T_DOT, dot, arr_a, arr_b, 12);
  BENCH(T_TWOCALLS, twocalls, 7);
  BENCH(T_BUMP, bump);
  BENCH(T_MIX8, mix8, 1234, 77);
  BENCH(T_UNPACK, unpack, img_c, packed);
  BENCH(T_FINDRUNS, find_runs, &dec_c, 16);
  BENCH(T_DIM1555, dim1555, 0x7BEF, 40);
  BENCH(T_OPS16, ops16, 1234, 4321, 5);
}

int main(void) {
  __asm__ volatile("di");
  result.magic = 0x5A5A5A;
  test_all(300);
  bench_all();
  done();
  __asm__ volatile("ei");
  return 0;
}

/* ABI differential test for gcc-ez80: every function in ../abi.c exists
   as c_* (ez80-clang, reference) and g_* (ez80-gcc).  main() feeds both
   the same inputs (random plus edge cases) and compares the digests.
   The host driver (run.py) breaks on done() and reads `result`.  */
#include <stdint.h>
#include <string.h>
#include <stdarg.h>

typedef long long ll;
typedef unsigned long long ull;
typedef __int48 i48;

struct S1 { char a; };
struct S3 { char a, b, c; };
struct S5 { char a; int b; char c; };
struct S7 { int x; long y; };
struct S8 { ll v; };
struct S13 { char a; long double d; int e; char f; };

#define DECL(p)                                                              \
  ull p##ll_arith(ll, ll);                                                   \
  ull p##ll_shift(ll, int);                                                  \
  ull p##ll_cmp(ll, ll);                                                     \
  ull p##ll_conv(ll, long, unsigned long, int, unsigned, signed char, short);\
  ll p##ll_mem(ll *, ll, int);                                               \
  ll p##ll_args(char, ll, int, long, ll, short);                             \
  ull p##i48_arith(i48, i48);                                                \
  ull p##i48_misc(i48, i48, int);                                            \
  ull p##f_arith(float, float);                                              \
  ull p##f_cmp(float, float);                                                \
  ull p##f_conv(float, int, long, unsigned long, ll);                        \
  ull p##d_arith(long double, long double);                                  \
  ull p##d_cmp(long double, long double);                                    \
  ull p##d_conv(long double, float, ll, long);                               \
  ull p##va_sum(int, ...);                                                   \
  ull p##va_outer(int, ...);                                                 \
  ull p##va_cross(int, long, ll, float, long double, char);                  \
  ull p##st_args(struct S1, struct S3, int, struct S5, struct S7, struct S8, \
                 struct S13, char);                                          \
  ull p##st_cross(int, long, ll, long double);                               \
  ull p##bitfields(int, int);                                                \
  ull p##vla(int, int);                                                      \
  ull p##switcher(int);                                                      \
  ull p##fnptr(ll, ll, int);                                                 \
  ull p##bits(ull, int);
DECL(c_)
DECL(g_)

enum { T_LL_ARITH, T_LL_SHIFT, T_LL_CMP, T_LL_CONV, T_LL_MEM, T_LL_ARGS,
       T_I48_ARITH, T_I48_MISC, T_F_ARITH, T_F_CMP, T_F_CONV, T_D_ARITH,
       T_D_CMP, T_D_CONV, T_VA_SUM, T_VA_OUTER, T_VA_CROSS, T_ST_ARGS,
       T_ST_CROSS, T_BITFIELDS, T_VLA, T_SWITCH, T_FNPTR, T_BITS, T_COUNT };

struct Result {
  int magic;
  int checks;
  int fails;
  int first_fail;
  int fail_count[T_COUNT];
};
volatile struct Result result;

static uint32_t seed = 4242;
static uint32_t rnd32(void) {
  seed = seed * 1103515245u + 12345u;
  return (seed >> 8) ^ (seed << 13);
}

static const ull edges[] = {
  0, 1, 2, 3, 7, 0xff, 0x100, 0x7fffff, 0x800000, 0xffffff, 0x1000000,
  0x7fffffff, 0x80000000, 0xffffffff, 0x100000000ULL, 0x7fffffffffffULL,
  0x800000000000ULL, 0xffffffffffffULL, 0x7fffffffffffffffULL,
  0x8000000000000000ULL, 0xffffffffffffffffULL, 0xfffffffffffffffeULL,
  0x123456789abcdef0ULL };
#define NEDGE (sizeof edges / sizeof edges[0])

static ull rnd64(int it) {
  if ((it & 3) == 0)
    return edges[rnd32() % NEDGE];
  ull v = ((ull)rnd32() << 32) | rnd32();
  switch (rnd32() & 3) {
    case 0: return v;
    case 1: return v >> (rnd32() % 64);
    case 2: return -(ll)(v >> (rnd32() % 64));
    default: return (ll)(int32_t)rnd32() >> (rnd32() % 24);
  }
}

static float rndf(int it) {
  static const float fe[] = { 0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 3.25f,
                              1e10f, -1e-10f, 16777216.0f, 8388607.0f,
                              2147483648.0f, -2147483648.0f, 4e9f };
  if ((it & 3) == 0)
    return fe[rnd32() % (sizeof fe / sizeof fe[0])];
  float f = (float)(int32_t)rnd32() / (float)(1 + (rnd32() & 0xffff));
  if (rnd32() & 1)
    f *= (float)(1 << (rnd32() % 30));
  return f;
}

static long double rndd(int it) {
  static const long double de[] = { 0.0L, -0.0L, 1.0L, -1.0L, 0.1L,
                                    1e100L, -1e-100L, 9007199254740993.0L,
                                    9.2e18L, -9.2e18L, 4294967295.0L };
  if ((it & 3) == 0)
    return de[rnd32() % (sizeof de / sizeof de[0])];
  long double d = (long double)(ll)rnd64(it) / (long double)(1 + rnd32());
  if (rnd32() & 1)
    d *= 1e12L;
  return d;
}

static void check(int id, int ok) {
  result.checks++;
  if (!ok) {
    if (!result.fails)
      result.first_fail = id;
    result.fails++;
    result.fail_count[id]++;
  }
}

__attribute__((noinline)) void done(void) { __asm__ volatile(""); }

static ll mem_c[8], mem_g[8];

#define CMP(id, call) check(id, c_##call == g_##call)

int main(void) {
  result.magic = 0x5a5a5a;
  for (int it = 0; it < 200; it++) {
    ll a = rnd64(it), b = rnd64(it + 1);
    int i = (int)rnd32(), j = (int)rnd32();
    long l = (long)rnd32();
    float fa = rndf(it), fb = rndf(it + 2);
    long double da = rndd(it), db = rndd(it + 1);

    CMP(T_LL_ARITH, ll_arith(a, b));
    CMP(T_LL_SHIFT, ll_shift(a, i));
    CMP(T_LL_CMP, ll_cmp(a, b));
    CMP(T_LL_CMP, ll_cmp(a, a));
    CMP(T_LL_CONV, ll_conv(a, l, (unsigned long)l, i, (unsigned)j,
                           (signed char)i, (short)j));
    for (int k = 0; k < 8; k++)
      mem_c[k] = mem_g[k] = (ll)rnd64(it + k);
    {
      int k = rnd32() % 6;
      check(T_LL_MEM, c_ll_mem(mem_c, a, k) == g_ll_mem(mem_g, a, k) &&
                          !memcmp(mem_c, mem_g, sizeof mem_c));
    }
    CMP(T_LL_ARGS, ll_args((char)i, a, j, l, b, (short)i));

    CMP(T_I48_ARITH, i48_arith((i48)a, (i48)b));
    CMP(T_I48_ARITH, i48_arith((i48)a, (i48)(ll)(signed char)j));
    CMP(T_I48_MISC, i48_misc((i48)a, (i48)b, i));
    CMP(T_I48_MISC, i48_misc((i48)a, (i48)a, j));

    CMP(T_F_ARITH, f_arith(fa, fb));
    CMP(T_F_CMP, f_cmp(fa, fb));
    CMP(T_F_CMP, f_cmp(fa, fa));
    CMP(T_F_CONV, f_conv(fa, i, l, (unsigned long)l, a));

    CMP(T_D_ARITH, d_arith(da, db));
    CMP(T_D_CMP, d_cmp(da, db));
    CMP(T_D_CMP, d_cmp(da, da));
    CMP(T_D_CONV, d_conv(da, fa, a, l));

    CMP(T_VA_SUM, va_sum(7, i, l, a, fa, da, j, (long)j));
    CMP(T_VA_SUM, va_sum(0));
    CMP(T_VA_OUTER, va_outer(5, i, j, i ^ j, 7, -1));
    CMP(T_VA_CROSS, va_cross(i, l, a, fa, da, (char)j));

    {
      struct S1 s1 = { (char)i };
      struct S3 s3 = { (char)j, (char)(j >> 8), (char)(j >> 16) };
      struct S5 s5 = { (char)i, j, (char)(i >> 9) };
      struct S7 s7 = { i, l };
      struct S8 s8 = { a };
      struct S13 s13 = { (char)j, da, i, (char)(i >> 4) };
      CMP(T_ST_ARGS, st_args(s1, s3, i, s5, s7, s8, s13, (char)l));
    }
    CMP(T_ST_CROSS, st_cross(i, l, a, da));

    CMP(T_BITFIELDS, bitfields(i, j));
    CMP(T_VLA, vla(i, j));
    CMP(T_SWITCH, switcher(i));
    CMP(T_FNPTR, fnptr(a, b, i));
    CMP(T_BITS, bits(a, i));
  }
  done();
  return 0;
}

/* _BitInt self-check for ez80-gcc (ez80-clang has no _BitInt on eZ80, so
   there is no differential reference).  Widths <= 64 are checked against
   64-bit arithmetic truncated to N bits; wider ones against exact
   products built from 32-bit pieces and algebraic identities
   (q*y + r == x, |r| < |y|, shifts round-trip, ...).  The host driver
   (run.py) breaks on done() and reads `result`.  */
#include <stdint.h>
#include <math.h>

typedef long long ll;
typedef unsigned long long ull;

enum { T_SMALL, T_MUL128, T_DIV128, T_DIVS, T_SHIFT, T_ADDSUB, T_CMP,
       T_CONV, T_W256, T_FLOAT, T_COUNT };

struct Result {
  int magic, checks, fails, first_fail;
  int fail_count[T_COUNT];
} result;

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

static unsigned long seed = 0x12345678;
static unsigned long rnd32(void) {
  seed = seed * 1103515245UL + 12345UL;
  return (seed >> 8) ^ (seed << 13);
}
static ull rnd64(int it) {
  static const ull edge[] = { 0, 1, ~0ULL, 0x8000000000000000ULL,
                              0x7fffffffffffffffULL, 0xffffffffULL, 2, 3 };
  if ((it & 7) == 0)
    return edge[rnd32() & 7];
  ull v = ((ull)rnd32() << 32) | rnd32();
  if (it & 2)
    v >>= rnd32() & 63;
  return v;
}

static ll sext(ull v, int n) { return (ll)(v << (64 - n)) >> (64 - n); }
static ull zext(ull v, int n) { return n == 64 ? v : v & ((1ULL << n) - 1); }

/* Exact 64x64 -> 128 product from 32-bit pieces.  */
static void mul64(ull a, ull b, ull *lo, ull *hi) {
  ull al = (unsigned long)a, ah = a >> 32, bl = (unsigned long)b, bh = b >> 32;
  ull ll_ = al * bl, lh = al * bh, hl = ah * bl, hh = ah * bh;
  ull mid = (ll_ >> 32) + (unsigned long)lh + (unsigned long)hl;
  *lo = (mid << 32) | (unsigned long)ll_;
  *hi = hh + (lh >> 32) + (hl >> 32) + (mid >> 32);
}

typedef unsigned _BitInt(128) u128;
typedef _BitInt(128) s128;
typedef _BitInt(100) s100;
typedef unsigned _BitInt(100) u100;
typedef unsigned _BitInt(256) u256;
typedef _BitInt(37) s37;
typedef unsigned _BitInt(37) u37;
typedef _BitInt(24) s24;
typedef unsigned _BitInt(48) u48;
typedef _BitInt(63) s63;

#define SMALL(T, N, SIGNED, a, b)                                           \
  do {                                                                      \
    T x_ = (T)(a), y_ = (T)(b) | 1;                                         \
    if (SIGNED) {                                                           \
      ll xa = sext(a, N), yb = sext((b) | 1, N);                            \
      check(T_SMALL, (ll)(T)(x_ + y_) == sext((ull)(xa + yb), N));          \
      check(T_SMALL, (ll)(T)(x_ - y_) == sext((ull)(xa - yb), N));          \
      check(T_SMALL, (ll)(T)(x_ * y_) == sext((ull)xa * (ull)yb, N));       \
      if (!(xa == sext(1ULL << (N - 1), N) && yb == -1)) {                  \
        check(T_SMALL, (ll)(x_ / y_) == xa / yb);                           \
        check(T_SMALL, (ll)(x_ % y_) == xa % yb);                           \
      }                                                                     \
      check(T_SMALL, (ll)(x_ >> 3) == xa >> 3);                             \
      check(T_SMALL, (x_ < y_) == (xa < yb));                               \
    } else {                                                                \
      ull xa = zext(a, N), yb = zext((b) | 1, N);                           \
      check(T_SMALL, (ull)(T)(x_ + y_) == zext(xa + yb, N));                \
      check(T_SMALL, (ull)(T)(x_ * y_) == zext(xa * yb, N));                \
      check(T_SMALL, (ull)(x_ / y_) == xa / yb);                            \
      check(T_SMALL, (ull)(x_ % y_) == xa % yb);                            \
      check(T_SMALL, (ull)(T)(x_ << 5) == zext(xa << 5, N));                \
      check(T_SMALL, (x_ < y_) == (xa < yb));                               \
    }                                                                       \
  } while (0)

static u128 mk128(ull hi, ull lo) { return ((u128)hi << 64) | lo; }

int main(void) {
  result.magic = 0x5a5a5a;
  for (int it = 0; it < 120; it++) {
    ull a = rnd64(it), b = rnd64(it + 1), c = rnd64(it + 3);
    int k = (int)(rnd32() % 128);

    SMALL(s24, 24, 1, a, b);
    SMALL(s37, 37, 1, a, b);
    SMALL(u37, 37, 0, a, b);
    SMALL(u48, 48, 0, a, b);
    SMALL(s63, 63, 1, a, b);

    /* 128-bit multiply against the exact product.  */
    {
      ull lo, hi;
      mul64(a, b, &lo, &hi);
      u128 p = (u128)a * (u128)b;
      check(T_MUL128, (ull)p == lo && (ull)(p >> 64) == hi);
      /* Truncation: low half of a wider product.  */
      u128 q = mk128(c, a) * (u128)b;
      check(T_MUL128, (ull)q == a * b);
      /* Exact division back.  */
      if (b) {
        check(T_DIV128, p / b == a && p % b == 0);
        u128 r = mk128(hi, lo) + (u128)(c % b);
        check(T_DIV128, r / b == a && r % b == c % b);
      }
    }
    /* Division identities, unsigned 128 and signed 100.  */
    {
      u128 x = mk128(a, c), y = mk128(b >> (k & 63), c | 1);
      u128 q = x / y, r = x % y;
      check(T_DIV128, q * y + r == x && r < y);
      s100 sx = (s100)mk128(a, c), sy = (s100)(ll)(b | 1);
      if (it & 1)
        sy = -sy;
      s100 sq = sx / sy, sr = sx % sy;
      check(T_DIVS, sq * sy + sr == sx);
      check(T_DIVS, (sr == 0) || ((sr < 0) == (sx < 0)));
      s100 ar = sr < 0 ? -sr : sr, ay = sy < 0 ? -sy : sy;
      check(T_DIVS, ar < ay);
    }
    /* Shifts.  */
    {
      u128 x = mk128(a, b);
      int s = k;
      u128 l = x << s, r = x >> s;
      check(T_SHIFT, (l >> s) == (s ? x & (((u128)1 << (128 - s)) - 1) : x));
      check(T_SHIFT, s < 64 ? (ull)(r >> 64) == (a >> s)
                            : (ull)r == (a >> (s - 64)) && (ull)(r >> 64) == 0);
      s128 n = (s128)x;
      check(T_SHIFT, (ull)((n >> 127)) == ((ll)a < 0 ? ~0ULL : 0));
      u100 m = (u100)x << (s % 100);
      check(T_SHIFT, ((u128)m >> 100) == 0);
    }
    /* Add/sub carries across limbs.  */
    {
      u128 x = mk128(a, b), y = mk128(c, ~b);
      u128 s = x + y;
      check(T_ADDSUB, s - y == x && s - x == y);
      ull lo = b + ~b, carry = lo < b;
      check(T_ADDSUB, (ull)s == lo && (ull)(s >> 64) == a + c + carry);
      check(T_ADDSUB, -(s128)x == (s128)(~x + 1));
    }
    /* Comparisons.  */
    {
      u128 x = mk128(a, b), y = mk128(a, c);
      check(T_CMP, (x < y) == (b < c) && (x == y) == (b == c));
      s128 sx = (s128)x, sy = (s128)mk128(c, b);
      check(T_CMP, (sx < sy) == ((ll)a < (ll)c || (a == c && 0)));
    }
    /* Conversions to and from narrower integers.  */
    {
      s100 x = (s100)(ll)a;
      check(T_CONV, (ll)x == (ll)a && (int)x == (int)(ll)a);
      check(T_CONV, (ll)(x >> 70) == ((ll)a < 0 ? -1 : 0));
      u128 u = (u128)(ull)a;
      check(T_CONV, (ull)(u >> 64) == 0 && (short)u == (short)a);
    }
    /* 256-bit: (2^128 + a) * (2^128 - a) == 2^256 - a^2 (mod 2^256).  */
    {
      u256 x = ((u256)1 << 128) + a, y = ((u256)1 << 128) - a;
      u256 p = x * y;
      u256 want = (u256)0 - (u256)a * (u256)a;
      check(T_W256, p == want);
      if (b)
        check(T_W256, (p / b) * b + p % b == p);
    }
    /* Conversions to and from float / long double (correct rounding of
       a <= 64-bit value matches CEdev's own long long conversions).  */
    {
      ll v = (ll)a >> 2;
      s128 x = (s128)v;
      check(T_FLOAT, (float)x == (float)v);
      check(T_FLOAT, (long double)x == (long double)v);
      u256 big = (u256)(ull)a << 100;
      check(T_FLOAT, (long double)big == ldexpl((long double)(ull)a, 100));
      check(T_FLOAT, (float)(big >> 60) == ldexpf((float)(ull)a, 40));
      float f = (float)v;
      check(T_FLOAT, (s128)f == (s128)(ll)f);
      long double d = (long double)v;
      check(T_FLOAT, (s128)d == (s128)(ll)d);
      ull m = (b >> 12) | 1; /* exact in a long double */
      long double h = ldexpl((long double)m, 150);
      check(T_FLOAT, (u256)h == (u256)m << 150);
    }
  }
  /* Fixed cases: truncation toward zero, sign, zero.  */
  check(T_FLOAT, (s128)-2.75f == -2 && (s128)2.75L == 2);
  check(T_FLOAT, (s128)0.0f == 0 && (s128)-0.5L == 0);
  check(T_FLOAT, (float)((s128)-1 << 100) == -ldexpf(1.0f, 100));
  done();
  return 0;
}

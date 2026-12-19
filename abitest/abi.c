/* ABI and runtime-helper coverage for gcc-ez80.

   This file is compiled twice: by ez80-clang with F(n) = c_##n and by
   ez80-gcc with F(n) = g_##n.  OTHER(n) names the same function built by
   the other compiler, so cross-calls check that the two agree on the
   calling convention (variadics, structs, wide types).

   Every test returns a 64-bit digest of its results; main.c compares the
   c_ and g_ digests on the same inputs.  */
#ifndef F
#define F(n) n
#define OTHER(n) n
#endif
#include <stdarg.h>
#include <stddef.h>

typedef long long ll;
typedef unsigned long long ull;
typedef __int48 i48;
typedef unsigned __int48 u48;

#define MIX(h, v) ((h) = ((h) ^ (ull)(v)) * 0x100000001B3ULL + 7)

/* ---- long long ------------------------------------------------------- */
ull F(ll_arith)(ll a, ll b)
{
  ull h = 0;
  MIX (h, a + b); MIX (h, a - b); MIX (h, a * b);
  MIX (h, a & b); MIX (h, a | b); MIX (h, a ^ b);
  MIX (h, -a); MIX (h, ~b);
  if (b != 0 && !(a == (ll)0x8000000000000000ULL && b == -1))
    { MIX (h, a / b); MIX (h, a % b); }
  if (b != 0)
    { MIX (h, (ull)a / (ull)b); MIX (h, (ull)a % (ull)b); }
  return h;
}

ull F(ll_shift)(ll a, int n)
{
  ull h = 0;
  n &= 63;
  MIX (h, a << n); MIX (h, a >> n); MIX (h, (ull)a >> n);
  MIX (h, a << 1); MIX (h, a >> 7); MIX (h, (ull)a >> 33);
  return h;
}

ull F(ll_cmp)(ll a, ll b)
{
  unsigned r = 0;
  r = r * 2 + (a < b);   r = r * 2 + (a <= b);  r = r * 2 + (a > b);
  r = r * 2 + (a >= b);  r = r * 2 + (a == b);  r = r * 2 + (a != b);
  r = r * 2 + ((ull)a < (ull)b);  r = r * 2 + ((ull)a <= (ull)b);
  r = r * 2 + ((ull)a > (ull)b);  r = r * 2 + ((ull)a >= (ull)b);
  r = r * 2 + (a == 0);  r = r * 2 + (a < 0);  r = r * 2 + (b > 5);
  return r;
}

ull F(ll_conv)(ll a, long l, unsigned long ul, int i, unsigned u,
		signed char c, short s)
{
  ull h = 0;
  MIX (h, (ll)l); MIX (h, (ull)ul); MIX (h, (ll)i); MIX (h, (ull)u);
  MIX (h, (ll)c); MIX (h, (ll)s);
  MIX (h, (long)a); MIX (h, (int)a); MIX (h, (short)a); MIX (h, (char)a);
  MIX (h, (unsigned long)(a >> 20));
  return h;
}

ll F(ll_mem)(ll *p, ll v, int k)
{
  p[k] += v;
  p[k + 1] = p[k] ^ v;
  return p[k + 1] - p[0];
}

/* Many arguments of mixed widths: checks stack slot layout.  */
ll F(ll_args)(char c, ll a, int i, long l, ll b, short s)
{
  return a * 3 + b - c + i * 5 + l - s;
}

/* ---- __int48 -------------------------------------------------------- */
ull F(i48_arith)(i48 a, i48 b)
{
  ull h = 0;
  MIX (h, (ll)(i48)(a + b)); MIX (h, (ll)(i48)(a - b));
  MIX (h, (ll)(i48)(a * b));
  MIX (h, (ll)(a & b)); MIX (h, (ll)(a | b)); MIX (h, (ll)(a ^ b));
  MIX (h, (ll)(i48)-a); MIX (h, (ll)~b);
  if (b != 0)
    {
      MIX (h, (ull)((u48)a / (u48)b)); MIX (h, (ull)((u48)a % (u48)b));
      if (!(b == -1))
	{ MIX (h, (ll)(a / b)); MIX (h, (ll)(a % b)); }
    }
  return h;
}

ull F(i48_misc)(i48 a, i48 b, int n)
{
  ull h = 0;
  n %= 48;
  if (n < 0)
    n = -n;
  MIX (h, (ll)(i48)(a << n)); MIX (h, (ll)(a >> n)); MIX (h, (ull)((u48)a >> n));
  unsigned r = 0;
  r = r * 2 + (a < b);  r = r * 2 + (a >= b); r = r * 2 + (a == b);
  r = r * 2 + ((u48)a < (u48)b); r = r * 2 + (a == 0); r = r * 2 + (a > b);
  MIX (h, r);
  MIX (h, (ll)(i48)(int)n); MIX (h, (ll)(i48)(long)a); MIX (h, (int)a);
  return h;
}

/* ---- float (32-bit; double is the same type in CEdev) --------------- */
static ull fbits (float f)
{
  union { float f; unsigned long u; } x;
  x.f = f;
  return x.u;
}

ull F(f_arith)(float a, float b)
{
  ull h = 0;
  MIX (h, fbits (a + b)); MIX (h, fbits (a - b)); MIX (h, fbits (a * b));
  MIX (h, fbits (a / b)); MIX (h, fbits (-a));
  MIX (h, fbits (a * 2.5f + 1.0f));
  return h;
}

ull F(f_cmp)(float a, float b)
{
  unsigned r = 0;
  r = r * 2 + (a < b);  r = r * 2 + (a <= b); r = r * 2 + (a > b);
  r = r * 2 + (a >= b); r = r * 2 + (a == b); r = r * 2 + (a != b);
  r = r * 2 + (a < 0.0f); r = r * 2 + (b > 1.5f);
  return r;
}

ull F(f_conv)(float a, int i, long l, unsigned long ul, ll q)
{
  ull h = 0;
  MIX (h, fbits ((float)i)); MIX (h, fbits ((float)l));
  MIX (h, fbits ((float)ul)); MIX (h, fbits ((float)q));
  MIX (h, fbits ((float)(unsigned)i)); MIX (h, fbits ((float)(short)i));
  if (a > -8e6f && a < 8e6f)
    { MIX (h, (int)a); MIX (h, (short)a); }
  if (a > -2e9f && a < 2e9f)
    MIX (h, (long)a);
  if (a >= 0.0f && a < 4e9f)
    MIX (h, (unsigned long)a);
  if (a > -9e18f && a < 9e18f)
    MIX (h, (ll)a);
  return h;
}

/* ---- long double (64-bit IEEE) -------------------------------------- */
static ull dbits (long double d)
{
  union { long double d; ull u; } x;
  x.d = d;
  return x.u;
}

ull F(d_arith)(long double a, long double b)
{
  ull h = 0;
  MIX (h, dbits (a + b)); MIX (h, dbits (a - b)); MIX (h, dbits (a * b));
  MIX (h, dbits (a / b)); MIX (h, dbits (-a));
  MIX (h, dbits (a * 0.5L - 3.0L));
  return h;
}

ull F(d_cmp)(long double a, long double b)
{
  unsigned r = 0;
  r = r * 2 + (a < b);  r = r * 2 + (a <= b); r = r * 2 + (a > b);
  r = r * 2 + (a >= b); r = r * 2 + (a == b); r = r * 2 + (a != b);
  return r;
}

ull F(d_conv)(long double a, float f, ll q, long l)
{
  ull h = 0;
  MIX (h, dbits ((long double)f)); MIX (h, fbits ((float)a));
  MIX (h, dbits ((long double)q)); MIX (h, dbits ((long double)(ull)q));
  MIX (h, dbits ((long double)l)); MIX (h, dbits ((long double)(unsigned long)l));
  if (a > -9e18L && a < 9e18L)
    MIX (h, (ll)a);
  if (a > -2e9L && a < 2e9L)
    MIX (h, (long)a);
  if (a >= 0.0L && a < 4e9L)
    MIX (h, (unsigned long)a);
  return h;
}

/* ---- variadics ------------------------------------------------------- */
ull F(va_sum)(int n, ...)
{
  va_list ap;
  ull h = 0;
  va_start (ap, n);
  for (int i = 0; i < n; i++)
    switch (i % 5)
      {
      case 0: MIX (h, va_arg (ap, int)); break;
      case 1: MIX (h, va_arg (ap, long)); break;
      case 2: MIX (h, va_arg (ap, ll)); break;
      case 3: MIX (h, fbits ((float)va_arg (ap, double))); break;
      case 4: MIX (h, dbits (va_arg (ap, long double))); break;
      }
  va_end (ap);
  return h;
}

ull F(va_inner)(int n, va_list ap)
{
  ull h = 0;
  for (int i = 0; i < n; i++)
    MIX (h, va_arg (ap, int));
  return h;
}

ull F(va_outer)(int n, ...)
{
  va_list ap;
  va_start (ap, n);
  ull h = F(va_inner) (n, ap);
  va_end (ap);
  return h;
}

extern ull OTHER(va_sum)(int, ...);
extern ull OTHER(va_outer)(int, ...);

/* Calls into the other compiler's variadic functions.  */
ull F(va_cross)(int a, long b, ll c, float d, long double e, char f)
{
  ull h = OTHER(va_sum) (5, a, b, c, d, e);
  MIX (h, OTHER(va_outer) (4, a, (int)f, a + 1, (int)b));
  return h;
}

/* ---- structs --------------------------------------------------------- */
struct S1 { char a; };
struct S3 { char a, b, c; };
struct S4 { short a; char b; char c; };
struct S5 { char a; int b; char c; };
struct S7 { int x; long y; };
struct S8 { ll v; };
struct S13 { char a; long double d; int e; char f; };

ull F(st_args)(struct S1 a, struct S3 b, int k, struct S5 c, struct S7 d,
	       struct S8 e, struct S13 f, char z)
{
  ull h = 0;
  MIX (h, a.a); MIX (h, b.a); MIX (h, b.b); MIX (h, b.c); MIX (h, k);
  MIX (h, c.a); MIX (h, c.b); MIX (h, c.c); MIX (h, d.x); MIX (h, d.y);
  MIX (h, e.v); MIX (h, f.a); MIX (h, dbits (f.d)); MIX (h, f.e);
  MIX (h, f.f); MIX (h, z);
  return h;
}

struct S3 F(st_ret3)(int k) { struct S3 s = { k, k >> 8, k >> 16 }; return s; }
struct S4 F(st_ret4)(int k) { struct S4 s = { k, k >> 3, k >> 11 }; return s; }
struct S7 F(st_ret7)(int k, long l) { struct S7 s = { k, l }; return s; }
struct S13 F(st_ret13)(char a, long double d)
{
  struct S13 s = { a, d, a * 3, (char)(a + 1) };
  return s;
}

extern ull OTHER(st_args)(struct S1, struct S3, int, struct S5, struct S7,
			  struct S8, struct S13, char);
extern struct S3 OTHER(st_ret3)(int);
extern struct S7 OTHER(st_ret7)(int, long);
extern struct S13 OTHER(st_ret13)(char, long double);

ull F(st_cross)(int k, long l, ll q, long double d)
{
  struct S1 a = { k };
  struct S3 b = OTHER(st_ret3) (k);
  struct S5 c = { k >> 2, k * 3, k >> 9 };
  struct S7 e7 = OTHER(st_ret7) (k, l);
  struct S8 e8 = { q };
  struct S13 f = OTHER(st_ret13) ((char)k, d);
  ull h = OTHER(st_args) (a, b, k, c, e7, e8, f, (char)l);
  struct S4 s4 = F(st_ret4) (k);
  MIX (h, s4.a); MIX (h, s4.b); MIX (h, s4.c);
  return h;
}

/* ---- misc C features ------------------------------------------------ */
struct Bits { unsigned a : 3; signed b : 5; unsigned c : 12; unsigned d : 1;
	      signed e : 9; };

ull F(bitfields)(int x, int y)
{
  struct Bits s;
  s.a = x; s.b = y; s.c = x * y; s.d = x >> 5; s.e = y - x;
  ull h = 0;
  MIX (h, s.a); MIX (h, s.b); MIX (h, s.c); MIX (h, s.d); MIX (h, s.e);
  s.b += 3; s.c ^= 0xabc;
  MIX (h, s.b); MIX (h, s.c);
  return h;
}

ull F(vla)(int n, int seed)
{
  n = (n & 31) + 1;
  int v[n];
  char *p = __builtin_alloca (n + 3);
  for (int i = 0; i < n; i++)
    v[i] = seed * i + 3, p[i] = (char)(seed + i);
  ull h = 0;
  for (int i = n - 1; i >= 0; i--)
    MIX (h, v[i] + p[i]);
  return h;
}

ull F(switcher)(int k)
{
  ull h = 0;
  for (int i = 0; i < 12; i++)
    switch ((k + i) & 15)
      {
      case 0: MIX (h, 11); break;
      case 1: MIX (h, 22); break;
      case 2: MIX (h, k); break;
      case 3: MIX (h, -k); /* fall through */
      case 4: MIX (h, 44); break;
      case 5: MIX (h, 55); break;
      case 7: MIX (h, 77); break;
      case 8: MIX (h, k * 8); break;
      case 9: MIX (h, 99); break;
      case 10: MIX (h, 1010); break;
      case 13: MIX (h, 1313); break;
      default: MIX (h, i); break;
      }
  return h;
}

/* Function pointers across compilers, and indirect calls returning wide
   values.  */
typedef ll (*llfn)(char, ll, int, long, ll, short);
extern ll OTHER(ll_args)(char, ll, int, long, ll, short);
ull F(fnptr)(ll a, ll b, int k)
{
  volatile llfn f = (k & 1) ? OTHER(ll_args) : F(ll_args);
  return f ((char)k, a, k, (long)b, b, (short)k);
}

/* ---- bit builtins (CEdev runtime helpers; clang-only spellings) ------- */
ull F(bits)(ull x, int k)
{
  ull h = 0;
  unsigned u = (unsigned)x | 1;
  unsigned short s = (unsigned short)x | 1;
  unsigned long l = (unsigned long)x | 1;
  u48 q = (u48)x | 1;
  ull w = x | 1;
  MIX (h, __builtin_clz (u)); MIX (h, __builtin_ctz (u));
  MIX (h, __builtin_clzs (s)); MIX (h, __builtin_ctzs (s));
  MIX (h, __builtin_clzl (l)); MIX (h, __builtin_ctzl (l));
  MIX (h, __builtin_clzll (w)); MIX (h, __builtin_ctzll (w));
  MIX (h, __builtin_popcount ((unsigned)x)); MIX (h, __builtin_popcountl ((unsigned long)x));
  MIX (h, __builtin_popcountll (x)); MIX (h, __builtin_parity ((unsigned)x));
  MIX (h, __builtin_ffs ((int)x)); MIX (h, __builtin_ffsl ((long)x));
  MIX (h, __builtin_clrsb ((int)x));
  MIX (h, __builtin_bswap16 ((unsigned short)x)); MIX (h, __builtin_bswap32 ((unsigned long)x));
  MIX (h, __builtin_bswap64 (x));
  MIX (h, __builtin_rotateleft32 ((unsigned long)x, k & 31));
  MIX (h, __builtin_rotateright16 ((unsigned short)x, k & 15));
  MIX (h, __builtin_rotateleft64 (x, k & 63));
  (void)q;
  return h;
}

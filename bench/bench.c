/* Benchmark functions: generic kernels plus code lifted from Shards'
   renderer.c (F(mix8), F(unpack), F(find_runs), F(dim1555)).  No `long`.  */
#ifndef F
#define F(n) n
#endif
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;

/* --- generic --- */
int F(add3)(int a, int b, int c) { return a + b + c; }
int F(sum)(const int *a, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
void F(copy)(unsigned char *d, const unsigned char *s, unsigned n) { while (n--) *d++ = *s++; }
int F(clamp)(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
unsigned F(my_strlen)(const char *s) { const char *p = s; while (*p) p++; return p - s; }
int F(dot)(const int *a, const int *b, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i] * b[i]; return s; }
extern void sink(int, int);
void F(twocalls)(int x) { sink(x, 1); sink(x + 5, 2); }
int F(g_counter);
void F(bump)(void) { F(g_counter)++; }

/* --- from shards-ce src/renderer.c --- */
static const uint8_t sprite_ink[16] = {0, 255, 31, 224, 7, 100, 3, 50, 9, 10, 11, 12, 13, 14, 15, 16};

uint8_t F(mix8)(unsigned a, unsigned b) {
  uint8_t h = (uint8_t)(a * 151u + b * 73u + 17u);
  h ^= h >> 3;
  h *= 29;
  return h ^ (h >> 4);
}

void F(unpack)(uint8_t *img, const uint8_t *packed) {
  for (unsigned i = 0; i < 128; i++) {
    img[2 * i] = sprite_ink[packed[i] >> 4];
    img[2 * i + 1] = sprite_ink[packed[i] & 15];
  }
}

struct Decoded {
  unsigned key;
  uint8_t img[16][16];
  uint8_t first[17];
  uint8_t run[128][3];
};

void F(find_runs)(struct Decoded *d, uint8_t size) {
  uint8_t n = 0;
  for (uint8_t row = 0; row < size; row++) {
    d->first[row] = n;
    const uint8_t *src = d->img[row];
    for (uint8_t col = 0; col < size;) {
      uint8_t c = src[col], end = col + 1;
      if (!c) { col = end; continue; }
      while (end < size && src[end] == c) ++end;
      if (n == 128) { d->first[0] = 255; return; }
      d->run[n][0] = col;
      d->run[n][1] = end;
      d->run[n++][2] = c;
      col = end;
    }
  }
  d->first[size] = n;
}

uint16_t F(dim1555)(uint16_t c, unsigned light) {
  unsigned r = (c >> 10) & 31, g = (c >> 5) & 31, b = c & 31;
  return (uint16_t)((r * light >> 5) << 10 | (g * light >> 5) << 5 | (b * light >> 5));
}

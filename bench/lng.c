typedef unsigned long u32; typedef long s32;
u32 shl(u32 a, unsigned char n) { return a << n; }
u32 shr(u32 a, unsigned char n) { return a >> n; }
s32 sar(s32 a, unsigned char n) { return a >> n; }
u32 shr15(u32 a) { return a >> 15; }
u32 mul(u32 a, u32 b) { return a * b; }
u32 udiv(u32 a, u32 b) { return a / b; }
s32 sdiv(s32 a, s32 b) { return a / b; }
u32 andl(u32 a, u32 b) { return a & b; }
int ltu(u32 a, u32 b) { return a < b ? 5 : 9; }
int lts(s32 a, s32 b) { return a < b ? 5 : 9; }
u32 zext(unsigned x) { return x; }
s32 sext(int x) { return x; }
unsigned trunc(u32 x) { return x; }

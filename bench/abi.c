char c1(char a, char b) { return a + b; }
short s1(short a, short b) { return a + b; }
int i1(int a, int b) { return a + b; }
long l1(long a, long b) { return a + b; }
long long ll1(long long a) { return a; }
int *p1(int *p, int i) { return p + i; }
extern int ext(int, char, long);
int call1(int x) { return ext(x, 3, 5L) + 1; }
int mul(int a, int b) { return a * b; }
int divi(int a, int b) { return a / b; }
int sum(const int *a, int n) { int s = 0; for (int i = 0; i < n; i++) s += a[i]; return s; }
void copy(unsigned char *d, const unsigned char *s, int n) { while (n--) *d++ = *s++; }
int g; void setg(int v) { g = v; }
int locals(int a) { volatile int x[4]; x[0]=a; x[3]=a+1; return x[0]+x[3]; }

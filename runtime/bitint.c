/* _BitInt runtime for ez80-gcc.

   GCC lowers large _BitInt multiplication and division to these libgcc
   entry points.  ez80-gcc uses little-endian 32-bit limbs (see
   ez80_c_bitint_type_info); bits of the top limb above the precision are
   unspecified.  Limbs are little-endian, so this code works on bytes and
   only rounds result sizes up to whole limbs.  A positive precision is an unsigned operand of that many
   bits, a negative one a signed operand of -prec bits.

   Copyright (C) 2026 The gcc-ez80 contributors.  GPLv3 or later, with the
   GCC Runtime Library Exception.  */

typedef unsigned char limb;
typedef long prec_t; /* SImode, as GCC passes it */

/* Bytes in an object of PREC bits: whole 4-byte limbs.  */
static unsigned long
obj_bytes (unsigned long bits)
{
  return (bits + 31) / 32 * 4;
}

static unsigned long
abs_prec (prec_t p)
{
  return p < 0 ? (unsigned long) -p : (unsigned long) p;
}

/* Limb I of X, with the partial top limb extended and limbs beyond the
   precision filled with the extension.  */
static limb
get_limb (const limb *x, prec_t prec, unsigned long i)
{
  unsigned long bits = abs_prec (prec);
  unsigned long n = (bits + 7) / 8;
  unsigned rem = bits % 8;
  limb top;

  if (n == 0)
    return 0;
  top = x[n - 1];
  if (rem)
    {
      if (prec < 0 && ((top >> (rem - 1)) & 1))
	top |= (limb) (0xFF << rem);
      else
	top &= (limb) ((1u << rem) - 1);
    }
  if (i < n - 1)
    return x[i];
  if (i == n - 1)
    return top;
  return prec < 0 && (top & 0x80) ? 0xFF : 0;
}

void
__mulbitint3 (limb *ret, prec_t retprec, const limb *u, prec_t uprec,
	      const limb *v, prec_t vprec)
{
  unsigned long rn = obj_bytes (abs_prec (retprec));
  unsigned long i, j;

  for (i = 0; i < rn; i++)
    ret[i] = 0;
  for (i = 0; i < rn; i++)
    {
      unsigned ui = get_limb (u, uprec, i);
      unsigned carry = 0;
      if (!ui)
	continue;
      for (j = 0; i + j < rn; j++)
	{
	  unsigned t = ret[i + j] + ui * get_limb (v, vprec, j) + carry;
	  ret[i + j] = (limb) t;
	  carry = t >> 8;
	}
    }
}

static void
negate (limb *x, unsigned long n)
{
  unsigned carry = 1;
  for (unsigned long i = 0; i < n; i++)
    {
      unsigned t = (limb) ~x[i] + carry;
      x[i] = (limb) t;
      carry = t >> 8;
    }
}

/* Store the N-limb two's complement value X into DST of PREC bits.  */
static void
put (limb *dst, prec_t prec, const limb *x, unsigned long n)
{
  unsigned long dn = obj_bytes (abs_prec (prec));
  limb ext = n && (x[n - 1] & 0x80) ? 0xFF : 0;
  for (unsigned long i = 0; i < dn; i++)
    dst[i] = i < n ? x[i] : ext;
}

void
__divmodbitint4 (limb *q, prec_t qprec, limb *r, prec_t rprec,
		 const limb *u, prec_t uprec, const limb *v, prec_t vprec)
{
  unsigned long ub = abs_prec (uprec), vb = abs_prec (vprec);
  /* One spare limb so that |INT_MIN| and the sign bit always fit.  */
  unsigned long n = ((ub > vb ? ub : vb) + 7) / 8 + 1;
  limb ua[n], va[n], quo[n], rem[n];
  unsigned long i;
  int bit;

  for (i = 0; i < n; i++)
    {
      ua[i] = get_limb (u, uprec, i);
      va[i] = get_limb (v, vprec, i);
      quo[i] = rem[i] = 0;
    }
  int neg_u = uprec < 0 && (ua[n - 1] & 0x80);
  int neg_v = vprec < 0 && (va[n - 1] & 0x80);
  if (neg_u)
    negate (ua, n);
  if (neg_v)
    negate (va, n);

  /* Restoring binary long division on the magnitudes.  */
  for (i = n; i-- > 0;)
    for (bit = 7; bit >= 0; bit--)
      {
	unsigned carry = (ua[i] >> bit) & 1;
	unsigned long k;
	for (k = 0; k < n; k++)
	  {
	    unsigned t = ((unsigned) rem[k] << 1) | carry;
	    rem[k] = (limb) t;
	    carry = t >> 8;
	  }
	/* rem >= va ?  */
	int ge = 1;
	for (k = n; k-- > 0;)
	  if (rem[k] != va[k])
	    {
	      ge = rem[k] > va[k];
	      break;
	    }
	if (ge)
	  {
	    unsigned borrow = 0;
	    for (k = 0; k < n; k++)
	      {
		unsigned t = rem[k] - va[k] - borrow;
		rem[k] = (limb) t;
		borrow = (t >> 8) & 1;
	      }
	    quo[i] |= (limb) (1u << bit);
	  }
      }

  if (q)
    {
      if (neg_u != neg_v)
	negate (quo, n);
      put (q, qprec, quo, n);
    }
  if (r)
    {
      if (neg_u)
	negate (rem, n);
      put (r, rprec, rem, n);
    }
}

/* Conversions between _BitInt and float (SFmode) / long double (DFmode).
   CEdev's double is float, so these are the only two formats.  */

/* Magnitude of X as the top 64 significant bits in *HI, with any lower
   nonzero bits ORed into bit 0 (sticky, so a single later rounding of *HI
   is correct), and the power of two to scale *HI by in *SCALE.  Returns
   whether X is negative.  */
static int
bitint_top64 (const limb *x, prec_t prec, unsigned long long *hi, int *scale)
{
  unsigned long bits = abs_prec (prec);
  unsigned long n = (bits + 7) / 8 + 1, i;
  limb m[n];
  int neg;

  for (i = 0; i < n; i++)
    m[i] = get_limb (x, prec, i);
  neg = prec < 0 && (m[n - 1] & 0x80);
  if (neg)
    negate (m, n);

  /* Index of the highest set bit.  */
  long top = -1;
  for (i = n; i-- > 0;)
    if (m[i])
      {
	int b = 7;
	while (!((m[i] >> b) & 1))
	  b--;
	top = (long) (i * 8 + b);
	break;
      }
  *hi = 0;
  *scale = 0;
  if (top < 0)
    return neg;

  long low = top - 63; /* bit position of *HI's bit 0 */
  int sticky = 0;
  for (long bit = top; bit >= 0 && bit >= low; bit--)
    if ((m[bit / 8] >> (bit % 8)) & 1)
      *hi |= 1ULL << (bit - (low > 0 ? low : 0));
  if (low > 0)
    {
      for (long bit = 0; bit < low; bit++)
	if ((m[bit / 8] >> (bit % 8)) & 1)
	  {
	    sticky = 1;
	    break;
	  }
      *hi |= sticky;
      *scale = (int) low;
    }
  return neg;
}

float frexpf (float, int *);
float ldexpf (float, int);
long double frexpl (long double, int *);
long double ldexpl (long double, int);

float
__floatbitintsf (const limb *u, prec_t prec)
{
  unsigned long long hi;
  int scale;
  int neg = bitint_top64 (u, prec, &hi, &scale);
  float f = ldexpf ((float) hi, scale);
  return neg ? -f : f;
}

long double
__floatbitintdf (const limb *u, prec_t prec)
{
  unsigned long long hi;
  int scale;
  int neg = bitint_top64 (u, prec, &hi, &scale);
  long double f = ldexpl ((long double) hi, scale);
  return neg ? -f : f;
}

/* Store MANT * 2^SHIFT (truncated toward zero), negated if NEG, into the
   PREC-bit _BitInt R.  */
static void
bitint_from_mant (limb *r, prec_t prec, unsigned long long mant, int shift,
		  int neg)
{
  unsigned long dn = obj_bytes (abs_prec (prec)), i;
  limb x[dn];

  if (shift < 0)
    {
      mant = shift <= -64 ? 0 : mant >> -shift;
      shift = 0;
    }
  for (i = 0; i < dn; i++)
    x[i] = 0;
  for (int b = 0; b < 64; b++)
    if ((mant >> b) & 1)
      {
	unsigned long pos = (unsigned long) shift + b;
	if (pos / 8 < dn)
	  x[pos / 8] |= (limb) (1u << (pos % 8));
      }
  if (neg)
    negate (x, dn);
  for (i = 0; i < dn; i++)
    r[i] = x[i];
}

void
__fixsfbitint (limb *r, prec_t prec, float a)
{
  int e = 0;
  int neg = a < 0;
  float m = frexpf (neg ? -a : a, &e);	/* |a| = m * 2^e, m in [0.5, 1) */
  if (!(m > 0))				/* zero or NaN */
    {
      bitint_from_mant (r, prec, 0, 0, 0);
      return;
    }
  bitint_from_mant (r, prec, (unsigned long long) ldexpf (m, 24), e - 24,
		    neg);
}

void
__fixdfbitint (limb *r, prec_t prec, long double a)
{
  int e = 0;
  int neg = a < 0;
  long double m = frexpl (neg ? -a : a, &e);
  if (!(m > 0))
    {
      bitint_from_mant (r, prec, 0, 0, 0);
      return;
    }
  bitint_from_mant (r, prec, (unsigned long long) ldexpl (m, 53), e - 53,
		    neg);
}

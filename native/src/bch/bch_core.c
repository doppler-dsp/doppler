/*
 * bch_core.c — a cyclic code with one correctable error.
 *
 * Everything is one operation, multiplication by x modulo g(x): the encoder
 * and the syndrome divide with it, the check of a code walks it to see that
 * no two positions share a syndrome, and the decoder walks it to the
 * position of the error. See docs/design/bch.md.
 */
#include "doppler/bch/bch_core.h"

/* r * x mod g. `g` has bit `parity` set and r is below it. */
static uint32_t
times_x (uint32_t r, uint32_t g, unsigned parity)
{
  r <<= 1;
  return (r >> parity) & 1u ? r ^ g : r;
}

/* The remainder of `nbits` bits followed by `parity` zeros. Feeding each bit
   in at the top of the register is what multiplies by x^parity. */
static uint32_t
remainder_of (const dp_bch_t *bch, const uint8_t *bits, unsigned nbits)
{
  const uint32_t g = bch->code.poly;
  const unsigned p = bch->parity;
  uint32_t       r = 0;
  for (unsigned i = 0; i < nbits; i++)
    r = times_x (r ^ ((uint32_t)(bits[i] & 1u) << (p - 1u)), g, p);
  return r;
}

int
dp_bch_init (dp_bch_t *bch, const dp_bch_code_t *c)
{
  unsigned parity = 0;
  while (parity < 31u && (c->poly >> (parity + 1u)) != 0)
    parity++;
  /* The x^0 term makes x invertible, which is what lets the walk below stand
     for every pair of positions. */
  if (parity == 0 || (c->poly & 1u) == 0 || c->n <= parity
      || (c->invert >> parity) != 0)
    return 0;

  /* A single error at x^p has the syndrome x^p mod g. The powers repeat only
     by returning to x^0, so the first return is the first pair of positions
     that cannot be told apart. */
  uint32_t r = 1u;
  for (unsigned p = 1; p < c->n; p++)
    {
      r = times_x (r, c->poly, parity);
      if (r == 1u)
        return 0;
    }

  bch->code   = *c;
  bch->parity = parity;
  bch->k      = c->n - parity;
  bch->len    = (size_t)c->n + c->filler;
  return 1;
}

void
dp_bch_encode (const dp_bch_t *bch, const uint8_t *info, uint8_t *check)
{
  const uint32_t sent = remainder_of (bch, info, bch->k) ^ bch->code.invert;
  for (unsigned i = 0; i < bch->parity; i++)
    check[i] = (uint8_t)((sent >> (bch->parity - 1u - i)) & 1u);
  for (unsigned i = 0; i < bch->code.filler; i++)
    check[bch->parity + i] = 0;
}

uint32_t
dp_bch_syndrome (const dp_bch_t *bch, const uint8_t *word)
{
  /* The parity the information calls for, against the parity received. */
  uint32_t s = remainder_of (bch, word, bch->k) ^ bch->code.invert;
  for (unsigned i = 0; i < bch->parity; i++)
    s ^= (uint32_t)(word[bch->k + i] & 1u) << (bch->parity - 1u - i);
  return s;
}

int
dp_bch_decode (const dp_bch_t *bch, uint8_t *word, int correct)
{
  const uint32_t s = dp_bch_syndrome (bch, word);
  if (s == 0)
    return 0;
  if (!correct)
    return -1;
  uint32_t r = 1u;
  for (unsigned p = 0; p < bch->code.n; p++)
    {
      if (r == s)
        {
          word[bch->code.n - 1u - p] ^= 1u;
          return 1;
        }
      r = times_x (r, bch->code.poly, bch->parity);
    }
  return -1;
}

#include <gfc/gfc.h>
#include <stdlib.h>

// The speck code is a cut down version of https://github.com/madmo/speck,
// licensed under the ISC license.
#define SPECK_TYPE uint32_t
#define SPECK_ROUNDS 27
#define SPECK_KEY_LEN 4

#define ROR(x, r) ((x >> r) | (x << ((sizeof(SPECK_TYPE) * 8) - r)))
#define ROL(x, r) ((x << r) | (x >> ((sizeof(SPECK_TYPE) * 8) - r)))
#define R(x, y, k) (x = ROR(x, 8), x += y, x ^= k, y = ROL(y, 3), y ^= x)

void speck_expand(SPECK_TYPE const K[SPECK_KEY_LEN],
                  SPECK_TYPE S[SPECK_ROUNDS]) {
  SPECK_TYPE i, b = K[0];
  SPECK_TYPE a[SPECK_KEY_LEN - 1];

  for (i = 0; i < (SPECK_KEY_LEN - 1); i++) {
    a[i] = K[i + 1];
  }
  S[0] = b;
  for (i = 0; i < SPECK_ROUNDS - 1; i++) {
    R(a[i % (SPECK_KEY_LEN - 1)], b, i);
    S[i + 1] = b;
  }
}

void speck_encrypt(SPECK_TYPE const pt[2], SPECK_TYPE ct[2],
                   SPECK_TYPE const K[SPECK_ROUNDS]) {
  SPECK_TYPE i;
  ct[0] = pt[0];
  ct[1] = pt[1];

  for (i = 0; i < SPECK_ROUNDS; i++) {
    R(ct[1], ct[0], K[i]);
  }
}

// Function Fe and fe are from the Figure 3 of
// https://www.cs.ucdavis.edu/~rogaway/papers/subset.pdf
// For the random function F we use speck
// with a block size of 64 bits and a key size of 128 bits.

// This is the random function F_j(R) in the paper.
uint64_t F(const GFC *gfc, const uint64_t j, const uint64_t R) {
  const uint32_t *key = gfc->speck_exp + (j - 1) * SPECK_ROUNDS;
  // Split and join the words by value instead of casting between uint64_t* and
  // uint32_t*: the latter violates strict aliasing and depends on endianness.
  const uint32_t pt[2] = {(uint32_t)R, (uint32_t)(R >> 32)};
  uint32_t ct[2];
  speck_encrypt(pt, ct, key);
  return ((uint64_t)ct[1] << 32) | ct[0];
}

// This is the function fe[r,a,b]_K(m) in the paper.
uint64_t fe(const GFC *gfc, const uint64_t m) {
  uint64_t L, R, tmp;

  L = m % gfc->a;
  R = m / gfc->a;

  for (uint64_t j = 1; j <= gfc->r; j++) {
    // j & 1 is true if j is odd
    // F is reduced first as L + F could overflow, which is not invertible.
    if (j & 1) {
      tmp = (L + F(gfc, j, R) % gfc->a) % gfc->a;
    } else {
      tmp = (L + F(gfc, j, R) % gfc->b) % gfc->b;
    }
    L = R;
    R = tmp;
  }

  if (gfc->r & 1) {
    return gfc->a * L + R;
  } else {
    return gfc->a * R + L;
  }
}

// This is the function fe^-1[r,a,b]_K(m) in the paper.
uint64_t fe_inv(const GFC *gfc, const uint64_t m) {
  uint64_t L, R, tmp;

  if (gfc->r & 1) {
    R = m % gfc->a;
    L = m / gfc->a;
  } else {
    L = m % gfc->a;
    R = m / gfc->a;
  }

  for (uint64_t j = gfc->r; j >= 1; j--) {
    if (j & 1) {
      // We apply the same trick as the following impl. to prevent underflows:
      // https://github.com/urbit/urbit-ob/blob/master/src/internal/ob.js#L152-L157
      tmp = (R + gfc->a - (F(gfc, j, L) % gfc->a)) % gfc->a;
      // tmp = (R - tmp) % gfc->a;
    } else {
      tmp = (R + gfc->b - (F(gfc, j, L) % gfc->b)) % gfc->b;
      // tmp = (R - tmp) % gfc->b;
    }
    R = L;
    L = tmp;
  }

  return gfc->a * R + L;
}

// Smallest x such that x * x >= n. This is computed with integers only as
// doubles cannot represent every n above 2^53.
static uint64_t ceil_sqrt(uint64_t n) {
  uint64_t x = 0; // floor(sqrt(n)), at most 2^32 - 1
  for (uint64_t bit = UINT64_C(1) << 31; bit != 0; bit >>= 1) {
    const uint64_t y = x | bit;
    if (y * y <= n) {
      x = y;
    }
  }
  return x * x < n ? x + 1 : x;
}

GFC *gfc_init(uint64_t range, uint64_t rounds, uint64_t seed) {
  // This also ensures that the size of the round keys does not overflow.
  if (rounds > GFC_MAX_ROUNDS) {
    return NULL;
  }
  GFC *gfc = calloc(1, sizeof(GFC));
  if (gfc == NULL) {
    return NULL;
  }
  gfc->M = range;
  gfc->r = rounds;
  // Compute the constants a and b such that ab >= range,
  // according to the method of Section 6.
  gfc->a = ceil_sqrt(range);
  gfc->b = gfc->a;
  // Precompute the speck round keys
  // (at least one, as calloc(0, ...) is allowed to return NULL)
  gfc->speck_exp =
      calloc((rounds > 0 ? rounds : 1) * SPECK_ROUNDS, sizeof(uint32_t));
  if (gfc->speck_exp == NULL) {
    free(gfc);
    return NULL;
  }
  for (uint64_t i = 0; i < gfc->r; i++) {
    const uint32_t key[SPECK_KEY_LEN] = {(uint32_t)seed, (uint32_t)(seed >> 32),
                                         (uint32_t)i, (uint32_t)(i >> 32)};
    speck_expand(key, gfc->speck_exp + i * SPECK_ROUNDS);
  }
  return gfc;
}

void gfc_destroy(GFC *gfc) {
  if (gfc == NULL) {
    return;
  }
  free(gfc->speck_exp);
  free(gfc);
}

// This is the function Fe^-1[r,a,b]_K(m) in the paper.
uint64_t gfc_decrypt(const GFC *gfc, const uint64_t m) {
  // Out of range inputs may never cycle back into the range.
  if (m >= gfc->M) {
    return GFC_INVALID;
  }
  uint64_t c = fe_inv(gfc, m);
  while (c >= gfc->M) {
    c = fe_inv(gfc, c);
  }
  return c;
}

// This is the function Fe[r,a,b]_K(m) in the paper.
uint64_t gfc_encrypt(const GFC *gfc, const uint64_t m) {
  // Out of range inputs may never cycle back into the range.
  if (m >= gfc->M) {
    return GFC_INVALID;
  }
  uint64_t c = fe(gfc, m);
  while (c >= gfc->M) {
    c = fe(gfc, c);
  }
  return c;
}

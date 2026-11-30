#include <gfc/gfc.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

// Internal functions, exposed here to check them against published vectors.
void speck_expand(const uint32_t K[4], uint32_t S[27]);
void speck_encrypt(const uint32_t pt[2], uint32_t ct[2], const uint32_t K[27]);

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      printf("%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond);          \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

void test_range(uint64_t range, uint64_t rounds) {
  uint64_t *counts = calloc(range + 1, sizeof(uint64_t));
  if (counts == NULL) {
    exit(1);
  }
  GFC *gfc = gfc_init(range, rounds, 42);
  for (uint64_t i = 0; i < range; i++) {
    uint64_t enc = gfc_encrypt(gfc, i);
    uint64_t dec = gfc_decrypt(gfc, enc);
    if (dec != i) {
      printf("dec[%" PRIu64 "] = %" PRIu64 "\n", i, dec);
      exit(1);
    }
    counts[enc]++;
  }
  for (uint64_t i = 0; i < range; i++) {
    if (counts[i] != 1) {
      printf("counts[%" PRIu64 "] = %" PRIu64 "\n", i, counts[i]);
      exit(1);
    }
  }
  gfc_destroy(gfc);
  free(counts);
}

// Speck64/128 test vector from the Speck paper
// (https://eprint.iacr.org/2013/404).
void test_speck_vector(void) {
  const uint32_t key[4] = {0x03020100, 0x0b0a0908, 0x13121110, 0x1b1a1918};
  const uint32_t pt[2] = {0x7475432d, 0x3b726574};
  uint32_t exp[27];
  uint32_t ct[2];
  speck_expand(key, exp);
  speck_encrypt(pt, ct, exp);
  CHECK(ct[0] == 0x454e028b);
  CHECK(ct[1] == 0x8c6fa548);
}

// These must never change: users rely on a (range, rounds, seed) triple always
// giving the same permutation, whatever the compiler, flags, or architecture.
void test_known_answers(void) {
  const struct {
    uint64_t range, rounds, seed;
    uint64_t in[4], out[4];
  } vectors[] = {
      {10, 6, 1, {0, 1, 5, 9}, {1, 7, 4, 9}},
      {10, 1, 0, {0, 1, 5, 9}, {0, 1, 4, 8}},
      {1000, 3, 7, {0, 1, 500, 999}, {315, 822, 851, 419}},
      {1000003,
       6,
       42,
       {0, 1, 500001, 1000002},
       {889943, 492907, 545812, 300448}},
      {1048576, 8, 7, {0, 1, 524288, 1048575}, {235544, 473915, 269945, 82575}},
      {1000000007,
       6,
       0xdeadbeefcafebabe,
       {0, 1, 500000003, 1000000006},
       {553073139, 308730037, 95473699, 801557730}},
      {1000000000000,
       10,
       42,
       {0, 1, 500000000000, 999999999999},
       {594356136099, 163058573437, 74421402632, 355163292529}},
      {1000000000000000000,
       6,
       42,
       {0, 1, 500000000000000000, 999999999999999999},
       {666992127046500639, 633116273882387081, 662871524785150783,
        969263539228674822}},
      {UINT64_MAX,
       6,
       2021,
       {0, 1, 9223372036854775807, UINT64_MAX - 1},
       {2877530710088213306, 16565805479418944180U, 792340170136848762,
        4687179331345586395}},
  };
  for (size_t i = 0; i < sizeof(vectors) / sizeof(vectors[0]); i++) {
    GFC *gfc = gfc_init(vectors[i].range, vectors[i].rounds, vectors[i].seed);
    CHECK(gfc != NULL);
    for (size_t j = 0; j < 4; j++) {
      CHECK(gfc_encrypt(gfc, vectors[i].in[j]) == vectors[i].out[j]);
      CHECK(gfc_decrypt(gfc, vectors[i].out[j]) == vectors[i].in[j]);
    }
    gfc_destroy(gfc);
  }
}

// Different seeds, including ones differing only in their upper half, must give
// different permutations.
void test_seeds(void) {
  enum { SEEDS = 256 };
  uint64_t first[2 * SEEDS][2];
  for (uint64_t i = 0; i < 2 * SEEDS; i++) {
    const uint64_t seed = i < SEEDS ? i : (i - SEEDS + 1) << 32;
    GFC *gfc = gfc_init(1000000000000, 6, seed);
    CHECK(gfc != NULL);
    first[i][0] = gfc_encrypt(gfc, 0);
    first[i][1] = gfc_encrypt(gfc, 1);
    gfc_destroy(gfc);
    for (uint64_t j = 0; j < i; j++) {
      CHECK(first[i][0] != first[j][0] || first[i][1] != first[j][1]);
    }
  }
}

// Check a sample of a range too large to be tested exhaustively.
void test_large_range(uint64_t range, uint64_t seed) {
  enum { SAMPLES = 1000 };
  GFC *gfc = gfc_init(range, 6, seed);
  CHECK(gfc != NULL);
  // a = b = ceil(sqrt(range)); a * b overflows when a = 2^32.
  CHECK(gfc->a == gfc->b);
  CHECK((gfc->a - 1) * (gfc->a - 1) < range);
  CHECK(gfc->a == UINT64_C(1) << 32 || gfc->a * gfc->a >= range);
  for (uint64_t i = 0; i < SAMPLES; i++) {
    const uint64_t in[3] = {i, range - 1 - i, i * (range / SAMPLES)};
    for (int j = 0; j < 3; j++) {
      const uint64_t enc = gfc_encrypt(gfc, in[j]);
      CHECK(enc < range);
      CHECK(gfc_decrypt(gfc, enc) == in[j]);
    }
  }
  gfc_destroy(gfc);
}

void test_large_ranges(void) {
  const uint64_t k = UINT32_MAX;
  const uint64_t ranges[] = {
      (UINT64_C(1) << 52) - 1,
      UINT64_C(1) << 52,
      (UINT64_C(1) << 52) + 1,
      (UINT64_C(1) << 53) + 1,
      1000000000000000000,
      10000000000000000000U,
      k * k - 1,
      k * k,
      k * k + 1,
      k * k + 2 * k,
      UINT64_MAX - 1,
      UINT64_MAX,
  };
  for (size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++) {
    for (uint64_t seed = 0; seed < 8; seed++) {
      test_large_range(ranges[i], seed);
    }
  }
}

// These inputs used to collide because L + F overflowed in the first round.
void test_round_overflow(void) {
  const uint64_t x = 4547599836270597839;
  const uint64_t y = 4547599835703138110;
  GFC *gfc = gfc_init(10000000000000000000U, 6, 1);
  CHECK(gfc != NULL);
  CHECK(gfc_encrypt(gfc, x) != gfc_encrypt(gfc, y));
  CHECK(gfc_decrypt(gfc, gfc_encrypt(gfc, x)) == x);
  CHECK(gfc_decrypt(gfc, gfc_encrypt(gfc, y)) == y);
  gfc_destroy(gfc);
}

void test_invalid_rounds(void) {
  CHECK(gfc_init(10, GFC_MAX_ROUNDS + 1, 1) == NULL);
  // rounds * 27 (the number of round keys) overflows to 2.
  CHECK(gfc_init(10, 683212743470724134, 1) == NULL);
  CHECK(gfc_init(10, UINT64_MAX, 1) == NULL);
  GFC *gfc = gfc_init(10, GFC_MAX_ROUNDS, 1);
  CHECK(gfc != NULL);
  CHECK(gfc_decrypt(gfc, gfc_encrypt(gfc, 5)) == 5);
  gfc_destroy(gfc);
}

void test_out_of_range(void) {
  const uint64_t ranges[] = {0, 1, 2, 3, 10, 1000003, UINT64_MAX};
  for (size_t i = 0; i < sizeof(ranges) / sizeof(ranges[0]); i++) {
    // With range = 2 and m = 2, seed 3 used to loop forever.
    for (uint64_t seed = 0; seed < 8; seed++) {
      GFC *gfc = gfc_init(ranges[i], 6, seed);
      CHECK(gfc != NULL);
      CHECK(gfc_encrypt(gfc, ranges[i]) == GFC_INVALID);
      CHECK(gfc_decrypt(gfc, ranges[i]) == GFC_INVALID);
      CHECK(gfc_encrypt(gfc, UINT64_MAX) == GFC_INVALID);
      CHECK(gfc_decrypt(gfc, UINT64_MAX) == GFC_INVALID);
      gfc_destroy(gfc);
    }
  }
}

int main() {
  test_speck_vector();
  test_known_answers();
  test_seeds();
  test_large_ranges();
  test_round_overflow();
  test_invalid_rounds();
  test_out_of_range();
  gfc_destroy(NULL);
  for (uint64_t range = 1; range <= 300; range++) {
    for (uint64_t rounds = 0; rounds <= 8; rounds++) {
      test_range(range, rounds);
    }
  }
  test_range(0, 0);
  test_range(0, 1);
  test_range(1, 0);
  test_range(1, 1);
  test_range(10, 1);
  test_range(100, 1);
  test_range(100, 6);
  test_range(500 * 1000, 6);
  return 0;
}

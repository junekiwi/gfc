#pragma once

#include <stdint.h>

// Maximum number of Feistel rounds. This bounds the memory used by a GFC
// (108 bytes per round); 6 to 10 rounds are enough in practice.
#define GFC_MAX_ROUNDS 65536

// Returned by gfc_encrypt and gfc_decrypt for out of range inputs. This is
// never a valid output as they are strictly below range <= UINT64_MAX.
#define GFC_INVALID UINT64_MAX

typedef struct GFC GFC;

struct GFC {
  uint64_t M;  // Range
  uint64_t r;  // Number of feistel rounds
  uint64_t a;
  uint64_t b;
  uint32_t* speck_exp;
};

// Create a permutation of [0, range). Returns NULL if rounds > GFC_MAX_ROUNDS,
// or if memory cannot be allocated. A range of 0 is valid, but empty.
GFC* gfc_init(uint64_t range, uint64_t rounds, uint64_t seed);

// Free a permutation. Does nothing if gfc is NULL.
void gfc_destroy(GFC* gfc);

// Both return GFC_INVALID if m >= range. gfc must not be NULL.
uint64_t gfc_decrypt(const GFC* gfc, uint64_t m);
uint64_t gfc_encrypt(const GFC* gfc, uint64_t m);

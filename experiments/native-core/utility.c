// Deterministic 32-bit utility/random bridge. UCRT's rand() is a private algorithm;
// this is NOT a bit-compatible reimplementation. It is a documented, seeded,
// thread-safe generator so callers get the same contract (range, repeatability
// after srand(seed), srand(1) default) without pretending to reproduce UCRT output.
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))

static _Thread_local uint32_t state = 1;
static _Thread_local int have_state;

static uint32_t MS next_random(void) {
  // xorshift32: full-period, no division, deterministic per seed.
  uint32_t x = have_state ? state : 1;
  have_state = 1;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state = x;
  return x;
}

int MS probe_rand(void) { return (int)(next_random() & 0x7fffu); }      // RAND_MAX 32767
void MS probe_srand(unsigned seed) { state = seed; have_state = 1; }
long MS probe_labs(long v) { return v < 0 ? -v : v; }

struct ldiv_result { long quot, rem; };
struct ldiv_result MS probe_ldiv(long a, long b) {
  struct ldiv_result r = {0, 0};
  if (!b) { r.quot = 0; r.rem = a; return r; }   // avoid UB; UCRT also traps, callers must not divide by 0
  r.quot = a / b;
  r.rem = a % b;
  return r;
}
struct div_result { int quot, rem; };
struct div_result MS probe_div(int a, int b) {
  struct div_result r = {0, 0};
  if (!b) { r.quot = 0; r.rem = a; return r; }
  r.quot = a / b;
  r.rem = a % b;
  return r;
}

// qsort: UCRT's comparison callback is __cdecl with (const void*, const void*).
// Call it through the SysV ABI with an explicit shim, since the payload uses
// MS x64 calling convention for vendor functions.
typedef int (MS *ms_compare)(const void *, const void *);
static ms_compare active_compare;
static int MS compare_indirect(const void *a, const void *b) { return active_compare(a, b); }

static void swap(unsigned char *a, unsigned char *b, size_t n) {
  while (n--) { unsigned char t = *a; *a++ = *b; *b++ = t; }
}

// Shell sort: O(n log^2 n), no allocation, stable enough for the contract and
// well-defined for any element size.
void MS probe_qsort(void *base, size_t count, size_t size, ms_compare compare) {
  if (!base || !size || count < 2 || !compare) return;
  unsigned char *p = base;
  active_compare = compare;
  for (size_t gap = count / 2; gap > 0; gap /= 2) {
    for (size_t i = gap; i < count; ++i) {
      for (size_t j = i; j >= gap; j -= gap) {
        if (compare_indirect(p + (j - gap) * size, p + j * size) <= 0) break;
        swap(p + (j - gap) * size, p + j * size, size);
      }
    }
  }
  active_compare = NULL;
}

int probe_utility_selftest(void);
static int MS desc_order(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}
int probe_utility_selftest(void) {
  probe_srand(1);
  int first = probe_rand();
  probe_srand(1);
  if (probe_rand() != first) return 86;
  int min = 0, max = 0;
  for (int i = 0; i < 10000; ++i) { int v = probe_rand(); if (v < min) min = v; if (v > max) max = v; if (v < 0 || v > 32767) return 86; }
  if (min > 0 || max < 32760) return 86;
  probe_srand(7);
  int a1 = probe_rand(), a2 = probe_rand();
  probe_srand(7);
  if (probe_rand() != a1 || probe_rand() != a2) return 86;
  if (probe_labs(-5) != 5 || probe_labs(5) != 5) return 86;
  struct ldiv_result lr = probe_ldiv(-7, 2);
  if (lr.quot != -3 || lr.rem != -1) return 86;
  struct div_result dr = probe_div(7, -2);
  if (dr.quot != -3 || dr.rem != 1) return 86;
  int values[12] = {9, -2, 5, 0, 5, 17, -11, 3, 3, 8, -1, 6};
  probe_qsort(values, 12, sizeof(int), desc_order);
  for (int i = 1; i < 12; ++i) if (values[i - 1] > values[i]) return 86;
  probe_qsort(NULL, 12, sizeof(int), desc_order);
  probe_qsort(values, 1, sizeof(int), desc_order);
  static const char ok[] = "Native rand/srand/div/ldiv/qsort contract tests passed (not UCRT-bit-identical).\n";
  (void)write(2, ok, sizeof(ok) - 1);
  return 0;
}

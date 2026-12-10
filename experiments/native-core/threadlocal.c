// Windows dynamic TLS emulated with native pthread TLS slots.
// No TEB, no Windows TLS vector, no FS/GS manipulation.
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
#define TLS_OUT_OF_INDEXES 0xFFFFFFFFu
#define PROBE_TLS_SLOTS 1088

static pthread_key_t keys[PROBE_TLS_SLOTS];
static unsigned char used[PROBE_TLS_SLOTS];
static pthread_mutex_t registry = PTHREAD_MUTEX_INITIALIZER;
static int initialised;
static unsigned never_value;

static void stop(const char *s) {
  size_t n = 0;
  while (s[n]) ++n;
  (void)write(2, s, n);
  _exit(84);
}

static void lock(void) { if (pthread_mutex_lock(&registry)) stop("PROBE STOP: TLS registry lock failed\n"); }
static void unlock(void) { if (pthread_mutex_unlock(&registry)) stop("PROBE STOP: TLS registry unlock failed\n"); }

static uint32_t MS tls_alloc(void) {
  lock();
  if (!initialised) {
    // One key is never handed out, so a valid slot can never be confused with 0
    // by code that treats the index as a boolean; the handle returned is the
    // slot number, exactly like a Windows TLS index.
    for (unsigned i = 0; i < PROBE_TLS_SLOTS; ++i) used[i] = 0;
    initialised = 1;
  }
  for (uint32_t i = 0; i < PROBE_TLS_SLOTS; ++i) {
    if (used[i]) continue;
    if (pthread_key_create(&keys[i], NULL)) { unlock(); return TLS_OUT_OF_INDEXES; }
    used[i] = 1;
    unlock();
    return i;
  }
  unlock();
  return TLS_OUT_OF_INDEXES;
}

static void *MS tls_get(uint32_t index) {
  if (index >= PROBE_TLS_SLOTS) return NULL;
  lock();
  int live = used[index] != 0;
  unlock();
  if (!live) return NULL;
  return pthread_getspecific(keys[index]);
}

static int MS tls_set(uint32_t index, void *value) {
  if (index >= PROBE_TLS_SLOTS) return 0;
  lock();
  int live = used[index] != 0;
  unlock();
  if (!live) return 0;
  return pthread_setspecific(keys[index], value) == 0;
}

static int MS tls_free(uint32_t index) {
  if (index >= PROBE_TLS_SLOTS) return 0;
  lock();
  if (!used[index]) { unlock(); return 0; }
  used[index] = 0;
  int result = pthread_key_delete(keys[index]) == 0;
  unlock();
  return result;
}

// --- WINMM timer services -------------------------------------------------
// Evidence: native-dynamic-tls-boundary.txt, initializer 0x140072920.
// The original stores the first DWORD of TIMECAPS and passes it to
// timeBeginPeriod. Windows reports the platform timer capabilities; here the
// native clock is already CLOCK_MONOTONIC, so the period request is recorded
// and validated, never faked as a Windows multimedia timer.
static uint32_t current_period;
static uint32_t originally_requested;

struct time_caps { uint32_t period_min, period_max; };

static uint32_t MS time_get_dev_caps(struct time_caps *caps, uint32_t size) {
  if (!caps || size < sizeof(*caps)) return 1; // MMSYSERR_INVALPARAM
  caps->period_min = 1;
  caps->period_max = 1000;
  return 0;
}

static uint32_t MS time_begin_period(uint32_t period) {
  if (period < 1 || period > 1000) return 1;
  if (!current_period) originally_requested = period;
  current_period = period;
  return 0;
}

static uint32_t MS time_end_period(uint32_t period) {
  if (period < 1 || period > 1000) return 1;
  if (period == current_period) current_period = 0;
  return 0;
}

static uint64_t monotonic_ms(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts)) stop("PROBE STOP: CLOCK_MONOTONIC unavailable\n");
  return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

static uint32_t MS time_get_time(void) { return (uint32_t)monotonic_ms(); }
static uint32_t MS get_tick_count(void) { return (uint32_t)monotonic_ms(); }
static uint64_t MS get_tick_count64(void) { return monotonic_ms(); }

// Exported MS-ABI entry points referenced by the generated image. Internal
// helpers keep plain C names; the exported names are the vendor import names.
void *MS probe_tls_alloc(void) { return (void *)(uintptr_t)tls_alloc(); }
void *MS probe_tls_get(uint32_t index) { return tls_get(index); }
int MS probe_tls_set(uint32_t index, void *value) { return tls_set(index, value); }
int MS probe_tls_free(uint32_t index) { return tls_free(index); }
uint32_t MS probe_time_get_dev_caps(struct time_caps *caps, uint32_t size) { return time_get_dev_caps(caps, size); }
uint32_t MS probe_time_begin_period(uint32_t period) { return time_begin_period(period); }
uint32_t MS probe_time_end_period(uint32_t period) { return time_end_period(period); }
uint32_t MS probe_time_get_time(void) { return time_get_time(); }
uint32_t MS probe_get_tick_count(void) { return get_tick_count(); }
uint64_t MS probe_get_tick_count64(void) { return get_tick_count64(); }

int probe_timing_selftest(void);
int probe_timing_selftest(void) {
  uint32_t a = tls_alloc(), b = tls_alloc();
  if (a == TLS_OUT_OF_INDEXES || b == TLS_OUT_OF_INDEXES || a == b) return 85;
  if (tls_get(a) != NULL || tls_get(b) != NULL) return 85;
  if (!tls_set(a, (void *)&never_value) || tls_get(a) != (void *)&never_value) return 85;
  if (tls_get(b) != NULL) return 85;
  if (!tls_free(a) || tls_get(a) != NULL) return 85;
  uint32_t c = tls_alloc();
  if (c != a) return 85;                 // freed slot is reused
  if (tls_get(c) != NULL) return 85;     // reused slot starts empty
  if (tls_set(9999, &never_value) || tls_get(9999) || tls_free(9999)) return 85;
  if (!tls_free(b) || !tls_free(c)) return 85;
  struct time_caps caps = {0xffffffffu, 0xffffffffu};
  if (time_get_dev_caps(&caps, 8) || caps.period_min != 1 || caps.period_max != 1000) return 85;
  if (!time_get_dev_caps(&caps, 4)) return 85;          // short buffer must be rejected
  if (!time_get_dev_caps(NULL, 8)) return 85;
  if (time_begin_period(0) == 0 || time_begin_period(1001) == 0) return 85;
  if (time_begin_period(1) || time_end_period(2) || !current_period) return 85;
  if (time_end_period(1) || current_period) return 85;
  uint64_t t0 = get_tick_count64();
  for (volatile unsigned i = 0; i < 100000; ++i) {}
  uint64_t t1 = get_tick_count64();
  if (t1 < t0) return 85;
  uint32_t t2 = time_get_time();
  if ((int32_t)(t2 - (uint32_t)t1) < 0 || (uint32_t)t2 - (uint32_t)t1 > 50) return 85;
  if (get_tick_count64() < t1 || get_tick_count() < (uint32_t)t1 - 50) return 85;
  static const char ok[] = "Native dynamic TLS/free/reuse and monotonic timer backend tests passed; no vendor code executed.\n";
  (void)write(2, ok, sizeof(ok) - 1);
  return 0;
}

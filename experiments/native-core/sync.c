#define _GNU_SOURCE
// Core-scoped adapter for opaque, process-private critical sections only.
// This is not a Win32 thread/process environment. No vendor code in self-test.
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdalign.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
static_assert(sizeof(pthread_mutex_t)<=40,"native mutex must fit caller's 40-byte storage");
static_assert(alignof(pthread_mutex_t)<=8,"native mutex alignment must fit Win64 core storage");
static void sync_failure(void){
  static const char message[]="PROBE STOP: native critical-section adapter failed; no success fallback\n";
  (void)write(2,message,sizeof(message)-1);_exit(80);
}
void MS probe_initialize_critical(void *storage){
  pthread_mutexattr_t attributes;
  if(!storage||((uintptr_t)storage&7))sync_failure();
  if(pthread_mutexattr_init(&attributes))sync_failure();
  if(pthread_mutexattr_settype(&attributes,PTHREAD_MUTEX_RECURSIVE))sync_failure();
  if(pthread_mutex_init(storage,&attributes))sync_failure();
  if(pthread_mutexattr_destroy(&attributes))sync_failure();
}
void MS probe_enter_critical(void *storage){if(pthread_mutex_lock(storage))sync_failure();}
void MS probe_leave_critical(void *storage){if(pthread_mutex_unlock(storage))sync_failure();}
void MS probe_delete_critical(void *storage){if(pthread_mutex_destroy(storage))sync_failure();}
int MS probe_try_critical(void *storage){
  int result=pthread_mutex_trylock(storage);
  if(result==0)return 1;
  if(result==EBUSY)return 0;
  sync_failure();return 0;
}
struct contention_test {void *storage;atomic_int ready,entered;int try_result;};
static void *contender(void *opaque){
  struct contention_test *t=opaque;
  t->try_result=probe_try_critical(t->storage);
  if(t->try_result)probe_leave_critical(t->storage);
  atomic_store(&t->ready,1);
  probe_enter_critical(t->storage);
  atomic_store(&t->entered,1);
  probe_leave_critical(t->storage);return NULL;
}
int probe_mutex_selftest(void){
  // Called before seccomp ONLY in this native-only test mode. The production
  // probe path never creates an unconfined thread or invokes this test helper.
  void *storage=calloc(1,40);
  if(!storage)return 83;
  probe_initialize_critical(storage);
  probe_enter_critical(storage);probe_enter_critical(storage);
  if(!probe_try_critical(storage))return 83;
  probe_leave_critical(storage); // Still owned twice by the current thread.
  struct contention_test t={.storage=storage};
  pthread_t thread;
  if(pthread_create(&thread,NULL,contender,&t))return 83;
  while(!atomic_load(&t.ready))sched_yield();
  if(t.try_result||atomic_load(&t.entered))return 83;
  probe_leave_critical(storage); // Still owned once; contender cannot enter.
  if(atomic_load(&t.entered))return 83;
  probe_leave_critical(storage);
  if(pthread_join(thread,NULL)||!atomic_load(&t.entered))return 83;
  probe_delete_critical(storage);free(storage);
  static const char message[]="Native critical-section recursion/contention/try/ownership/destruction test passed; no vendor code executed.\n";
  (void)write(2,message,sizeof(message)-1);return 0;
}

// Compiler guard ABI only. Real ELF TLS; no TEB, Windows TLS vector or FS changes.
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
_Thread_local int32_t probe_thread_epoch=INT32_MIN;
static pthread_mutex_t gate=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
static int waited;
static int32_t *global_epoch(void){return (int32_t*)UINT64_C(0x14138a044);}
static void failed(void){static const char s[]="PROBE STOP: compiler guard invariant failed\n";(void)write(2,s,sizeof(s)-1);_exit(80);}
static void lock(void){if(pthread_mutex_lock(&gate))failed();}
static void unlock(void){if(pthread_mutex_unlock(&gate))failed();}
void MS probe_guard_header(int32_t *p){
  lock();
  while(__atomic_load_n(p,__ATOMIC_ACQUIRE)==-1){
    __atomic_fetch_add(&waited,1,__ATOMIC_SEQ_CST);
    if(pthread_cond_wait(&changed,&gate))failed();
  }
  if(*p==0)__atomic_store_n(p,-1,__ATOMIC_RELEASE);
  else probe_thread_epoch=*global_epoch();
  unlock();
}
void MS probe_guard_footer(int32_t *p){
  lock();
  if(*p!=-1||*global_epoch()==INT32_MAX)failed();
  int32_t next=*global_epoch()+1;*global_epoch()=next;
  __atomic_store_n(p,next,__ATOMIC_RELEASE);probe_thread_epoch=next;
  unlock();if(pthread_cond_broadcast(&changed))failed();
}
void MS probe_guard_abort(int32_t *p){
  lock();if(*p!=-1)failed();__atomic_store_n(p,0,__ATOMIC_RELEASE);
  unlock();if(pthread_cond_broadcast(&changed))failed();
}
// Generated assembly executes the same FS/TPOFF payload as the lowered site.
struct instruction_result {uint64_t epoch,rdx,before,after;};
void probe_epoch_instruction_test(struct instruction_result *out);
static int32_t once_guard;
static int published;
static int initializers;
static void *contender(void *unused){
  (void)unused;
  if(probe_thread_epoch!=INT32_MIN)return (void*)1;
  if(__atomic_load_n(&once_guard,__ATOMIC_ACQUIRE)>probe_thread_epoch){
    probe_guard_header(&once_guard);
    if(once_guard==-1){
      while(__atomic_load_n(&waited,__ATOMIC_SEQ_CST)<3)sched_yield();
      published=12345;__atomic_fetch_add(&initializers,1,__ATOMIC_SEQ_CST);probe_guard_footer(&once_guard);
    }
  }
  if(published!=12345||probe_thread_epoch<once_guard)return (void*)1;
  return NULL;
}
int probe_language_selftest(void){
  struct instruction_result out;
  const int32_t samples[]={INT32_MIN,-17,321};
  for(unsigned i=0;i<3;++i){
    probe_thread_epoch=samples[i];probe_epoch_instruction_test(&out);
    if(out.epoch!=(uint32_t)samples[i]||out.rdx!=4||((out.before^out.after)&UINT64_C(0x8d5)))return 83;
  }
  probe_thread_epoch=INT32_MIN;
  int32_t first=0,second=0;
  probe_guard_header(&first);if(first!=-1)return 83;
  probe_guard_abort(&first);if(first!=0)return 83;
  probe_guard_header(&first);probe_guard_footer(&first);
  if(first!=INT32_MIN+1||probe_thread_epoch!=first)return 83;
  probe_guard_header(&second);probe_guard_footer(&second);
  probe_guard_header(&first);if(probe_thread_epoch!=second)return 83;
  pthread_t threads[4];
  for(unsigned i=0;i<4;++i)if(pthread_create(&threads[i],NULL,contender,NULL))failed();
  for(unsigned i=0;i<4;++i){void *result=NULL;if(pthread_join(threads[i],&result)||result)return 83;}
  if(__atomic_load_n(&initializers,__ATOMIC_SEQ_CST)!=1)return 83;
  static const char message[]="ELF TLS instruction/flags, thread isolation, guard abort/retry/publication tests passed; no vendor code executed.\n";
  (void)write(2,message,sizeof(message)-1);return 0;
}

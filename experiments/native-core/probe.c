#define _GNU_SOURCE
// Private, fail-fast native ROOT experiment. NOT the application or a PE loader.
// No original entry point, DLL loader, Win32 process environment or TEB emulation.
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/futex.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <sys/syscall.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <ucontext.h>
#include "metadata.h"
#ifndef PROBE_COMPILER_TLS_GATE
#define PROBE_COMPILER_TLS_GATE 0
#endif

#define MS __attribute__((ms_abi))
#define COUNT(a) (sizeof(a)/sizeof((a)[0]))
typedef void (MS *original_void_fn)(void);
static volatile sig_atomic_t stage;
static volatile sig_atomic_t initializer_index = -1;
static original_void_fn deferred[8192];
static size_t deferred_count;

static void raw_string(const char *s) { size_t n=0; while(s[n])++n; (void)write(2,s,n); }
static void raw_hex(uintptr_t x) {
  char s[2+sizeof(x)*2+1]; const char digits[]="0123456789abcdef";
  s[0]='0';s[1]='x';
  for(size_t i=0;i<sizeof(x)*2;++i)s[2+i]=digits[(x>>((sizeof(x)*2-1-i)*4))&15];
  s[sizeof(s)-1]=0;raw_string(s);
}
static void fault(int sig, siginfo_t *info, void *context) {
  ucontext_t *uc=context;
  raw_string("PROBE STOP: signal=");raw_hex((uintptr_t)sig);
  raw_string(" rip=");raw_hex((uintptr_t)uc->uc_mcontext.gregs[REG_RIP]);
  raw_string(" address=");raw_hex((uintptr_t)info->si_addr);
  raw_string(" stage=");raw_hex((uintptr_t)stage);
  raw_string(" initializer=");raw_hex((uintptr_t)initializer_index);
  if(sig==SIGSYS){raw_string(" syscall=");raw_hex((uintptr_t)info->si_syscall);}
  raw_string("\nNo success or initialized-engine claim.\n");_Exit(79);
}
__attribute__((noreturn)) void probe_unresolved(unsigned id, uintptr_t caller) {
  raw_string("PROBE STOP: unsupported import ");
  raw_string(id<COUNT(original_import_names)?original_import_names[id]:"INVALID IMPORT INDEX");
  raw_string(" caller=");raw_hex(caller);
  raw_string(" stage=");raw_hex((uintptr_t)stage);
  raw_string(" initializer=");raw_hex((uintptr_t)initializer_index);
  raw_string("\nNo fallback or success-stub.\n");_Exit(78);
}

void *MS probe_malloc(size_t n){return malloc(n);}
void *MS probe_calloc(size_t n,size_t s){return calloc(n,s);}
void *MS probe_realloc(void *p,size_t n){return realloc(p,n);}
void MS probe_free(void *p){free(p);}
void *MS probe_memcpy(void *d,const void *s,size_t n){return memcpy(d,s,n);}
void *MS probe_memmove(void *d,const void *s,size_t n){return memmove(d,s,n);}
void *MS probe_memset(void *d,int c,size_t n){return memset(d,c,n);}
int MS probe_memcmp(const void *a,const void *b,size_t n){return memcmp(a,b,n);}
size_t MS probe_strlen(const char *s){return strlen(s);}
int MS probe_strcmp(const char *a,const char *b){return strcmp(a,b);}
int MS probe_strncmp(const char *a,const char *b,size_t n){return strncmp(a,b,n);}
char *MS probe_strncpy(char *d,const char *s,size_t n){return strncpy(d,s,n);}
char *MS probe_strdup(const char *s){return strdup(s);}
// Parentheses select the legacy C function, not glibc's const-preserving macro;
// UCRT's imported ABI returns char* even when its input parameter is const char*.
char *MS probe_strchr(const char *s,int c){return (strchr)(s,c);}
void *MS probe_aligned_malloc(size_t size,size_t alignment);
void MS probe_aligned_free(void *p);
void *MS probe_aligned_realloc(void *p,size_t size,size_t alignment);
int MS probe_crt_atexit(original_void_fn f){
  // The experiment always ends through _Exit: Windows teardown is NOT tested.
  if(!f||deferred_count==COUNT(deferred))return -1;
  deferred[deferred_count++]=f;return 0;
}

// Compiler ABI callback-table layout, not a Windows process/loader structure.
struct probe_exit_table { original_void_fn *first,*last,*end; };
_Static_assert(sizeof(struct probe_exit_table)==24,"onexit table ABI size");
int MS probe_register_onexit(struct probe_exit_table *t,original_void_fn f){
  if(!t||!f){errno=EINVAL;return -1;}
  if(!t->first){
    if(t->last||t->end){errno=EINVAL;return -1;}
    t->first=malloc(32*sizeof(*t->first));
    if(!t->first)return -1;
    t->last=t->first;t->end=t->first+32;
  }
  if(t->last<t->first||t->last>t->end){errno=EINVAL;return -1;}
  if(t->last==t->end){
    size_t count=(size_t)(t->last-t->first),capacity=count*2;
    if(!count||capacity>65536){errno=ENOMEM;return -1;}
    original_void_fn *p=realloc(t->first,capacity*sizeof(*p));
    if(!p)return -1;
    t->first=p;t->last=p+count;t->end=p+capacity;
  }
  *t->last++=f;return 0;
}
static unsigned callback_count;
static unsigned char callback_order[300];
static void MS callback_a(void){callback_order[callback_count++]=1;}
static void MS callback_b(void){callback_order[callback_count++]=2;}
int probe_format_selftest(void);
int probe_values_selftest(void);
int probe_math_selftest(void);
static int abi_selftest(void){
  if(probe_format_selftest()||probe_values_selftest()||probe_math_selftest())return 83;
  const char search[]={'a',(char)255,'b','a',0};
  char *(MS *volatile search_fn)(const char*,int)=probe_strchr;
  if(search_fn(search,'a')!=search||search_fn(search,255)!=search+1||search_fn(search,0)!=search+4||search_fn(search,'z')!=NULL)return 83;
  for(size_t a=1;a<=4096;a*=2){
    for(size_t n=1;n<=257;n+=16){
      void *p=probe_aligned_malloc(n,a);
      if(!p||((uintptr_t)p&(a-1)))return 83;
      memset(p,0x5a,n);probe_aligned_free(p);
    }
  }
  unsigned char *block=probe_aligned_malloc(24,64);
  if(!block)return 83;
  memset(block,0xa5,24);
  block=probe_aligned_realloc(block,97,64);
  if(!block||((uintptr_t)block&63))return 83;
  for(unsigned i=0;i<24;++i)if(block[i]!=0xa5)return 83;
  block=probe_aligned_realloc(block,7,64);
  if(!block)return 83;
  for(unsigned i=0;i<7;++i)if(block[i]!=0xa5)return 83;
  if(probe_aligned_realloc(block,0,64)!=NULL)return 83;
  struct probe_exit_table table={0};
  for(unsigned i=0;i<300;++i)if(probe_register_onexit(&table,i&1?callback_b:callback_a))return 83;
  if(table.last-table.first!=300||table.end<table.last)return 83;
  while(table.last!=table.first)(*--table.last)();
  if(callback_count!=300)return 83;
  for(unsigned i=0;i<300;++i)if(callback_order[i]!=((299-i)&1?2:1))return 83;
  free(table.first);
  raw_string("Native MS-ABI callback table growth/storage/LIFO test passed; no vendor code executed.\n");
  return 0;
}

#define ALLOW(n) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,(n),0,1), BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
static void confine(void){
  struct sock_filter filter[]={
    BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,arch)),
    BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,AUDIT_ARCH_X86_64,1,0),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
    BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,nr)),
    // Only stdout/stderr writes. No open/read/writev/network/USB/ioctl/exec/clone.
    BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,SYS_write,0,5),
    BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[0])),
    BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,1,2,0),
    BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,2,1,0),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_TRAP),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
    // No newly executable memory, even via otherwise native allocator calls.
    BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,SYS_mmap,0,4),
    BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[2])),
    BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,PROT_EXEC,0,1),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_TRAP),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
    BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,SYS_mprotect,0,4),
    BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[2])),
    BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,PROT_EXEC,0,1),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_TRAP),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
    ALLOW(SYS_brk),ALLOW(SYS_munmap),ALLOW(SYS_mremap),ALLOW(SYS_madvise),
    ALLOW(SYS_futex),ALLOW(SYS_clock_gettime),ALLOW(SYS_getpid),ALLOW(SYS_gettid),
    ALLOW(SYS_getrandom),ALLOW(SYS_rt_sigreturn),ALLOW(SYS_exit),ALLOW(SYS_exit_group),
    BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_TRAP)
  };
  struct sock_fprog program={.len=(unsigned short)COUNT(filter),.filter=filter};
  if(prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)||prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&program)){
    perror("confinement unavailable; vendor code will NOT run");_Exit(77);
  }
}
static void install_guards(void){
  struct rlimit cpu={3,3},memory={UINT64_C(512)*1024*1024,UINT64_C(512)*1024*1024},core={0,0};
  struct itimerval deadline={.it_value={.tv_sec=5}};
  if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&memory)||setrlimit(RLIMIT_CORE,&core)||setitimer(ITIMER_REAL,&deadline,NULL)){
    perror("resource limits/deadline");_Exit(77);
  }
  struct sigaction action={0};action.sa_sigaction=fault;action.sa_flags=SA_SIGINFO;
  sigemptyset(&action.sa_mask);
  const int signals[]={SIGSEGV,SIGBUS,SIGILL,SIGFPE,SIGSYS,SIGXCPU,SIGALRM};
  for(size_t i=0;i<COUNT(signals);++i)if(sigaction(signals[i],&action,NULL)){perror("sigaction");_Exit(77);}
  uintptr_t cookie=0;
  if(getrandom(&cookie,sizeof(cookie),0)!=(ssize_t)sizeof(cookie)){perror("cookie entropy");_Exit(77);}
  cookie&=UINT64_C(0xffffffffffff);
  if(!cookie||cookie==UINT64_C(0x2b992ddfa232)){raw_string("bad cookie entropy\n");_Exit(77);}
  *(uintptr_t*)UINT64_C(0x14138a048)=cookie;
  *(uintptr_t*)UINT64_C(0x14138a050)=~cookie;
}
static void check_guard(const char *name){
  // Invalid/no-effect arguments keep even a broken filter test non-destructive.
  stage=3;
  if(!strcmp(name,"socket"))(void)syscall(SYS_socket,AF_INET,SOCK_STREAM,0);
  else if(!strcmp(name,"file"))(void)syscall(SYS_openat,AT_FDCWD,NULL,O_WRONLY|O_CREAT,S_IRUSR|S_IWUSR);
  else if(!strcmp(name,"device"))(void)syscall(SYS_ioctl,-1,0,0);
  else if(!strcmp(name,"exec"))(void)syscall(SYS_execve,NULL,NULL,NULL);
  else if(!strcmp(name,"thread"))(void)syscall(SYS_clone3,NULL,0);
  else if(!strcmp(name,"read"))(void)syscall(SYS_read,-1,NULL,0);
  else if(!strcmp(name,"other-fd"))(void)syscall(SYS_write,-1,"x",1);
  else if(!strcmp(name,"exec-memory"))(void)syscall(SYS_mmap,NULL,4096,PROT_READ|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
  else if(!strcmp(name,"exec-protect"))(void)syscall(SYS_mprotect,NULL,4096,PROT_EXEC);
  else if(!strcmp(name,"blocked-wait")){static unsigned word;(void)syscall(SYS_futex,&word,FUTEX_WAIT_PRIVATE,0,NULL,NULL,0);}
  else {raw_string("Unknown guard test\n");_Exit(64);}
  raw_string("GUARD TEST FAILED: forbidden syscall returned\n");_Exit(82);
}
int probe_mutex_selftest(void);
int probe_timing_selftest(void);
int probe_utility_selftest(void);
#if PROBE_COMPILER_TLS_GATE
int probe_language_selftest(void);
#endif
int main(int argc,char **argv){
  if(argc!=2||(strcmp(argv[1],"--root")&&strcmp(argv[1],"--abi-selftest")&&strcmp(argv[1],"--mutex-selftest")&&strcmp(argv[1],"--language-selftest")&&strcmp(argv[1],"--timing-selftest")&&strcmp(argv[1],"--utility-selftest")&&strncmp(argv[1],"--guard-",8))){
    fputs("Private native-core probe; usage: native-core-probe --root or --guard-<test>\n",stderr);return 64;
  }
  // No vendor execution before strict syscall confinement is installed.
  install_guards();
  // Native-only helper: joins its own test thread before returning; never runs
  // original initializers. Vendor execution is confined and single-threaded.
  if(!strcmp(argv[1],"--mutex-selftest"))return probe_mutex_selftest();
  if(!strcmp(argv[1],"--timing-selftest"))return probe_timing_selftest();
  if(!strcmp(argv[1],"--utility-selftest"))return probe_utility_selftest();
  if(!strcmp(argv[1],"--language-selftest")){
#if PROBE_COMPILER_TLS_GATE
    return probe_language_selftest();
#else
    return 64;
#endif
  }
  confine();
  if(!strncmp(argv[1],"--guard-",8))check_guard(argv[1]+8);
  if(!strcmp(argv[1],"--abi-selftest"))return abi_selftest();
  stage=4;
  // Verified OS-independent C initializer: OR4 into printf options and OR2 into
  // scanf options via two leaf address getters. Do NOT run Windows C startup.
  ((original_void_fn)UINT64_C(0x140b58710))();
  if(*(volatile uint64_t*)UINT64_C(0x141ad9360)!=4||*(volatile uint64_t*)UINT64_C(0x141ad9388)!=2){
    raw_string("PROBE STOP: unexpected compiler stdio option state\n");_exit(80);
  }
  raw_string("Verified pure C stdio initializer restored (printf=4, scanf=2).\n");
  stage=1;
  raw_string("Native ELF entry, syscall confinement active; no original PE entry/DLL/TEB.\n");
  for(size_t i=0;i<COUNT(original_initializers);++i){
    initializer_index=(sig_atomic_t)i;
    if(i%100==0){raw_string("Initializer ");raw_hex(i);raw_string(" address=");raw_hex(original_initializers[i]);raw_string("\n");}
    if(original_initializers[i]==UINT64_C(0x140b58720)){
      // Verified compiler-host setup ONLY: SetUnhandledExceptionFilter and
      // _set_new_mode(0). Linux owns fault handling here; native malloc already
      // has mode-0 (no C++ new-handler) behavior. Do not invent a Win32 filter
      // implementation or skip application initializers. Exception/teardown
      // equivalence is explicitly outside this probe and remains unverified.
      raw_string("Host CRT initializer replaced by native fault guards/malloc mode 0; MSVC exception compatibility NOT established.\n");
      continue;
    }
    ((original_void_fn)original_initializers[i])();
  }
  stage=2;raw_string("C++ application initializers returned; constructing ROOT, not the shared null factory.\n");
  void *root=calloc(1,0x19388);
  if(!root){raw_string("ROOT allocation failed\n");_Exit(80);}
  typedef void *(MS *root_ctor)(void*,void*,void*,void*,void*,uint32_t,void*,const char*);
  void *result=((root_ctor)UINT64_C(0x140129450))(root,NULL,NULL,NULL,NULL,0,NULL,NULL);
  raw_string("ROOT constructor returned=");raw_hex((uintptr_t)result);
  raw_string(" state=");raw_hex((uintptr_t)root);
  raw_string("\nThis is NOT a loaded show, programmer, application, or completed port. Teardown not tested.\n");
  _Exit(result==root?0:81);
}

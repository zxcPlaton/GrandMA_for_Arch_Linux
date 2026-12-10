// Owned aligned allocations: retain requested size for correct realloc copying.
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
struct block_header {void *base;size_t size,alignment;uint64_t tag;};
static const uint64_t block_tag=UINT64_C(0x67a2e1f040000001);
static struct block_header *header(void *p){
  struct block_header *h=(struct block_header*)((unsigned char*)p-sizeof(struct block_header));
  if(h->tag!=block_tag){
    static const char message[]="PROBE STOP: foreign or damaged aligned allocation\n";
    (void)write(2,message,sizeof(message)-1);_exit(80);
  }
  return h;
}
void *MS probe_aligned_malloc(size_t size,size_t alignment){
  if(!size||!alignment||(alignment&(alignment-1))){errno=EINVAL;return NULL;}
  size_t effective=alignment<sizeof(void*)?sizeof(void*):alignment;
  if(effective-1>SIZE_MAX-sizeof(struct block_header)){errno=ENOMEM;return NULL;}
  size_t overhead=sizeof(struct block_header)+effective-1;
  if(size>SIZE_MAX-overhead){errno=ENOMEM;return NULL;}
  void *base=malloc(size+overhead);
  if(!base)return NULL;
  uintptr_t address=((uintptr_t)base+overhead)&~(uintptr_t)(effective-1);
  struct block_header *h=(struct block_header*)(address-sizeof(struct block_header));
  *h=(struct block_header){base,size,alignment,block_tag};
  return (void*)address;
}
void MS probe_aligned_free(void *p){if(p){struct block_header *h=header(p);void *base=h->base;h->tag=0;free(base);}}
void *MS probe_aligned_realloc(void *p,size_t size,size_t alignment){
  if(!p)return probe_aligned_malloc(size,alignment);
  struct block_header *h=header(p);
  if(alignment!=h->alignment){errno=EINVAL;return NULL;}
  if(!size){probe_aligned_free(p);return NULL;}
  void *next=probe_aligned_malloc(size,alignment);
  if(!next)return NULL; // The original allocation remains valid on failure.
  memcpy(next,p,size<h->size?size:h->size);probe_aligned_free(p);return next;
}

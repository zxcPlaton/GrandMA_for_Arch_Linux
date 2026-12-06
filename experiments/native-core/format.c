// Bootstrap-only narrow integer/string formatting bridge, Linux x86-64.
// Unknown flags, locales, wide/floating formats and truncation FAIL explicitly.
#include <assert.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
static void unsupported(void){
  static const char message[]="PROBE STOP: unsupported formatting contract (flags/locale/specifier/truncation); no success fallback\n";
  (void)write(2,message,sizeof(message)-1);_exit(78);
}
struct native_va {unsigned gp,fp;void *overflow,*registers;};
static_assert(sizeof(va_list)==24,"requires Linux x86-64 SysV va_list");
static_assert(sizeof(struct native_va)==sizeof(va_list),"va_list layout size");
static void translate(const char *in,char out[512]){
  // Translation never grows the input. Bound it before any flag/width loop.
  size_t length=0;while(length<400&&in[length])++length;
  if(length==400)unsupported();
  size_t i=0,o=0;
  while(in[i]){
    if(i>400||o>480)unsupported();
    out[o++]=in[i++];
    if(out[o-1]!='%')continue;
    if(in[i]=='%'){out[o++]=in[i++];continue;}
    while(in[i]&&strchr("-+ #0",in[i]))out[o++]=in[i++];
    if(in[i]=='*')out[o++]=in[i++];
    else while(in[i]>='0'&&in[i]<='9'){if(i>450)unsupported();out[o++]=in[i++];}
    if(in[i]=='.'){
      out[o++]=in[i++];
      if(in[i]=='*')out[o++]=in[i++];
      else while(in[i]>='0'&&in[i]<='9'){if(i>450)unsupported();out[o++]=in[i++];}
    }
    char length[3]={0};unsigned l=0;
    if(in[i]=='I'){
      ++i;
      if(in[i]=='6'&&in[i+1]=='4'){length[l++]='l';length[l++]='l';i+=2;}
      else if(in[i]=='3'&&in[i+1]=='2')i+=2;
      else unsupported();
    }else if(in[i]=='l'){
      ++i; // Microsoft long is 32-bit, unlike SysV long: remove a single l.
      if(in[i]=='l'){++i;length[l++]='l';length[l++]='l';}
      else if(in[i]=='s'||in[i]=='c')unsupported();
    }else if(in[i]=='h'){
      length[l++]=in[i++];if(in[i]=='h')length[l++]=in[i++];
    }else if(in[i]&&strchr("jzt",in[i]))length[l++]=in[i++];
    if(!in[i]||!strchr("diuoxXcs",in[i]))unsupported();
    if((in[i]=='s'||in[i]=='c')&&l)unsupported();
    for(unsigned k=0;k<l;++k)out[o++]=length[k];
    out[o++]=in[i++];
  }
  out[o]=0;
}
static int render(char *buffer,size_t count,const char *format,void *arguments){
  // Every Microsoft x64 variadic slot is 8 bytes. Exhausting both SysV register
  // areas makes libc consume those same stack slots. Only compatible types are
  // admitted by translate(); no long double/wchar/Windows locale is guessed.
  struct native_va representation={48,304,arguments,NULL};
  va_list list;memcpy(list,&representation,sizeof(list));
  int result=vsnprintf(buffer,count,format,list);va_end(list);return result;
}
int MS probe_stdio_vsprintf(uint64_t options,char *buffer,size_t count,const char *format,void *locale,void *arguments){
  // Verified C initializer adds bit4 (legacy wide-specifier policy). Wide
  // conversions remain rejected, so this bit does not alter our narrow subset.
  if((options!=1&&options!=5)||locale||!buffer||!format||!count)unsupported();
  char translated[512];translate(format,translated);
  int needed=render(NULL,0,translated,arguments);
  if(needed<0||(size_t)needed>=count)unsupported();
  return render(buffer,count,translated,arguments);
}
static int MS test_call(uint64_t options,char *buffer,const char *format,...){
  __builtin_ms_va_list args;__builtin_ms_va_start(args,format);
  int n=probe_stdio_vsprintf(options,buffer,128,format,NULL,args);
  __builtin_ms_va_end(args);return n;
}
int probe_format_selftest(void){
  char out[128];
  for(uint64_t options=1;options<=5;options+=4){
    if(test_call(options,out,"%03i",7)!=3||strcmp(out,"007"))return 83;
    if(test_call(options,out,"%03i %s %I64x %ld",-7,"abc",UINT64_C(0x1122334455667788),-123)!=29||strcmp(out,"-07 abc 1122334455667788 -123"))return 83;
    if(test_call(options,out,"[%*.*s] %% %hhu",6,3,"abcdef",255)!=14||strcmp(out,"[   abc] % 255"))return 83;
  }
  static const char message[]="Native MS-to-SysV variadic formatting tests passed (narrow integer/string subset only).\n";
  (void)write(2,message,sizeof(message)-1);return 0;
}

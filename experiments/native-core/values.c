// Pure value conversions only. No socket creation, network I/O or WSA runtime.
#include <arpa/inet.h>
#include <stdint.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
uint32_t MS probe_ipv4_addr(const char *text){return inet_addr(text);}
int probe_values_selftest(void){
  uint32_t (MS *volatile parse)(const char*)=probe_ipv4_addr;
  if(parse("127.0.0.1")!=UINT32_C(0x0100007f)||parse("127.1")!=UINT32_C(0x0100007f))return 83;
  if(parse("192.168.0.1")!=UINT32_C(0x0100a8c0)||parse("0.0.0.0")!=0)return 83;
  if(parse("255.255.255.255")!=UINT32_MAX||parse("invalid")!=UINT32_MAX)return 83;
  static const char message[]="Native IPv4 scalar parsing tests passed; no sockets or network I/O.\n";
  (void)write(2,message,sizeof(message)-1);return 0;
}

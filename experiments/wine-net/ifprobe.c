#define _GNU_SOURCE
#include <ifaddrs.h>
#include <stdio.h>
#include <net/if.h>
#include <arpa/inet.h>
int main(void){
  struct ifaddrs *ifa=NULL;
  if(getifaddrs(&ifa)){perror("getifaddrs");return 1;}
  for(struct ifaddrs *p=ifa;p;p=p->ifa_next){
    char buf[64]="-";
    if(p->ifa_addr&&p->ifa_addr->sa_family==AF_INET)
      inet_ntop(AF_INET,&((struct sockaddr_in*)p->ifa_addr)->sin_addr,buf,sizeof buf);
    printf("%-10s family=%d flags=0x%x ip=%s\n",p->ifa_name,p->ifa_addr?p->ifa_addr->sa_family:-1,p->ifa_flags,buf);
  }
  return 0;
}

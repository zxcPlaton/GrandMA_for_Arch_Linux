#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <net/if.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>
int main(void){
  int s=socket(AF_INET,SOCK_DGRAM,0);
  const char *names[]={"lo","eth0"};
  for(int i=0;i<2;i++){
    struct ifreq r; memset(&r,0,sizeof r); strncpy(r.ifr_name,names[i],IFNAMSIZ-1);
    int a=ioctl(s,SIOCGIFADDR,&r);
    printf("%s SIOCGIFADDR=%d %s\n",names[i],a,a?"":inet_ntoa(((struct sockaddr_in*)&r.ifr_addr)->sin_addr));
    memset(&r,0,sizeof r); strncpy(r.ifr_name,names[i],IFNAMSIZ-1);
    int h=ioctl(s,SIOCGIFHWADDR,&r);
    printf("%s SIOCGIFHWADDR=%d\n",names[i],h);
    memset(&r,0,sizeof r); strncpy(r.ifr_name,names[i],IFNAMSIZ-1);
    int f=ioctl(s,SIOCGIFFLAGS,&r);
    printf("%s SIOCGIFFLAGS=%d flags=0x%x\n",names[i],f,(unsigned short)r.ifr_flags);
  }
  return 0;
}

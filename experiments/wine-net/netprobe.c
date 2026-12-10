// Diagnostic only: report what Windows networking APIs return inside this Wine
// prefix. Never shipped, never part of the port.
#include <stdio.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
int main(void) {
  WSADATA wsa;
  int r = WSAStartup(MAKEWORD(2, 2), &wsa);
  printf("WSAStartup=%d\n", r);
  ULONG size = 0;
  DWORD rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, NULL, NULL, &size);
  printf("GetAdaptersAddresses(size probe)=%lu size=%lu\n", (unsigned long)rc, (unsigned long)size);
  PIP_ADAPTER_ADDRESSES addrs = (PIP_ADAPTER_ADDRESSES)malloc(size ? size : 1);
  rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, NULL, addrs, &size);
  printf("GetAdaptersAddresses=%lu\n", (unsigned long)rc);
  if (rc == NO_ERROR) {
    for (PIP_ADAPTER_ADDRESSES a = addrs; a; a = a->Next) {
      printf("adapter: %ls ifindex=%lu oper=%u mtu=%lu\n", a->FriendlyName,
             (unsigned long)a->IfIndex, a->OperStatus, (unsigned long)a->Mtu);
      for (PIP_ADAPTER_UNICAST_ADDRESS u = a->FirstUnicastAddress; u; u = u->Next) {
        char buf[64] = {0};
        DWORD blen = sizeof buf;
        if (u->Address.lpSockaddr->sa_family == AF_INET) {
          getnameinfo(u->Address.lpSockaddr, u->Address.iSockaddrLength, buf, sizeof buf, NULL, 0, NI_NUMERICHOST);
          printf("  ipv4: %s\n", buf);
        }
      }
    }
  }
  IP_ADAPTER_INFO info[16];
  ULONG isize = sizeof info;
  rc = GetAdaptersInfo(info, &isize);
  printf("GetAdaptersInfo=%lu count-size=%lu\n", (unsigned long)rc, (unsigned long)isize);
  if (rc == NO_ERROR) {
    for (PIP_ADAPTER_INFO p = info; p; p = p->Next)
      printf("  info adapter: %s desc=%s ip=%s\n", p->AdapterName, p->Description, p->IpAddressList.IpAddress.String);
  }
  SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  printf("socket=%llu\n", (unsigned long long)s);
  struct sockaddr_in sa;
  memset(&sa,0,sizeof sa);
  sa.sin_family = AF_INET;
  sa.sin_port = htons(9999);
  sa.sin_addr.s_addr = inet_addr("236.4.1.0");
  int on = 1;
  int jr = setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *)&(struct ip_mreq){0}, 0);
  printf("setsockopt-zero=%d\n", jr);
  struct ip_mreq mreq;
  mreq.imr_multiaddr.s_addr = inet_addr("236.4.1.0");
  mreq.imr_interface.s_addr = inet_addr("10.8.112.33");
  jr = setsockopt(s, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *)&mreq, sizeof mreq);
  printf("join-multicast=%d err=%d\n", jr, WSAGetLastError());
  (void)sa;
  return 0;
}

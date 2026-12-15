#define _POSIX_C_SOURCE 200809L
#include "net.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include <ifaddrs.h>
#endif
int net_init(void) {
#ifdef _WIN32
  WSADATA data;
  return WSAStartup(MAKEWORD(2, 2), &data) == 0;
#else
  return 1;
#endif
}
void net_cleanup(void) {
#ifdef _WIN32
  WSACleanup();
#endif
}
void net_close(Socket fd) {
  if (fd == BAD_SOCKET)
    return;
#ifdef _WIN32
  closesocket(fd);
#else
  close(fd);
#endif
}
static int again(void) {
#ifdef _WIN32
  int e = WSAGetLastError();
  return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEINTR;
#else
  return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS ||
         errno == EINTR;
#endif
}
int net_nonblock(Socket fd) {
#ifdef _WIN32
  u_long value = 1;
  return ioctlsocket(fd, FIONBIO, &value) == 0;
#else
  int flags = fcntl(fd, F_GETFL, 0);
  return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}
int64_t net_now(void) {
#ifdef _WIN32
  return (int64_t)GetTickCount64();
#else
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}
static Socket open_address(const char *host, int port, int listening) {
  struct addrinfo hints, *list, *a;
  char service[16];
  Socket fd = BAD_SOCKET;
  memset(&hints, 0, sizeof(hints));
  hints.ai_family = AF_INET;
  hints.ai_socktype = SOCK_STREAM;
  hints.ai_flags = listening ? AI_PASSIVE : 0;
  snprintf(service, sizeof(service), "%d", port);
  if (getaddrinfo(host, service, &hints, &list) != 0)
    return BAD_SOCKET;
  for (a = list; a; a = a->ai_next) {
    int one = 1;
    fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (fd == BAD_SOCKET)
      continue;
    if (listening) {
      setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one));
      if (bind(fd, a->ai_addr, (int)a->ai_addrlen) == 0 && listen(fd, 8) == 0 &&
          net_nonblock(fd))
        break;
    } else if (net_nonblock(fd)) {
      int result = connect(fd, a->ai_addr, (int)a->ai_addrlen);
      if (result == 0)
        break;
      if (again()) {
        fd_set set;
        struct timeval timeout = {5, 0};
        int error = 0;
#ifdef _WIN32
        int size = sizeof(error);
#else
        socklen_t size = sizeof(error);
#endif
        FD_ZERO(&set);
        FD_SET(fd, &set);
        if (select((int)fd + 1, NULL, &set, NULL, &timeout) > 0 &&
            getsockopt(fd, SOL_SOCKET, SO_ERROR, (char *)&error, &size) == 0 &&
            error == 0)
          break;
      }
    }
    net_close(fd);
    fd = BAD_SOCKET;
  }
  freeaddrinfo(list);
  return fd;
}
Socket net_listen(const char *address, int port) {
  return open_address(address, port, 1);
}
Socket net_connect(const char *host, int port) {
  return open_address(host, port, 0);
}

Socket net_connect_begin(const char *address,int port) {
  struct sockaddr_in destination;
  memset(&destination,0,sizeof destination);
  destination.sin_family=AF_INET;
  destination.sin_port=htons((uint16_t)port);
  if(inet_pton(AF_INET,address,&destination.sin_addr)!=1)return BAD_SOCKET;
  Socket fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
  if(fd==BAD_SOCKET)return fd;
  if(net_nonblock(fd) && (connect(fd,(const struct sockaddr *)&destination,
                                sizeof destination)==0 || again()))
    return fd;
  net_close(fd);
  return BAD_SOCKET;
}

int net_connect_poll(Socket fd) {
#ifndef _WIN32
  if(fd<0 || fd>=FD_SETSIZE)return -1;
#else
  if(fd==BAD_SOCKET)return -1;
#endif
  fd_set write_set,error_set;
  FD_ZERO(&write_set);
  FD_ZERO(&error_set);
  FD_SET(fd,&write_set);
  FD_SET(fd,&error_set);
  struct timeval zero={0,0};
#ifdef _WIN32
  int ready=select(0,NULL,&write_set,&error_set,&zero);
#else
  int ready=select(fd+1,NULL,&write_set,&error_set,&zero);
#endif
  if(ready<=0)return ready==0 || again()?0:-1;
  int error=0;
#ifdef _WIN32
  int size=sizeof error;
#else
  socklen_t size=sizeof error;
#endif
  if(getsockopt(fd,SOL_SOCKET,SO_ERROR,(char *)&error,&size)!=0 || error)return -1;
  return 1;
}
void net_connection(Connection *c, Socket fd) {
  int enabled = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&enabled,
             sizeof enabled);
  memset(c, 0, sizeof(*c));
  c->fd = fd;
}
void net_put32(unsigned char *p, int value) {
  uint32_t x = htonl((uint32_t)value);
  memcpy(p, &x, 4);
}
int net_get32(const unsigned char *p) {
  uint32_t x;
  memcpy(&x, p, 4);
  return (int)(int32_t)ntohl(x);
}
int net_read(Connection *c) {
  int n;
  if (c->input_size == NET_BUFFER)
    return 0;
  n = recv(c->fd, (char *)c->input + c->input_size,
           (int)(NET_BUFFER - c->input_size), 0);
  if (n == 0)
    return 0;
  if (n < 0)
    return again();
  c->input_size += (size_t)n;
  return 1;
}
int net_flush(Connection *c) {
  int n;
  if (c->sent == c->output_size) {
    c->sent = c->output_size = 0;
    return 1;
  }
#ifdef MSG_NOSIGNAL
  n = send(c->fd, (const char *)c->output + c->sent,
           (int)(c->output_size - c->sent), MSG_NOSIGNAL);
#else
  n = send(c->fd, (const char *)c->output + c->sent,
           (int)(c->output_size - c->sent), 0);
#endif
  if (n < 0)
    return again();
  if (n == 0)
    return 0;
  c->sent += (size_t)n;
  if (c->sent == c->output_size)
    c->sent = c->output_size = 0;
  return 1;
}
int net_queue(Connection *c, int type, const void *data, size_t len) {
  unsigned char *p;
  if (len > FRAME_MAX)
    return 0;
  if (c->sent) {
    memmove(c->output, c->output + c->sent, c->output_size - c->sent);
    c->output_size -= c->sent;
    c->sent = 0;
  }
  if (c->output_size + 12 + len > NET_BUFFER)
    return 0;
  p = c->output + c->output_size;
  net_put32(p, 0x53473231);
  net_put32(p + 4, type);
  net_put32(p + 8, (int)len);
  if (len)
    memcpy(p + 12, data, len);
  c->output_size += 12 + len;
  return 1;
}
/* TCP is a byte stream: retain partial frames and consume merged frames one by
 * one. */
int net_frame(Connection *c, int *type, unsigned char *data, size_t *len) {
  int n;
  if (c->input_size < 12)
    return 0;
  if (net_get32(c->input) != 0x53473231)
    return -1;
  n = net_get32(c->input + 8);
  if (n < 0 || n > FRAME_MAX)
    return -1;
  if (c->input_size < 12 + (size_t)n)
    return 0;
  *type = net_get32(c->input + 4);
  *len = (size_t)n;
  memcpy(data, c->input + 12, *len);
  c->input_size -= 12 + *len;
  memmove(c->input, c->input + 12 + *len, c->input_size);
  return 1;
}

void network_local_addresses(char *text,size_t size){
 char host[256];struct addrinfo hints={0},*list=NULL;size_t used=0;
 if(!size)return;
 text[0]=0;
#ifndef _WIN32
 struct ifaddrs *interfaces=NULL;
 if(getifaddrs(&interfaces)==0){
  for(struct ifaddrs *it=interfaces;it;it=it->ifa_next){
   if(!it->ifa_addr||it->ifa_addr->sa_family!=AF_INET)continue;
   const char *ip=inet_ntoa(((struct sockaddr_in*)it->ifa_addr)->sin_addr);
   if(!ip||!strncmp(ip,"127.",4)||strstr(text,ip))continue;
   int n=snprintf(text+used,size-used,"%s%s",used?" / ":"",ip);if(n<0||(size_t)n>=size-used)break;used+=(size_t)n;
  }
  freeifaddrs(interfaces);
 }
 if(text[0])return;
#endif
 hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
 if(gethostname(host,sizeof host)==0 && getaddrinfo(host,NULL,&hints,&list)==0){
  for(struct addrinfo *a=list;a;a=a->ai_next){
   struct sockaddr_in *v=(struct sockaddr_in*)a->ai_addr;const char *ip=inet_ntoa(v->sin_addr);
   if(!ip||!strncmp(ip,"127.",4)||strstr(text,ip))continue;
   int n=snprintf(text+used,size-used,"%s%s",used?" / ":"",ip);if(n<0||(size_t)n>=size-used)break;used+=(size_t)n;
  }
  freeaddrinfo(list);
 }
 if(!text[0])snprintf(text,size,"127.0.0.1 (check LAN address)");
}

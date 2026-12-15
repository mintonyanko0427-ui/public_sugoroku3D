#ifndef STARPARTY_NET_H
#define STARPARTY_NET_H
#include <stddef.h>
#include <stdint.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Socket;
#define BAD_SOCKET INVALID_SOCKET
#else
#include <sys/select.h>
#include <sys/socket.h>
typedef int Socket;
#define BAD_SOCKET (-1)
#endif
#define NET_BUFFER 8192
#define FRAME_MAX 2048

typedef struct {
  Socket fd;
  unsigned char input[NET_BUFFER], output[NET_BUFFER];
  size_t input_size, output_size, sent;
} Connection;
extern void network_local_addresses(char *text,size_t size);
extern int net_init(void);
extern void net_cleanup(void);
extern void net_close(Socket fd);
extern int net_nonblock(Socket fd);
extern int64_t net_now(void);
extern Socket net_listen(const char *address, int port);
extern Socket net_connect(const char *host, int port);
/* Numeric IPv4 connect starts immediately; poll returns -1, 0 or 1. */
extern Socket net_connect_begin(const char *address,int port);
extern int net_connect_poll(Socket fd);
extern void net_connection(Connection *c, Socket fd);
extern int net_read(Connection *c);
extern int net_flush(Connection *c);
extern int net_queue(Connection *c, int type, const void *data, size_t length);
extern int net_frame(Connection *c, int *type, unsigned char *data,
                     size_t *length);
extern void net_put32(unsigned char *p, int value);
extern int net_get32(const unsigned char *p);
#endif

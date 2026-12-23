#ifndef NET_H
#define NET_H

#include <stddef.h>

#define URL_MAXSIZE 8192
#define HOST_MAXSIZE 256
#define HOST_HEADER_MAXSIZE 512
#define PORT_MAXSIZE 16

typedef struct {
    char url[URL_MAXSIZE];
    char host[HOST_MAXSIZE];
    char host_header[HOST_HEADER_MAXSIZE];
    char port[PORT_MAXSIZE];
    char path[URL_MAXSIZE];
} HttpReq;

int write_all(int fd, const char *buf, size_t len);
int parse_request(int fd, HttpReq *req);
int connect_host(const char *host, const char *port);
int listen_on(const char *port);

#endif

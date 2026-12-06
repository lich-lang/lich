/* ==========================================================================
 *  lich_net.c — sockets TCP para el framework web y clientes de red.
 *  Windows (Winsock2) y POSIX.
 * ========================================================================== */
#include "lich_rt.h"
#include <stdio.h>

#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <winsock2.h>
  #include <ws2tcpip.h>
  typedef SOCKET sock_t;
  #define CLOSESOCK closesocket
  static void net_init(void) { static int done; if (!done) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); done = 1; } }
#else
  #include <sys/socket.h>
  #include <netinet/in.h>
  #include <netdb.h>
  #include <unistd.h>
  #include <arpa/inet.h>
  #include <fcntl.h>
  typedef int sock_t;
  #define CLOSESOCK close
  static void net_init(void) {}
#endif

int64_t lich_net_listen(int64_t port) {
    net_init();
    sock_t s = socket(AF_INET, SOCK_STREAM, 0);
    if ((int64_t)s < 0) return -1;
    int yes = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof yes);
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr*)&a, sizeof a) != 0) { CLOSESOCK(s); return -1; }
    if (listen(s, 64) != 0) { CLOSESOCK(s); return -1; }
    return (int64_t)s;
}

int64_t lich_net_accept(int64_t srv) {
    sock_t c = accept((sock_t)srv, NULL, NULL);
    return (int64_t)c;
}

int64_t lich_net_connect(lich_str host, int64_t port) {
    net_init();
    char ps[16]; snprintf(ps, sizeof ps, "%lld", (long long)port);
    struct addrinfo hints, *res = NULL; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(lich_str_cstr(host), ps, &hints, &res) != 0 || !res) return -1;
    sock_t s = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (connect(s, res->ai_addr, (int)res->ai_addrlen) != 0) { CLOSESOCK(s); freeaddrinfo(res); return -1; }
    freeaddrinfo(res); return (int64_t)s;
}

/* Lee una petición HTTP completa (cabeceras + cuerpo según Content-Length). */
lich_str lich_net_recv_http(int64_t fd) {
    lich_sb_begin();
    char buf[8192]; int64_t total = 0, header_end = -1, need = -1;
    for (;;) {
        int n = recv((sock_t)fd, buf, sizeof buf, 0);
        if (n <= 0) break;
        lich_sb_lit(buf, n); total += n;
        if (header_end < 0) {
            lich_str cur = lich_sb_end(); lich_sb_begin(); lich_sb_str(cur);
            int64_t p = lich_str_find(cur, LICH_S("\r\n\r\n"));
            if (p >= 0) {
                header_end = p + 4;
                lich_str low = lich_str_lower((lich_str){cur.ptr, header_end, 1});
                int64_t cl = lich_str_find(low, LICH_S("content-length:"));
                need = header_end + (cl >= 0 ? strtoll(low.ptr + cl + 15, NULL, 10) : 0);
            }
        }
        if (need >= 0 && total >= need) break;
        if (total > 32 * 1024 * 1024) break;
    }
    return lich_sb_end();
}

lich_str lich_net_recv(int64_t fd, int64_t max) {
    if (max <= 0) max = 65536;
    char* d = (char*)lich_temp_alloc(max + 1);
    int n = recv((sock_t)fd, d, (int)max, 0);
    if (n < 0) n = 0; d[n] = 0;
    return (lich_str){ d, n, 1 };
}

lich_str lich_net_recv_all(int64_t fd) {
    lich_sb_begin(); char buf[8192]; int n;
    while ((n = recv((sock_t)fd, buf, sizeof buf, 0)) > 0) lich_sb_lit(buf, n);
    return lich_sb_end();
}

bool lich_net_send(int64_t fd, lich_str data) {
    int64_t off = 0;
    while (off < data.len) {
        int n = send((sock_t)fd, data.ptr + off, (int)(data.len - off), 0);
        if (n <= 0) return false; off += n;
    }
    return true;
}

void lich_net_close(int64_t fd) { CLOSESOCK((sock_t)fd); }

void lich_net_set_nonblocking(int64_t fd, bool on) {
#ifdef _WIN32
    u_long m = on ? 1 : 0; ioctlsocket((sock_t)fd, FIONBIO, &m);
#else
    int fl = fcntl((int)fd, F_GETFL, 0); fcntl((int)fd, F_SETFL, on ? (fl | O_NONBLOCK) : (fl & ~O_NONBLOCK));
#endif
}
void lich_net_set_timeout(int64_t fd, int64_t ms) {
#ifdef _WIN32
    DWORD t = (DWORD)ms; setsockopt((sock_t)fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof t);
#else
    struct timeval tv = { (time_t)(ms / 1000), (suseconds_t)((ms % 1000) * 1000) };
    setsockopt((int)fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
#endif
}
int64_t lich_net_udp_open(int64_t port) {
    net_init();
    sock_t s = socket(AF_INET, SOCK_DGRAM, 0);
    if ((int64_t)s < 0) return -1;
    struct sockaddr_in a; memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr*)&a, sizeof a) != 0) { CLOSESOCK(s); return -1; }
    return (int64_t)s;
}
bool lich_net_udp_send(int64_t fd, lich_str host, int64_t port, lich_str data) {
    struct addrinfo hints, *res = NULL; memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_DGRAM;
    char ps[16]; snprintf(ps, sizeof ps, "%lld", (long long)port);
    if (getaddrinfo(lich_str_cstr(host), ps, &hints, &res) != 0 || !res) return false;
    int n = sendto((sock_t)fd, data.ptr, (int)data.len, 0, res->ai_addr, (int)res->ai_addrlen);
    freeaddrinfo(res); return n == data.len;
}
lich_str lich_net_udp_recv(int64_t fd, lich_str* host, int64_t* port) {
    char* d = (char*)lich_temp_alloc(65536); struct sockaddr_in from; socklen_t fl = sizeof from;
    int n = recvfrom((sock_t)fd, d, 65535, 0, (struct sockaddr*)&from, &fl);
    if (n < 0) n = 0; d[n] = 0;
    if (n > 0) {
        char hs[64]; inet_ntop(AF_INET, &from.sin_addr, hs, sizeof hs);
        lich_str_assign(host, lich_str_from_cstr(hs)); *port = ntohs(from.sin_port);
    }
    return (lich_str){ d, n, 1 };
}
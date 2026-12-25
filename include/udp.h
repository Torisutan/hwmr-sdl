/* Datagrams for net.cpp. The headers of the system stay in udp.cpp: they clash with those of the game. */
#ifndef UDP_H
#define UDP_H

#include <stddef.h>
#include <string>

typedef struct {
    unsigned char data[32];     /* a sockaddr_in or sockaddr_in6 */
    int size;
} UdpAddress;

bool udpOpen(int port);         /* 0 = any port; false if it is in use */
void udpClose(void);
void udpSend(const UdpAddress &to, const void *data, size_t size);
int udpReceive(UdpAddress *from, void *data, size_t size);      /* the size of the next one, -1 = there is none */
void udpBroadcast(int port, const void *data, size_t size);     /* to the local network and to this computer */
bool udpFind(const char *text, int port, UdpAddress *address);  /* "name", "1.2.3.4:5678", "[::1]:5678"; port if there is none in it */
bool udpSame(const UdpAddress &a, const UdpAddress &b);
std::string udpText(const UdpAddress &address);

#endif

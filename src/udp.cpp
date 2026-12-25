/* Of the port, not of the original: datagrams, over IPv4 and IPv6. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Socket;
#define NO_SOCKET INVALID_SOCKET
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Socket;
#define NO_SOCKET (-1)
#define closesocket close
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "udp.h"

#define KINDS_IP 2
#define ERRORS_MAX 32           /* Windows reports here that somebody does not listen any more */

static Socket sockets[KINDS_IP] = {NO_SOCKET, NO_SOCKET};      /* IPv4, IPv6 */

static bool systemStart(void)
{
#ifdef _WIN32
    static bool started;
    WSADATA data;

    started = started || WSAStartup(MAKEWORD(2, 2), &data) == 0;
    return started;
#else
    return true;
#endif
}

static Socket socketOpen(int family, int port)
{
    Socket s = socket(family, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_storage address;
    socklen_t size;
    int yes = 1;
    bool ok;

    if (s == NO_SOCKET)
        return s;
    memset(&address, 0, sizeof(address));
    if (family == AF_INET6) {
        sockaddr_in6 *to = (sockaddr_in6 *)&address;

        to->sin6_family = AF_INET6;
        to->sin6_port = htons((unsigned short)port);
        size = sizeof(*to);
        setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, (const char *)&yes, sizeof(yes));
    } else {
        sockaddr_in *to = (sockaddr_in *)&address;

        to->sin_family = AF_INET;
        to->sin_port = htons((unsigned short)port);
        size = sizeof(*to);
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&yes, sizeof(yes));
    }
    ok = bind(s, (sockaddr *)&address, size) == 0;
#ifdef _WIN32
    u_long on = 1;

    ok = ok && ioctlsocket(s, FIONBIO, &on) == 0;
#else
    ok = ok && fcntl(s, F_SETFL, O_NONBLOCK) == 0;
#endif
    if (ok)
        return s;
    closesocket(s);
    return NO_SOCKET;
}

bool udpOpen(int port)
{
    udpClose();
    if (!systemStart())
        return false;
    sockets[0] = socketOpen(AF_INET, port);
    sockets[1] = socketOpen(AF_INET6, port);    /* not every computer has it */
    return sockets[0] != NO_SOCKET;
}

void udpClose(void)
{
    for (Socket &s : sockets) {
        if (s != NO_SOCKET)
            closesocket(s);
        s = NO_SOCKET;
    }
}

void udpSend(const UdpAddress &to, const void *data, size_t size)
{
    Socket s = sockets[to.size == (int)sizeof(sockaddr_in6)];

    if (s != NO_SOCKET && to.size)
        sendto(s, (const char *)data, (int)size, 0, (const sockaddr *)to.data, to.size);        /* what is lost is sent again anyway */
}

int udpReceive(UdpAddress *from, void *data, size_t size)
{
    static_assert(sizeof(from->data) >= sizeof(sockaddr_in6), "UdpAddress is too small");

    for (Socket s : sockets) {
        for (int i = 0; s != NO_SOCKET && i < ERRORS_MAX; i++) {
            sockaddr_storage address;
            socklen_t length = sizeof(address);
            int got = (int)recvfrom(s, (char *)data, (int)size, 0, (sockaddr *)&address, &length);

            if (got >= 0 && length <= (socklen_t)sizeof(from->data)) {
                memset(from, 0, sizeof(*from));
                memcpy(from->data, &address, length);
                from->size = (int)length;
                return got;
            }
#ifdef _WIN32
            if (got < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
                break;
#else
            if (got < 0)
                break;
#endif
        }
    }
    return -1;
}

static UdpAddress addressV4(unsigned ip, int port)
{
    UdpAddress to;
    sockaddr_in address;

    memset(&to, 0, sizeof(to));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)port);
    address.sin_addr.s_addr = ip;
    memcpy(to.data, &address, sizeof(address));
    to.size = sizeof(address);
    return to;
}

void udpBroadcast(int port, const void *data, size_t size)
{
    udpSend(addressV4(htonl(INADDR_LOOPBACK), port), data, size);
    udpSend(addressV4(htonl(INADDR_BROADCAST), port), data, size);
#ifndef _WIN32
    /* the address above only reaches one of the networks */
    ifaddrs *list = NULL;

    if (getifaddrs(&list))
        return;
    for (ifaddrs *i = list; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && i->ifa_flags & IFF_BROADCAST && i->ifa_broadaddr)
            udpSend(addressV4(((const sockaddr_in *)i->ifa_broadaddr)->sin_addr.s_addr, port), data, size);
    freeifaddrs(list);
#endif
}

bool udpFind(const char *text, int port, UdpAddress *address)
{
    std::string name(text), number = std::to_string(port);
    size_t end = name.find(']'), colon = name.rfind(':');
    addrinfo hints, *found = NULL;
    int given;

    if (!systemStart())
        return false;
    if (!name.empty() && name[0] == '[' && end != std::string::npos) {
        if (name.size() > end + 2 && name[end + 1] == ':')
            number = name.substr(end + 2);
        name = name.substr(1, end - 1);
    } else if (colon != std::string::npos && name.find(':') == colon) {         /* more than one: IPv6 without a port */
        number = name.substr(colon + 1);
        name = name.substr(0, colon);
    }
    given = atoi(number.c_str());
    if (name.empty() || given < 1 || given > 65535)
        return false;
    number = std::to_string(given);
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = sockets[1] == NO_SOCKET ? AF_INET : AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(name.c_str(), number.c_str(), &hints, &found) || !found)
        return false;
    memset(address, 0, sizeof(*address));
    if (found->ai_addrlen <= sizeof(address->data)) {
        memcpy(address->data, found->ai_addr, found->ai_addrlen);
        address->size = (int)found->ai_addrlen;
    }
    freeaddrinfo(found);
    return address->size != 0;
}

bool udpSame(const UdpAddress &a, const UdpAddress &b)
{
    if (a.size != b.size)
        return false;
    if (a.size == (int)sizeof(sockaddr_in6)) {
        const sockaddr_in6 *x = (const sockaddr_in6 *)a.data, *y = (const sockaddr_in6 *)b.data;

        return x->sin6_port == y->sin6_port && !memcmp(&x->sin6_addr, &y->sin6_addr, sizeof(x->sin6_addr));
    }
    const sockaddr_in *x = (const sockaddr_in *)a.data, *y = (const sockaddr_in *)b.data;

    return x->sin_port == y->sin_port && x->sin_addr.s_addr == y->sin_addr.s_addr;
}

std::string udpText(const UdpAddress &address)
{
    char host[80], port[16];

    if (!address.size || getnameinfo((const sockaddr *)address.data, address.size, host, sizeof(host), port, sizeof(port), NI_NUMERICHOST | NI_NUMERICSERV))
        return "?";
    return (strchr(host, ':') ? "[" + std::string(host) + "]" : std::string(host)) + ":" + port;
}

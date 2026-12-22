// Runs the remote control firmware logic on a PC with real UDP and TCP sockets and a fake LED driver, so that the
// Android app (or any client) can be tested end to end without a board.
//
//   remote_host <key code> [udp port] [tcp port] [columns] [rows]
//
// It opens pairing and prints "PIN <digits>", then READY when it listens, and "STATE <power> <brightness> <mode> <lit pixels>" on stdout whenever a line
// "state" arrives on stdin, so a test can see what the panel is showing. A line "quit" stops it.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET sock_t;
#define CLOSESOCK closesocket
static void setNonBlocking(sock_t s)
{
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
}
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int sock_t;
#define INVALID_SOCKET (-1)
#define CLOSESOCK close
static void setNonBlocking(sock_t s)
{
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
}
#endif

#include "SPServer.h"

using namespace spx;

struct HostDriver : SmartPixelDriver
{
    std::vector<uint8_t> px;
    explicit HostDriver(int n) : px(n * 4, 0) {}
    void setPixel(uint16_t i, uint8_t r, uint8_t g, uint8_t b, uint8_t w) override
    {
        if ((size_t)i * 4 + 3 < px.size())
        {
            px[i * 4] = r;
            px[i * 4 + 1] = g;
            px[i * 4 + 2] = b;
            px[i * 4 + 3] = w;
        }
    }
    void show() override {}
    bool hasWhite() const override { return false; }
    void setLength(uint16_t n) override { px.assign(n * 4, 0); }
    int lit() const
    {
        int c = 0;
        for (size_t i = 0; i < px.size() / 4; i++)
            c += (px[i * 4] | px[i * 4 + 1] | px[i * 4 + 2]) != 0;
        return c;
    }
};

static std::random_device rd;
static void randomFill(uint8_t *out, size_t n)
{
    for (size_t i = 0; i < n; i++)
        out[i] = (uint8_t)rd();
}

static sock_t udpSock = INVALID_SOCKET, listenSock = INVALID_SOCKET;
static sock_t tcpSock[kMaxTcp] = {INVALID_SOCKET, INVALID_SOCKET};

struct HostNet : Net
{
    void udpSend(uint32_t ip, uint16_t port, const uint8_t *d, size_t n) override
    {
        sockaddr_in to;
        memset(&to, 0, sizeof(to));
        to.sin_family = AF_INET;
        to.sin_addr.s_addr = ip;
        to.sin_port = htons(port);
        sendto(udpSock, (const char *)d, (int)n, 0, (sockaddr *)&to, sizeof(to));
    }
    void tcpSend(int conn, const uint8_t *d, size_t n) override
    {
        if (conn >= 0 && conn < kMaxTcp && tcpSock[conn] != INVALID_SOCKET)
            send(tcpSock[conn], (const char *)d, (int)n, 0);
    }
    void tcpClose(int conn) override
    {
        if (conn >= 0 && conn < kMaxTcp && tcpSock[conn] != INVALID_SOCKET)
        {
            CLOSESOCK(tcpSock[conn]);
            tcpSock[conn] = INVALID_SOCKET;
        }
    }
};

static sock_t bindSocket(int type, uint16_t port)
{
    sock_t s = socket(AF_INET, type, 0);
    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof(yes));
    sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(s, (sockaddr *)&a, sizeof(a)) != 0)
    {
        fprintf(stderr, "cannot bind port %d\n", port);
        exit(2);
    }
    setNonBlocking(s);
    return s;
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        fprintf(stderr, "usage: remote_host <key code> [udp port] [tcp port] [columns] [rows]\n");
        return 1;
    }
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    uint8_t key[kKeySize];
    if (!codeToKey(argv[1], key))
    {
        fprintf(stderr, "bad key code\n");
        return 1;
    }
    uint16_t udpPort = argc > 2 ? (uint16_t)atoi(argv[2]) : 4210;
    uint16_t tcpPort = argc > 3 ? (uint16_t)atoi(argv[3]) : 4211;
    uint16_t cols = argc > 4 ? (uint16_t)atoi(argv[4]) : 16;
    uint16_t rows = argc > 5 ? (uint16_t)atoi(argv[5]) : 16;

    HostDriver drv(cols * rows);
    SmartPixel screen(drv, cols, rows);
    screen.begin();
    Device device(screen, drv);
    device.platform.id[0] = 0xDE;
    device.platform.id[5] = 0x01;
    device.platform.rssi = -52;
    device.platform.freeHeap = 40000;
    HostNet net;
    LinkServer server(device, net);
    auto start = std::chrono::steady_clock::now();
    auto nowMs = [&]() { return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(); };

    Config config;
    config.defaults(cols, rows, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG, 5);
    device.begin(config, nowMs());
    server.wire.begin(randomFill);
    server.wire.setKey(key);
    server.unpaired = true;
    server.wire.openPairing(nowMs(), 0);

    udpSock = bindSocket(SOCK_DGRAM, udpPort);
    listenSock = bindSocket(SOCK_STREAM, tcpPort);
    listen(listenSock, 4);

    printf("PIN %s\n", server.wire.pin());
    printf("READY\n");
    fflush(stdout);

    std::thread input([&]() {
        char line[64];
        while (fgets(line, sizeof(line), stdin))
        {
            if (strncmp(line, "quit", 4) == 0)
                exit(0);
            if (strncmp(line, "pixel ", 6) == 0)
            {
                size_t i = (size_t)atoi(line + 6) * 4;
                if (i + 2 < drv.px.size())
                    printf("PIXEL %d %d %d\n", drv.px[i], drv.px[i + 1], drv.px[i + 2]);
                fflush(stdout);
            }
            if (strncmp(line, "state", 5) == 0)
            {
                uint8_t st[64];
                device.buildState(st, sizeof(st));
                printf("STATE %d %d %d %d\n", st[2], st[3], st[1], drv.lit());
                fflush(stdout);
            }
        }
    });
    input.detach();

    static uint8_t buf[2048];
    for (;;)
    {
        uint32_t now = nowMs();
        for (int i = 0; i < 16; i++)
        {
            sockaddr_in from;
            socklen_t fl = sizeof(from);
            int n = recvfrom(udpSock, (char *)buf, sizeof(buf), 0, (sockaddr *)&from, &fl);
            if (n <= 0)
                break;
            server.onUdp(buf, (size_t)n, from.sin_addr.s_addr, ntohs(from.sin_port), now);
        }
        sock_t c = accept(listenSock, 0, 0);
        if (c != INVALID_SOCKET)
        {
            int slot = -1;
            for (int i = 0; i < kMaxTcp; i++)
                if (tcpSock[i] == INVALID_SOCKET)
                {
                    slot = i;
                    break;
                }
            if (slot < 0)
                CLOSESOCK(c);
            else
            {
                setNonBlocking(c);
                int yes = 1;
                setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof(yes));
                server.tcpClosed(slot);
                tcpSock[slot] = c;
            }
        }
        for (int i = 0; i < kMaxTcp; i++)
        {
            if (tcpSock[i] == INVALID_SOCKET)
                continue;
            int n = recv(tcpSock[i], (char *)buf, sizeof(buf), 0);
            if (n > 0)
                server.onTcp(i, buf, (size_t)n, now);
            else if (n == 0)
            {
                server.tcpClosed(i);
                CLOSESOCK(tcpSock[i]);
                tcpSock[i] = INVALID_SOCKET;
            }
        }
        device.loop(now);
        server.loop(now);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

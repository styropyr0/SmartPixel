#ifndef SPSERVER_H
#define SPSERVER_H

// Receives packets from UDP and TCP, runs the handshake, hands the messages to the device and sends the answers.
// The sockets themselves are behind the Net interface, so the sketch plugs in the ESP8266 or ESP32 sockets and the tests plug in
// something else.

#include "SPDevice.h"

namespace spx
{
static const int kMaxTcp = 2;
static const size_t kTcpBuffer = kMaxPacket + 2;

/**
 * @brief The sockets, implemented by the sketch.
 */
class Net
{
public:
    virtual ~Net() {}
    virtual void udpSend(uint32_t ip, uint16_t port, const uint8_t *data, size_t n) = 0;
    virtual void tcpSend(int conn, const uint8_t *data, size_t n) = 0;
    virtual void tcpClose(int conn) = 0;
};

class LinkServer
{
public:
    LinkServer(Device &device, Net &network) : unpaired(false), accessPoint(false), dev(device), net(network)
    {
        memset(tcp, 0, sizeof(tcp));
    }

    Wire wire;

    /** @brief True until the first phone has paired. The announcement tells the app about it. */
    bool unpaired;

    /** @brief True while the device runs its own network because it could not join one. */
    bool accessPoint;

    /** @brief Called when a phone has paired with the PIN. */
    void (*onPaired)(void *ctx) = 0;
    void *onPairedCtx = 0;

    /** @brief A datagram arrived on the UDP port. The buffer is changed (decrypted in place). */
    void onUdp(uint8_t *pkt, size_t n, uint32_t ip, uint16_t port, uint32_t now)
    {
        if (n < 2 || pkt[0] != kMagic)
            return;
        if (pkt[1] == kDiscover)
        {
            sendAnnounce(pkt, n, ip, port, now);
            return;
        }
        packet(pkt, n, ip, port, -1, now);
    }

    /** @brief Bytes arrived on a TCP connection. They are cut into packets here, a packet is a 2 byte length and then the data. */
    void onTcp(int conn, const uint8_t *data, size_t n, uint32_t now)
    {
        if (conn < 0 || conn >= kMaxTcp)
            return;
        Stream &s = tcp[conn];
        while (n)
        {
            size_t room = kTcpBuffer - s.fill;
            size_t take = n < room ? n : room;
            memcpy(s.buf + s.fill, data, take);
            s.fill += take;
            data += take;
            n -= take;
            for (;;)
            {
                if (s.fill < 2)
                    break;
                size_t len = getU16(s.buf);
                if (len == 0 || len > kMaxPacket)
                {
                    closeTcp(conn);
                    return;
                }
                if (s.fill < 2 + len)
                    break;
                packet(s.buf + 2, len, 0, 0, (int8_t)conn, now);
                size_t used = 2 + len;
                memmove(s.buf, s.buf + used, s.fill - used);
                s.fill -= used;
            }
            if (s.fill == kTcpBuffer)
            {
                closeTcp(conn);
                return;
            }
        }
    }

    void tcpClosed(int conn)
    {
        if (conn < 0 || conn >= kMaxTcp)
            return;
        tcp[conn].fill = 0;
        wire.dropConnection((int8_t)conn);
    }

    /** @brief Housekeeping: drops quiet sessions and tells TCP clients when something changed. */
    void loop(uint32_t now)
    {
        wire.expire(now);
        dev.platform.clients = (uint8_t)wire.activeCount();
        if (dev.takeStateChanged())
        {
            uint8_t state[64];
            size_t n = dev.buildState(state, sizeof(state));
            for (int i = 0; i < kMaxSessions; i++)
            {
                Session *s = wire.session(i);
                if (s && s->active && s->conn >= 0)
                    sendTo(s, state, n);
            }
        }
    }

private:
    struct Stream
    {
        uint8_t buf[kTcpBuffer];
        size_t fill;
    };

    struct Target
    {
        LinkServer *server;
        Session *session;
    };

    static void replyThunk(void *ctx, const uint8_t *msg, size_t n)
    {
        Target *t = (Target *)ctx;
        t->server->sendTo(t->session, msg, n);
    }

    void packet(uint8_t *pkt, size_t n, uint32_t ip, uint16_t port, int8_t conn, uint32_t now)
    {
        if (n < 2 || pkt[0] != kMagic)
            return;
        if (pkt[1] == kHello)
        {
            uint8_t out[16];
            size_t len = wire.hello(pkt, n, now, ip, port, conn, out);
            if (len)
                sendRaw(conn, ip, port, out, len);
            return;
        }
        if (pkt[1] == kPairInit)
        {
            uint8_t out[40];
            size_t len = wire.pairInit(pkt, n, now, ip, port, conn, out);
            if (len)
                sendRaw(conn, ip, port, out, len);
            return;
        }
        if (pkt[1] == kPairProof)
        {
            uint8_t out[40];
            bool paired;
            size_t len = wire.pairProof(pkt, n, now, ip, port, conn, out, &paired);
            if (len)
                sendRaw(conn, ip, port, out, len);
            if (paired)
            {
                unpaired = false;
                if (onPaired)
                    onPaired(onPairedCtx);
            }
            return;
        }
        const uint8_t *msg;
        size_t msgLen;
        Session *s = wire.open(pkt, n, now, ip, port, &msg, &msgLen);
        if (!s)
            return;
        Target target = {this, s};
        Reply reply = {replyThunk, &target};
        dev.platform.clients = (uint8_t)wire.activeCount();
        dev.handle(msg, msgLen, reply, now);
    }

    void sendTo(Session *s, const uint8_t *msg, size_t n)
    {
        static uint8_t out[kMaxPacket];
        size_t len = wire.seal(s, msg, n, out, sizeof(out));
        if (len)
            sendRaw(s->conn, s->ip, s->port, out, len);
    }

    void sendRaw(int8_t conn, uint32_t ip, uint16_t port, const uint8_t *data, size_t n)
    {
        if (conn >= 0)
        {
            static uint8_t framed[kTcpBuffer];
            putU16(framed, (uint16_t)n);
            memcpy(framed + 2, data, n);
            net.tcpSend(conn, framed, n + 2);
        }
        else
        {
            net.udpSend(ip, port, data, n);
        }
    }

    void sendAnnounce(const uint8_t *pkt, size_t n, uint32_t ip, uint16_t port, uint32_t now)
    {
        if (n != 10)
            return;
        uint8_t out[64];
        out[0] = kMagic;
        out[1] = kAnnounce;
        memcpy(out + 2, pkt + 2, 8);
        size_t len = 10 + dev.buildAnnounce(out + 10, sizeof(out) - 10, unpaired, accessPoint, wire.pairingOpen(now));
        net.udpSend(ip, port, out, len);
    }

    void closeTcp(int conn)
    {
        tcpClosed(conn);
        net.tcpClose(conn);
    }

    Device &dev;
    Net &net;
    Stream tcp[kMaxTcp];
};

}

#endif

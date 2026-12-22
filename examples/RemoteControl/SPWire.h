#ifndef SPWIRE_H
#define SPWIRE_H

// Packets, handshake and sessions of the remote control protocol (see docs/REMOTE_PROTOCOL.md).
// Nothing here touches the network or the hardware, so the same file also builds on a PC for testing.

#include "SPCrypto.h"

namespace spx
{
static const uint8_t kMagic = 0x53;

enum PacketType : uint8_t
{
    kHello = 1,
    kChallenge = 2,
    kDataToDevice = 3,
    kDataToClient = 4,
    kDiscover = 5,
    kAnnounce = 6,
    kPairInit = 7,
    kPairReply = 8,
    kPairProof = 9,
    kPairDone = 10
};

enum PairStatus : uint8_t
{
    kPairOk = 0,
    kPairWrongPin = 1,
    kPairNewPin = 2,
    kPairNotOpen = 3
};

static const size_t kHeaderSize = 14;
static const size_t kMaxPacket = 1400;
static const size_t kMaxMessage = kMaxPacket - kHeaderSize - kTagSize;
static const int kMaxSessions = 4;
static const uint32_t kPendingMs = 10000;
static const uint32_t kIdleMs = 20000;
static const uint32_t kHelloGapMs = 20;
static const uint32_t kPairPendingMs = 30000;
static const uint32_t kPairInitGapMs = 400;
static const int kPairTries = 3;

inline void putU16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

inline void putU32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

inline void putU64(uint8_t *p, uint64_t v)
{
    putU32(p, (uint32_t)(v >> 32));
    putU32(p + 4, (uint32_t)v);
}

inline uint16_t getU16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

inline uint32_t getU32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

inline uint64_t getU64(const uint8_t *p)
{
    return ((uint64_t)getU32(p) << 32) | getU32(p + 4);
}

/**
 * @brief One client that finished the handshake (or is in the middle of it).
 */
struct Session
{
    bool used;
    bool active;
    uint32_t sid;
    uint8_t keyToDevice[kKeySize];
    uint8_t keyToClient[kKeySize];
    uint64_t rxMax;
    uint64_t rxWindow;
    uint64_t txCounter;
    uint32_t created;
    uint32_t lastSeen;
    uint32_t ip;
    uint16_t port;
    int8_t conn;
};

typedef void (*FillRandom)(uint8_t *out, size_t count);

/**
 * @brief Runs the handshake and seals / opens the packets of every session.
 */
class Wire
{
public:
    Wire() : rnd(0), haveKey(false), lastHello(0), helloSeen(false), pairOpen(false), pairTimed(false), pairDeadline(0), tries(0),
             pinFresh(false), hasPending(false), lastPairInit(0), pairInitSeen(false)
    {
        memset(sessions, 0, sizeof(sessions));
        memset(pinDigits, 0, sizeof(pinDigits));
    }

    /** @brief Sets the function that fills a buffer with random bytes (the hardware generator on the ESP). */
    void begin(FillRandom fill)
    {
        rnd = fill;
    }

    /** @brief Sets the pairing key. Every session that was made with the old key is dropped. */
    void setKey(const uint8_t *newKey)
    {
        memcpy(key, newKey, kKeySize);
        haveKey = true;
        dropAll();
    }

    /**
     * @brief Opens pairing: makes a new random PIN and accepts pairing exchanges until it is used, runs out of tries or expires.
     * @param windowMs How long it stays open, 0 to keep it open until a phone has paired.
     */
    void openPairing(uint32_t now, uint32_t windowMs)
    {
        if (!rnd)
            return;
        uint32_t v;
        do
        {
            uint8_t b[4];
            rnd(b, sizeof(b));
            v = getU32(b);
        } while (v >= 4000000000UL);
        v %= 1000000UL;
        for (int i = (int)kPinDigits - 1; i >= 0; i--)
        {
            pinDigits[i] = (char)('0' + v % 10);
            v /= 10;
        }
        pinDigits[kPinDigits] = 0;
        pairOpen = true;
        pairTimed = windowMs != 0;
        pairDeadline = now + windowMs;
        tries = kPairTries;
        hasPending = false;
        pinFresh = true;
    }

    /** @brief Stops accepting pairing exchanges and forgets the PIN. */
    void closePairing()
    {
        pairOpen = false;
        hasPending = false;
        memset(pinDigits, 0, sizeof(pinDigits));
    }

    /** @brief True while a phone can pair with the PIN. */
    bool pairingOpen(uint32_t now)
    {
        if (pairOpen && pairTimed && (int32_t)(now - pairDeadline) >= 0)
            closePairing();
        return pairOpen;
    }

    /** @brief The PIN to show to the user: six digits, empty while pairing is closed. */
    const char *pin() const
    {
        return pinDigits;
    }

    /** @brief True once after a new PIN was made, so the sketch can show it. */
    bool takePinFresh()
    {
        bool f = pinFresh;
        pinFresh = false;
        return f;
    }

    /**
     * @brief Answers the first pairing packet (the phone's public key) with the device's public key.
     * @param out At least 34 bytes.
     * @return Length of the answer, 0 if it is ignored (pairing closed, not a valid packet or too soon).
     */
    size_t pairInit(const uint8_t *pkt, size_t n, uint32_t now, uint32_t ip, uint16_t port, int8_t conn, uint8_t *out)
    {
        if (!rnd || !pairingOpen(now) || n != 2 + kPointSize || pkt[0] != kMagic || pkt[1] != kPairInit)
            return 0;
        if (pairInitSeen && (uint32_t)(now - lastPairInit) < kPairInitGapMs)
            return 0;
        pairInitSeen = true;
        lastPairInit = now;

        uint8_t priv[kPointSize], shared[kPointSize];
        rnd(priv, sizeof(priv));
        bool ok = x25519Public(priv, pending.devicePub) && x25519(priv, pkt + 2, shared);
        memset(priv, 0, sizeof(priv));
        if (!ok)
            return 0;
        memcpy(pending.clientPub, pkt + 2, kPointSize);
        pairKey(shared, pending.clientPub, pending.devicePub, pending.key);
        memset(shared, 0, sizeof(shared));
        pending.ip = ip;
        pending.port = port;
        pending.conn = conn;
        pending.created = now;
        hasPending = true;

        out[0] = kMagic;
        out[1] = kPairReply;
        memcpy(out + 2, pending.devicePub, kPointSize);
        return 2 + kPointSize;
    }

    /**
     * @brief Checks the phone's proof that it knows the PIN. If it does, answers with the pairing key hidden under the PIN.
     * @param out At least 35 bytes.
     * @param paired Set to true when the PIN was right and the key is in the answer.
     * @return Length of the answer, 0 if it is ignored.
     */
    size_t pairProof(const uint8_t *pkt, size_t n, uint32_t now, uint32_t ip, uint16_t port, int8_t conn, uint8_t *out, bool *paired)
    {
        *paired = false;
        if (!haveKey || n != 2 + kProofSize || pkt[0] != kMagic || pkt[1] != kPairProof)
            return 0;
        out[0] = kMagic;
        out[1] = kPairDone;
        bool mine = hasPending && pairingOpen(now) && (uint32_t)(now - pending.created) <= kPairPendingMs && pending.conn == conn &&
                    pending.ip == ip && pending.port == port;
        if (!mine)
        {
            out[2] = kPairNotOpen;
            return 3;
        }
        hasPending = false;

        uint8_t expect[32];
        pinMac(pending.key, "SPX1app", pinDigits, 0, 0, expect);
        if (!sameBytes(expect, pkt + 2, kProofSize))
        {
            if (--tries <= 0)
            {
                openPairing(now, pairTimed ? (uint32_t)(pairDeadline - now) : 0);
                out[2] = kPairNewPin;
                out[3] = 0;
            }
            else
            {
                out[2] = kPairWrongPin;
                out[3] = (uint8_t)tries;
            }
            return 4;
        }

        uint8_t mask[32], tag[32];
        pinMac(pending.key, "SPX1mask", pinDigits, 0, 0, mask);
        out[2] = kPairOk;
        for (size_t i = 0; i < kKeySize; i++)
            out[3 + i] = (uint8_t)(key[i] ^ mask[i]);
        pinMac(pending.key, "SPX1dev", pinDigits, out + 3, kKeySize, tag);
        memcpy(out + 3 + kKeySize, tag, kProofSize);
        memset(pending.key, 0, sizeof(pending.key));
        closePairing();
        *paired = true;
        return 3 + kKeySize + kProofSize;
    }

    void dropAll()
    {
        memset(sessions, 0, sizeof(sessions));
    }

    /** @brief Forgets the sessions that belong to a TCP connection that was closed. */
    void dropConnection(int8_t conn)
    {
        for (int i = 0; i < kMaxSessions; i++)
            if (sessions[i].used && sessions[i].conn == conn)
                sessions[i].used = false;
    }

    /** @brief Drops the sessions that have been quiet for too long. */
    void expire(uint32_t now)
    {
        for (int i = 0; i < kMaxSessions; i++)
        {
            Session &s = sessions[i];
            if (!s.used)
                continue;
            uint32_t age = now - s.lastSeen;
            if ((!s.active && age > kPendingMs) || (s.active && s.conn < 0 && age > kIdleMs * 6))
                s.used = false;
        }
    }

    /**
     * @brief Answers a HELLO with a CHALLENGE.
     * @param out At least 20 bytes.
     * @return Length of the answer, 0 if the HELLO is ignored (not a HELLO, too many, too soon or no key).
     */
    size_t hello(const uint8_t *pkt, size_t n, uint32_t now, uint32_t ip, uint16_t port, int8_t conn, uint8_t *out)
    {
        if (!haveKey || !rnd || n != 10 || pkt[0] != kMagic || pkt[1] != kHello)
            return 0;
        if (helloSeen && (uint32_t)(now - lastHello) < kHelloGapMs)
            return 0;
        helloSeen = true;
        lastHello = now;

        Session *s = slot(now);
        if (!s)
            return 0;
        memset(s, 0, sizeof(*s));
        s->used = true;
        s->created = s->lastSeen = now;
        s->ip = ip;
        s->port = port;
        s->conn = conn;

        uint8_t serverNonce[8], sidBytes[4];
        rnd(serverNonce, sizeof(serverNonce));
        do
        {
            rnd(sidBytes, sizeof(sidBytes));
            s->sid = getU32(sidBytes);
        } while (s->sid == 0 || sidInUse(s->sid, s));
        putU32(sidBytes, s->sid);

        deriveKey(key, "SPX1c2s", pkt + 2, serverNonce, sidBytes, s->keyToDevice);
        deriveKey(key, "SPX1s2c", pkt + 2, serverNonce, sidBytes, s->keyToClient);

        out[0] = kMagic;
        out[1] = kChallenge;
        memcpy(out + 2, serverNonce, 8);
        memcpy(out + 10, sidBytes, 4);
        return 14;
    }

    /**
     * @brief Checks and decrypts a packet from a client, in place.
     * @param msg Set to the decrypted message inside pkt.
     * @return The session it belongs to, or null if the packet is not authentic, is a replay or belongs to no session.
     */
    Session *open(uint8_t *pkt, size_t n, uint32_t now, uint32_t ip, uint16_t port, const uint8_t **msg, size_t *msgLen)
    {
        if (n < kHeaderSize + 1 + kTagSize || n > kMaxPacket || pkt[0] != kMagic || pkt[1] != kDataToDevice)
            return 0;
        uint32_t sid = getU32(pkt + 2);
        Session *s = find(sid);
        if (!s)
            return 0;
        uint64_t ctr = getU64(pkt + 6);
        if (ctr == 0)
            return 0;
        uint64_t diff = 0;
        if (ctr <= s->rxMax)
        {
            diff = s->rxMax - ctr;
            if (diff >= 64 || ((s->rxWindow >> diff) & 1))
                return 0;
        }
        uint8_t nonce[kNonceSize];
        memcpy(nonce, pkt + 2, 12);
        size_t len = n - kHeaderSize - kTagSize;
        if (!gcmOpen(s->keyToDevice, nonce, pkt, kHeaderSize, pkt + kHeaderSize, len, pkt + kHeaderSize + len))
            return 0;
        if (ctr > s->rxMax)
        {
            uint64_t shift = ctr - s->rxMax;
            s->rxWindow = shift >= 64 ? 0 : (s->rxWindow << shift);
            s->rxWindow |= 1;
            s->rxMax = ctr;
        }
        else
        {
            s->rxWindow |= ((uint64_t)1 << diff);
        }
        s->active = true;
        s->lastSeen = now;
        if (s->conn < 0)
        {
            s->ip = ip;
            s->port = port;
        }
        *msg = pkt + kHeaderSize;
        *msgLen = len;
        return s;
    }

    /**
     * @brief Encrypts a message for a client.
     * @return Length of the packet written to out, 0 if it does not fit.
     */
    size_t seal(Session *s, const uint8_t *msg, size_t n, uint8_t *out, size_t cap)
    {
        if (!s || !s->used || n == 0 || kHeaderSize + n + kTagSize > cap)
            return 0;
        s->txCounter++;
        out[0] = kMagic;
        out[1] = kDataToClient;
        putU32(out + 2, s->sid);
        putU64(out + 6, s->txCounter);
        memcpy(out + kHeaderSize, msg, n);
        uint8_t nonce[kNonceSize];
        memcpy(nonce, out + 2, 12);
        gcmSeal(s->keyToClient, nonce, out, kHeaderSize, out + kHeaderSize, n, out + kHeaderSize + n);
        return kHeaderSize + n + kTagSize;
    }

    Session *session(int index)
    {
        return (index >= 0 && index < kMaxSessions && sessions[index].used) ? &sessions[index] : 0;
    }

    /** @brief Number of clients that have proven they know the key. */
    int activeCount() const
    {
        int c = 0;
        for (int i = 0; i < kMaxSessions; i++)
            c += sessions[i].used && sessions[i].active;
        return c;
    }

private:
    Session *find(uint32_t sid)
    {
        for (int i = 0; i < kMaxSessions; i++)
            if (sessions[i].used && sessions[i].sid == sid)
                return &sessions[i];
        return 0;
    }

    bool sidInUse(uint32_t sid, const Session *except) const
    {
        for (int i = 0; i < kMaxSessions; i++)
            if (&sessions[i] != except && sessions[i].used && sessions[i].sid == sid)
                return true;
        return false;
    }

    // A free slot, else the oldest handshake that never finished, else the active client that has been quiet the longest
    // for at least kIdleMs. A flood of HELLO packets can only push out half open sessions and idle clients.
    Session *slot(uint32_t now)
    {
        for (int i = 0; i < kMaxSessions; i++)
            if (!sessions[i].used)
                return &sessions[i];
        Session *best = 0;
        for (int i = 0; i < kMaxSessions; i++)
            if (!sessions[i].active && (!best || (now - sessions[i].created) > (now - best->created)))
                best = &sessions[i];
        if (best)
            return best;
        for (int i = 0; i < kMaxSessions; i++)
        {
            Session &s = sessions[i];
            if (s.conn < 0 && (now - s.lastSeen) > kIdleMs && (!best || (now - s.lastSeen) > (now - best->lastSeen)))
                best = &s;
        }
        return best;
    }

    struct PendingPair
    {
        uint8_t clientPub[kPointSize];
        uint8_t devicePub[kPointSize];
        uint8_t key[32];
        uint32_t ip;
        uint16_t port;
        int8_t conn;
        uint32_t created;
    };

    Session sessions[kMaxSessions];
    uint8_t key[kKeySize];
    FillRandom rnd;
    bool haveKey;
    uint32_t lastHello;
    bool helloSeen;
    bool pairOpen;
    bool pairTimed;
    uint32_t pairDeadline;
    int tries;
    bool pinFresh;
    bool hasPending;
    uint32_t lastPairInit;
    bool pairInitSeen;
    char pinDigits[kPinDigits + 1];
    PendingPair pending;
};

}

#endif

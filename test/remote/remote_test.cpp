// Tests for the remote control firmware (examples/RemoteControl) that run on a PC.
// The crypto is checked against vectors made by an independent implementation (vectors.py).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "SPCurve25519.h"
#include "SPServer.h"

using namespace spx;

static int checks = 0, failures = 0;

#define CHECK(cond)                                                       \
    do                                                                    \
    {                                                                     \
        checks++;                                                         \
        if (!(cond))                                                      \
        {                                                                 \
            failures++;                                                   \
            printf("FAIL line %d: %s\n", __LINE__, #cond);               \
        }                                                                 \
    } while (0)

typedef std::vector<uint8_t> Bytes;

static Bytes fromHex(const char *hex)
{
    Bytes out;
    for (size_t i = 0; hex[i] && hex[i + 1]; i += 2)
    {
        char pair[3] = {hex[i], hex[i + 1], 0};
        out.push_back((uint8_t)strtol(pair, 0, 16));
    }
    return out;
}

static std::string toHex(const uint8_t *p, size_t n)
{
    static const char d[] = "0123456789abcdef";
    std::string s;
    for (size_t i = 0; i < n; i++)
    {
        s += d[p[i] >> 4];
        s += d[p[i] & 15];
    }
    return s;
}

// Random bytes that can be scripted, then fall back to a plain generator
static Bytes scripted;
static uint32_t rngState = 12345;

static void testRandom(uint8_t *out, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        if (!scripted.empty())
        {
            out[i] = scripted.front();
            scripted.erase(scripted.begin());
        }
        else
        {
            rngState ^= rngState << 13;
            rngState ^= rngState >> 17;
            rngState ^= rngState << 5;
            out[i] = (uint8_t)(rngState >> 11);
        }
    }
}

struct MockDriver : SmartPixelDriver
{
    std::vector<uint8_t> px;
    int shows = 0;
    explicit MockDriver(int n) : px(n * 4, 0) {}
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
    void show() override { shows++; }
    bool hasWhite() const override { return false; }
    void setLength(uint16_t n) override { px.assign(n * 4, 0); }
    uint32_t at(int i) const { return ((uint32_t)px[i * 4] << 16) | (px[i * 4 + 1] << 8) | px[i * 4 + 2]; }
    int lit() const
    {
        int c = 0;
        for (size_t i = 0; i < px.size() / 4; i++)
            c += at((int)i) != 0;
        return c;
    }
};

struct LoopNet : Net
{
    struct Out
    {
        bool tcp;
        int conn;
        uint32_t ip;
        uint16_t port;
        Bytes data;
    };
    std::vector<Out> sent;
    int closed = -1;
    void udpSend(uint32_t ip, uint16_t port, const uint8_t *d, size_t n) override
    {
        sent.push_back({false, -1, ip, port, Bytes(d, d + n)});
    }
    void tcpSend(int conn, const uint8_t *d, size_t n) override { sent.push_back({true, conn, 0, 0, Bytes(d, d + n)}); }
    void tcpClose(int conn) override { closed = conn; }
};

static const uint8_t kMaster[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};

// A client built from the same primitives (which the vector test checks separately)
struct Client
{
    uint8_t master[16];
    uint8_t cnonce[8];
    uint8_t keyToDevice[16], keyToClient[16];
    uint32_t sid = 0;
    uint64_t counter = 0;
    uint64_t lastRx = 0;

    explicit Client(const uint8_t *key = kMaster)
    {
        memcpy(master, key, 16);
        testRandom(cnonce, 8);
    }

    Bytes hello() const
    {
        Bytes p = {kMagic, kHello};
        p.insert(p.end(), cnonce, cnonce + 8);
        return p;
    }

    bool accept(const Bytes &challenge)
    {
        if (challenge.size() != 14 || challenge[0] != kMagic || challenge[1] != kChallenge)
            return false;
        sid = getU32(challenge.data() + 10);
        deriveKey(master, "SPX1c2s", cnonce, challenge.data() + 2, challenge.data() + 10, keyToDevice);
        deriveKey(master, "SPX1s2c", cnonce, challenge.data() + 2, challenge.data() + 10, keyToClient);
        counter = 0;
        return true;
    }

    Bytes seal(const Bytes &msg, uint64_t ctr = 0)
    {
        if (ctr == 0)
            ctr = ++counter;
        Bytes p(kHeaderSize + msg.size() + kTagSize);
        p[0] = kMagic;
        p[1] = kDataToDevice;
        putU32(&p[2], sid);
        putU64(&p[6], ctr);
        memcpy(&p[kHeaderSize], msg.data(), msg.size());
        uint8_t nonce[12];
        memcpy(nonce, &p[2], 12);
        gcmSeal(keyToDevice, nonce, p.data(), kHeaderSize, &p[kHeaderSize], msg.size(), &p[kHeaderSize + msg.size()]);
        return p;
    }

    bool open(const Bytes &packet, Bytes &msg)
    {
        if (packet.size() < kHeaderSize + 1 + kTagSize || packet[1] != kDataToClient || getU32(&packet[2]) != sid)
            return false;
        Bytes c = packet;
        uint8_t nonce[12];
        memcpy(nonce, &c[2], 12);
        size_t len = c.size() - kHeaderSize - kTagSize;
        if (!gcmOpen(keyToClient, nonce, c.data(), kHeaderSize, &c[kHeaderSize], len, &c[kHeaderSize + len]))
            return false;
        uint64_t ctr = getU64(&c[6]);
        if (ctr <= lastRx)
            return false;
        lastRx = ctr;
        msg.assign(c.begin() + kHeaderSize, c.begin() + kHeaderSize + len);
        return true;
    }
};

struct Rig
{
    MockDriver drv;
    SmartPixel screen;
    Device dev;
    LoopNet net;
    LinkServer server;
    Client client;
    uint32_t now = 1000;
    int pairedCalls = 0;

    Rig(uint16_t cols = 16, uint16_t rows = 16)
        : drv(cols * rows), screen(drv, cols, rows), dev(screen, drv), server(dev, net)
    {
        screen.begin();
        dev.platform.id[5] = 0x42;
        Config c;
        c.defaults(cols, rows, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG, 5);
        dev.begin(c, now);
        server.wire.begin(testRandom);
        server.wire.setKey(kMaster);
        server.unpaired = true;
        server.onPaired = [](void *ctx) { ++*(int *)ctx; };
        server.onPairedCtx = &pairedCalls;
    }

    // Runs the handshake over UDP
    bool connect()
    {
        net.sent.clear();
        Bytes h = client.hello();
        server.onUdp(h.data(), h.size(), 0x0A000001, 4000, now);
        if (net.sent.size() != 1)
            return false;
        return client.accept(net.sent[0].data);
    }

    // Sends a message over UDP and returns the answers
    std::vector<Bytes> ask(const Bytes &msg)
    {
        net.sent.clear();
        Bytes p = client.seal(msg);
        server.onUdp(p.data(), p.size(), 0x0A000001, 4000, now);
        std::vector<Bytes> answers;
        for (auto &o : net.sent)
        {
            Bytes m;
            if (!o.tcp && client.open(o.data, m))
                answers.push_back(m);
        }
        return answers;
    }

    Bytes askOne(const Bytes &msg)
    {
        auto a = ask(msg);
        return a.empty() ? Bytes() : a[0];
    }

    void run(uint32_t ms)
    {
        for (uint32_t t = 0; t < ms; t += 10)
        {
            now += 10;
            dev.loop(now);
            server.loop(now);
        }
    }
};

static Bytes M(std::initializer_list<int> v)
{
    Bytes b;
    for (int x : v)
        b.push_back((uint8_t)x);
    return b;
}

static Bytes setParam(uint8_t param, int value)
{
    if (param == kTransition)
        return M({kSet, param, value >> 8, value & 255});
    return M({kSet, param, value});
}

// positions inside the STATE message
enum
{
    S_MODE = 1,
    S_POWER,
    S_BRIGHTNESS,
    S_EFFECT,
    S_SPEED,
    S_INTENSITY,
    S_PALETTE,
    S_FPS,
    S_FLAGS,
    S_EASING,
    S_ROTATION,
    S_MIRROR,
    S_NCOLORS,
    S_COLORS,
    S_BG = S_COLORS + 9,
    S_TRANSITION = S_BG + 3,
    S_STREAM_TIMEOUT = S_TRANSITION + 2,
    S_PL_COUNT,
    S_PL_INDEX,
    S_W,
    S_H = S_W + 2,
    S_LENGTH = S_H + 2
};

static void testVectors()
{
    // Printed by test/remote/vectors.py
    Bytes master = fromHex("000102030405060708090a0b0c0d0e0f");
    Bytes cn = fromHex("1011121314151617"), sn = fromHex("2021222324252627");
    uint8_t sidBytes[4] = {1, 2, 3, 4};
    uint8_t kc[16], ks[16];
    deriveKey(master.data(), "SPX1c2s", cn.data(), sn.data(), sidBytes, kc);
    deriveKey(master.data(), "SPX1s2c", cn.data(), sn.data(), sidBytes, ks);
    CHECK(toHex(kc, 16) == "8309e2f4a88414246447488604773e2c");
    CHECK(toHex(ks, 16) == "a864c3db7906a839d0709d0ffb1e25a2");

    // handshake with the scripted random numbers of the vectors
    Wire wire;
    wire.begin(testRandom);
    wire.setKey(master.data());
    scripted = fromHex("202122232425262701020304");
    Bytes hello = fromHex("53011011121314151617");
    uint8_t out[16];
    size_t n = wire.hello(hello.data(), hello.size(), 100, 1, 2, -1, out);
    CHECK(n == 14 && toHex(out, n) == "5302202122232425262701020304");

    // a packet from the client opens, and the answer matches the vector
    Bytes ping = fromHex("53030102030400000000000000016efa13b6308b85b1211978f183c7657b50aa483daa");
    const uint8_t *msg;
    size_t msgLen;
    Session *s = wire.open(ping.data(), ping.size(), 200, 1, 2, &msg, &msgLen);
    CHECK(s != 0 && msgLen == 5 && toHex(msg, msgLen) == "01aabbccdd");
    if (s)
    {
        s->txCounter = 6;
        Bytes pong = fromHex("81aabbccdd00000005c8300002");
        uint8_t packet[64];
        size_t len = wire.seal(s, pong.data(), pong.size(), packet, sizeof(packet));
        CHECK(len > 0 &&
              toHex(packet, len) == "5304010203040000000000000007deb75797f601bc3f18e6b137d5d5a0df9232839136cd5bd7e1620f7bf4");
    }

    // the same packet again is a replay
    Bytes again = fromHex("53030102030400000000000000016efa13b6308b85b1211978f183c7657b50aa483daa");
    CHECK(wire.open(again.data(), again.size(), 300, 1, 2, &msg, &msgLen) == 0);

    char code[40];
    keyToCode(master.data(), code);
    CHECK(std::string(code) == "AAAQ-EAYE-AUDA-OCAJ-BIFQ-YDIO-B4");
    uint8_t back[16];
    CHECK(codeToKey("aaaq eaye-AUDA-ocaj-BIFQ-YDIO-b4", back) && memcmp(back, master.data(), 16) == 0);
    CHECK(!codeToKey("AAAQ-EAYE", back));
    CHECK(!codeToKey("AAAQ-EAYE-AUDA-OCAJ-BIFQ-YDIO-B1", back)); // 1 is not in the alphabet
    for (int i = 0; i < 50; i++)
    {
        uint8_t k[16], k2[16];
        testRandom(k, 16);
        keyToCode(k, code);
        CHECK(codeToKey(code, k2) && memcmp(k, k2, 16) == 0);
    }
}

static void testWire()
{
    Rig rig;
    CHECK(rig.connect());
    Bytes ping = M({kPing, 1, 2, 3, 4});
    CHECK(!rig.askOne(ping).empty());

    // tampering with any byte is rejected
    Bytes good = rig.client.seal(ping);
    int accepted = 0;
    for (size_t i = 0; i < good.size(); i++)
    {
        Bytes bad = good;
        bad[i] ^= 0x01;
        rig.net.sent.clear();
        rig.server.onUdp(bad.data(), bad.size(), 1, 1, rig.now);
        accepted += rig.net.sent.size();
    }
    CHECK(accepted == 0);

    // the untouched one still works, once
    rig.net.sent.clear();
    Bytes copy = good;
    rig.server.onUdp(copy.data(), copy.size(), 1, 1, rig.now);
    CHECK(rig.net.sent.size() == 1);
    rig.net.sent.clear();
    copy = good;
    rig.server.onUdp(copy.data(), copy.size(), 1, 1, rig.now);
    CHECK(rig.net.sent.size() == 0);

    // packets may arrive out of order inside the window, but only once, and not when too old
    uint64_t base = rig.client.counter;
    Bytes p1 = rig.client.seal(ping, base + 10), p2 = rig.client.seal(ping, base + 5), p3 = rig.client.seal(ping, base + 80);
    Bytes p4 = rig.client.seal(ping, base + 12);
    auto sendP = [&](Bytes p) { rig.net.sent.clear(); rig.server.onUdp(p.data(), p.size(), 1, 1, rig.now); return rig.net.sent.size(); };
    CHECK(sendP(p1) == 1);
    CHECK(sendP(p2) == 1);
    CHECK(sendP(p2) == 0);
    CHECK(sendP(p3) == 1);
    CHECK(sendP(p1) == 0); // 70 behind the newest, outside the 64 packet window
    CHECK(sendP(p4) == 0);
    CHECK(sendP(rig.client.seal(ping, 0xFFFFFFFFFFFFULL)) == 1);

    // counter zero is not allowed, an unknown session id and a wrong key are ignored
    Bytes z = rig.client.seal(ping, 1);
    putU64(&z[6], 0);
    CHECK(sendP(z) == 0);
    Bytes other = rig.client.seal(ping);
    putU32(&other[2], rig.client.sid + 1);
    CHECK(sendP(other) == 0);
    Client stranger(kMaster);
    stranger.sid = rig.client.sid;
    memset(stranger.keyToDevice, 7, 16);
    CHECK(sendP(stranger.seal(ping)) == 0);

    // a client that knows the wrong code cannot talk to the device, however it tries
    Rig rig2;
    uint8_t wrong[16];
    memset(wrong, 9, 16);
    Client intruder(wrong);
    Bytes h = intruder.hello();
    rig2.net.sent.clear();
    rig2.server.onUdp(h.data(), h.size(), 5, 5, rig2.now);
    CHECK(rig2.net.sent.size() == 1 && intruder.accept(rig2.net.sent[0].data));
    rig2.net.sent.clear();
    Bytes p = intruder.seal(M({kSet, kPower, 0}));
    rig2.server.onUdp(p.data(), p.size(), 5, 5, rig2.now);
    CHECK(rig2.net.sent.empty() && rig2.dev.cfg.power == 1 && rig2.pairedCalls == 0);

    // handshake rules: wrong size, too soon, and a flood only pushes out half open sessions
    Rig rig3;
    uint8_t buf[40] = {kMagic, kHello, 1, 2, 3, 4, 5, 6, 7, 8};
    rig3.net.sent.clear();
    rig3.server.onUdp(buf, 9, 1, 1, rig3.now);
    CHECK(rig3.net.sent.empty());
    CHECK(rig3.connect());
    Bytes valid = rig3.client.seal(ping);
    rig3.server.onUdp(valid.data(), valid.size(), 1, 1, rig3.now);
    CHECK(rig3.pairedCalls == 0);
    for (int i = 0; i < 200; i++)
    {
        rig3.now += 25;
        uint8_t hello[10] = {kMagic, kHello, 9, 9, 9, 9, 9, 9, 9, (uint8_t)i};
        rig3.server.onUdp(hello, 10, 7, 7, rig3.now);
    }
    CHECK(!rig3.askOne(ping).empty()); // the real client is still connected after the flood
    rig3.net.sent.clear();
    uint8_t quick[10] = {kMagic, kHello, 1, 1, 1, 1, 1, 1, 1, 1};
    rig3.server.onUdp(quick, 10, 7, 7, rig3.now + 1000);
    rig3.server.onUdp(quick, 10, 7, 7, rig3.now + 1001);
    CHECK(rig3.net.sent.size() == 1); // the second one came too soon

    // a new key drops every session
    rig3.server.wire.setKey(kMaster);
    CHECK(rig3.askOne(ping).empty());

    // knowing the key is not pairing, only the PIN exchange is
    CHECK(rig3.pairedCalls == 0);

    // discovery needs no key and answers with the size and name
    Rig rig4;
    uint8_t discover[10] = {kMagic, kDiscover, 1, 2, 3, 4, 5, 6, 7, 8};
    rig4.server.onUdp(discover, 10, 0x0A000009, 4210, rig4.now);
    CHECK(rig4.net.sent.size() == 1);
    const Bytes &a = rig4.net.sent[0].data;
    CHECK(a.size() > 20 && a[1] == kAnnounce && memcmp(&a[2], discover + 2, 8) == 0 && a[10 + 5] == 0x42);
    CHECK(getU16(&a[10 + 7]) == 16 && getU16(&a[10 + 9]) == 16 && (a[10 + 11] & 1));
    CHECK(rig4.net.sent[0].ip == 0x0A000009 && rig4.net.sent[0].port == 4210);
}

// Everything a phone does to pair: public key, proof of the PIN, and the key that comes back
struct Pairer
{
    uint8_t priv[32], pub[32], devicePub[32], pairKeyBytes[32];

    Pairer()
    {
        testRandom(priv, 32);
        x25519Public(priv, pub);
    }

    Bytes init() const
    {
        Bytes p = {kMagic, kPairInit};
        p.insert(p.end(), pub, pub + 32);
        return p;
    }

    bool takeReply(const Bytes &reply)
    {
        if (reply.size() != 34 || reply[0] != kMagic || reply[1] != kPairReply)
            return false;
        memcpy(devicePub, &reply[2], 32);
        uint8_t shared[32];
        if (!x25519(priv, devicePub, shared))
            return false;
        pairKey(shared, pub, devicePub, pairKeyBytes);
        return true;
    }

    Bytes proof(const char *pin) const
    {
        uint8_t mac[32];
        pinMac(pairKeyBytes, "SPX1app", pin, 0, 0, mac);
        Bytes p = {kMagic, kPairProof};
        p.insert(p.end(), mac, mac + kProofSize);
        return p;
    }

    bool takeKey(const Bytes &done, const char *pin, uint8_t *key) const
    {
        if (done.size() != 35 || done[0] != kMagic || done[1] != kPairDone || done[2] != kPairOk)
            return false;
        uint8_t tag[32], mask[32];
        pinMac(pairKeyBytes, "SPX1dev", pin, &done[3], kKeySize, tag);
        if (!sameBytes(tag, &done[3 + kKeySize], kProofSize))
            return false;
        pinMac(pairKeyBytes, "SPX1mask", pin, 0, 0, mask);
        for (size_t i = 0; i < kKeySize; i++)
            key[i] = (uint8_t)(done[3 + i] ^ mask[i]);
        return true;
    }
};

static Bytes lastReply(Rig &rig)
{
    return rig.net.sent.empty() ? Bytes() : rig.net.sent.back().data;
}

// The X25519 used on the ESP32 (no BearSSL there) has to give the same bytes as BearSSL, which the ESP8266 and the tests use
static void testCurve25519()
{
    // RFC 7748 section 5.2, first vector
    Bytes k = fromHex("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4");
    Bytes u = fromHex("e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c");
    uint8_t out[32];
    curve25519::scalarMult(out, k.data(), u.data());
    CHECK(toHex(out, 32) == "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552");

    // section 6.1, both sides get the same secret
    Bytes ap = fromHex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    Bytes bp = fromHex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    uint8_t base[32] = {9}, aPub[32], bPub[32], s1[32], s2[32];
    curve25519::scalarMult(aPub, ap.data(), base);
    curve25519::scalarMult(bPub, bp.data(), base);
    curve25519::scalarMult(s1, ap.data(), bPub);
    curve25519::scalarMult(s2, bp.data(), aPub);
    CHECK(toHex(s1, 32) == "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742" && memcmp(s1, s2, 32) == 0);

    // random scalars and points, including points with the top bit set and the all zero point
    uint32_t seed = 987654321;
    int same = 0;
    for (int i = 0; i < 300; i++)
    {
        uint8_t sc[32], pt[32], a[32], b[32];
        for (int j = 0; j < 32; j++)
        {
            seed = seed * 1664525u + 1013904223u;
            sc[j] = (uint8_t)(seed >> 24);
            seed = seed * 1664525u + 1013904223u;
            pt[j] = (uint8_t)(seed >> 24);
        }
        if (i % 7 == 0)
            pt[31] |= 0x80;
        if (i == 5)
            memset(pt, 0, 32);
        curve25519::scalarMult(a, sc, pt);
        bool ok = x25519(sc, pt, b);
        bool nonZero = false;
        for (int j = 0; j < 32; j++)
            nonZero |= a[j] != 0;
        same += (!ok && !nonZero) || (ok && memcmp(a, b, 32) == 0);
    }
    CHECK(same == 300);
}

static void testPairing()
{
    // X25519 against RFC 7748 section 6.1
    Bytes ap = fromHex("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a");
    Bytes bp = fromHex("5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb");
    uint8_t aPub[32], bPub[32], s1[32], s2[32];
    CHECK(x25519Public(ap.data(), aPub) && toHex(aPub, 32) == "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
    CHECK(x25519Public(bp.data(), bPub) && toHex(bPub, 32) == "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f");
    CHECK(x25519(ap.data(), bPub, s1) && x25519(bp.data(), aPub, s2) && memcmp(s1, s2, 32) == 0);
    CHECK(toHex(s1, 32) == "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");
    uint8_t zero[32] = {0};
    CHECK(!x25519(ap.data(), zero, s1));

    // the PIN values against Python's hmac
    uint8_t pk[32], mac[32];
    pairKey(s2, aPub, bPub, pk);
    CHECK(toHex(pk, 32) == "2ba17e9a5287bfbe770a18ecd50a3d35ce8b3ed9dbc5f2025662d49064c528a9");
    pinMac(pk, "SPX1app", "042517", 0, 0, mac);
    CHECK(toHex(mac, 32) == "4e6b6f6f74a01e6f7cb10c453e6a613a675be1b5417576f6b59823ea0575f8a5");
    pinMac(pk, "SPX1mask", "042517", 0, 0, mac);
    CHECK(toHex(mac, 32) == "5764adacd9ec9ef263c9f6368d8a8bd26d56a16d670004560ad82990c3535380");
    uint8_t enc[16];
    for (int i = 0; i < 16; i++)
        enc[i] = (uint8_t)i;
    pinMac(pk, "SPX1dev", "042517", enc, 16, mac);
    CHECK(toHex(mac, 32) == "3bc05f463ce6f1260f34f507016e468992412b0643f2a5c006b25194764e5cbd");

    // a closed device ignores the first packet
    Rig rig;
    Pairer phone;
    Bytes init = phone.init();
    rig.server.onUdp(init.data(), init.size(), 0x0A000001, 4000, rig.now);
    CHECK(rig.net.sent.empty());

    // the PIN is six digits, and a full exchange hands over the key
    rig.server.wire.openPairing(rig.now, 0);
    const char *pin = rig.server.wire.pin();
    bool digits = strlen(pin) == 6;
    for (int i = 0; i < 6; i++)
        digits = digits && pin[i] >= '0' && pin[i] <= '9';
    CHECK(digits);
    char pinCopy[8];
    strcpy(pinCopy, pin);
    CHECK(rig.server.wire.takePinFresh() && !rig.server.wire.takePinFresh());
    rig.server.onUdp(init.data(), init.size(), 0x0A000001, 4000, rig.now);
    CHECK(rig.net.sent.size() == 1 && phone.takeReply(lastReply(rig)));
    rig.net.sent.clear();
    Bytes proof = phone.proof(pinCopy);
    rig.server.onUdp(proof.data(), proof.size(), 0x0A000001, 4000, rig.now + 5);
    uint8_t got[16];
    CHECK(rig.net.sent.size() == 1 && phone.takeKey(lastReply(rig), pinCopy, got));
    CHECK(memcmp(got, kMaster, 16) == 0 && rig.pairedCalls == 1 && !rig.server.unpaired);
    CHECK(!rig.server.wire.pairingOpen(rig.now + 5) && rig.server.wire.pin()[0] == 0);

    // the key it handed over works for a normal session
    Client paired(got);
    Bytes h = paired.hello();
    rig.net.sent.clear();
    rig.server.onUdp(h.data(), h.size(), 0x0A000001, 4000, rig.now + 100);
    CHECK(rig.net.sent.size() == 1 && paired.accept(rig.net.sent[0].data));

    // a second try with the same proof gets nothing useful: the exchange is used up
    rig.net.sent.clear();
    rig.server.onUdp(proof.data(), proof.size(), 0x0A000001, 4000, rig.now + 200);
    CHECK(rig.net.sent.size() == 1 && rig.net.sent[0].data[2] == kPairNotOpen);

    // wrong PINs: two answers with the tries left, then a new PIN
    Rig rig2;
    rig2.server.wire.openPairing(rig2.now, 0);
    rig2.server.wire.takePinFresh();
    char first[8];
    strcpy(first, rig2.server.wire.pin());
    uint32_t t = rig2.now;
    int answers[3] = {0, 0, 0}, left[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++)
    {
        t += 1000;
        Pairer p;
        Bytes in = p.init();
        rig2.net.sent.clear();
        rig2.server.onUdp(in.data(), in.size(), 9, 9, t);
        CHECK(rig2.net.sent.size() == 1 && p.takeReply(lastReply(rig2)));
        rig2.net.sent.clear();
        char wrongPin[8];
        strcpy(wrongPin, first);
        wrongPin[5] = (char)(wrongPin[5] == '9' ? '0' : wrongPin[5] + 1);
        Bytes pr = p.proof(wrongPin);
        rig2.server.onUdp(pr.data(), pr.size(), 9, 9, t + 5);
        Bytes r = lastReply(rig2);
        CHECK(r.size() == 4 && r[1] == kPairDone);
        answers[i] = r[2];
        left[i] = r[3];
    }
    CHECK(answers[0] == kPairWrongPin && left[0] == 2 && answers[1] == kPairWrongPin && left[1] == 1 && answers[2] == kPairNewPin);
    CHECK(rig2.server.wire.takePinFresh() && rig2.server.wire.pairingOpen(t) && rig2.pairedCalls == 0);

    // a proof from another address, or without a first packet, is refused
    Rig rig3;
    rig3.server.wire.openPairing(rig3.now, 0);
    Pairer p3;
    Bytes in3 = p3.init();
    rig3.server.onUdp(in3.data(), in3.size(), 1, 1, rig3.now);
    CHECK(p3.takeReply(lastReply(rig3)));
    rig3.net.sent.clear();
    Bytes pr3 = p3.proof(rig3.server.wire.pin());
    rig3.server.onUdp(pr3.data(), pr3.size(), 2, 2, rig3.now + 5);
    CHECK(rig3.net.sent.size() == 1 && rig3.net.sent[0].data[2] == kPairNotOpen && rig3.pairedCalls == 0);

    // first packets come at most every 400 ms, and a window with a time limit closes
    Rig rig4;
    rig4.server.wire.openPairing(rig4.now, 2000);
    Pairer p4;
    Bytes in4 = p4.init();
    rig4.net.sent.clear();
    rig4.server.onUdp(in4.data(), in4.size(), 1, 1, rig4.now);
    rig4.server.onUdp(in4.data(), in4.size(), 1, 1, rig4.now + 100);
    CHECK(rig4.net.sent.size() == 1);
    CHECK(rig4.server.wire.pairingOpen(rig4.now + 1999) && !rig4.server.wire.pairingOpen(rig4.now + 2000));

    // a public key of all zeros is refused
    Rig rig5;
    rig5.server.wire.openPairing(rig5.now, 0);
    Bytes bad = {kMagic, kPairInit};
    bad.resize(34, 0);
    rig5.server.onUdp(bad.data(), bad.size(), 1, 1, rig5.now);
    CHECK(rig5.net.sent.empty());

    // the announcement says when pairing is open
    Rig rig6;
    rig6.server.wire.openPairing(rig6.now, 0);
    uint8_t discover[10] = {kMagic, kDiscover, 1, 2, 3, 4, 5, 6, 7, 8};
    rig6.server.onUdp(discover, 10, 5, 5, rig6.now);
    CHECK(rig6.net.sent.size() == 1 && (rig6.net.sent[0].data[10 + 11] & 8));

    // the key never appears in a reply of a failed exchange
    Rig rig7;
    rig7.server.wire.openPairing(rig7.now, 0);
    Pairer p7;
    Bytes in7 = p7.init();
    rig7.server.onUdp(in7.data(), in7.size(), 1, 1, rig7.now);
    CHECK(p7.takeReply(lastReply(rig7)));
    Bytes junkProof = {kMagic, kPairProof};
    junkProof.resize(18, 7);
    rig7.net.sent.clear();
    rig7.server.onUdp(junkProof.data(), junkProof.size(), 1, 1, rig7.now + 5);
    bool leaked = false;
    for (auto &o : rig7.net.sent)
        leaked = leaked || std::search(o.data.begin(), o.data.end(), kMaster, kMaster + 16) != o.data.end();
    CHECK(!leaked);
}

static void testInfoAndLists()
{
    Rig rig;
    CHECK(rig.connect());
    Bytes info = rig.askOne(M({kGetInfo}));
    CHECK(info.size() > 20 && info[0] == kInfo && info[1] == kProtocolVersion && getU16(&info[2]) == 16 && getU16(&info[4]) == 16);
    CHECK(info[13] == 0x42);

    auto effects = rig.ask(M({kGetEffects}));
    int listed = 0;
    bool names = true;
    for (auto &m : effects)
    {
        CHECK(m[0] == kEffects);
        size_t at = 2;
        for (int i = 0; i < m[1]; i++)
        {
            uint8_t id = m[at], len = m[at + 1];
            std::string name((const char *)&m[at + 2], len);
            names = names && name == SP_NAME_STR(SPEffects::name(id)) && SPEffects::isEnabled(id);
            at += 2 + len;
            listed++;
        }
        CHECK(at == m.size());
    }
    int enabled = 0;
    for (uint8_t i = 0; i < SPEffects::count(); i++)
        enabled += SPEffects::isEnabled(i);
    CHECK(listed == enabled && names);

    Bytes pal = rig.askOne(M({kGetPalettes}));
    CHECK(pal.size() > 40 && pal[0] == kPalettes && pal[1] == SP_PAL_COUNT);
    Bytes state = rig.askOne(M({kGetState}));
    CHECK(state.size() == S_LENGTH && state[0] == kState && state[S_MODE] == kModeEffect && state[S_POWER] == 1);
    CHECK(getU16(&state[S_W]) == 16 && getU16(&state[S_H]) == 16);
    Bytes pong = rig.askOne(M({kPing, 9, 8, 7, 6}));
    CHECK(pong.size() == 13 && pong[0] == kPong && pong[1] == 9 && pong[4] == 6);
}

static void testControls()
{
    Rig rig;
    CHECK(rig.connect());

    Bytes st = rig.askOne(setParam(kBrightness, 77));
    CHECK(st.size() == S_LENGTH && st[S_BRIGHTNESS] == 77 && rig.screen.getBrightness() == 77);
    st = rig.askOne(setParam(kSpeed, 200));
    CHECK(st[S_SPEED] == 200);
    st = rig.askOne(setParam(kIntensity, 33));
    CHECK(st[S_INTENSITY] == 33);
    st = rig.askOne(setParam(kPalette, SP_PAL_OCEAN));
    CHECK(st[S_PALETTE] == SP_PAL_OCEAN);
    st = rig.askOne(setParam(kReverse, 1));
    CHECK(st[S_FLAGS] & Config::kFlagReverse);
    st = rig.askOne(setParam(kGamma, 0));
    CHECK(!(st[S_FLAGS] & Config::kFlagGamma));
    st = rig.askOne(setParam(kFps, 20));
    CHECK(st[S_FPS] == 20);
    st = rig.askOne(setParam(kEasing, 3));
    CHECK(st[S_EASING] == 3);
    st = rig.askOne(setParam(kMirror, 3));
    CHECK(st[S_MIRROR] == 3);
    st = rig.askOne(setParam(kTransition, 1500));
    CHECK(getU16(&st[S_TRANSITION]) == 1500);
    st = rig.askOne(setParam(kStreamTimeout, 3));
    CHECK(st[S_STREAM_TIMEOUT] == 3);

    // bad values are refused and change nothing
    Bytes bad = rig.askOne(setParam(kFps, 0));
    CHECK(bad.size() == 3 && bad[0] == kAck && bad[1] == kSet && bad[2] == kBadArguments);
    CHECK(rig.askOne(setParam(kFps, 101))[2] == kBadArguments);
    CHECK(rig.askOne(setParam(kRotation, 4))[2] == kBadArguments);
    CHECK(rig.askOne(setParam(kPalette, 40))[2] == kBadArguments);
    CHECK(rig.askOne(setParam(kEffect, 200))[2] == kBadArguments);
    CHECK(rig.askOne(setParam(kMode, kModeStream))[2] == kBadArguments);
    CHECK(rig.askOne(setParam(99, 1))[2] == kUnsupported);
    CHECK(rig.askOne(M({kSet}))[2] == kBadArguments);
    CHECK(rig.askOne(M({0x7E}))[2] == kUnsupported);
    CHECK(rig.dev.cfg.fps == 20);

    // every enabled preset can be chosen and draws something
    for (uint8_t id = 0; id < SPEffects::count(); id++)
    {
        if (!SPEffects::isEnabled(id))
            continue;
        st = rig.askOne(setParam(kEffect, id));
        CHECK(st.size() == S_LENGTH && st[S_EFFECT] == id && st[S_MODE] == kModeEffect);
        rig.run(600);
    }

    // next, previous, random move on to an enabled preset
    uint8_t before = rig.dev.cfg.effect;
    st = rig.askOne(setParam(kNext, 0));
    CHECK(st[S_EFFECT] != before && SPEffects::isEnabled(st[S_EFFECT]));
    st = rig.askOne(setParam(kPrevious, 0));
    CHECK(st[S_EFFECT] == before);
    st = rig.askOne(M({kSet, kRandom}));
    CHECK(SPEffects::isEnabled(st[S_EFFECT]));

    // colors
    st = rig.askOne(M({kSetColors, 2, 255, 0, 0, 0, 0, 255}));
    CHECK(st[S_NCOLORS] == 2 && st[S_COLORS] == 255 && st[S_COLORS + 5] == 255);
    st = rig.askOne(M({kSetColors, 0}));
    CHECK(st[S_NCOLORS] == 0);
    CHECK(rig.askOne(M({kSetColors, 4, 1, 2, 3}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetColors, 2, 1, 2, 3}))[2] == kBadArguments);
    CHECK(!rig.askOne(M({kSetBackground, 10, 20, 30})).empty() && rig.dev.cfg.background[2] == 30);
    CHECK(rig.askOne(M({kSetBackground, 10}))[2] == kBadArguments);

    // rotation swaps width and height
    Rig wide(8, 4);
    CHECK(wide.connect());
    st = wide.askOne(setParam(kRotation, 1));
    CHECK(getU16(&st[S_W]) == 4 && getU16(&st[S_H]) == 8 && st[S_ROTATION] == 1);
    wide.run(300);

    // power off blacks out the panel, on brings the animation back
    st = rig.askOne(setParam(kPower, 0));
    CHECK(st[S_POWER] == 0 && rig.drv.lit() == 0);
    rig.run(300);
    CHECK(rig.drv.lit() == 0);
    st = rig.askOne(setParam(kPower, 1));
    rig.run(600);
    CHECK(rig.drv.lit() > 0);
}

static void testStreaming()
{
    Rig rig;
    CHECK(rig.connect());
    rig.askOne(setParam(kStreamTimeout, 2));

    // three pixels in RGB888 with the show flag
    Bytes msg = M({kPixels, 1, 0, 17, 0, 3, 255, 0, 0, 0, 255, 0, 0, 0, 255});
    int shows = rig.drv.shows;
    CHECK(rig.ask(msg).empty()); // no answer, streaming is fire and forget
    CHECK(rig.drv.shows == shows + 1);
    CHECK(rig.screen.getPixel(1, 1) == SmartPixel::Color(255, 0, 0));
    CHECK(rig.screen.getPixel(2, 1) == SmartPixel::Color(0, 255, 0));
    CHECK(rig.screen.getPixel(3, 1) == SmartPixel::Color(0, 0, 255));
    CHECK(rig.dev.takeStateChanged()); // the app is told that streaming started
    rig.server.loop(rig.now);
    Bytes st = rig.askOne(M({kGetState}));
    CHECK(st[S_MODE] == kModeStream);

    // RGB565 white and an end of row pixel
    rig.ask(M({kPixels, 3, 0, 255, 0, 1, 0xFF, 0xFF}));
    CHECK(rig.screen.getPixel(15, 15) == SmartPixel::Color(255, 255, 255));
    rig.ask(M({kPixels, 2, 0, 0, 0, 1, 0xF8, 0x00}));
    CHECK(rig.screen.getPixel(0, 0) == SmartPixel::Color(255, 0, 0));

    // not shown without the flag
    shows = rig.drv.shows;
    rig.ask(M({kPixels, 0, 0, 5, 0, 1, 9, 9, 9}));
    CHECK(rig.drv.shows == shows);

    // a fill
    rig.ask(M({kFill, 1, 1, 2, 3}));
    CHECK(rig.screen.getPixel(7, 7) == SmartPixel::Color(1, 2, 3));

    // too many, too short and out of range are refused
    CHECK(rig.askOne(M({kPixels, 1, 0, 250, 0, 10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 1, 2, 3, 4, 5, 6, 7, 8, 9, 1, 2, 3, 4, 5, 6}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kPixels, 1, 0, 0, 0, 5, 1, 2, 3}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kFill, 1, 1}))[2] == kBadArguments);

    // the animation comes back by itself when the app goes quiet, and the app is told
    rig.dev.takeStateChanged();
    rig.run(1500);
    CHECK(rig.dev.cfg.mode == kModeEffect);
    st = rig.askOne(M({kGetState}));
    CHECK(st[S_MODE] == kModeStream);
    rig.run(1000);
    st = rig.askOne(M({kGetState}));
    CHECK(st[S_MODE] == kModeEffect);

    // or when it says so
    rig.ask(M({kFill, 1, 9, 9, 9}));
    st = rig.askOne(M({kStreamEnd}));
    CHECK(st.size() == S_LENGTH && st[S_MODE] == kModeEffect);

    // streaming is ignored while the device is switched off
    rig.askOne(setParam(kPower, 0));
    rig.ask(M({kFill, 1, 9, 9, 9}));
    st = rig.askOne(M({kGetState}));
    CHECK(st[S_MODE] == kModeEffect && rig.drv.lit() == 0);
}

// The colors on the LEDs keep their hue when the panel is dim
static void testDimColors()
{
    Rig rig;
    CHECK(rig.connect());
    rig.askOne(setParam(kBrightness, 40));
    rig.askOne(setParam(kGamma, 1));
    rig.ask(M({kFill, 1, 255, 149, 0})); // orange
    uint32_t c = rig.drv.at(0);
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    CHECK(r > 20 && g > 4 && g < r / 2 && b == 0);
}

static void testStreamAfterFade()
{
    Rig rig;
    CHECK(rig.connect());
    rig.askOne(setParam(kGamma, 0));
    rig.askOne(setParam(kBrightness, 255));
    rig.screen.setFade(10); // a playlist was fading when the app started to draw
    rig.ask(M({kFill, 1, 200, 0, 0}));
    CHECK(((rig.drv.at(0) >> 16) & 255) >= 199);
}

static void testUserPalettes()
{
    Rig rig;
    CHECK(rig.connect());
    const uint8_t id = SP_PAL_USER + 2;
    CHECK(rig.askOne(setParam(kPalette, id))[2] == kBadArguments); // nothing stored there yet
    Bytes st = rig.askOne(M({kSetPalette, 2, 3, 0, 255, 0, 0, 128, 0, 255, 0, 255, 0, 0, 255, 4, 'M', 'i', 'n', 'e'}));
    CHECK(st.size() == S_LENGTH);
    st = rig.askOne(setParam(kPalette, id));
    CHECK(st.size() == S_LENGTH && st[S_PALETTE] == id);
    CHECK(SPPalettes::ramp(id, 0) == SmartPixel::Color(255, 0, 0));
    CHECK(SPPalettes::ramp(id, 128) == SmartPixel::Color(0, 255, 0));
    CHECK(SPPalettes::ramp(id, 255) == SmartPixel::Color(0, 0, 255));
    CHECK(SPPalettes::color(id, 0) == SPPalettes::color(id, 255)); // no seam when it scrolls

    Bytes list = rig.askOne(M({kGetUserPalettes}));
    CHECK(list == M({kUserPaletteList, 1, 2, 3, 0, 255, 0, 0, 128, 0, 255, 0, 255, 0, 0, 255, 4, 'M', 'i', 'n', 'e'}));

    // a first color that does not start at 0 fills the beginning
    rig.askOne(M({kSetPalette, 0, 2, 100, 9, 8, 7, 200, 1, 2, 3, 1, 'x'}));
    CHECK(SPPalettes::ramp(SP_PAL_USER, 0) == SmartPixel::Color(9, 8, 7) && SPPalettes::ramp(SP_PAL_USER, 255) == SmartPixel::Color(1, 2, 3));

    // bad ones change nothing: slot, one color, too many, wrong order, cut off
    CHECK(rig.askOne(M({kSetPalette, SP_USER_PALETTES, 2, 0, 1, 1, 1, 255, 2, 2, 2, 0}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPalette, 1, 1, 0, 1, 1, 1, 0}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPalette, 1, 9}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPalette, 2, 2, 200, 1, 1, 1, 100, 2, 2, 2, 0}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPalette, 2, 2, 0, 1, 1, 1}))[2] == kBadArguments);
    CHECK(rig.dev.cfg.palettes[2].count == 3);

    // they survive a restart, also when all of them are full
    for (uint8_t i = 0; i < SP_USER_PALETTES; i++)
    {
        Bytes m = {kSetPalette, i, kMaxStops};
        for (uint8_t k = 0; k < kMaxStops; k++)
            for (uint8_t v : {(uint8_t)(k * 30), k, i, (uint8_t)7})
                m.push_back(v);
        m.push_back(kPaletteNameSize - 1);
        for (int k = 0; k < kPaletteNameSize - 1; k++)
            m.push_back('n');
        CHECK(rig.askOne(m).size() == S_LENGTH);
    }
    CHECK(rig.askOne(M({kGetUserPalettes})).size() == 2 + SP_USER_PALETTES * (size_t)(3 + kMaxStops * 4 + kPaletteNameSize - 1));
    uint8_t blob[kConfigSize];
    size_t n = rig.dev.cfg.save(blob, sizeof(blob));
    Config loaded;
    CHECK(n > 0 && loaded.load(blob, n) && loaded.palettes[7].count == kMaxStops && loaded.palettes[7].stops[1] == 0 && loaded.palettes[7].stops[2] == 7);

    // a record of firmware before 1.2.0 has no palettes and still loads
    size_t old = n - SP_USER_PALETTES * (size_t)(2 + kMaxStops * 4 + kPaletteNameSize - 1);
    blob[0] = 1;
    CHECK(loaded.load(blob, old) && loaded.palettes[7].count == 0 && loaded.palette == id);

    // removing the one in use goes back to the colors of the effect
    st = rig.askOne(M({kSetPalette, 2, 0}));
    CHECK(st.size() == S_LENGTH && st[S_PALETTE] == SP_PAL_AUTO);
}

static void testModes()
{
    Rig rig;
    CHECK(rig.connect());

    // text
    Bytes text = M({kSetText, 1, 1, 200, 255, 255, 255, 0, 0, 0, 5, 'H', 'e', 'l', 'l', 'o'});
    Bytes st = rig.askOne(text);
    CHECK(st.size() == S_LENGTH && st[S_MODE] == kModeText);
    CHECK(std::string(rig.dev.cfg.text) == "Hello");
    rig.run(3000);
    CHECK(rig.drv.lit() > 0);
    CHECK(rig.askOne(M({kSetText, 1, 9, 200, 255, 255, 255, 0, 0, 0, 1, 'a'}))[2] == kBadArguments); // size 9
    CHECK(rig.askOne(M({kSetText, 1, 1, 200, 255, 255, 255, 0, 0, 0, 9, 'a'}))[2] == kBadArguments); // cut short

    // a playlist
    Bytes list = M({kSetPlaylist, 3, SP_FX_CHASE, 0, 2, 150, 100, SP_PAL_AUTO, SP_FX_COMET, 0, 2, 100, 100, SP_PAL_FOREST,
                    SP_FX_BOUNCE, 0, 1, 200, 50, SP_PAL_LAVA});
    st = rig.askOne(list);
    CHECK(st.size() == S_LENGTH && st[S_MODE] == kModePlaylist && st[S_PL_COUNT] == 3);
    rig.run(500);
    Bytes back = rig.askOne(M({kGetPlaylist}));
    CHECK(back.size() == 2 + 3 * 6 && back[1] == 3 && back[2] == SP_FX_CHASE && getU16(&back[3]) == 2 && back[19] == SP_PAL_LAVA);
    rig.askOne(setParam(kShuffle, 1));
    rig.askOne(setParam(kNext, 0));
    rig.run(8000);
    CHECK(rig.drv.lit() > 0);

    // the app can go back to a single preset and the playlist stays stored
    st = rig.askOne(setParam(kEffect, SP_FX_RAINBOW));
    CHECK(st[S_MODE] == kModeEffect && st[S_PL_COUNT] == 3);
    st = rig.askOne(setParam(kMode, kModePlaylist));
    CHECK(st[S_MODE] == kModePlaylist);
    st = rig.askOne(setParam(kMode, kModeText));
    CHECK(st[S_MODE] == kModeText);

    // bad playlists
    CHECK(rig.askOne(M({kSetPlaylist, 9}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPlaylist, 1, 250, 0, 5, 1, 1, 255}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPlaylist, 1, SP_FX_SOLID, 0, 0, 1, 1, 255}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetPlaylist, 2, SP_FX_SOLID, 0, 5, 1, 1, 255}))[2] == kBadArguments);

    // an empty playlist falls back to the single preset
    st = rig.askOne(M({kSetPlaylist, 0}));
    rig.run(200);
    CHECK(st[S_PL_COUNT] == 0);
}

static bool roomForGrid = true;

// There is no fixed number of LEDs: anything the 16 bit pixel index can address and the memory can hold is accepted
static void testLargeGrids()
{
    Rig rig;
    CHECK(rig.connect());

    // one column of 2000 leds, then 300 x 10
    Bytes st = rig.askOne(M({kSetGrid, 0, 1, 0x07, 0xD0, 0}));
    CHECK(st.size() == S_LENGTH && getU16(&st[S_W]) == 1 && getU16(&st[S_H]) == 2000);
    rig.ask(M({kPixels, 1, 0x07, 0xCF, 0, 1, 255, 0, 0}));
    CHECK(rig.screen.getPixel(0, 1999) == SP_RED && (rig.drv.at(1999) & 0xFFFF) == 0 && rig.drv.at(1999) != 0);
    st = rig.askOne(M({kSetGrid, 0x01, 0x2C, 0, 10, 0}));
    CHECK(st.size() == S_LENGTH && getU16(&st[S_W]) == 300 && getU16(&st[S_H]) == 10);
    rig.run(500);

    // the settings of a large grid survive a restart
    uint8_t saved[512];
    size_t n = rig.dev.cfg.save(saved, sizeof(saved));
    Config again;
    again.defaults(1, 1, 0, 5);
    CHECK(n > 0 && again.load(saved, n) && again.cols == 300 && again.rows == 10);

    // what the protocol cannot address
    CHECK(rig.askOne(M({kSetGrid, 0, 255, 1, 1, 0})).size() == S_LENGTH);             // 65535 leds
    CHECK(rig.askOne(M({kSetGrid, 1, 0, 1, 0, 0}))[2] == kBadArguments);              // 65536 leds
    CHECK(rig.askOne(M({kSetGrid, 0, 1, 0x80, 0, 0}))[2] == kBadArguments);           // a side over 32767

    // a grid the memory cannot hold is refused and the old one stays
    rig.askOne(M({kSetGrid, 0, 8, 0, 4, 0}));
    rig.dev.platform.hasRoom = [](uint32_t, uint32_t) { return roomForGrid; };
    roomForGrid = false;
    CHECK(rig.askOne(M({kSetGrid, 0, 1, 0x07, 0xD0, 4}))[2] == kTooBig);
    CHECK(rig.dev.cfg.cols == 8 && rig.dev.cfg.rows == 4 && rig.dev.cfg.layout == 0);
    CHECK(rig.screen.width() == 8 && rig.screen.height() == 4 && rig.drv.px.size() == 8 * 4 * 4);
    rig.run(500);
    roomForGrid = true;
    CHECK(rig.askOne(M({kSetGrid, 0, 1, 0x07, 0xD0, 4})).size() == S_LENGTH);
}

static void testSettings()
{
    Rig rig;
    CHECK(rig.connect());

    // grid
    Bytes st = rig.askOne(M({kSetGrid, 0, 8, 0, 4, SP_TOP_LEFT | SP_COL_MAJOR | SP_PROGRESSIVE}));
    CHECK(st.size() == S_LENGTH && getU16(&st[S_W]) == 8 && getU16(&st[S_H]) == 4);
    CHECK(rig.screen.indexOf(1, 1) == 5);
    rig.run(500);
    CHECK(rig.askOne(M({kSetGrid, 0, 0, 0, 4, 0}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetGrid, 4, 0, 4, 0, 0}))[2] == kBadArguments); // 1024 x 1024 leds
    CHECK(rig.askOne(M({kSetGrid, 0, 8}))[2] == kBadArguments);

    // leds (a pin outside the usable ones is refused)
    CHECK(rig.askOne(M({kSetLeds, 5, 0, 0}))[2] == kBadArguments); // no ledType hook in this test, still validated
    CHECK(rig.askOne(M({kSetLeds, 7, 0, 0}))[2] == kBadArguments);
    CHECK(rig.askOne(M({kSetLeds, 5, 6, 0}))[2] == kBadArguments);

    // name
    Bytes name = M({kSetName, 6, 'S', 'i', 'g', 'n', 'a', 'l'});
    CHECK(!rig.askOne(name).empty() && std::string(rig.dev.cfg.name) == "Signal");
    CHECK(rig.askOne(M({kSetName, 0}))[2] == kBadArguments);

    // settings are saved a moment after the last change, or at once on request
    rig.run(2000);
    CHECK(!rig.dev.wantsSave(rig.now));
    rig.run(2500);
    CHECK(rig.dev.wantsSave(rig.now) && !rig.dev.wantsSave(rig.now));
    rig.askOne(setParam(kSpeed, 5));
    CHECK(!rig.dev.wantsSave(rig.now));
    rig.ask(M({kSave}));
    CHECK(rig.dev.wantsSave(rig.now));

    // the saved record loads back identically, and damage is detected
    uint8_t blob[kConfigSize];
    size_t n = rig.dev.cfg.save(blob, sizeof(blob));
    CHECK(n > 100);
    Config loaded;
    CHECK(loaded.load(blob, n));
    CHECK(loaded.cols == 8 && loaded.rows == 4 && loaded.speed == 5 && std::string(loaded.name) == "Signal");
    uint8_t blob2[kConfigSize];
    CHECK(loaded.save(blob2, sizeof(blob2)) == n && memcmp(blob, blob2, n) == 0);
    CHECK(!loaded.load(blob, n - 1));
    blob[0] = 9;
    CHECK(!loaded.load(blob, n));
    Config c2;
    c2.defaults(4, 4, 0, 5);
    c2.cols = 0;
    n = c2.save(blob, sizeof(blob));
    CHECK(!loaded.load(blob, n));
    c2.cols = 4;
    c2.mode = kModeStream;
    n = c2.save(blob, sizeof(blob));
    CHECK(!loaded.load(blob, n));

    // actions that the sketch carries out after the answer
    CHECK(rig.dev.takeAction() == kNoAction);
    rig.ask(M({kReboot}));
    CHECK(rig.dev.takeAction() == kDoReboot);
    rig.ask(M({kFactoryReset}));
    CHECK(rig.dev.takeAction() == kDoFactoryReset);
    Bytes key = M({kSetKey, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16});
    CHECK(!rig.askOne(key).empty());
    CHECK(rig.dev.takeAction() == kDoSetKey && rig.dev.newKey()[15] == 16);
    CHECK(rig.askOne(M({kSetKey, 1, 2, 3}))[2] == kBadArguments);
    CHECK(rig.dev.takeAction() == kNoAction);
    Bytes wifi = M({kSetWifi, 4, 'h', 'o', 'm', 'e', 8, 'p', 'a', 's', 's', 'w', 'o', 'r', 'd'});
    CHECK(!rig.askOne(wifi).empty());
    CHECK(rig.dev.takeAction() == kDoSetWifi && std::string(rig.dev.newSsid()) == "home" && std::string(rig.dev.newPassword()) == "password");
    CHECK(rig.askOne(M({kSetWifi, 4, 'h', 'o', 'm', 'e', 3, 'a', 'b', 'c'}))[2] == kBadArguments); // password too short
    CHECK(rig.askOne(M({kSetWifi, 0, 0}))[2] == kBadArguments);
    CHECK(!rig.askOne(M({kSetWifi, 4, 'o', 'p', 'e', 'n', 0})).empty()); // an open network has no password
    CHECK(rig.dev.takeAction() == kDoSetWifi);
}

static void testTcp()
{
    Rig rig;
    rig.client = Client(kMaster);
    // handshake over TCP connection 1, with the bytes arriving in odd pieces
    Bytes hello = rig.client.hello();
    Bytes framed = {0, (uint8_t)hello.size()};
    framed.insert(framed.end(), hello.begin(), hello.end());
    rig.net.sent.clear();
    rig.server.onTcp(1, framed.data(), 1, rig.now);
    rig.server.onTcp(1, framed.data() + 1, 4, rig.now);
    CHECK(rig.net.sent.empty());
    rig.server.onTcp(1, framed.data() + 5, framed.size() - 5, rig.now);
    CHECK(rig.net.sent.size() == 1 && rig.net.sent[0].tcp && rig.net.sent[0].conn == 1);
    const Bytes &ch = rig.net.sent[0].data;
    CHECK(ch.size() == 16 && getU16(ch.data()) == 14);
    CHECK(rig.client.accept(Bytes(ch.begin() + 2, ch.end())));

    // two messages in one chunk are both answered
    Bytes p1 = rig.client.seal(M({kPing, 1, 1, 1, 1})), p2 = rig.client.seal(M({kGetState}));
    Bytes both = {(uint8_t)(p1.size() >> 8), (uint8_t)p1.size()};
    both.insert(both.end(), p1.begin(), p1.end());
    both.push_back((uint8_t)(p2.size() >> 8));
    both.push_back((uint8_t)p2.size());
    both.insert(both.end(), p2.begin(), p2.end());
    rig.net.sent.clear();
    rig.server.onTcp(1, both.data(), both.size(), rig.now);
    CHECK(rig.net.sent.size() == 2);
    Bytes m;
    CHECK(rig.net.sent[1].tcp && rig.client.open(Bytes(rig.net.sent[0].data.begin() + 2, rig.net.sent[0].data.end()), m) && m[0] == kPong);
    CHECK(rig.client.open(Bytes(rig.net.sent[1].data.begin() + 2, rig.net.sent[1].data.end()), m) && m[0] == kState);

    // a change made over TCP is pushed to every TCP client, a change from elsewhere too
    rig.net.sent.clear();
    rig.dev.cfg.brightness = 5;
    Bytes sp = rig.client.seal(setParam(kSpeed, 10));
    Bytes f = {(uint8_t)(sp.size() >> 8), (uint8_t)sp.size()};
    f.insert(f.end(), sp.begin(), sp.end());
    rig.server.onTcp(1, f.data(), f.size(), rig.now);
    rig.server.loop(rig.now + 10);
    int states = 0;
    for (auto &o : rig.net.sent)
        if (o.tcp && rig.client.open(Bytes(o.data.begin() + 2, o.data.end()), m) && m[0] == kState)
            states++;
    CHECK(states == 2); // the answer and the push

    // an impossible length closes the connection, and so does an endless packet
    rig.net.closed = -1;
    uint8_t junk[2] = {0xFF, 0xFF};
    rig.server.onTcp(0, junk, 2, rig.now);
    CHECK(rig.net.closed == 0);
    rig.net.closed = -1;
    uint8_t zero[2] = {0, 0};
    rig.server.onTcp(0, zero, 2, rig.now);
    CHECK(rig.net.closed == 0);

    // closing the connection forgets its session
    rig.server.tcpClosed(1);
    rig.net.sent.clear();
    Bytes late = rig.client.seal(M({kPing, 1, 1, 1, 1}));
    Bytes lf = {(uint8_t)(late.size() >> 8), (uint8_t)late.size()};
    lf.insert(lf.end(), late.begin(), late.end());
    rig.server.onTcp(1, lf.data(), lf.size(), rig.now);
    CHECK(rig.net.sent.empty());
    rig.server.onTcp(7, lf.data(), lf.size(), rig.now); // no such connection
    CHECK(rig.net.sent.empty());
}

static void testTextImage()
{
    Rig rig;
    CHECK(rig.connect());
    // 3 columns of 10 rows, two bytes each: a full column, an empty one and only the lowest pixel
    const Bytes good = {kSetTextImage, 1, 2, 255, 1, 2, 3, 0, 0, 0, 2, 'H', 'i', 1, 10, 0, 3, 0xFF, 0x03, 0, 0, 0, 0x02};
    Bytes st = rig.askOne(good);
    CHECK(st.size() == S_LENGTH && st[S_MODE] == kModeText);
    CHECK(std::string(rig.dev.cfg.text) == "Hi" && rig.dev.cfg.textSize == 2);

    // it enters on the right, 3 pixels above the middle of the 16 rows
    const SPColor c = SmartPixel::Color(1, 2, 3);
    bool whole = false;
    for (int i = 0; i < 100 && !whole; i++)
    {
        rig.run(10);
        if (rig.screen.getPixel(13, 3) != c)
            continue;
        whole = true;
        for (int16_t y = 0; y < 16; y++)
        {
            CHECK(rig.screen.getPixel(13, y) == (y >= 3 && y < 13 ? c : 0));
            CHECK(rig.screen.getPixel(14, y) == 0);
            CHECK(rig.screen.getPixel(15, y) == (y == 12 ? c : 0));
        }
    }
    CHECK(whole);
    rig.run(3000); // leaves on the left and starts again

    // twice as big, then larger than the panel
    Bytes m = good;
    m[13] = 2;
    CHECK(rig.askOne(m).size() == S_LENGTH);
    rig.run(1500);
    m[13] = 16;
    CHECK(rig.askOne(m).size() == S_LENGTH);
    rig.run(3000);

    // bad ones: scale, height, no width, a byte too few and one too many
    m = good, m[13] = 0;
    CHECK(rig.askOne(m)[2] == kBadArguments);
    m = good, m[14] = 65;
    CHECK(rig.askOne(m)[2] == kBadArguments);
    m = good, m[16] = 0;
    CHECK(rig.askOne(m)[2] == kBadArguments);
    m = good, m.pop_back();
    CHECK(rig.askOne(m)[2] == kBadArguments);
    m = good, m.push_back(0);
    CHECK(rig.askOne(m)[2] == kBadArguments);
    rig.run(500);

    // the largest one fits a packet together with the longest text
    m = {kSetTextImage, 0, 4, 255, 9, 9, 9, 0, 0, 0, kTextSize - 1};
    m.insert(m.end(), kTextSize - 1, 'x');
    for (uint8_t v : {1, 16, kMaxTextImage / 2 >> 8, kMaxTextImage / 2 & 255})
        m.push_back(v);
    m.insert(m.end(), kMaxTextImage, 0xFF);
    CHECK(m.size() <= kMaxMessage);
    CHECK(rig.askOne(m).size() == S_LENGTH);
    rig.run(500);

    // it comes back after an effect, and plain text replaces it
    rig.askOne(setParam(kMode, kModeEffect));
    rig.run(100);
    CHECK(rig.askOne(setParam(kMode, kModeText))[S_MODE] == kModeText);
    rig.run(100);
    CHECK(rig.askOne(M({kSetText, 1, 1, 200, 255, 255, 255, 0, 0, 0, 1, 'a'})).size() == S_LENGTH);
    rig.run(100);
}

// Changes have to show in what is playing, not only the next time something starts
static void testLiveChanges()
{
    Rig rig;
    CHECK(rig.connect());
    auto allAre = [&](SPColor c) {
        for (int16_t y = 0; y < (int16_t)rig.screen.height(); y++)
            for (int16_t x = 0; x < (int16_t)rig.screen.width(); x++)
                if (rig.screen.getPixel(x, y) != c)
                    return false;
        return true;
    };
    rig.askOne(setParam(kGamma, 0));
    rig.askOne(M({kSet, kTransition, 0, 0}));
    CHECK(rig.dev.cfg.order == kOrderRgb); // what a fresh board starts with
    // two solid items of 60 seconds
    Bytes list = {kSetPlaylist, 2, SP_FX_SOLID, 0, 60, 128, 128, SP_PAL_AUTO, SP_FX_SOLID, 0, 60, 128, 128, SP_PAL_AUTO};
    CHECK(rig.askOne(list)[S_MODE] == kModePlaylist);
    rig.run(200);
    rig.askOne(M({kSetColors, 1, 10, 20, 30}));
    rig.run(200);
    CHECK(allAre(SmartPixel::Color(10, 20, 30)));

    // the second item goes on after a change of the grid, the wiring or the rotation, and fills the new grid
    rig.askOne(setParam(kNext, 0));
    rig.run(200);
    CHECK(rig.askOne(M({kGetState}))[S_PL_INDEX] == 1);
    rig.askOne(M({kSetGrid, 0, 1, 0, 50, 0}));
    rig.run(200);
    CHECK(rig.askOne(M({kGetState}))[S_PL_INDEX] == 1);
    CHECK(rig.screen.width() == 1 && rig.screen.height() == 50 && allAre(SmartPixel::Color(10, 20, 30)));
    rig.askOne(M({kSetGrid, 0, 8, 0, 8, SP_ZIGZAG}));
    rig.askOne(setParam(kRotation, 1));
    rig.run(200);
    CHECK(rig.askOne(M({kGetState}))[S_PL_INDEX] == 1);
    CHECK(rig.screen.width() == 8 && allAre(SmartPixel::Color(10, 20, 30)));

    // text keeps its place when only its look changes, and starts over with other words
    const Bytes text = {kSetText, 1, 1, 255, 9, 9, 9, 0, 0, 0, 4, 'I', 'I', 'I', 'I'};
    rig.askOne(text);
    rig.run(150);
    auto lit = [&](SPColor c) {
        int n = 0;
        for (int16_t y = 0; y < 8; y++)
            for (int16_t x = 0; x < 8; x++)
                n += rig.screen.getPixel(x, y) == c;
        return n;
    };
    CHECK(lit(SmartPixel::Color(9, 9, 9)) > 7);
    Bytes other = text;
    other[4] = 77;
    rig.askOne(other);
    rig.run(20);
    CHECK(lit(SmartPixel::Color(77, 9, 9)) > 7);
    rig.askOne(M({kSetGrid, 0, 8, 0, 9, 0}));
    rig.run(20);
    CHECK(lit(SmartPixel::Color(77, 9, 9)) > 7);
    other[11] = 'l';
    rig.askOne(other);
    rig.run(20);
    CHECK(lit(SmartPixel::Color(77, 9, 9)) == 0);
}

static void testFuzz()
{
    Rig rig;
    CHECK(rig.connect());
    uint32_t seed = 99;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };

    // random messages inside a valid session, as a hostile but authenticated client could send
    const uint8_t types[] = {kPing, kGetInfo, kGetState, kGetEffects, kGetPalettes, kGetPlaylist, kSet, kSetColors, kSetBackground,
                             kSetText, kSetTextImage, kSetPlaylist, kSave, kSetName, kSetWifi, kSetKey, kSetGrid, kSetLeds, kPixels, kFill,
                             kStreamEnd, 0, 0x7F, 0xFF};
    for (int i = 0; i < 20000; i++)
    {
        Bytes m;
        m.push_back(types[rnd() % sizeof(types)]);
        size_t len = rnd() % 40;
        for (size_t j = 0; j < len; j++)
            m.push_back((uint8_t)(rnd() % 4 == 0 ? rnd() : rnd() % 8));
        rig.ask(m);
        rig.dev.takeAction();
        if (i % 50 == 0)
            rig.run(30);
        if (i % 1000 == 0)
            rig.askOne(M({kSetGrid, 0, 16, 0, 16, 0})), rig.askOne(setParam(kPower, 1));
    }
    CHECK(true);

    // random datagrams and random framing never get an answer or a crash
    rig.net.sent.clear();
    for (int i = 0; i < 20000; i++)
    {
        Bytes junk(rnd() % 120);
        for (auto &b : junk)
            b = (uint8_t)rnd();
        if (!junk.empty() && i % 3 == 0)
            junk[0] = kMagic;
        if (junk.size() > 1 && i % 5 == 0)
            junk[1] = (uint8_t)(rnd() % 8);
        rig.server.onUdp(junk.data(), junk.size(), 3, 3, rig.now);
        rig.server.onTcp((int)(rnd() % 3), junk.data(), junk.size(), rig.now);
    }
    int unauthenticatedAnswers = 0;
    for (auto &o : rig.net.sent)
        unauthenticatedAnswers += !(o.data.size() >= 2 && (o.data[1] == kChallenge || o.data[1] == kAnnounce));
    CHECK(unauthenticatedAnswers == 0);
}

int main()
{
    testVectors();
    testWire();
    testCurve25519();
    testPairing();
    testInfoAndLists();
    testControls();
    testStreaming();
    testDimColors();
    testStreamAfterFade();
    testUserPalettes();
    testModes();
    testSettings();
    testLargeGrids();
    testTcp();
    testTextImage();
    testLiveChanges();
    testFuzz();
    printf("%d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}

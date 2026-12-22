#ifndef SPCURVE25519_H
#define SPCURVE25519_H

// X25519 (RFC 7748) for boards whose core has no BearSSL, the ESP32 for one. This is the compact TweetNaCl scalar
// multiplication (public domain, by Bernstein, Janssen, Lange, Schwabe and others). It is not the fastest version, a
// multiplication takes a few milliseconds on an ESP32, which only matters once per pairing. Nothing here touches the
// hardware, so the tests also run it on a PC and compare it with BearSSL.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace spx
{
namespace curve25519
{
typedef int64_t Gf[16];

static const Gf k121665 = {0xDB41, 1};

inline void carry(Gf o)
{
    for (int i = 0; i < 16; i++)
    {
        o[i] += (int64_t)1 << 16;
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c * ((int64_t)1 << 16);
    }
}

inline void select(Gf p, Gf q, int64_t b)
{
    int64_t c = ~(b - 1);
    for (int i = 0; i < 16; i++)
    {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}

inline void pack(uint8_t *o, const Gf n)
{
    Gf m, t;
    for (int i = 0; i < 16; i++)
        t[i] = n[i];
    carry(t);
    carry(t);
    carry(t);
    for (int j = 0; j < 2; j++)
    {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; i++)
        {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int64_t b = (m[15] >> 16) & 1;
        m[14] &= 0xffff;
        select(t, m, 1 - b);
    }
    for (int i = 0; i < 16; i++)
    {
        o[2 * i] = (uint8_t)(t[i] & 0xff);
        o[2 * i + 1] = (uint8_t)(t[i] >> 8);
    }
}

inline void unpack(Gf o, const uint8_t *n)
{
    for (int i = 0; i < 16; i++)
        o[i] = n[2 * i] + ((int64_t)n[2 * i + 1] << 8);
    o[15] &= 0x7fff;
}

inline void add(Gf o, const Gf a, const Gf b)
{
    for (int i = 0; i < 16; i++)
        o[i] = a[i] + b[i];
}

inline void sub(Gf o, const Gf a, const Gf b)
{
    for (int i = 0; i < 16; i++)
        o[i] = a[i] - b[i];
}

inline void mul(Gf o, const Gf a, const Gf b)
{
    int64_t t[31];
    for (int i = 0; i < 31; i++)
        t[i] = 0;
    for (int i = 0; i < 16; i++)
        for (int j = 0; j < 16; j++)
            t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; i++)
        t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; i++)
        o[i] = t[i];
    carry(o);
    carry(o);
}

inline void square(Gf o, const Gf a)
{
    mul(o, a, a);
}

inline void invert(Gf o, const Gf in)
{
    Gf c;
    for (int a = 0; a < 16; a++)
        c[a] = in[a];
    for (int a = 253; a >= 0; a--)
    {
        square(c, c);
        if (a != 2 && a != 4)
            mul(c, c, in);
    }
    for (int a = 0; a < 16; a++)
        o[a] = c[a];
}

/**
 * @brief q = n * p on Curve25519. All three are 32 bytes, little endian, n is clamped here.
 */
inline void scalarMult(uint8_t *q, const uint8_t *n, const uint8_t *p)
{
    uint8_t z[32];
    int64_t x[80];
    Gf a, b, c, d, e, f;
    for (int i = 0; i < 31; i++)
        z[i] = n[i];
    z[31] = (uint8_t)((n[31] & 127) | 64);
    z[0] &= 248;
    unpack(x, p);
    for (int i = 0; i < 16; i++)
    {
        b[i] = x[i];
        d[i] = a[i] = c[i] = 0;
    }
    a[0] = d[0] = 1;
    for (int i = 254; i >= 0; --i)
    {
        int64_t r = (z[i >> 3] >> (i & 7)) & 1;
        select(a, b, r);
        select(c, d, r);
        add(e, a, c);
        sub(a, a, c);
        add(c, b, d);
        sub(b, b, d);
        square(d, e);
        square(f, a);
        mul(a, c, a);
        mul(c, b, e);
        add(e, a, c);
        sub(a, a, c);
        square(b, a);
        sub(c, d, f);
        mul(a, c, k121665);
        add(a, a, d);
        mul(c, c, a);
        mul(a, d, f);
        mul(d, b, x);
        square(b, e);
        select(a, b, r);
        select(c, d, r);
    }
    for (int i = 0; i < 16; i++)
    {
        x[i + 16] = a[i];
        x[i + 32] = c[i];
        x[i + 48] = b[i];
        x[i + 64] = d[i];
    }
    invert(x + 32, x + 32);
    mul(x + 16, x + 16, x + 32);
    pack(q, x + 16);
}

}
}

#endif

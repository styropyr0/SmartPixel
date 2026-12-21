// Test only: wraps calloc/free so buffer overruns in SmartPixelEffects.cpp are caught.
// Build it in with: g++ ... -include test/heap_guard.h src/SmartPixelEffects.cpp ...
#ifndef SP_HEAP_GUARD_H
#define SP_HEAP_GUARD_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const size_t kGuard = 32;

static inline void *spGuardCalloc(size_t n, size_t sz)
{
    size_t bytes = n * sz;
    unsigned char *p = (unsigned char *)malloc(bytes + 2 * kGuard + sizeof(size_t));
    memcpy(p, &bytes, sizeof(size_t));
    memset(p + sizeof(size_t), 0xAB, kGuard);
    memset(p + sizeof(size_t) + kGuard, 0, bytes);
    memset(p + sizeof(size_t) + kGuard + bytes, 0xCD, kGuard);
    return p + sizeof(size_t) + kGuard;
}

static inline void spGuardFree(void *q)
{
    if (!q)
        return;
    unsigned char *p = (unsigned char *)q - kGuard - sizeof(size_t);
    size_t bytes;
    memcpy(&bytes, p, sizeof(size_t));
    for (size_t i = 0; i < kGuard; i++)
    {
        if (p[sizeof(size_t) + i] != 0xAB || p[sizeof(size_t) + kGuard + bytes + i] != 0xCD)
        {
            printf("HEAP GUARD: buffer of %u bytes was overrun\n", (unsigned)bytes);
            exit(3);
        }
    }
    free(p);
}

#define calloc spGuardCalloc
#define free spGuardFree
#endif

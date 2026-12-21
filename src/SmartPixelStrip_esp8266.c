// This is a mash-up of the Due show() code + insights from Michael Miller's
// ESP8266 work for the NeoPixelBus library: github.com/Makuna/NeoPixelBus
// Needs to be a separate .c file to enforce ICACHE_RAM_ATTR execution.

#if defined(ESP8266)

#include <Arduino.h>
#include <eagle_soc.h>

static uint32_t _getCycleCount(void) __attribute__((always_inline));
static inline uint32_t _getCycleCount(void)
{
  uint32_t ccount;
  __asm__ __volatile__("rsr %0,ccount" : "=a"(ccount));
  return ccount;
}

IRAM_ATTR void smartPixelEspShow(
    uint16_t pin, uint8_t *pixels, uint32_t numBytes, __attribute__((unused)) boolean is800KHz)
{
#define CYCLES_800_T0H (F_CPU / 2500001)
#define CYCLES_800_T1H (F_CPU / 1250001)
#define CYCLES_800 (F_CPU / 800001)
#define CYCLES_400_T0H (F_CPU / 2000000)
#define CYCLES_400_T1H (F_CPU / 833333)
#define CYCLES_400 (F_CPU / 400000)

  uint8_t *p, *end, pix, mask;
  uint32_t t, time0, time1, period, c, startTime;
  uint32_t pinMask;
  pinMask = _BV(pin);
  p = pixels;
  end = p + numBytes;
  pix = *p++;
  mask = 0x80;
  startTime = 0;

#ifdef NEO_KHZ400
  if (is800KHz)
  {
#endif
    time0 = CYCLES_800_T0H;
    time1 = CYCLES_800_T1H;
    period = CYCLES_800;
#ifdef NEO_KHZ400
  }
  else
  {
    time0 = CYCLES_400_T0H;
    time1 = CYCLES_400_T1H;
    period = CYCLES_400;
  }
#endif

  for (t = time0;; t = time0)
  {
    if (pix & mask)
      t = time1;
    while (((c = _getCycleCount()) - startTime) < period)
      ;
    GPIO_REG_WRITE(GPIO_OUT_W1TS_ADDRESS, pinMask);
    startTime = c;
    while (((c = _getCycleCount()) - startTime) < t)
      ;
    GPIO_REG_WRITE(GPIO_OUT_W1TC_ADDRESS, pinMask);
    if (!(mask >>= 1))
    {
      if (p >= end)
        break;
      pix = *p++;
      mask = 0x80;
    }
  }
  while ((_getCycleCount() - startTime) < period)
    ;
}

#endif

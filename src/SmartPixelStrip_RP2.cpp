#if defined(ARDUINO_ARCH_RP2040)

#include "SmartPixelStrip.h"

bool SmartPixelStrip::rp2040claimPIO(void)
{
  pio = NULL;

  if (!pio_claim_free_sm_and_add_program_for_gpio_range(&ws2812_program, &pio, &pio_sm, &pio_program_offset, pin, 1, true))
  {
    pio = NULL;
    pio_sm = -1;
    pio_program_offset = 0;
    return false;
  }

  if (is800KHz)
  {
    ws2812_program_init(pio, pio_sm, pio_program_offset, pin, 800000, 8);
  }
  else
  {
    ws2812_program_init(pio, pio_sm, pio_program_offset, pin, 400000, 8);
  }

  return true;
}

void SmartPixelStrip::rp2040releasePIO(void)
{
  if (pio == NULL)
    return;

  pio_remove_program_and_unclaim_sm(&ws2812_program, pio, pio_sm, pio_program_offset);
}

void SmartPixelStrip::rp2040Show(uint8_t *pixels, uint32_t numBytes)
{
  if (!pio || (pio_sm < 0))
  {
    return;
  }

  while (numBytes--)
    pio_sm_put_blocking(pio, pio_sm, ((uint32_t)*pixels++) << 24);
}
#endif

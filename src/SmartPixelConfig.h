#ifndef SMARTPIXEL_CONFIG_H
#define SMARTPIXEL_CONFIG_H

#ifdef __cplusplus

// Lets the same code build on Arduino and on a PC
#if defined(ARDUINO)
#include <Arduino.h>
#else
#include <stdint.h>
#ifndef PROGMEM
#define PROGMEM
#endif
#ifndef pgm_read_byte
#define pgm_read_byte(addr) (*(const uint8_t *)(addr))
#define pgm_read_word(addr) (*(const uint16_t *)(addr))
#endif
#ifndef pgm_read_ptr
#define pgm_read_ptr(addr) (*(void *const *)(addr))
#endif
#endif

// Lets the Wi-Fi and watchdog tasks of ESP boards run between rows of a big frame. Nothing on other boards.
#if defined(ARDUINO) && (defined(ESP8266) || defined(ESP32))
#define SP_YIELD() yield()
#else
#define SP_YIELD() ((void)0)
#endif

// Names live in flash on AVR (an Uno has only 2 KB of RAM). Serial.print() and String accept this type directly,
// elsewhere it is a plain const char *.
#if defined(ARDUINO) && defined(__AVR__)
typedef const __FlashStringHelper *SPName;
#define SP_NAME(p) (reinterpret_cast<SPName>(p))
#else
typedef const char *SPName;
#define SP_NAME(p) (p)
#endif

// Draw straight into the driver's own pixel memory instead of keeping a second copy of the frame.
// A 16x16 panel then needs 768 bytes instead of 1536, which is the difference on a board with 2 KB of RAM.
// Default on for AVR (Uno, Nano, Mega). With it on, brightness, gamma and fade are applied while drawing instead of
// when show() is called, getPixel() returns the dimmed value and setMaxMilliamps() has no effect.
#ifndef SP_SHARED_BUFFER
#if defined(__AVR__)
#define SP_SHARED_BUFFER 1
#else
#define SP_SHARED_BUFFER 0
#endif
#endif

#endif
#endif

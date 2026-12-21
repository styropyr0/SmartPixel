#ifndef SMARTPIXEL_EFFECTS_CONFIG_H
#define SMARTPIXEL_EFFECTS_CONFIG_H

// Which animation presets are compiled in. A preset that is switched off costs no flash at all.
//
// SP_FX_SET picks the starting point:
//   0 = every preset              (default everywhere except AVR)
//   1 = a small set of the cheap ones (default on AVR, an Arduino Uno / Nano has 32 KB of flash)
//   2 = nothing, then switch on only what you want
// Change it here, or define it in your build flags. Then turn single presets on or off, for example
//   #define SP_FX_ON_PLASMA 1
//   #define SP_FX_ON_FIRE 0
// A define in the sketch itself is not seen by the library, put these lines here or in build flags.

#ifndef SP_FX_SET
#if defined(__AVR__)
#define SP_FX_SET 1
#else
#define SP_FX_SET 0
#endif
#endif

// value for presets that belong to the small set / presets that do not
#if SP_FX_SET == 0
#define SP_FX_IN_SMALL 1
#define SP_FX_NOT_SMALL 1
#elif SP_FX_SET == 1
#define SP_FX_IN_SMALL 1
#define SP_FX_NOT_SMALL 0
#else
#define SP_FX_IN_SMALL 0
#define SP_FX_NOT_SMALL 0
#endif

#ifndef SP_FX_ON_SOLID
#define SP_FX_ON_SOLID SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_BLINK
#define SP_FX_ON_BLINK SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_BREATHE
#define SP_FX_ON_BREATHE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_STROBE
#define SP_FX_ON_STROBE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_HEARTBEAT
#define SP_FX_ON_HEARTBEAT SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_COLOR_CYCLE
#define SP_FX_ON_COLOR_CYCLE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_WIPE
#define SP_FX_ON_WIPE SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_RAINBOW
#define SP_FX_ON_RAINBOW SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_FLOW
#define SP_FX_ON_FLOW SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_GLITTER
#define SP_FX_ON_GLITTER SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_THEATER
#define SP_FX_ON_THEATER SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_THEATER_RAINBOW
#define SP_FX_ON_THEATER_RAINBOW SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_CHASE
#define SP_FX_ON_CHASE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_COMET
#define SP_FX_ON_COMET SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_SCANNER
#define SP_FX_ON_SCANNER SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_DUAL_SCANNER
#define SP_FX_ON_DUAL_SCANNER SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_RUNNING
#define SP_FX_ON_RUNNING SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_BOUNCE
#define SP_FX_ON_BOUNCE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_ELASTIC
#define SP_FX_ON_ELASTIC SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_BACK
#define SP_FX_ON_BACK SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_EASED
#define SP_FX_ON_EASED SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_BALLS
#define SP_FX_ON_BALLS SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_BALLS_2D
#define SP_FX_ON_BALLS_2D SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_EQUALIZER
#define SP_FX_ON_EQUALIZER SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_TWINKLE
#define SP_FX_ON_TWINKLE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_SPARKLE
#define SP_FX_ON_SPARKLE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_CONFETTI
#define SP_FX_ON_CONFETTI SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_SHIMMER
#define SP_FX_ON_SHIMMER SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_METEOR
#define SP_FX_ON_METEOR SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_FIREWORKS
#define SP_FX_ON_FIREWORKS SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_LIGHTNING
#define SP_FX_ON_LIGHTNING SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_POLICE
#define SP_FX_ON_POLICE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_CANDLE
#define SP_FX_ON_CANDLE SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_RIPPLE
#define SP_FX_ON_RIPPLE SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_WAVES
#define SP_FX_ON_WAVES SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_PLASMA
#define SP_FX_ON_PLASMA SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_NOISE
#define SP_FX_ON_NOISE SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_LAVA_LAMP
#define SP_FX_ON_LAVA_LAMP SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_RADIAL
#define SP_FX_ON_RADIAL SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_SWIRL
#define SP_FX_ON_SWIRL SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_FIRE
#define SP_FX_ON_FIRE SP_FX_IN_SMALL
#endif
#ifndef SP_FX_ON_MATRIX
#define SP_FX_ON_MATRIX SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_RAIN
#define SP_FX_ON_RAIN SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_SNOW
#define SP_FX_ON_SNOW SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_CHECKERS
#define SP_FX_ON_CHECKERS SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_DNA
#define SP_FX_ON_DNA SP_FX_NOT_SMALL
#endif
#ifndef SP_FX_ON_LIFE
#define SP_FX_ON_LIFE SP_FX_NOT_SMALL
#endif

#endif

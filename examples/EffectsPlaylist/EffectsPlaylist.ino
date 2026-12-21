#include <SmartPixel.h>
#include <SmartPixelEffects.h>
#include <SmartPixelNeoPixel.h>

// Plays a set of presets one after the other, fading through black between them, in random order.
// Each preset is its own object so it can have its own speed, colors and direction.
// (On an Uno / Nano only a few presets are compiled in and each object costs about 100 bytes of RAM, so the list
// is shorter there.)

#define LED_PIN 5
#define COLS 16
#define ROWS 16

SmartPixelNeoPixel driver(COLS * ROWS, LED_PIN);
SmartPixel screen(driver, COLS, ROWS);

SPEffects fire(SP_FX_FIRE);
// faster
SPEffects comet(SP_FX_COMET, 150);
SPEffects bounce(SP_FX_BOUNCE);
// slower
SPEffects rainbow(SP_FX_RAINBOW, 90);
#if !defined(__AVR__)
SPEffects plasma(SP_FX_PLASMA, 90);
// lots of balls
SPEffects balls(SP_FX_BALLS_2D, 150, 200);
SPEffects fireworks(SP_FX_FIREWORKS);
SPEffects matrix(SP_FX_MATRIX);
#endif

SPPlayer player(screen);

void setup()
{
    screen.begin();
    screen.setBrightness(40);
    screen.setGamma(true);
    screen.setMaxMilliamps(1500);

    bounce.setColors(SP_CYAN, SP_MAGENTA);

    player.add(fire, 8000);
    player.add(comet, 8000);
    player.add(bounce, 8000);
    player.add(rainbow, 8000);
#if !defined(__AVR__)
    plasma.setPalette(SP_PAL_SUNSET);
    player.add(plasma, 8000);
    player.add(balls, 8000);
    player.add(fireworks, 10000);
    player.add(matrix, 8000);
#endif

    player.setTransition(600);
    player.setShuffle(true);
}

void loop()
{
    player.update();
}

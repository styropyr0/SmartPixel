#include <SmartPixel.h>
#include <SmartPixelAnimations.h>
#include <SmartPixelNeoPixel.h>

#define LED_PIN 5
#define COLS 16
#define ROWS 16

SmartPixelNeoPixel driver(COLS * ROWS, LED_PIN);
SmartPixel screen(driver, COLS, ROWS);

SPScrollText text("SMART PIXEL", SP_CYAN, 1, 60, false);
SPRainbow rainbow;
SPPlasma plasma;
SPFire fire;
SPMatrixRain rain;
SPBouncingBall ball(2);
SPPlayer player(screen);

void setup()
{
    screen.begin();
    screen.setBrightness(40);
    screen.setGamma(true);
    screen.setMaxMilliamps(1500);

    player.add(text);
    player.add(rainbow, 6000);
    player.add(plasma, 6000);
    player.add(fire, 8000);
    player.add(rain, 6000);
    player.add(ball, 6000);
}

void loop()
{
    player.update();
}

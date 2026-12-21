#include <SmartPixel.h>
#include <SmartPixelNeoPixel.h>

// The usual NeoPixel strip calls (setPixelColor, fill, rainbow, show...) work on the same object,
// and the grid drawing is available on top of it.
#define LED_PIN 5
#define COLS 8
#define ROWS 8

SmartPixelNeoPixel driver(COLS * ROWS, LED_PIN, NEO_GRBW + NEO_KHZ800);
SmartPixel strip(driver, COLS, ROWS);

void setup()
{
    strip.begin();
    strip.setBrightness(50);

    strip.rainbow();
    strip.show();
    delay(1000);

    strip.fill(SmartPixel::Color(0, 0, 0, 255), 0, 32);
    strip.setPixelColor(63, 255, 0, 0, 0);
    strip.show();
}

void loop()
{
}

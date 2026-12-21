#include <SmartPixel.h>
#include <SmartPixelNeoPixel.h>

// Linear chase for testing a strip or a panel's wiring.
// A bright head runs along the LED chain (LED 0 -> last LED) with a fading tail.
// Each lap uses a new color: red, green, blue, white. If the colors come out
// in the wrong order, change NEO_GRB to NEO_RGB / NEO_BRG / ... in the driver
// line below (use NEO_GRBW for RGBW strips).

#define LED_PIN 5
// total LEDs in the chain
#define LED_COUNT 64
// tail length in LEDs
#define TAIL 8
// time between steps
#define STEP_MS 40

// A plain strip, one row. The chase follows the chain so the layout does not matter.
SmartPixelNeoPixel driver(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
SmartPixel strip(driver, LED_COUNT, 1);

const SPColor laps[] = {SP_RED, SP_GREEN, SP_BLUE, SP_WHITE};
const uint8_t lapCount = sizeof(laps) / sizeof(laps[0]);

uint16_t head = 0;
uint8_t lap = 0;
unsigned long lastStep = 0;

void setup()
{
    strip.begin();
    strip.setBrightness(40);
    strip.clear();
    strip.show();
}

void loop()
{
    if (millis() - lastStep < STEP_MS)
        return;
    lastStep = millis();

    SPColor c = laps[lap];
    uint8_t r = (c >> 16) & 0xFF;
    uint8_t g = (c >> 8) & 0xFF;
    uint8_t b = c & 0xFF;

    strip.clear();
    for (uint8_t t = 0; t < TAIL; t++)
    {
        int32_t n = (int32_t)head - t;
        if (n < 0)
            break;
        uint16_t level = 255 - (uint16_t)t * 255 / TAIL;
        strip.setPixelColor(n, (uint8_t)(r * level / 255), (uint8_t)(g * level / 255), (uint8_t)(b * level / 255));
    }
    strip.show();

    if (++head >= LED_COUNT + TAIL)
    {
        head = 0;
        lap = (lap + 1) % lapCount;
    }
}

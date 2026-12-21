#include <SmartPixel.h>
#include <SmartPixelNeoPixel.h>

#define LED_PIN 5
#define COLS 16
#define ROWS 16

SmartPixelNeoPixel driver(COLS * ROWS, LED_PIN, NEO_GRB + NEO_KHZ800);
// First LED is top left, the chain runs along the rows and snakes back and forth
SmartPixel screen(driver, COLS, ROWS, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG);

void setup()
{
    screen.begin();
    screen.setBrightness(40);
    screen.setMaxMilliamps(1500);

    screen.clear();
    screen.drawRect(0, 0, 16, 16, SP_BLUE);
    screen.fillCircle(8, 8, 4, SP_ORANGE);
    screen.drawLine(0, 0, 15, 15, SP_GREEN);
    screen.setCursor(2, 5);
    screen.setTextColor(SP_WHITE);
    screen.print("Hi");
    screen.show();
}

void loop()
{
}

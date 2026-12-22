#ifndef SMARTPIXEL_H
#define SMARTPIXEL_H

#ifdef __cplusplus

#include <stdint.h>
#include <stddef.h>
#include "SmartPixelConfig.h"
#include "SmartPixelDriver.h"

// Colors are packed as 0xWWRRGGBB (white is ignored on RGB only LEDs)
typedef uint32_t SPColor;

#define SP_BLACK 0x000000UL
#define SP_WHITE 0xFFFFFFUL
#define SP_RED 0xFF0000UL
#define SP_GREEN 0x00FF00UL
#define SP_BLUE 0x0000FFUL
#define SP_YELLOW 0xFFFF00UL
#define SP_CYAN 0x00FFFFUL
#define SP_MAGENTA 0xFF00FFUL
#define SP_ORANGE 0xFF6000UL

// Wiring layout flags. Pick one from each group and combine them with |
enum SPLayout
{
    SP_TOP_LEFT = 0,
    SP_TOP_RIGHT = 1,
    SP_BOTTOM_LEFT = 2,
    SP_BOTTOM_RIGHT = 3,
    SP_ROW_MAJOR = 0,
    SP_COL_MAJOR = 4,
    SP_PROGRESSIVE = 0,
    SP_ZIGZAG = 8
};

/**
 * @brief Treats a chain of addressable LEDs as a grid of columns x rows.
 *
 * Supports strip style addressing, RGBW, brightness and gamma, and adds grid drawing, text,
 * bitmaps and animations on top.
 * The whole frame is kept in RAM, nothing is sent to the LEDs until show() is called.
 */
class SmartPixel
{
public:
    /**
     * @brief Constructs the grid.
     * @param driver Where the finished frame is sent (see SmartPixelDriver).
     * @param cols Number of LEDs in a row.
     * @param rows Number of rows.
     * @param layout How the chain is wired, for example SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG.
     * @note The default layout is the usual snake wired panel starting at the top left.
     */
    SmartPixel(SmartPixelDriver &driver, uint16_t cols, uint16_t rows, uint8_t layout = SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG);

    /** Frees the frame (unless it belongs to the driver). */
    ~SmartPixel();

    /**
     * @brief Allocates the frame and starts the driver.
     * @return True if everything is ready, false if memory ran out or the driver failed.
     * @note Uses 3 bytes per pixel, or 4 for RGBW LEDs.
     */
    bool begin();

    /**
     * @brief Changes the grid size. The frame is cleared.
     * @return True on success.
     */
    bool updateLength(uint16_t cols, uint16_t rows);

    /**
     * @brief Splits the grid into panels that are chained together.
     * @param tileW Width of one panel.
     * @param tileH Height of one panel.
     * @param tileLayout How the panels are chained. The layout given to the constructor then
     * describes the wiring inside a single panel.
     * @return False if the grid is not an exact multiple of the panel size.
     */
    bool setTiles(uint16_t tileW, uint16_t tileH, uint8_t tileLayout = SP_TOP_LEFT | SP_ROW_MAJOR | SP_PROGRESSIVE);

    /**
     * @brief Changes how the chain is wired, for example SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG.
     * @note The picture in the frame stays as it is, only the position of each pixel on the LEDs changes.
     */
    void setLayout(uint8_t newLayout) { layout = newLayout; }

    /**
     * @brief Rotates the drawing area.
     * @param r 0, 1, 2 or 3 for 0, 90, 180 or 270 degrees.
     * @note With 90 or 270 width() and height() swap places.
     */
    void setRotation(uint8_t r);

    /**
     * @brief Flips the drawing area, useful when a panel is mounted the other way round.
     */
    void setMirror(bool mirrorX, bool mirrorY);

    /** @brief Changes the data pin of the driver. */
    void setPin(int16_t pin) { drv.setPin(pin); }

    /** @brief The data pin of the driver, or -1 if the driver does not have one. */
    int16_t getPin() const { return drv.getPin(); }

    /** @brief Changes the LED type (color order and speed) of the driver. */
    void updateType(uint16_t type) { drv.updateType(type); }

    /** @brief True when the previous frame has been sent and show() can be called again. */
    bool canShow() { return drv.canShow(); }

    /**
     * @brief Sets the overall brightness, 0 to 255.
     * @note Applied when the frame is sent, so the stored colors stay untouched. With a shared
     * buffer (SP_SHARED_BUFFER, the default on AVR) it is applied as colors are drawn, so set it before drawing.
     */
    void setBrightness(uint8_t b) { brightness = b; }

    /** @brief The brightness set with setBrightness(). */
    uint8_t getBrightness() const { return brightness; }

    /**
     * @brief Turns on gamma correction (gamma 2.6) for the output.
     */
    void setGamma(bool on) { gammaOn = on; }

    /**
     * @brief Limits the current drawn by the LEDs.
     * @param ma Budget in milliamps, 0 means no limit.
     * @note Uses 20mA per channel at full value as an estimate and dims the whole frame to fit.
     */
    void setMaxMilliamps(uint16_t ma) { maxMa = ma; }

    /**
     * @brief Master fade, 255 is fully visible and 0 is dark. Works on top of setBrightness() and
     * is meant for fading a whole show in or out (the player uses it for transitions).
     */
    void setFade(uint8_t f) { fadeLevel = f; }

    /** @brief The master fade set with setFade(). */
    uint8_t getFade() const { return fadeLevel; }

    /**
     * @brief Sends the frame to the LEDs.
     */
    void show();

    /** @brief Width of the drawing area in pixels, after rotation. */
    uint16_t width() const { return (rotation & 1) ? rows : cols; }

    /** @brief Height of the drawing area in pixels, after rotation. */
    uint16_t height() const { return (rotation & 1) ? cols : rows; }

    /** @brief Total number of LEDs (columns * rows). */
    uint16_t numPixels() const { return cols * rows; }

    /**
     * @brief Finds the position in the LED chain of a grid coordinate.
     * @return The chain index, or -1 if x,y is outside the grid.
     */
    int32_t indexOf(int16_t x, int16_t y) const;

    /** @brief Sets one LED by its position n along the chain, from red, green and blue values. */
    void setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b);

    /** @brief Sets one LED by its position n along the chain, from red, green, blue and white values. */
    void setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b, uint8_t w);

    /** @brief Sets one LED by its position n along the chain, from a packed 0xWWRRGGBB color. */
    void setPixelColor(uint16_t n, SPColor c);

    /** @brief The color stored for LED n along the chain. */
    SPColor getPixelColor(uint16_t n) const;

    /**
     * @brief Multiplies the stored color of one LED by s / 255, without touching brightness or gamma.
     * Use this instead of getPixelColor() + setPixelColor() to dim a pixel you already drew.
     */
    void scalePixel(uint16_t n, uint8_t s);

    /**
     * @brief Fills part of the chain with one color.
     * @param first First LED to fill.
     * @param count How many LEDs, 0 means all the way to the end.
     */
    void fill(SPColor c = 0, uint16_t first = 0, uint16_t count = 0);

    /** @brief Turns every LED off in the frame. */
    void clear() { fill(0); }

    /**
     * @brief Fills the chain with one or more rainbow cycles.
     * @param firstHue Hue of the first LED, 0 to 65535.
     * @param reps Number of cycles over the whole chain, negative runs backwards.
     */
    void rainbow(uint16_t firstHue = 0, int8_t reps = 1, uint8_t saturation = 255, uint8_t value = 255, bool gammify = true);

    /**
     * @brief Direct access to the frame, in chain order.
     * @note Channels are always stored R, G, B (and W for RGBW LEDs), the driver takes care of
     * the real color order. There is no bounds checking on this pointer.
     */
    uint8_t *getPixels() const { return buf; }

    /** @brief Sets one pixel by grid coordinate. Anything outside the grid is ignored. */
    void drawPixel(int16_t x, int16_t y, SPColor c);

    /**
     * @brief Mixes a color into one pixel.
     * @param alpha 255 replaces the pixel, 0 leaves it alone.
     */
    void blendPixel(int16_t x, int16_t y, SPColor c, uint8_t alpha);

    /** @brief The color at a grid coordinate, 0 if it is outside the grid. */
    SPColor getPixel(int16_t x, int16_t y) const;

    /** @brief Draws a horizontal line of width w starting at x,y. */
    void drawFastHLine(int16_t x, int16_t y, int16_t w, SPColor c);

    /** @brief Draws a vertical line of height h starting at x,y. */
    void drawFastVLine(int16_t x, int16_t y, int16_t h, SPColor c);

    /** @brief Draws a line between two points. */
    void drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, SPColor c);

    /** @brief Draws the outline of a rectangle with its top left corner at x,y. */
    void drawRect(int16_t x, int16_t y, int16_t w, int16_t h, SPColor c);

    /** @brief Draws a filled rectangle with its top left corner at x,y. */
    void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, SPColor c);

    /** @brief Draws the outline of a circle around x0,y0. */
    void drawCircle(int16_t x0, int16_t y0, int16_t r, SPColor c);

    /** @brief Draws a filled circle around x0,y0. */
    void fillCircle(int16_t x0, int16_t y0, int16_t r, SPColor c);

    /** @brief Draws the outline of a triangle. */
    void drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, SPColor c);

    /** @brief Draws a filled triangle. */
    void fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, SPColor c);

    /** @brief Draws the outline of a rectangle with rounded corners of radius r. */
    void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, SPColor c);

    /** @brief Draws a filled rectangle with rounded corners of radius r. */
    void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, SPColor c);

    /**
     * @brief Adds a color on top of what is already there (channels stop at 255), so overlapping
     * light gets brighter instead of replacing each other.
     */
    void addPixel(int16_t x, int16_t y, SPColor c);

    /** @brief Same as addPixel(), but n counts along the chain. */
    void addPixelColor(uint16_t n, SPColor c);

    /**
     * @brief Fills a rectangle with a smooth gradient from a to b.
     * @param vertical False blends from left to right, true from top to bottom.
     */
    void fillGradient(int16_t x, int16_t y, int16_t w, int16_t h, SPColor a, SPColor b, bool vertical = false);

    /**
     * @brief Draws a progress bar, percent is 0 to 100.
     */
    void drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t percent, SPColor fg, SPColor bg = SP_BLACK);

    /**
     * @brief Draws a 1 bit image.
     * @param bits Image data, each row padded to whole bytes, the top bit is the leftmost pixel. May live in PROGMEM.
     * @note The version without bg leaves the background pixels as they are.
     */
    /** @brief Draws a 1 bit image, only the set bits are drawn. */
    void drawBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h, SPColor color);

    /** @brief Draws a 1 bit image, the cleared bits are drawn in the bg color. */
    void drawBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h, SPColor color, SPColor bg);

    /**
     * @brief Draws an RGB565 image (w * h values). May live in PROGMEM.
     * @param transparentKey RGB565 value that is skipped, or -1 to draw everything.
     */
    void drawRGB565(int16_t x, int16_t y, const uint16_t *data, int16_t w, int16_t h, int32_t transparentKey = -1);

    /** @brief Moves the text cursor, the top left corner of the next character. */
    void setCursor(int16_t x, int16_t y)
    {
        cursorX = x;
        cursorY = y;
    }

    /** @brief Sets the text color, the background behind letters is left alone. */
    void setTextColor(SPColor c)
    {
        textColor = c;
        textHasBg = false;
    }

    /** @brief Sets the text color and fills the background behind each letter with bg. */
    void setTextColor(SPColor c, SPColor bg)
    {
        textColor = c;
        textBg = bg;
        textHasBg = true;
    }

    /** @brief Scales the text, 1 is the 5x7 font, 2 is twice as big and so on. */
    void setTextSize(uint8_t s) { textSize = s ? s : 1; }

    /** @brief If true, text continues on the next line when it reaches the right edge. */
    void setTextWrap(bool w) { wrap = w; }

    /** @brief Draws one character at x,y without using the cursor, the background is left alone. */
    void drawChar(int16_t x, int16_t y, char ch, SPColor color, uint8_t size = 1);

    /** @brief Draws one character at x,y without using the cursor, on a bg colored background. */
    void drawChar(int16_t x, int16_t y, char ch, SPColor color, SPColor bg, uint8_t size);

    /** @brief Draws a character at the cursor and moves the cursor. A newline starts a new line. */
    void write(char c);

    /** @brief Draws a string at the cursor. */
    void print(const char *s);

    /** @brief Draws a single character at the cursor. */
    void print(char c) { write(c); }

    /** @brief Draws a number at the cursor. */
    void print(int v) { print((long)v); }

    /** @brief Draws a number at the cursor. */
    void print(long v);

    /**
     * @brief Width in pixels the text would take at the current text size.
     */
    int16_t textWidth(const char *s) const;

    // Whole frame
    /**
     * @brief Shifts the picture.
     * @param wrapAround If true what leaves one side comes back on the other, otherwise it is lost.
     */
    void scroll(int16_t dx, int16_t dy, bool wrapAround = false);

    /**
     * @brief Darkens every pixel, 255 turns the frame black.
     */
    void fade(uint8_t amount);

    /**
     * @brief Softens the picture by letting each pixel bleed into its neighbours.
     * @param amount 0 does nothing, 255 is the strongest blur. Call it more than once for more.
     */
    void blur(uint8_t amount);

    /**
     * @brief Copies one half of the picture mirrored onto the other half.
     * @param horizontal True copies the left half onto the right, false copies the top half onto the bottom.
     */
    void reflect(bool horizontal = true);

    /** @brief Packs red, green and blue into one color. */
    static SPColor Color(uint8_t r, uint8_t g, uint8_t b) { return ((SPColor)r << 16) | ((SPColor)g << 8) | b; }

    /** @brief Packs red, green, blue and white into one color. */
    static SPColor Color(uint8_t r, uint8_t g, uint8_t b, uint8_t w) { return ((SPColor)w << 24) | ((SPColor)r << 16) | ((SPColor)g << 8) | b; }

    /** @brief The white part of a packed color. */
    static uint8_t white(SPColor c) { return c >> 24; }

    /** @brief The red part of a packed color. */
    static uint8_t red(SPColor c) { return c >> 16; }

    /** @brief The green part of a packed color. */
    static uint8_t green(SPColor c) { return c >> 8; }

    /** @brief The blue part of a packed color. */
    static uint8_t blue(SPColor c) { return c; }

    /**
     * @brief Color from hue, saturation and value. Hue 0 to 65535 is one full turn of the color wheel.
     */
    static SPColor ColorHSV(uint16_t hue, uint8_t sat = 255, uint8_t val = 255);

    /** @brief A color from a 256 step color wheel (red, green, blue, back to red). */
    static SPColor Wheel(uint8_t pos);

    /** @brief Blends two colors. t = 0 gives a, t = 255 gives b. */
    static SPColor mix(SPColor a, SPColor b, uint8_t t);

    /** @brief Multiplies every channel of c by s / 255. */
    static SPColor scale(SPColor c, uint8_t s);

    /** @brief Adds two colors channel by channel, each channel stops at 255. */
    static SPColor add(SPColor a, SPColor b);

    /** @brief Gamma corrects one channel value (gamma 2.6). */
    static uint8_t gamma8(uint8_t x);

    /** @brief Gamma corrects every channel of a color. */
    static SPColor gamma32(SPColor c);

    /** @brief Sine wave as 0 to 255, where 256 angle steps make a full turn. */
    static uint8_t sine8(uint8_t angle);

    /**
     * @brief Small and fast random numbers, returns 0 to maxExclusive - 1.
     */
    static uint16_t rnd(uint16_t maxExclusive);

    /** @brief Sets the seed of rnd(), so a sequence can be repeated. */
    static void seed(uint32_t s);

private:
    SmartPixel(const SmartPixel &);
    SmartPixel &operator=(const SmartPixel &);

    bool map(int16_t x, int16_t y, uint16_t &px, uint16_t &py) const;
    uint16_t stripIndex(uint16_t px, uint16_t py) const;
    void put(uint8_t *p, SPColor c) const;
    SPColor get(const uint8_t *p) const;
    SPColor adj(SPColor c) const;
    bool acquire();
    void release();
    SPColor rawGet(int16_t x, int16_t y) const;
    void rawPut(int16_t x, int16_t y, SPColor c);
    void drawCharImpl(int16_t x, int16_t y, char ch, SPColor color, SPColor bg, bool hasBg, uint8_t size);
    void drawBitmapImpl(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h, SPColor color, SPColor bg, bool hasBg);

    SmartPixelDriver &drv;
    uint16_t cols, rows;
    uint8_t layout;
    uint16_t tileW, tileH;
    uint8_t tileLayout;
    uint8_t rotation;
    bool mirrorX, mirrorY;
    uint8_t brightness;
    uint8_t fadeLevel;
    bool gammaOn;
    uint16_t maxMa;
    uint8_t *buf;
    uint8_t bpp;
    bool shared;
    uint8_t offR, offG, offB, offW;

    int16_t cursorX, cursorY;
    SPColor textColor, textBg;
    bool textHasBg;
    uint8_t textSize;
    bool wrap;
};

#endif
#endif

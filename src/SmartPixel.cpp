#include "SmartPixel.h"
#include "SmartPixelFont.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

template <typename T>
static inline void spSwap(T &a, T &b)
{
    T t = a;
    a = b;
    b = t;
}

static inline int32_t spMin(int32_t a, int32_t b)
{
    return a < b ? a : b;
}

static inline int32_t spMax(int32_t a, int32_t b)
{
    return a > b ? a : b;
}

// gamma 2.6, same curve as NeoPixel gamma8, kept in flash (RAM is scarce on small boards)
static const uint8_t PROGMEM gammaTable[256] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3,
    3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 5, 6, 6, 6, 6, 7,
    7, 7, 8, 8, 8, 9, 9, 9, 10, 10, 10, 11, 11, 11, 12, 12,
    13, 13, 13, 14, 14, 15, 15, 16, 16, 17, 17, 18, 18, 19, 19, 20,
    20, 21, 21, 22, 22, 23, 24, 24, 25, 25, 26, 27, 27, 28, 29, 29,
    30, 31, 31, 32, 33, 34, 34, 35, 36, 37, 38, 38, 39, 40, 41, 42,
    42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57,
    58, 59, 60, 61, 62, 63, 64, 65, 66, 68, 69, 70, 71, 72, 73, 75,
    76, 77, 78, 80, 81, 82, 84, 85, 86, 88, 89, 90, 92, 93, 94, 96,
    97, 99, 100, 102, 103, 105, 106, 108, 109, 111, 112, 114, 115, 117, 119, 120,
    122, 124, 125, 127, 129, 130, 132, 134, 136, 137, 139, 141, 143, 145, 146, 148,
    150, 152, 154, 156, 158, 160, 162, 164, 166, 168, 170, 172, 174, 176, 178, 180,
    182, 184, 186, 188, 191, 193, 195, 197, 199, 202, 204, 206, 209, 211, 213, 215,
    218, 220, 223, 225, 227, 230, 232, 235, 237, 240, 242, 245, 247, 250, 252, 255};
static uint32_t rngState = 0x2545F491UL;

// Position of x,y along a w * h chain wired as described by the layout flags
static uint32_t layoutIndex(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t flags)
{
    if (flags & 1)
        x = w - 1 - x;
    if (flags & 2)
        y = h - 1 - y;
    uint16_t major, minor, len;
    if (flags & SP_COL_MAJOR)
    {
        major = x;
        minor = y;
        len = h;
    }
    else
    {
        major = y;
        minor = x;
        len = w;
    }
    if ((flags & SP_ZIGZAG) && (major & 1))
        minor = len - 1 - minor;
    return (uint32_t)major * len + minor;
}

SmartPixel::SmartPixel(SmartPixelDriver &driver, uint16_t cols, uint16_t rows, uint8_t layout)
    : drv(driver), cols(cols), rows(rows), layout(layout), tileW(0), tileH(0), tileLayout(0),
      rotation(0), mirrorX(false), mirrorY(false), brightness(255), fadeLevel(255), gammaOn(false), maxMa(0),
      buf(NULL), bpp(3), shared(false), offR(0), offG(1), offB(2), offW(3), cursorX(0), cursorY(0), textColor(SP_WHITE), textBg(0), textHasBg(false),
      textSize(1), wrap(true)
{
}

SmartPixel::~SmartPixel()
{
    release();
}

void SmartPixel::release()
{
    if (!shared)
        free(buf);
    buf = NULL;
    shared = false;
    offR = 0;
    offG = 1;
    offB = 2;
    offW = 3;
}

// Takes the driver's own pixel memory when allowed and possible, otherwise allocates a frame
bool SmartPixel::acquire()
{
    bpp = drv.hasWhite() ? 4 : 3;
#if SP_SHARED_BUFFER
    uint8_t r, g, b, w;
    uint32_t bytes = 0;
    uint8_t *m = drv.pixelMemory(r, g, b, w, bytes);
    if (m && bytes >= (uint32_t)cols * rows * bpp)
    {
        buf = m;
        shared = true;
        offR = r;
        offG = g;
        offB = b;
        offW = bpp == 4 ? w : 0;
        return true;
    }
#endif
    buf = (uint8_t *)calloc((size_t)cols * rows, bpp);
    return buf != NULL;
}

bool SmartPixel::begin()
{
    release();
    if (!drv.begin())
        return false;
    return acquire();
}

bool SmartPixel::updateLength(uint16_t newCols, uint16_t newRows)
{
    release();
    cols = newCols;
    rows = newRows;
    if (tileW && (cols % tileW || rows % tileH))
        tileW = tileH = 0;
    drv.setLength(cols * rows);
    return acquire();
}

bool SmartPixel::setTiles(uint16_t w, uint16_t h, uint8_t panelLayout)
{
    if (w == 0 || h == 0 || cols % w || rows % h)
        return false;
    tileW = w;
    tileH = h;
    tileLayout = panelLayout;
    return true;
}

void SmartPixel::setRotation(uint8_t r)
{
    rotation = r & 3;
}

void SmartPixel::setMirror(bool mx, bool my)
{
    mirrorX = mx;
    mirrorY = my;
}

bool SmartPixel::map(int16_t x, int16_t y, uint16_t &px, uint16_t &py) const
{
    int32_t W = width(), H = height();
    if (x < 0 || y < 0 || x >= W || y >= H)
        return false;
    if (mirrorX)
        x = (int16_t)(W - 1 - x);
    if (mirrorY)
        y = (int16_t)(H - 1 - y);
    switch (rotation)
    {
    case 0:
        px = x;
        py = y;
        break;
    case 1:
        px = y;
        py = rows - 1 - x;
        break;
    case 2:
        px = cols - 1 - x;
        py = rows - 1 - y;
        break;
    default:
        px = cols - 1 - y;
        py = x;
        break;
    }
    return true;
}

uint16_t SmartPixel::stripIndex(uint16_t px, uint16_t py) const
{
    if (tileW == 0)
        return (uint16_t)layoutIndex(px, py, cols, rows, layout);
    uint32_t tile = layoutIndex(px / tileW, py / tileH, cols / tileW, rows / tileH, tileLayout);
    return (uint16_t)(tile * tileW * tileH + layoutIndex(px % tileW, py % tileH, tileW, tileH, layout));
}

int32_t SmartPixel::indexOf(int16_t x, int16_t y) const
{
    uint16_t px, py;
    if (!map(x, y, px, py))
        return -1;
    return stripIndex(px, py);
}

void SmartPixel::put(uint8_t *p, SPColor c) const
{
    p[offR] = red(c);
    p[offG] = green(c);
    p[offB] = blue(c);
    if (bpp == 4)
        p[offW] = white(c);
}

SPColor SmartPixel::get(const uint8_t *p) const
{
    return Color(p[offR], p[offG], p[offB], bpp == 4 ? p[offW] : 0);
}

// In shared buffer mode brightness and gamma are applied as colors are stored, the master fade is applied to the whole frame in show()
SPColor SmartPixel::adj(SPColor c) const
{
    if (!shared)
        return c;
    if (gammaOn)
        c = gamma32(c);
    uint32_t f = (uint32_t)brightness + 1;
    if (f >= 256)
        return c;
    return Color((red(c) * f) >> 8, (green(c) * f) >> 8, (blue(c) * f) >> 8, (white(c) * f) >> 8);
}

SPColor SmartPixel::rawGet(int16_t x, int16_t y) const
{
    int32_t i = indexOf(x, y);
    return (buf && i >= 0) ? get(buf + (uint32_t)i * bpp) : 0;
}

void SmartPixel::rawPut(int16_t x, int16_t y, SPColor c)
{
    int32_t i = indexOf(x, y);
    if (buf && i >= 0)
        put(buf + (uint32_t)i * bpp, c);
}

void SmartPixel::show()
{
    if (!buf)
        return;
    if (shared)
    {
        if (fadeLevel < 255)
        {
            uint16_t k = (uint16_t)fadeLevel + 1;
            uint32_t total = (uint32_t)cols * rows * bpp;
            for (uint32_t i = 0; i < total; i++)
                buf[i] = (uint8_t)((buf[i] * k) >> 8);
        }
        drv.show();
        return;
    }
    uint32_t n = (uint32_t)cols * rows;
    uint32_t factor = (((uint32_t)brightness + 1) * ((uint32_t)fadeLevel + 1)) >> 8;

    if (maxMa)
    {
        uint64_t sum = 0;
        for (uint32_t i = 0; i < n * bpp; i++)
            sum += buf[i];
        uint64_t ma = ((sum * factor) >> 8) * 20 / 255;
        if (ma > maxMa)
            factor = (uint32_t)((uint64_t)factor * maxMa / ma);
    }

    for (uint32_t i = 0; i < n; i++)
    {
        const uint8_t *p = buf + i * bpp;
        uint8_t r = p[0], g = p[1], b = p[2], w = bpp == 4 ? p[3] : 0;
        // Gamma first, then the brightness. The other way round a dim panel has only two or three levels left per
        // channel, and orange, for example, comes out as plain red.
        if (gammaOn)
        {
            r = gamma8(r);
            g = gamma8(g);
            b = gamma8(b);
            w = gamma8(w);
        }
        r = (r * factor) >> 8;
        g = (g * factor) >> 8;
        b = (b * factor) >> 8;
        w = (w * factor) >> 8;
        drv.setPixel(i, r, g, b, w);
    }
    drv.show();
}

void SmartPixel::setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b)
{
    setPixelColor(n, Color(r, g, b));
}

void SmartPixel::setPixelColor(uint16_t n, uint8_t r, uint8_t g, uint8_t b, uint8_t w)
{
    setPixelColor(n, Color(r, g, b, w));
}

void SmartPixel::setPixelColor(uint16_t n, SPColor c)
{
    if (buf && n < numPixels())
        put(buf + (uint32_t)n * bpp, adj(c));
}

void SmartPixel::scalePixel(uint16_t n, uint8_t s)
{
    if (!buf || n >= numPixels())
        return;
    uint8_t *p = buf + (uint32_t)n * bpp;
    put(p, scale(get(p), s));
}

SPColor SmartPixel::getPixelColor(uint16_t n) const
{
    if (!buf || n >= numPixels())
        return 0;
    return get(buf + (uint32_t)n * bpp);
}

void SmartPixel::fill(SPColor c, uint16_t first, uint16_t count)
{
    uint32_t n = numPixels();
    if (!buf || first >= n)
        return;
    uint32_t end = (count == 0 || (uint32_t)first + count > n) ? n : (uint32_t)first + count;
    c = adj(c);
    for (uint32_t i = first; i < end; i++)
        put(buf + i * bpp, c);
}

void SmartPixel::rainbow(uint16_t firstHue, int8_t reps, uint8_t saturation, uint8_t value, bool gammify)
{
    uint16_t n = numPixels();
    for (uint16_t i = 0; i < n; i++)
    {
        uint16_t hue = firstHue + (uint16_t)(((int64_t)i * reps * 65536) / n);
        SPColor c = ColorHSV(hue, saturation, value);
        setPixelColor(i, gammify ? gamma32(c) : c);
    }
}

void SmartPixel::drawPixel(int16_t x, int16_t y, SPColor c)
{
    int32_t i = indexOf(x, y);
    if (buf && i >= 0)
        put(buf + (uint32_t)i * bpp, adj(c));
}

void SmartPixel::blendPixel(int16_t x, int16_t y, SPColor c, uint8_t alpha)
{
    int32_t i = indexOf(x, y);
    if (!buf || i < 0)
        return;
    uint8_t *p = buf + (uint32_t)i * bpp;
    c = adj(c);
    uint8_t src[4] = {red(c), green(c), blue(c), white(c)};
    uint8_t off[4] = {offR, offG, offB, offW};
    for (uint8_t k = 0; k < bpp; k++)
        p[off[k]] = (uint8_t)((p[off[k]] * (255 - alpha) + src[k] * alpha) / 255);
}

SPColor SmartPixel::getPixel(int16_t x, int16_t y) const
{
    int32_t i = indexOf(x, y);
    if (!buf || i < 0)
        return 0;
    return get(buf + (uint32_t)i * bpp);
}

void SmartPixel::drawFastHLine(int16_t x, int16_t y, int16_t w, SPColor c)
{
    if (w <= 0)
        return;
    int32_t x0 = spMax(x, 0), x1 = spMin((int32_t)x + w - 1, (int32_t)width() - 1);
    for (int32_t i = x0; i <= x1; i++)
        drawPixel((int16_t)i, y, c);
}

void SmartPixel::drawFastVLine(int16_t x, int16_t y, int16_t h, SPColor c)
{
    if (h <= 0)
        return;
    int32_t y0 = spMax(y, 0), y1 = spMin((int32_t)y + h - 1, (int32_t)height() - 1);
    for (int32_t i = y0; i <= y1; i++)
        drawPixel(x, (int16_t)i, c);
}

// Bresenham
void SmartPixel::drawLine(int16_t x0, int16_t y0, int16_t x1, int16_t y1, SPColor c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int32_t dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int32_t sx = x0 < x1 ? 1 : -1;
    int32_t sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy;
    int32_t x = x0, y = y0;
    while (true)
    {
        drawPixel((int16_t)x, (int16_t)y, c);
        if (x == x1 && y == y1)
            break;
        int32_t e2 = 2 * err;
        if (e2 >= dy)
        {
            err += dy;
            x += sx;
        }
        if (e2 <= dx)
        {
            err += dx;
            y += sy;
        }
    }
}

void SmartPixel::drawRect(int16_t x, int16_t y, int16_t w, int16_t h, SPColor c)
{
    if (w <= 0 || h <= 0)
        return;
    drawFastHLine(x, y, w, c);
    drawFastHLine(x, y + h - 1, w, c);
    drawFastVLine(x, y, h, c);
    drawFastVLine(x + w - 1, y, h, c);
}

void SmartPixel::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, SPColor c)
{
    if (w <= 0 || h <= 0)
        return;
    int32_t y0 = spMax(y, 0), y1 = spMin((int32_t)y + h - 1, (int32_t)height() - 1);
    for (int32_t j = y0; j <= y1; j++)
        drawFastHLine(x, (int16_t)j, w, c);
}

// Midpoint circle
void SmartPixel::drawCircle(int16_t x0, int16_t y0, int16_t r, SPColor c)
{
    if (r < 0)
        return;
    if (r == 0)
    {
        drawPixel(x0, y0, c);
        return;
    }
    int16_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
    drawPixel(x0, y0 + r, c);
    drawPixel(x0, y0 - r, c);
    drawPixel(x0 + r, y0, c);
    drawPixel(x0 - r, y0, c);
    while (x < y)
    {
        if (f >= 0)
        {
            y--;
            ddy += 2;
            f += ddy;
        }
        x++;
        ddx += 2;
        f += ddx;
        drawPixel(x0 + x, y0 + y, c);
        drawPixel(x0 - x, y0 + y, c);
        drawPixel(x0 + x, y0 - y, c);
        drawPixel(x0 - x, y0 - y, c);
        drawPixel(x0 + y, y0 + x, c);
        drawPixel(x0 - y, y0 + x, c);
        drawPixel(x0 + y, y0 - x, c);
        drawPixel(x0 - y, y0 - x, c);
    }
}

void SmartPixel::fillCircle(int16_t x0, int16_t y0, int16_t r, SPColor c)
{
    if (r < 0)
        return;
    float rr = (r + 0.5f) * (r + 0.5f);
    for (int16_t dy = -r; dy <= r; dy++)
    {
        int16_t dx = (int16_t)sqrtf(rr - (float)dy * dy);
        drawFastHLine(x0 - dx, y0 + dy, 2 * dx + 1, c);
    }
}

void SmartPixel::drawTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, SPColor c)
{
    drawLine(x0, y0, x1, y1, c);
    drawLine(x1, y1, x2, y2, c);
    drawLine(x2, y2, x0, y0, c);
}

void SmartPixel::fillTriangle(int16_t x0, int16_t y0, int16_t x1, int16_t y1, int16_t x2, int16_t y2, SPColor c)
{
    if (y0 > y1)
    {
        spSwap(y0, y1);
        spSwap(x0, x1);
    }
    if (y1 > y2)
    {
        spSwap(y1, y2);
        spSwap(x1, x2);
    }
    if (y0 > y1)
    {
        spSwap(y0, y1);
        spSwap(x0, x1);
    }
    if (y0 == y2)
    {
        int32_t a = spMin(x0, spMin(x1, x2)), b = spMax(x0, spMax(x1, x2));
        drawFastHLine((int16_t)a, y0, (int16_t)(b - a + 1), c);
        return;
    }
    int32_t yStart = spMax(y0, 0), yEnd = spMin(y2, (int32_t)height() - 1);
    for (int32_t y = yStart; y <= yEnd; y++)
    {
        int32_t xa = x0 + (int32_t)(x2 - x0) * (y - y0) / (y2 - y0);
        int32_t xb;
        if (y < y1)
            xb = x0 + (int32_t)(x1 - x0) * (y - y0) / (y1 - y0);
        else if (y2 == y1)
            xb = x1;
        else
            xb = x1 + (int32_t)(x2 - x1) * (y - y1) / (y2 - y1);
        if (xa > xb)
            spSwap(xa, xb);
        drawFastHLine((int16_t)xa, (int16_t)y, (int16_t)(xb - xa + 1), c);
    }
}

void SmartPixel::drawBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h, SPColor color)
{
    drawBitmapImpl(x, y, bits, w, h, color, 0, false);
}

void SmartPixel::drawBitmap(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h, SPColor color, SPColor bg)
{
    drawBitmapImpl(x, y, bits, w, h, color, bg, true);
}

void SmartPixel::drawBitmapImpl(int16_t x, int16_t y, const uint8_t *bits, int16_t w, int16_t h, SPColor color, SPColor bg, bool hasBg)
{
    int16_t byteWidth = (w + 7) / 8;
    for (int16_t j = 0; j < h; j++)
    {
        for (int16_t i = 0; i < w; i++)
        {
            uint8_t b = pgm_read_byte(bits + (int32_t)j * byteWidth + i / 8);
            if (b & (0x80 >> (i & 7)))
                drawPixel(x + i, y + j, color);
            else if (hasBg)
                drawPixel(x + i, y + j, bg);
        }
    }
}

void SmartPixel::drawRGB565(int16_t x, int16_t y, const uint16_t *data, int16_t w, int16_t h, int32_t transparentKey)
{
    for (int16_t j = 0; j < h; j++)
    {
        for (int16_t i = 0; i < w; i++)
        {
            uint16_t v = pgm_read_word(data + (int32_t)j * w + i);
            if (transparentKey >= 0 && v == (uint16_t)transparentKey)
                continue;
            uint8_t r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
            drawPixel(x + i, y + j, Color((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2)));
        }
    }
}

void SmartPixel::drawChar(int16_t x, int16_t y, char ch, SPColor color, uint8_t size)
{
    drawCharImpl(x, y, ch, color, 0, false, size);
}

void SmartPixel::drawChar(int16_t x, int16_t y, char ch, SPColor color, SPColor bg, uint8_t size)
{
    drawCharImpl(x, y, ch, color, bg, true, size);
}

void SmartPixel::drawCharImpl(int16_t x, int16_t y, char ch, SPColor color, SPColor bg, bool hasBg, uint8_t size)
{
    if (size == 0)
        size = 1;
    if (ch < 32 || ch > 126)
        ch = '?';
    const uint8_t *glyph = SP_FONT5X7 + (ch - 32) * 5;
    for (int16_t col = 0; col < 6; col++)
    {
        uint8_t line = col < 5 ? pgm_read_byte(glyph + col) : 0;
        for (int16_t row = 0; row < 7; row++, line >>= 1)
        {
            bool on = line & 1;
            if (!on && !hasBg)
                continue;
            SPColor c = on ? color : bg;
            if (size == 1)
                drawPixel(x + col, y + row, c);
            else
                fillRect(x + col * size, y + row * size, size, size, c);
        }
    }
}

void SmartPixel::write(char c)
{
    if (c == '\n')
    {
        cursorX = 0;
        cursorY += 8 * textSize;
        return;
    }
    if (c == '\r')
        return;
    if (wrap && cursorX + 5 * textSize > (int16_t)width())
    {
        cursorX = 0;
        cursorY += 8 * textSize;
    }
    drawCharImpl(cursorX, cursorY, c, textColor, textBg, textHasBg, textSize);
    cursorX += 6 * textSize;
}

void SmartPixel::print(const char *s)
{
    while (s && *s)
        write(*s++);
}

void SmartPixel::print(long v)
{
    char digits[14];
    int n = 0;
    bool negative = v < 0;
    unsigned long u = negative ? 0UL - (unsigned long)v : (unsigned long)v;
    do
    {
        digits[n++] = '0' + (u % 10);
        u /= 10;
    } while (u && n < 12);
    if (negative)
        write('-');
    while (n)
        write(digits[--n]);
}

int16_t SmartPixel::textWidth(const char *s) const
{
    int16_t n = (int16_t)strlen(s);
    return n ? (int16_t)(n * 6 * textSize - textSize) : 0;
}

void SmartPixel::scroll(int16_t dx, int16_t dy, bool wrapAround)
{
    if (!buf || (dx == 0 && dy == 0))
        return;
    size_t bytes = (size_t)cols * rows * bpp;
    uint8_t *old = (uint8_t *)malloc(bytes);
    if (!old)
        return;
    memcpy(old, buf, bytes);
    int32_t W = width(), H = height();
    for (int32_t y = 0; y < H; y++)
    {
        for (int32_t x = 0; x < W; x++)
        {
            int32_t sx = x - dx, sy = y - dy;
            if (wrapAround)
            {
                sx = ((sx % W) + W) % W;
                sy = ((sy % H) + H) % H;
            }
            int32_t to = indexOf((int16_t)x, (int16_t)y);
            int32_t from = (sx >= 0 && sy >= 0 && sx < W && sy < H) ? indexOf((int16_t)sx, (int16_t)sy) : -1;
            if (from >= 0)
                memcpy(buf + to * bpp, old + from * bpp, bpp);
            else
                memset(buf + to * bpp, 0, bpp);
        }
    }
    free(old);
}

void SmartPixel::fade(uint8_t amount)
{
    if (!buf)
        return;
    uint16_t keep = 256 - amount;
    size_t n = (size_t)cols * rows * bpp;
    for (size_t i = 0; i < n; i++)
        buf[i] = (uint8_t)((buf[i] * keep) >> 8);
}

SPColor SmartPixel::ColorHSV(uint16_t hue, uint8_t sat, uint8_t val)
{
    uint32_t h6 = (uint32_t)hue * 6;
    uint8_t sector = (uint8_t)(h6 >> 16);
    uint8_t f = (uint8_t)(h6 >> 8);
    uint8_t p = (val * (255 - sat)) / 255;
    uint8_t q = (val * (255 - (sat * f) / 255)) / 255;
    uint8_t t = (val * (255 - (sat * (255 - f)) / 255)) / 255;
    switch (sector)
    {
    case 0:
        return Color(val, t, p);
    case 1:
        return Color(q, val, p);
    case 2:
        return Color(p, val, t);
    case 3:
        return Color(p, q, val);
    case 4:
        return Color(t, p, val);
    default:
        return Color(val, p, q);
    }
}

SPColor SmartPixel::Wheel(uint8_t pos)
{
    return ColorHSV((uint16_t)pos * 257);
}

SPColor SmartPixel::mix(SPColor a, SPColor b, uint8_t t)
{
    return Color((red(a) * (255 - t) + red(b) * t) / 255,
                 (green(a) * (255 - t) + green(b) * t) / 255,
                 (blue(a) * (255 - t) + blue(b) * t) / 255,
                 (white(a) * (255 - t) + white(b) * t) / 255);
}

SPColor SmartPixel::scale(SPColor c, uint8_t s)
{
    return Color(red(c) * s / 255, green(c) * s / 255, blue(c) * s / 255, white(c) * s / 255);
}

uint8_t SmartPixel::gamma8(uint8_t x)
{
    return pgm_read_byte(&gammaTable[x]);
}

SPColor SmartPixel::gamma32(SPColor c)
{
    return Color(gamma8(red(c)), gamma8(green(c)), gamma8(blue(c)), gamma8(white(c)));
}

uint8_t SmartPixel::sine8(uint8_t angle)
{
    return (uint8_t)(127.5f + 127.5f * sinf(angle * (6.2831853f / 256.0f)));
}

void SmartPixel::seed(uint32_t s)
{
    rngState = s ? s : 1;
}

// xorshift32
uint16_t SmartPixel::rnd(uint16_t maxExclusive)
{
    rngState ^= rngState << 13;
    rngState ^= rngState >> 17;
    rngState ^= rngState << 5;
    return maxExclusive ? (uint16_t)((rngState >> 8) % maxExclusive) : 0;
}

SPColor SmartPixel::add(SPColor a, SPColor b)
{
    uint32_t r = red(a) + red(b), g = green(a) + green(b), bl = blue(a) + blue(b), w = white(a) + white(b);
    return Color(r > 255 ? 255 : r, g > 255 ? 255 : g, bl > 255 ? 255 : bl, w > 255 ? 255 : w);
}

void SmartPixel::addPixelColor(uint16_t n, SPColor c)
{
    if (!buf || n >= numPixels())
        return;
    uint8_t *p = buf + (uint32_t)n * bpp;
    put(p, add(get(p), adj(c)));
}

void SmartPixel::addPixel(int16_t x, int16_t y, SPColor c)
{
    int32_t i = indexOf(x, y);
    if (i >= 0)
        addPixelColor((uint16_t)i, c);
}

void SmartPixel::fillGradient(int16_t x, int16_t y, int16_t w, int16_t h, SPColor a, SPColor b, bool vertical)
{
    int16_t span = vertical ? h : w;
    for (int16_t j = 0; j < h; j++)
        for (int16_t i = 0; i < w; i++)
        {
            int16_t k = vertical ? j : i;
            uint8_t t = span > 1 ? (uint8_t)((int32_t)k * 255 / (span - 1)) : 0;
            drawPixel(x + i, y + j, mix(a, b, t));
        }
}

void SmartPixel::drawProgressBar(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t percent, SPColor fg, SPColor bg)
{
    if (percent > 100)
        percent = 100;
    fillRect(x, y, w, h, bg);
    fillRect(x, y, (int16_t)((int32_t)w * percent / 100), h, fg);
}

// True if the pixel xx,yy (relative to the rectangle) lies inside a w * h rectangle with rounded corners of radius r
static bool roundRectHas(int16_t xx, int16_t yy, int16_t w, int16_t h, int16_t r)
{
    if (xx < 0 || yy < 0 || xx >= w || yy >= h)
        return false;
    if (r < 0)
        r = 0;
    if (r * 2 > w)
        r = w / 2;
    if (r * 2 > h)
        r = h / 2;
    int16_t cx = xx < r ? r : (xx > w - 1 - r ? w - 1 - r : xx);
    int16_t cy = yy < r ? r : (yy > h - 1 - r ? h - 1 - r : yy);
    int32_t dx = xx - cx, dy = yy - cy;
    return dx * dx + dy * dy <= (int32_t)r * r;
}

void SmartPixel::fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, SPColor c)
{
    for (int16_t j = 0; j < h; j++)
        for (int16_t i = 0; i < w; i++)
            if (roundRectHas(i, j, w, h, r))
                drawPixel(x + i, y + j, c);
}

void SmartPixel::drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, SPColor c)
{
    for (int16_t j = 0; j < h; j++)
        for (int16_t i = 0; i < w; i++)
            if (roundRectHas(i, j, w, h, r) && !roundRectHas(i - 1, j - 1, w - 2, h - 2, r - 1))
                drawPixel(x + i, y + j, c);
}

// Same idea as FastLED blur1d, run along every row and then along every column
void SmartPixel::blur(uint8_t amount)
{
    if (!buf || !amount)
        return;
    uint8_t keep = 255 - amount, seep = amount >> 1;
    int16_t W = width(), H = height();
    for (int16_t y = 0; y < H; y++)
    {
        SPColor carry = 0;
        for (int16_t x = 0; x < W; x++)
        {
            SPColor cur = rawGet(x, y);
            SPColor part = scale(cur, seep);
            cur = add(scale(cur, keep), carry);
            if (x)
                rawPut(x - 1, y, add(rawGet(x - 1, y), part));
            rawPut(x, y, cur);
            carry = part;
        }
    }
    for (int16_t x = 0; x < W; x++)
    {
        SPColor carry = 0;
        for (int16_t y = 0; y < H; y++)
        {
            SPColor cur = rawGet(x, y);
            SPColor part = scale(cur, seep);
            cur = add(scale(cur, keep), carry);
            if (y)
                rawPut(x, y - 1, add(rawGet(x, y - 1), part));
            rawPut(x, y, cur);
            carry = part;
        }
    }
}

void SmartPixel::reflect(bool horizontal)
{
    int16_t W = width(), H = height();
    if (horizontal)
    {
        for (int16_t y = 0; y < H; y++)
            for (int16_t x = 0; x < W / 2; x++)
                rawPut(W - 1 - x, y, rawGet(x, y));
    }
    else
    {
        for (int16_t y = 0; y < H / 2; y++)
            for (int16_t x = 0; x < W; x++)
                rawPut(x, H - 1 - y, rawGet(x, y));
    }
}

#include "SmartPixelPalette.h"
#include "SmartPixelEasing.h"
#include <string.h>

// Gradient stops: position, r, g, b. Rainbow has no stops, it is computed.
static const uint8_t PROGMEM kStops[] = {
    0, 0, 0, 40, 90, 0, 70, 170, 170, 0, 180, 210, 230, 130, 240, 230, 255, 230, 255, 255,
    0, 5, 40, 5, 80, 30, 120, 15, 150, 110, 190, 40, 210, 200, 230, 90, 255, 255, 255, 170,
    0, 10, 0, 0, 70, 140, 0, 0, 140, 255, 40, 0, 200, 255, 140, 0, 255, 255, 220, 100,
    0, 0, 0, 0, 85, 200, 20, 0, 150, 255, 110, 0, 210, 255, 210, 40, 255, 255, 255, 255,
    0, 0, 50, 200, 100, 60, 120, 255, 170, 255, 255, 255, 220, 130, 180, 255, 255, 0, 50, 200,
    0, 85, 0, 171, 64, 255, 0, 60, 128, 255, 120, 0, 192, 255, 210, 0, 255, 85, 0, 171,
    0, 20, 0, 60, 70, 150, 0, 90, 140, 255, 60, 40, 200, 255, 160, 0, 255, 255, 230, 120,
    0, 0, 0, 60, 90, 0, 80, 200, 180, 120, 200, 255, 255, 255, 255, 255,
    0, 0, 200, 100, 85, 0, 120, 220, 170, 150, 0, 200, 255, 0, 200, 100,
    0, 255, 60, 160, 64, 255, 200, 230, 128, 120, 220, 255, 192, 255, 255, 150, 255, 255, 60, 160,
    0, 255, 0, 120, 64, 120, 0, 255, 128, 0, 200, 255, 192, 0, 255, 120, 255, 255, 0, 120,
    0, 255, 170, 170, 51, 255, 230, 150, 102, 170, 255, 170, 153, 150, 220, 255, 204, 210, 170, 255, 255, 255, 170, 170,
    0, 0, 0, 0, 70, 0, 70, 10, 180, 0, 255, 60, 255, 200, 255, 200,
    0, 255, 0, 0, 128, 0, 0, 255, 255, 255, 0, 0,
    0, 0, 255, 0, 140, 255, 255, 0, 255, 255, 0, 0};

// Number of stops per palette, same order as SPPaletteId (rainbow has none)
static const uint8_t PROGMEM kCount[SP_PAL_COUNT] = {0, 5, 5, 5, 5, 5, 5, 5, 4, 4, 5, 5, 6, 4, 3, 3};

// Palettes whose last color equals the first one, they loop without a seam
static const uint16_t kCyclic = (1u << SP_PAL_RAINBOW) | (1u << SP_PAL_CLOUD) | (1u << SP_PAL_PARTY) | (1u << SP_PAL_AURORA) |
                                (1u << SP_PAL_CANDY) | (1u << SP_PAL_NEON) | (1u << SP_PAL_PASTEL) | (1u << SP_PAL_POLICE);

#if SP_USER_PALETTES > 0
static const uint8_t *userStops[SP_USER_PALETTES];
static uint8_t userCount[SP_USER_PALETTES];

static bool isUser(uint8_t id)
{
    return id >= SP_PAL_USER && id < SP_PAL_USER + SP_USER_PALETTES && userCount[id - SP_PAL_USER];
}

static SPColor userRamp(const uint8_t *s, uint8_t n, uint8_t pos)
{
    if (pos <= s[0])
        return SmartPixel::Color(s[1], s[2], s[3]);
    for (uint8_t i = 1; i < n; i++, s += 4)
    {
        if (pos <= s[4])
        {
            uint8_t t = (uint8_t)(((uint16_t)(pos - s[0]) * 255) / (s[4] - s[0]));
            return SmartPixel::mix(SmartPixel::Color(s[1], s[2], s[3]), SmartPixel::Color(s[5], s[6], s[7]), t);
        }
    }
    return SmartPixel::Color(s[1], s[2], s[3]);
}
#endif

void SPPalettes::setUser(uint8_t slot, const uint8_t *stops, uint8_t count)
{
#if SP_USER_PALETTES > 0
    if (slot >= SP_USER_PALETTES)
        return;
    userStops[slot] = stops;
    userCount[slot] = stops ? count : 0;
#else
    (void)slot;
    (void)stops;
    (void)count;
#endif
}

bool SPPalettes::exists(uint8_t id)
{
#if SP_USER_PALETTES > 0
    if (isUser(id))
        return true;
#endif
    return id < SP_PAL_COUNT;
}

SPColor SPPalettes::ramp(uint8_t id, uint8_t pos)
{
#if SP_USER_PALETTES > 0
    if (isUser(id))
        return userRamp(userStops[id - SP_PAL_USER], userCount[id - SP_PAL_USER], pos);
#endif
    if (id == SP_PAL_RAINBOW || id >= SP_PAL_COUNT)
        return SmartPixel::ColorHSV((uint16_t)pos * 257);

    uint16_t off = 0;
    for (uint8_t k = 1; k < id; k++)
        off += (uint16_t)pgm_read_byte(&kCount[k]) * 4;
    uint8_t n = pgm_read_byte(&kCount[id]);
    const uint8_t *s = kStops + off;

    for (uint8_t i = 1; i < n; i++)
    {
        uint8_t p1 = pgm_read_byte(s + i * 4);
        if (pos <= p1)
        {
            uint8_t p0 = pgm_read_byte(s + (i - 1) * 4);
            uint8_t t = p1 > p0 ? (uint8_t)(((uint16_t)(pos - p0) * 255) / (p1 - p0)) : 255;
            SPColor a = SmartPixel::Color(pgm_read_byte(s + (i - 1) * 4 + 1), pgm_read_byte(s + (i - 1) * 4 + 2), pgm_read_byte(s + (i - 1) * 4 + 3));
            SPColor b = SmartPixel::Color(pgm_read_byte(s + i * 4 + 1), pgm_read_byte(s + i * 4 + 2), pgm_read_byte(s + i * 4 + 3));
            return SmartPixel::mix(a, b, t);
        }
    }
    uint8_t last = (n - 1) * 4;
    return SmartPixel::Color(pgm_read_byte(s + last + 1), pgm_read_byte(s + last + 2), pgm_read_byte(s + last + 3));
}

SPColor SPPalettes::color(uint8_t id, uint8_t pos)
{
    bool loops = id >= SP_PAL_COUNT || ((kCyclic >> id) & 1);
#if SP_USER_PALETTES > 0
    if (isUser(id))
        loops = ramp(id, 0) == ramp(id, 255);
#endif
    if (loops)
        return ramp(id, pos);
    return ramp(id, pos < 128 ? (uint8_t)(pos * 2) : (uint8_t)((255 - pos) * 2));
}

static const char kPalName0[] PROGMEM = "Rainbow";
static const char kPalName1[] PROGMEM = "Ocean";
static const char kPalName2[] PROGMEM = "Forest";
static const char kPalName3[] PROGMEM = "Lava";
static const char kPalName4[] PROGMEM = "Heat";
static const char kPalName5[] PROGMEM = "Cloud";
static const char kPalName6[] PROGMEM = "Party";
static const char kPalName7[] PROGMEM = "Sunset";
static const char kPalName8[] PROGMEM = "Ice";
static const char kPalName9[] PROGMEM = "Aurora";
static const char kPalName10[] PROGMEM = "Candy";
static const char kPalName11[] PROGMEM = "Neon";
static const char kPalName12[] PROGMEM = "Pastel";
static const char kPalName13[] PROGMEM = "Matrix";
static const char kPalName14[] PROGMEM = "Police";
static const char kPalName15[] PROGMEM = "VU";
static const char *const kPalNames[] PROGMEM = {kPalName0, kPalName1, kPalName2, kPalName3, kPalName4, kPalName5, kPalName6, kPalName7, kPalName8, kPalName9, kPalName10, kPalName11, kPalName12, kPalName13, kPalName14, kPalName15};

SPName SPPalettes::name(uint8_t id)
{
    static const char kAuto[] PROGMEM = "Auto";
    return SP_NAME(id < SP_PAL_COUNT ? (const char *)pgm_read_ptr(&kPalNames[id]) : kAuto);
}

// Same as strcasecmp, but the second string is in flash
static bool sameNameP(const char *a, const char *b)
{
    for (;; a++, b++)
    {
        char x = *a, y = (char)pgm_read_byte(b);
        if (x >= 'A' && x <= 'Z')
            x += 32;
        if (y >= 'A' && y <= 'Z')
            y += 32;
        if (x != y)
            return false;
        if (!x)
            return true;
    }
}

int16_t SPPalettes::find(const char *n)
{
    if (!n)
        return -1;
    for (uint8_t i = 0; i < SP_PAL_COUNT; i++)
        if (sameNameP(n, (const char *)pgm_read_ptr(&kPalNames[i])))
            return i;
    return -1;
}

static const char kEaseName0[] PROGMEM = "Linear";
static const char kEaseName1[] PROGMEM = "InQuad";
static const char kEaseName2[] PROGMEM = "OutQuad";
static const char kEaseName3[] PROGMEM = "InOutQuad";
static const char kEaseName4[] PROGMEM = "InCubic";
static const char kEaseName5[] PROGMEM = "OutCubic";
static const char kEaseName6[] PROGMEM = "InOutCubic";
static const char kEaseName7[] PROGMEM = "InSine";
static const char kEaseName8[] PROGMEM = "OutSine";
static const char kEaseName9[] PROGMEM = "InOutSine";
static const char kEaseName10[] PROGMEM = "InExpo";
static const char kEaseName11[] PROGMEM = "OutExpo";
static const char kEaseName12[] PROGMEM = "InOutExpo";
static const char kEaseName13[] PROGMEM = "InBack";
static const char kEaseName14[] PROGMEM = "OutBack";
static const char kEaseName15[] PROGMEM = "InOutBack";
static const char kEaseName16[] PROGMEM = "InElastic";
static const char kEaseName17[] PROGMEM = "OutElastic";
static const char kEaseName18[] PROGMEM = "InOutElastic";
static const char kEaseName19[] PROGMEM = "InBounce";
static const char kEaseName20[] PROGMEM = "OutBounce";
static const char kEaseName21[] PROGMEM = "InOutBounce";
static const char *const kEaseNames[] PROGMEM = {kEaseName0, kEaseName1, kEaseName2, kEaseName3, kEaseName4, kEaseName5, kEaseName6, kEaseName7, kEaseName8, kEaseName9, kEaseName10, kEaseName11, kEaseName12, kEaseName13, kEaseName14, kEaseName15, kEaseName16, kEaseName17, kEaseName18, kEaseName19, kEaseName20, kEaseName21};

SPName SPEasing::name(uint8_t type)
{
    return SP_NAME((const char *)pgm_read_ptr(&kEaseNames[type < SP_EASE_COUNT ? type : 0]));
}

// Host side tests, no hardware needed.
// Build and run from the SmartPixel folder:
//   g++ -std=c++11 -Wall -Wextra -Isrc test/test_smartpixel.cpp src/SmartPixel.cpp src/SmartPixelAnimations.cpp src/SmartPixelEffects.cpp src/SmartPixelPalette.cpp -o test/t && test/t
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include "SmartPixel.h"
#include "SmartPixelAnimations.h"
#include "SmartPixelEffects.h"

static int failed = 0, checks = 0;
#define CHECK(cond)                                                    \
    do                                                                 \
    {                                                                  \
        checks++;                                                      \
        if (!(cond))                                                   \
        {                                                              \
            failed++;                                                  \
            printf("FAIL line %d: %s\n", __LINE__, #cond);             \
        }                                                              \
    } while (0)

// Behaves like a strip that keeps its own pixel memory in G,R,B(,W) order. With SP_SHARED_BUFFER on, SmartPixel
// draws into that memory directly, otherwise it hands the pixels over one by one.
struct MockDriver : SmartPixelDriver
{
    std::vector<uint8_t> px; // r,g,b,w per LED, filled by setPixel()
    std::vector<uint8_t> mem; // the driver's own memory
    int shows = 0;
    bool rgbw;
    uint8_t bytes() const { return rgbw ? 4 : 3; }
    explicit MockDriver(int n, bool white = false) : px(n * 4, 0), mem(n * (white ? 4 : 3), 0), rgbw(white) {}
    void setPixel(uint16_t i, uint8_t r, uint8_t g, uint8_t b, uint8_t w) override
    {
        px[i * 4] = r;
        px[i * 4 + 1] = g;
        px[i * 4 + 2] = b;
        px[i * 4 + 3] = w;
    }
    uint8_t *pixelMemory(uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &w, uint32_t &size) override
    {
        r = 1;
        g = 0;
        b = 2;
        w = rgbw ? 3 : 1;
        size = (uint32_t)mem.size();
        return mem.data();
    }
    void show() override { shows++; }
    bool hasWhite() const override { return rgbw; }
    void setLength(uint16_t n) override
    {
        px.assign(n * 4, 0);
        mem.assign(n * bytes(), 0);
    }
    uint32_t at(int i) const
    {
#if SP_SHARED_BUFFER
        const uint8_t *p = &mem[i * bytes()];
        return ((uint32_t)(rgbw ? p[3] : 0) << 24) | (p[1] << 16) | (p[0] << 8) | p[2];
#else
        return ((uint32_t)px[i * 4 + 3] << 24) | (px[i * 4] << 16) | (px[i * 4 + 1] << 8) | px[i * 4 + 2];
#endif
    }
};

static void dump(SmartPixel &g)
{
    for (int y = 0; y < g.height(); y++)
    {
        for (int x = 0; x < g.width(); x++)
            putchar(g.getPixel(x, y) ? '#' : '.');
        putchar('\n');
    }
}

static int lit(SmartPixel &g)
{
    int n = 0;
    for (int y = 0; y < g.height(); y++)
        for (int x = 0; x < g.width(); x++)
            n += g.getPixel(x, y) != 0;
    return n;
}

static void testLayouts()
{
    MockDriver d(12);
    SmartPixel a(d, 4, 3);
    CHECK(a.indexOf(0, 0) == 0 && a.indexOf(3, 0) == 3);
    CHECK(a.indexOf(3, 1) == 4 && a.indexOf(0, 1) == 7);
    CHECK(a.indexOf(0, 2) == 8);
    CHECK(a.indexOf(4, 0) == -1 && a.indexOf(-1, 0) == -1);

    SmartPixel b(d, 4, 3, SP_TOP_LEFT | SP_COL_MAJOR | SP_PROGRESSIVE);
    CHECK(b.indexOf(0, 2) == 2 && b.indexOf(1, 0) == 3 && b.indexOf(1, 2) == 5);

    SmartPixel c(d, 4, 3, SP_BOTTOM_RIGHT | SP_ROW_MAJOR | SP_ZIGZAG);
    CHECK(c.indexOf(3, 2) == 0 && c.indexOf(2, 2) == 1 && c.indexOf(3, 1) == 7);

    // every layout, rotation and mirror has to hit each LED exactly once
    for (int corner = 0; corner < 4; corner++)
        for (int major = 0; major <= 4; major += 4)
            for (int zig = 0; zig <= 8; zig += 8)
                for (int rot = 0; rot < 4; rot++)
                    for (int m = 0; m < 4; m++)
                    {
                        MockDriver dd(35);
                        SmartPixel g(dd, 7, 5, corner | major | zig);
                        g.setRotation(rot);
                        g.setMirror(m & 1, m & 2);
                        std::vector<int> seen(35, 0);
                        for (int y = 0; y < g.height(); y++)
                            for (int x = 0; x < g.width(); x++)
                            {
                                int32_t i = g.indexOf(x, y);
                                CHECK(i >= 0 && i < 35);
                                if (i >= 0 && i < 35)
                                    seen[i]++;
                            }
                        for (int i = 0; i < 35; i++)
                            CHECK(seen[i] == 1);
                    }

    // two 4x2 panels side by side
    MockDriver dt(16);
    SmartPixel t(dt, 8, 2);
    CHECK(t.setTiles(4, 2));
    CHECK(t.indexOf(0, 0) == 0 && t.indexOf(3, 1) == 4 && t.indexOf(4, 0) == 8 && t.indexOf(7, 1) == 12);
    CHECK(!t.setTiles(3, 2));
}

static void testStripApi()
{
    MockDriver d(12);
    SmartPixel g(d, 4, 3);
    CHECK(g.begin());
    CHECK(g.numPixels() == 12);

    g.setPixelColor(5, 10, 20, 30);
    CHECK(g.getPixelColor(5) == SmartPixel::Color(10, 20, 30));
    g.setPixelColor(6, SP_RED);
    CHECK(g.getPixelColor(6) == SP_RED);
    g.setPixelColor(99, SP_RED); // out of range is ignored
    CHECK(g.getPixelColor(99) == 0);

    // grid and strip views agree: chain index 4 is x=3, y=1 on a snake panel
    g.clear();
    g.setPixelColor(4, SP_BLUE);
    CHECK(g.getPixel(3, 1) == SP_BLUE);

    g.clear();
    g.fill(SP_GREEN, 2, 3);
    CHECK(g.getPixelColor(1) == 0 && g.getPixelColor(2) == SP_GREEN && g.getPixelColor(4) == SP_GREEN && g.getPixelColor(5) == 0);
    g.fill(SP_RED, 10); // count 0 runs to the end
    CHECK(g.getPixelColor(10) == SP_RED && g.getPixelColor(11) == SP_RED && g.getPixelColor(9) == 0);
    g.fill(SP_WHITE);
    CHECK(g.getPixelColor(0) == SP_WHITE && g.getPixelColor(11) == SP_WHITE);

    // raw buffer is in chain order, RGB
    g.clear();
    g.setPixelColor(2, 1, 2, 3);
#if SP_SHARED_BUFFER
    // the frame is the driver's own memory, in its channel order (G, R, B in the mock)
    CHECK(g.getPixels()[6] == 2 && g.getPixels()[7] == 1 && g.getPixels()[8] == 3);
#else
    CHECK(g.getPixels()[6] == 1 && g.getPixels()[7] == 2 && g.getPixels()[8] == 3);
#endif
    CHECK(g.getPixelColor(2) == SmartPixel::Color(1, 2, 3));

    // rainbow: first pixel red at hue 0, no gamma
    g.rainbow(0, 1, 255, 255, false);
    CHECK(g.getPixelColor(0) == SP_RED);
    CHECK(g.getPixelColor(4) == SmartPixel::ColorHSV(65536 * 4 / 12));
    g.rainbow(0, -1, 255, 255, false);
    CHECK(g.getPixelColor(1) == SmartPixel::ColorHSV((uint16_t)(-65536 / 12)));

    CHECK(g.updateLength(8, 2));
    CHECK(g.numPixels() == 16 && g.getPixelColor(0) == 0);
    g.setPixelColor(15, SP_RED);
    CHECK(g.getPixelColor(15) == SP_RED && d.px.size() == 64);

    CHECK(SmartPixel::gamma8(0) == 0 && SmartPixel::gamma8(255) == 255);
    for (int i = 1; i < 256; i++)
        CHECK(SmartPixel::gamma8(i) >= SmartPixel::gamma8(i - 1));
    CHECK(SmartPixel::gamma32(SmartPixel::Color(255, 0, 255, 255)) == SmartPixel::Color(255, 0, 255, 255));
    CHECK(SmartPixel::sine8(0) >= 126 && SmartPixel::sine8(64) == 255 && SmartPixel::sine8(192) == 0);
}

static void testRGBW()
{
    MockDriver d(4, true);
    SmartPixel g(d, 2, 2);
    CHECK(g.begin());
    g.setPixelColor(0, 10, 20, 30, 40);
    CHECK(g.getPixelColor(0) == SmartPixel::Color(10, 20, 30, 40));
    g.fill(SmartPixel::Color(0, 0, 0, 200));
    CHECK(SmartPixel::white(g.getPixelColor(3)) == 200 && g.getPixel(1, 1) == SmartPixel::Color(0, 0, 0, 200));
    g.show();
    CHECK(d.at(0) == SmartPixel::Color(0, 0, 0, 200));
    g.fade(128);
    CHECK(SmartPixel::white(g.getPixelColor(0)) == 100);
    g.drawPixel(0, 0, SP_WHITE); // plain RGB white does not touch the white LED
    CHECK(SmartPixel::white(g.getPixelColor(0)) == 0);

    // pure RGB driver ignores the white byte
    MockDriver d3(4, false);
    SmartPixel g3(d3, 2, 2);
    g3.begin();
    g3.setPixelColor(0, SmartPixel::Color(1, 2, 3, 99));
    CHECK(g3.getPixelColor(0) == SmartPixel::Color(1, 2, 3));
}

static void testDrawing()
{
    MockDriver d(64);
    SmartPixel g(d, 8, 8);
    CHECK(g.begin());
    g.drawPixel(2, 3, SP_RED);
    CHECK(g.getPixel(2, 3) == SP_RED);
    g.drawPixel(-1, 0, SP_RED);
    g.drawPixel(8, 8, SP_RED);
    CHECK(lit(g) == 1);

    g.clear();
    g.drawLine(0, 0, 7, 7, SP_WHITE);
    CHECK(lit(g) == 8 && g.getPixel(0, 0) && g.getPixel(7, 7));
    g.clear();
    g.drawLine(-50, 3, 80, 3, SP_WHITE);
    CHECK(lit(g) == 8);

    g.clear();
    g.fillRect(1, 1, 3, 2, SP_BLUE);
    CHECK(lit(g) == 6);
    g.clear();
    g.fillRect(-2, -2, 4, 4, SP_BLUE);
    CHECK(lit(g) == 4);
    g.clear();
    g.drawRect(0, 0, 8, 8, SP_BLUE);
    CHECK(lit(g) == 28);
    g.clear();
    g.fillCircle(4, 4, 3, SP_GREEN);
    CHECK(lit(g) > 20 && g.getPixel(4, 4));
    g.clear();
    g.drawCircle(4, 4, 3, SP_GREEN);
    CHECK(lit(g) > 8 && !g.getPixel(4, 4));
    g.clear();
    g.fillTriangle(0, 0, 7, 0, 0, 7, SP_RED);
    CHECK(lit(g) >= 30 && g.getPixel(0, 0) && g.getPixel(7, 0) && g.getPixel(0, 7));

    g.clear();
    g.setCursor(0, 0);
    g.setTextColor(SP_WHITE);
    g.print("A");
    printf("-- 'A' --\n");
    dump(g);
    CHECK(lit(g) > 10 && !g.getPixel(7, 7) && !g.getPixel(0, 7));
    CHECK(g.textWidth("AB") == 11);

    // text with a background paints the whole 6x7 cell
    g.clear();
    g.setCursor(0, 0);
    g.setTextColor(SP_WHITE, SP_BLUE);
    g.print("A");
    CHECK(g.getPixel(5, 0) == SP_BLUE && g.getPixel(0, 0) == SP_BLUE && g.getPixel(1, 0) == SP_WHITE);
    CHECK(g.getPixel(5, 6) == SP_BLUE && g.getPixel(6, 6) == 0);
    g.setTextColor(SP_WHITE);

    g.clear();
    g.setTextWrap(false);
    g.setCursor(0, 0);
    g.print(-42);
    g.setTextWrap(true);
    CHECK(lit(g) > 6);

    static const uint8_t bmp[] = {0xAA, 0x55};
    g.clear();
    g.drawBitmap(0, 0, bmp, 8, 2, SP_WHITE);
    CHECK(lit(g) == 8);
    g.fill(SP_RED);
    g.drawBitmap(0, 0, bmp, 8, 2, SP_WHITE);
    CHECK(g.getPixel(1, 0) == SP_RED && g.getPixel(0, 0) == SP_WHITE);
    g.drawBitmap(0, 0, bmp, 8, 2, SP_WHITE, SP_BLUE);
    CHECK(g.getPixel(1, 0) == SP_BLUE);

    static const uint16_t img[] = {0xF800, 0x07E0, 0x001F, 0x0000};
    g.clear();
    g.drawRGB565(0, 0, img, 2, 2, 0x0000);
    CHECK(g.getPixel(0, 0) == SP_RED && g.getPixel(1, 0) == SP_GREEN && g.getPixel(0, 1) == SP_BLUE && g.getPixel(1, 1) == 0);

    g.clear();
    g.drawPixel(7, 0, SP_WHITE);
    g.scroll(1, 0, false);
    CHECK(lit(g) == 0);
    g.drawPixel(7, 0, SP_WHITE);
    g.scroll(1, 0, true);
    CHECK(g.getPixel(0, 0) == SP_WHITE && lit(g) == 1);
    g.scroll(0, 2, false);
    CHECK(g.getPixel(0, 2) == SP_WHITE);

    for (int r = 0; r < 4; r++)
    {
        g.setRotation(r);
        g.clear();
        g.drawPixel(0, 0, SP_WHITE);
        CHECK(lit(g) == 1);
    }
    g.setRotation(0);

    g.fill(SP_WHITE);
    g.fade(128);
    CHECK(SmartPixel::red(g.getPixel(0, 0)) == 127);
    g.fill(0);
    g.blendPixel(0, 0, SP_WHITE, 128);
    CHECK(SmartPixel::red(g.getPixel(0, 0)) == 128);

    CHECK(SmartPixel::ColorHSV(0) == SP_RED);
    CHECK(SmartPixel::ColorHSV(21845) == SP_GREEN);
    CHECK(SmartPixel::ColorHSV(43690) == SP_BLUE);
    CHECK(SmartPixel::mix(SP_BLACK, SP_WHITE, 255) == SP_WHITE);
    CHECK(SmartPixel::Color(1, 2, 3, 4) == 0x04010203UL);
}

// red channel of LED i as it reaches the LEDs
static int redOut(const MockDriver &d, int i)
{
#if SP_SHARED_BUFFER
    return (d.at(i) >> 16) & 0xFF;
#else
    return d.px[i * 4];
#endif
}

static void testLayoutChange()
{
    MockDriver d(12);
    SmartPixel g(d, 4, 3, SP_TOP_LEFT | SP_ROW_MAJOR | SP_PROGRESSIVE);
    g.begin();
    CHECK(g.indexOf(1, 1) == 5);
    g.setLayout(SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG);
    CHECK(g.indexOf(1, 1) == 6);
    g.setLayout(SP_TOP_LEFT | SP_COL_MAJOR | SP_PROGRESSIVE);
    CHECK(g.indexOf(1, 1) == 4);
}

static void testOutput()
{
    MockDriver d(16);
    SmartPixel g(d, 4, 4);
    g.begin();
    g.setBrightness(127);
    g.fill(SP_WHITE);
    g.show();
    CHECK(d.shows == 1 && redOut(d, 0) == 127 && g.getBrightness() == 127);
    g.setBrightness(255);
    g.fill(SP_WHITE);
    g.show();
    CHECK(redOut(d, 0) == 255);
    g.setGamma(true);
    g.fill(SmartPixel::Color(128, 128, 128));
    g.show();
    CHECK(redOut(d, 0) < 50 && redOut(d, 0) > 30);
    g.setGamma(false);

    g.clear();
    g.drawPixel(3, 1, SP_RED);
    g.show();
    CHECK(d.at(4) == SP_RED && d.at(7) == 0);

#if !SP_SHARED_BUFFER
    // 16 white pixels are about 960mA, a 480mA budget has to roughly halve them
    // (not available when drawing straight into the driver's memory)
    g.setMaxMilliamps(480);
    g.fill(SP_WHITE);
    g.show();
    CHECK(d.px[0] >= 120 && d.px[0] <= 130);
#endif
}

static void testAnimations()
{
    MockDriver d(256);
    SmartPixel g(d, 16, 16);
    g.begin();
    SPRainbow rainbow;
    SPPlasma plasma;
    SPFire fire;
    SPMatrixRain rain;
    SPBouncingBall ball(2);
    SPTwinkle tw;
    SPScrollText text("Hi!", SP_CYAN, 1, 50, false);
    static const uint16_t frames[] = {0xF800, 0xF800, 0xF800, 0xF800, 0x07E0, 0x07E0, 0x07E0, 0x07E0};
    SPFrames fr(frames, 2, 2, 2, 100, false, -1, 3, 3);

    SPAnimation *all[] = {&rainbow, &plasma, &fire, &rain, &ball, &tw, &text};
    for (SPAnimation *a : all)
    {
        SPPlayer p(g);
        p.play(*a);
        int drawn = 0;
        for (uint32_t t = 0; t < 4000; t += 10)
            drawn += p.update(t);
        CHECK(drawn > 10);
        CHECK(lit(g) > 0 || a == &text || a == &rain);
    }
    CHECK(text.finished());

    SmartPixel::seed(7);
    SPPlayer p(g);
    p.play(fire);
    for (uint32_t t = 0; t < 3000; t += 40)
        p.update(t);
    printf("-- fire --\n");
    dump(g);
    CHECK(lit(g) > 20);

    SPPlayer pf(g);
    pf.play(fr);
    for (uint32_t t = 0; t < 1000; t += 10)
        pf.update(t);
    CHECK(!pf.isRunning() && g.getPixel(3, 3) == SP_GREEN);

    SPPlayer pl(g);
    SPRainbow r1;
    SPTwinkle t2;
    pl.add(r1, 500);
    pl.add(t2, 500);
    int showsBefore = d.shows;
    for (uint32_t t = 0; t < 2000; t += 10)
        pl.update(t);
    CHECK(d.shows - showsBefore > 30 && pl.isRunning());
}


// Presets, palettes, easing, extras

static int chainLit(SmartPixel &g)
{
    int n = 0;
    for (uint16_t i = 0; i < g.numPixels(); i++)
        n += g.getPixelColor(i) != 0;
    return n;
}

static std::vector<uint8_t> snapshot(SmartPixel &g)
{
    return std::vector<uint8_t>(g.getPixels(), g.getPixels() + (size_t)g.numPixels() * 3);
}

static void testEasing()
{
    for (int t = 0; t < SP_EASE_COUNT; t++)
    {
        CHECK(SPEasing::apply(t, 0.0f) == 0.0f);
        CHECK(SPEasing::apply(t, 1.0f) == 1.0f);
        CHECK(SPEasing::name(t)[0] != 0);
        for (int i = 0; i <= 20; i++)
        {
            float v = SPEasing::apply(t, i / 20.0f);
            CHECK(v == v && v > -0.6f && v < 1.6f); // finite, overshoot stays reasonable
        }
    }
    float b = SPEasing::apply(SP_EASE_OUT_BOUNCE, 0.5f);
    CHECK(b > 0.76f && b < 0.77f);
    float prev = 0;
    bool mono = true;
    for (int i = 1; i <= 50; i++)
    {
        float v = SPEasing::apply(SP_EASE_INOUT_CUBIC, i / 50.0f);
        mono = mono && v >= prev;
        prev = v;
    }
    CHECK(mono);
    CHECK(SPEasing::apply(SP_EASE_OUT_BACK, 0.8f) > 1.0f);    // overshoots
    CHECK(SPEasing::apply(SP_EASE_OUT_ELASTIC, 0.15f) > 1.0f); // overshoots
}

static void testPalettes()
{
    CHECK(SPPalettes::ramp(SP_PAL_HEAT, 0) == SP_BLACK);
    CHECK(SPPalettes::ramp(SP_PAL_HEAT, 255) == SP_WHITE);
    CHECK(SPPalettes::ramp(SP_PAL_VU, 0) == SP_GREEN);
    CHECK(SPPalettes::ramp(SP_PAL_VU, 255) == SP_RED);
    CHECK(SPPalettes::ramp(SP_PAL_POLICE, 128) == SP_BLUE);
    for (int id = 0; id < SP_PAL_COUNT; id++)
    {
        CHECK(SPPalettes::name(id)[0] != 0);
        CHECK(SPPalettes::find(SPPalettes::name(id)) == id);
        // scrolling forever must not show a jump where 255 meets 0
        SPColor a = SPPalettes::color(id, 255), b = SPPalettes::color(id, 0);
        int d = abs((int)SmartPixel::red(a) - (int)SmartPixel::red(b)) + abs((int)SmartPixel::green(a) - (int)SmartPixel::green(b)) +
                abs((int)SmartPixel::blue(a) - (int)SmartPixel::blue(b));
        CHECK(d < 12);
        for (int p = 0; p < 256; p++)
            SPPalettes::color(id, p), SPPalettes::ramp(id, p);
    }
    CHECK(SPPalettes::find("ocean") == SP_PAL_OCEAN && SPPalettes::find("nope") == -1);
}

static void testCoreExtras()
{
    MockDriver d(25);
    SmartPixel g(d, 5, 5, SP_TOP_LEFT | SP_ROW_MAJOR | SP_PROGRESSIVE);
    g.begin();
    g.drawPixel(1, 1, SmartPixel::Color(200, 100, 0));
    g.addPixel(1, 1, SmartPixel::Color(100, 100, 10));
    CHECK(g.getPixel(1, 1) == SmartPixel::Color(255, 200, 10));
    CHECK(SmartPixel::add(SP_WHITE, SP_WHITE) == SP_WHITE);

    g.clear();
    g.fillGradient(0, 0, 5, 5, SP_BLACK, SP_WHITE, false);
    CHECK(g.getPixel(0, 3) == SP_BLACK && g.getPixel(4, 3) == SP_WHITE);
    CHECK(SmartPixel::red(g.getPixel(2, 0)) > 100 && SmartPixel::red(g.getPixel(2, 0)) < 156);
    g.fillGradient(0, 0, 5, 5, SP_RED, SP_BLUE, true);
    CHECK(g.getPixel(3, 0) == SP_RED && g.getPixel(3, 4) == SP_BLUE);

    g.clear();
    g.drawPixel(2, 2, SP_WHITE);
    g.blur(128);
    CHECK(g.getPixel(2, 2) != SP_WHITE && g.getPixel(1, 2) != 0 && g.getPixel(2, 1) != 0 && g.getPixel(3, 2) != 0 && g.getPixel(2, 3) != 0);
    CHECK(SmartPixel::red(g.getPixel(2, 2)) < 255);
    int total = 0;
    for (int y = 0; y < 5; y++)
        for (int x = 0; x < 5; x++)
            total += SmartPixel::red(g.getPixel(x, y));
    CHECK(total > 200 && total <= 262); // spreads the light, does not create it

    g.clear();
    g.fillRoundRect(0, 0, 5, 5, 2, SP_RED);
    CHECK(g.getPixel(0, 0) == 0 && g.getPixel(2, 2) == SP_RED && g.getPixel(2, 0) == SP_RED && g.getPixel(0, 2) == SP_RED);
    g.clear();
    g.drawRoundRect(0, 0, 5, 5, 1, SP_RED);
    CHECK(g.getPixel(0, 0) == 0 && g.getPixel(1, 0) == SP_RED && g.getPixel(2, 2) == 0 && g.getPixel(4, 2) == SP_RED);

    g.clear();
    g.drawProgressBar(0, 0, 5, 2, 60, SP_GREEN, SP_BLUE);
    CHECK(g.getPixel(2, 0) == SP_GREEN && g.getPixel(3, 1) == SP_BLUE && g.getPixel(3, 0) == SP_BLUE);

    g.clear();
    g.drawPixel(0, 0, SP_RED);
    g.drawPixel(1, 3, SP_GREEN);
    g.reflect(true);
    CHECK(g.getPixel(4, 0) == SP_RED && g.getPixel(3, 3) == SP_GREEN);
    g.reflect(false);
    CHECK(g.getPixel(0, 4) == SP_RED && g.getPixel(1, 3) == 0); // the top half replaced the bottom half

    // master fade scales the output on top of brightness
    g.clear();
    g.setBrightness(255);
    g.setFade(255);
    g.fill(SP_WHITE);
    g.show();
    CHECK(d.at(0) == SP_WHITE);
    g.setFade(127);
    g.fill(SP_WHITE);
    g.show();
    CHECK((d.at(0) & 0xFF) > 120 && (d.at(0) & 0xFF) < 130);
    g.setFade(0);
    g.fill(SP_WHITE);
    g.show();
    CHECK(d.at(0) == 0);

    g.setFade(255);
    g.fill(SP_WHITE);
    g.show();
    g.setFade(100);
    g.drawPixel(0, 0, SP_WHITE);
    g.show();
    CHECK((d.at(5) & 0xFF) < 110 && (d.at(5) & 0xFF) > 90);
    g.setFade(0);
    g.show();
    bool dark = true;
    for (int i = 0; i < 25; i++)
        dark = dark && d.at(i) == 0;
    CHECK(dark);
    g.setFade(255);
}

struct Shape
{
    int w, h;
    uint8_t layout;
    bool rgbw;
};

static void runEffect(int id, const Shape &sh, uint8_t speed, uint8_t inten, bool rev, int frames, int *litFrames = NULL)
{
    MockDriver d(sh.w * sh.h, sh.rgbw);
    SmartPixel g(d, sh.w, sh.h, sh.layout);
    g.begin();
    SPEffects fxo(id, speed, inten);
    fxo.setReverse(rev);
    fxo.begin(g, 0);
    uint32_t t = 0;
    for (int f = 0; f < frames; f++)
    {
        t += 25 + (f % 7 == 0 ? 60 : 0); // uneven frame times, like a real loop
        fxo.draw(g, t);
        g.show();
        if (litFrames && chainLit(g))
            (*litFrames)++;
    }
}

static void testEffects()
{
    CHECK(SPEffects::count() == SP_FX_COUNT && SP_FX_COUNT >= 40);
    int enabled = 0;
    for (int id = 0; id < SP_FX_COUNT; id++)
    {
        CHECK(SPEffects::name(id)[0] != 0);
        CHECK(SPEffects::find(SPEffects::name(id)) == (SPEffects::isEnabled(id) ? id : -1));
        enabled += SPEffects::isEnabled(id);
    }
    printf("  %d of %d presets enabled\n", enabled, SP_FX_COUNT);
    CHECK(enabled > 0);
    CHECK(SPEffects::find("palette flow") == SP_FX_FLOW && SPEffects::find("PALETTE_FLOW") == SP_FX_FLOW && SPEffects::find("zzz") == -1);

    const Shape shapes[] = {{16, 16, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG, false},
                            {64, 1, SP_TOP_LEFT | SP_ROW_MAJOR | SP_PROGRESSIVE, false},
                            {8, 8, SP_BOTTOM_RIGHT | SP_COL_MAJOR | SP_ZIGZAG, true},
                            {1, 1, SP_TOP_LEFT, false},
                            {3, 2, SP_TOP_LEFT, false},
                            {1, 40, SP_TOP_LEFT, false},
                            {5, 1, SP_TOP_LEFT, false}};
    const uint8_t speeds[] = {0, 1, 128, 255};
    const uint8_t intens[] = {0, 128, 255};

    // every preset on every shape, with every knob extreme, forward and reversed
    for (int id = 0; id < SP_FX_COUNT; id++)
        for (const Shape &sh : shapes)
            if (SPEffects::isEnabled(id))
            for (uint8_t sp : speeds)
                for (uint8_t in : intens)
                    for (int rv = 0; rv < 2; rv++)
                        runEffect(id, sh, sp, in, rv, 60);
    CHECK(true); // nothing crashed

    // at normal settings each preset has to light something on a normal panel within 8 seconds
    for (int id = 0; id < SP_FX_COUNT; id++)
    {
        if (!SPEffects::isEnabled(id))
            continue;
        int lit = 0;
        SmartPixel::seed(1234 + id);
        runEffect(id, shapes[0], 128, 128, false, 320, &lit);
        if (!lit)
            printf("  preset never lit up: %s\n", SPEffects::name(id));
        CHECK(lit > 0);
        lit = 0;
        runEffect(id, shapes[1], 128, 128, false, 320, &lit);
        if (!lit)
            printf("  preset never lit up on a strip: %s\n", SPEffects::name(id));
        CHECK(lit > 0);
    }

    // speed 0 pauses: the picture does not change any more (random presets excluded)
    for (int id = 0; id < SP_FX_COUNT; id++)
    {
        if (id == SP_FX_GLITTER || !SPEffects::isEnabled(id))
            continue;
        MockDriver d(64);
        SmartPixel g(d, 8, 8);
        g.begin();
        SmartPixel::seed(99);
        SPEffects e(id, 128, 128);
        e.begin(g, 0);
        uint32_t t = 0;
        for (int f = 0; f < 40; f++)
            e.draw(g, t += 25);
        e.setSpeed(0);
        e.draw(g, t += 25); // settles
        std::vector<uint8_t> a = snapshot(g);
        for (int f = 0; f < 10; f++)
            e.draw(g, t += 25);
        if (snapshot(g) != a)
            printf("  not paused at speed 0: %s\n", SPEffects::name(id));
        CHECK(snapshot(g) == a);
    }

    // faster speed means the animation covers more ground in the same time
    {
        MockDriver d(64);
        SmartPixel g(d, 64, 1);
        g.begin();
        SPEffects slow(SP_FX_FLOW, 64, 128), fast(SP_FX_FLOW, 200, 128);
        slow.begin(g, 0);
        fast.begin(g, 0);
        slow.draw(g, 0);
        fast.draw(g, 0);
        std::vector<uint8_t> s0 = snapshot(g);
        slow.draw(g, 250);
        std::vector<uint8_t> s1 = snapshot(g);
        g.clear();
        fast.draw(g, 250);
        std::vector<uint8_t> f1 = snapshot(g);
        // count pixels that changed from the start picture, the faster one has moved further
        int ds = 0, df = 0;
        for (size_t i = 0; i < s0.size(); i++)
            ds += abs((int)s1[i] - s0[i]), df += abs((int)f1[i] - s0[i]);
        CHECK(df > ds && ds > 0);
    }

    // palette and custom colors
    {
        MockDriver d(16);
        SmartPixel g(d, 16, 1);
        g.begin();
        SPEffects e(SP_FX_SOLID);
        e.setColor(SP_BLUE);
        e.begin(g, 0);
        e.draw(g, 0);
        CHECK(g.getPixelColor(3) == SP_BLUE);
        e.setColors(SP_RED, SP_GREEN);
        e.setEffect(SP_FX_FLOW);
        e.draw(g, 25);
        bool hasRed = false, hasGreen = false;
        for (int i = 0; i < 16; i++)
        {
            SPColor c = g.getPixelColor(i);
            hasRed |= SmartPixel::red(c) > 150 && SmartPixel::green(c) < 100;
            hasGreen |= SmartPixel::green(c) > 150 && SmartPixel::red(c) < 100;
        }
        CHECK(hasRed && hasGreen);
        e.setPalette(SP_PAL_OCEAN);
        CHECK(e.getPalette() == SP_PAL_OCEAN);
        e.setPalette(SP_PAL_AUTO);
        CHECK(e.getPalette() == SP_PAL_PARTY); // the default palette of palette flow
        e.setBackground(SP_BLUE);
        e.setEffect(SP_FX_SPARKLE);
        e.draw(g, 50);
        CHECK(g.getPixelColor(0) == SP_BLUE || g.getPixelColor(0) != 0);
    }

    // next / previous wrap around, and effects can be switched while running
    {
        SPEffects e(SP_FX_COUNT - 1);
        uint8_t start = e.effect();
        CHECK(SPEffects::isEnabled(start));
        e.next();
        CHECK(SPEffects::isEnabled(e.effect()));
        if (enabled == SP_FX_COUNT)
            CHECK(e.effect() == 0);
        e.previous();
        CHECK(e.effect() == start); // next and previous undo each other, skipping presets that are switched off
        e.setEffect(200);
        CHECK(e.effect() == start);
        for (int id = 0; id < SP_FX_COUNT; id++)
        {
            e.setEffect(id);
            CHECK(SPEffects::isEnabled(e.effect()));
        }
        MockDriver d(64);
        SmartPixel g(d, 8, 8);
        g.begin();
        e.begin(g, 0);
        uint32_t t = 0;
        for (int i = 0; i < 4 * SP_FX_COUNT; i++)
        {
            e.randomEffect();
            for (int f = 0; f < 5; f++)
                e.draw(g, t += 25);
        }
        CHECK(true);
    }

    // grid size changing under a running preset must not break stateful presets
    {
        MockDriver d(256);
        SmartPixel g(d, 16, 16);
        g.begin();
        for (int id : {SP_FX_FIRE, SP_FX_MATRIX, SP_FX_EQUALIZER, SP_FX_LIFE, SP_FX_RIPPLE})
        {
            SPEffects e(id);
            e.begin(g, 0);
            uint32_t t = 0;
            for (int f = 0; f < 20; f++)
                e.draw(g, t += 25);
            g.updateLength(10, 20);
            for (int f = 0; f < 20; f++)
                e.draw(g, t += 25);
            g.updateLength(16, 16);
        }
        CHECK(true);
    }
}

// where along a strip the brightest pixel is over time
static void trackDot(int id, uint8_t inten, int frames, float &minPos, float &maxPos, int &moves)
{
    MockDriver d(64);
    SmartPixel g(d, 64, 1);
    g.begin();
    SPEffects e(id, 128, inten);
    e.begin(g, 0);
    minPos = 1000;
    maxPos = -1;
    moves = 0;
    int last = -1;
    uint32_t t = 0;
    for (int f = 0; f < frames; f++)
    {
        e.draw(g, t += 25);
        int best = -1, bv = 0;
        for (int i = 0; i < 64; i++)
        {
            int v = SmartPixel::red(g.getPixelColor(i)) + SmartPixel::green(g.getPixelColor(i)) + SmartPixel::blue(g.getPixelColor(i));
            if (v > bv)
                bv = v, best = i;
        }
        if (best >= 0)
        {
            if (best < minPos)
                minPos = best;
            if (best > maxPos)
                maxPos = best;
            if (best != last)
                moves++;
            last = best;
        }
    }
}

static void testMotion()
{
    float lo, hi;
    int moves;
    // the bouncy and sweeping presets really travel the whole strip
    const int ids[] = {SP_FX_SCANNER, SP_FX_BOUNCE, SP_FX_ELASTIC, SP_FX_BACK, SP_FX_EASED, SP_FX_CHASE, SP_FX_COMET};
    for (int id : ids)
    {
        if (!SPEffects::isEnabled(id))
            continue;
        trackDot(id, 128, 400, lo, hi, moves);
        if (!(lo < 12 && hi > 50 && moves > 30))
            printf("  %s: lo=%.0f hi=%.0f moves=%d\n", SPEffects::name(id), lo, hi, moves);
        CHECK(lo < 12 && hi > 50 && moves > 30);
    }
    // one ball: it falls to the floor and comes back up several times
    if (SPEffects::isEnabled(SP_FX_BALLS))
    {
        trackDot(SP_FX_BALLS, 0, 600, lo, hi, moves);
        CHECK(lo <= 2 && hi >= 35 && moves > 40);
    }
    // reverse flips the direction of travel: a comet starts near the other end
    {
        MockDriver d(64);
        SmartPixel g(d, 64, 1);
        g.begin();
        SPEffects f(SP_FX_COMET, 128, 128), r(SP_FX_COMET, 128, 128);
        r.setReverse(true);
        f.begin(g, 0);
        r.begin(g, 0);
        f.draw(g, 0);
        for (int i = 1; i <= 20; i++)
            f.draw(g, i * 25);
        int fe = 0;
        for (int i = 0; i < 64; i++)
            if (g.getPixelColor(i))
                fe = i;
        r.draw(g, 0);
        for (int i = 1; i <= 20; i++)
            r.draw(g, i * 25);
        int rs = 63;
        for (int i = 63; i >= 0; i--)
            if (g.getPixelColor(i))
                rs = i;
        CHECK(fe < 32 && rs > 32);
    }
    // equalizer bars overshoot their target (springy), fire stays inside the panel and heats the bottom
    {
        MockDriver d(256);
        SmartPixel g(d, 16, 16);
        g.begin();
        SPEffects e(SP_FX_FIRE);
        if (!SPEffects::isEnabled(SP_FX_FIRE))
            e.setEffect(SP_FX_FLOW); // nothing to check for fire, the check below is then trivial
        e.begin(g, 0);
        uint32_t t = 0;
        for (int i = 0; i < 120; i++)
            e.draw(g, t += 25);
        int bottom = 0, top = 0;
        for (int x = 0; x < 16; x++)
        {
            bottom += g.getPixel(x, 15) != 0;
            top += g.getPixel(x, 0) != 0;
        }
        if (SPEffects::isEnabled(SP_FX_FIRE))
            CHECK(bottom > 8 && top < bottom);
    }
}

static void testPlayerExtras()
{
    MockDriver d(16);
    SmartPixel g(d, 16, 1);
    g.begin();
    SPEffects a(SP_FX_SOLID), b(SP_FX_BLINK), c(SP_FX_FLOW);
    a.setColor(SP_RED);
    b.setColor(SP_GREEN);
    c.setColor(SP_BLUE);

    SPPlayer p(g);
    p.add(a, 1000);
    p.add(b, 1000);
    p.add(c, 1000);
    CHECK(p.size() == 3 && p.index() == 0);
    p.update(0);
    p.next();
    p.update(10);
    CHECK(p.index() == 1);
    p.previous();
    p.update(20);
    CHECK(p.index() == 0);
    p.previous();
    p.update(30);
    CHECK(p.index() == 2);

    // with a transition the picture fades to black, then the next one fades in
    SPPlayer q(g);
    SPEffects s1(SP_FX_SOLID), s2(SP_FX_SOLID);
    s1.setColor(SP_RED);
    s2.setColor(SP_GREEN);
    q.add(s1, 1000);
    q.add(s2, 1000);
    q.setTransition(400);
    uint8_t minFade = 255;
    bool sawSecond = false, fadedIn = false;
    int lastIndex = 0;
    for (uint32_t t = 0; t < 1900; t += 25)
    {
        q.update(t);
        if (q.index() == 1)
        {
            sawSecond = true;
            if (lastIndex == 0)
                CHECK(g.getFade() < 255); // the new one starts dark
            if (g.getFade() == 255)
                fadedIn = true;
        }
        lastIndex = q.index();
        if (g.getFade() < minFade)
            minFade = g.getFade();
    }
    CHECK(minFade < 40 && sawSecond && fadedIn && g.getFade() == 255);

    // shuffle never repeats the same entry back to back and visits all of them
    SPPlayer r(g);
    r.add(a);
    r.add(b);
    r.add(c);
    r.setShuffle(true);
    r.update(0);
    int seen[3] = {0, 0, 0};
    int prev = r.index();
    bool repeat = false;
    for (int i = 0; i < 60; i++)
    {
        r.next();
        r.update(100 + i);
        if ((int)r.index() == prev)
            repeat = true;
        prev = r.index();
        seen[prev]++;
    }
    CHECK(!repeat && seen[0] && seen[1] && seen[2]);
}

int main()
{
    testLayouts();
    testStripApi();
    testRGBW();
    testDrawing();
    testOutput();
    testLayoutChange();
    testAnimations();
    testEasing();
    testPalettes();
    testCoreExtras();
    testEffects();
    testMotion();
    testPlayerExtras();
    printf("%d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}

#include "SmartPixelEffects.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const float kPi = 3.14159265f;
static const float kTau = 6.28318531f;

// names, default palettes and the enabled flags all live in flash
#define SP_FX_STR(id, n, p) static const char kFxName_##id[] PROGMEM = n;
SP_EFFECT_LIST(SP_FX_STR)
#undef SP_FX_STR
#define SP_FX_PTR(id, n, p) kFxName_##id,
static const char *const kNames[SP_FX_COUNT] PROGMEM = {SP_EFFECT_LIST(SP_FX_PTR)};
#undef SP_FX_PTR
#define SP_FX_EN(id, n, p) (uint8_t)(SP_FX_ON_##id),
static const uint8_t PROGMEM kEnabled[SP_FX_COUNT] = {SP_EFFECT_LIST(SP_FX_EN)};
#undef SP_FX_EN
#define SP_FX_PAL(id, n, p) (uint8_t)SP_PAL_##p,
static const uint8_t PROGMEM kDefaultPal[SP_FX_COUNT] = {SP_EFFECT_LIST(SP_FX_PAL)};
#undef SP_FX_PAL

// Small helpers

static inline uint8_t spU8(float v)
{
    return v <= 0.0f ? 0 : (v >= 255.0f ? 255 : (uint8_t)(v + 0.5f));
}

static inline uint8_t wrap8(float v)
{
    return (uint8_t)(int32_t)floorf(v);
}

static inline float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float maxf(float a, float b)
{
    return a > b ? a : b;
}

static inline float minf(float a, float b)
{
    return a < b ? a : b;
}

static inline float randf()
{
    return SmartPixel::rnd(1000) / 1000.0f;
}

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dUL;
    x ^= x >> 15;
    x *= 0x846ca68bUL;
    x ^= x >> 16;
    return x;
}

static float hashf(int32_t x, int32_t y = 0)
{
    return (hash32((uint32_t)x * 73856093UL ^ (uint32_t)y * 19349663UL) & 0xFFFF) / 65535.0f;
}

static float smooth(float t)
{
    return t * t * (3.0f - 2.0f * t);
}

static float noise1(float x)
{
    int32_t i = (int32_t)floorf(x);
    float f = smooth(x - i);
    return hashf(i) * (1.0f - f) + hashf(i + 1) * f;
}

static float noise2(float x, float y)
{
    int32_t ix = (int32_t)floorf(x), iy = (int32_t)floorf(y);
    float fx = smooth(x - ix), fy = smooth(y - iy);
    float a = hashf(ix, iy) * (1.0f - fx) + hashf(ix + 1, iy) * fx;
    float b = hashf(ix, iy + 1) * (1.0f - fx) + hashf(ix + 1, iy + 1) * fx;
    return a * (1.0f - fy) + b * fy;
}

// Compares a name from RAM with one in flash, ignoring case; spaces and underscores count as the same
static bool sameName(const char *a, const char *b)
{
    for (;; a++, b++)
    {
        char x = *a, y = (char)pgm_read_byte(b);
        if (x >= 'A' && x <= 'Z')
            x += 32;
        if (y >= 'A' && y <= 'Z')
            y += 32;
        if (x == '_')
            x = ' ';
        if (y == '_')
            y = ' ';
        if (x != y)
            return false;
        if (!x)
            return true;
    }
}

// Setup

static uint8_t firstEnabled(uint8_t wanted)
{
    for (uint8_t i = 0; i < SP_FX_COUNT; i++)
    {
        uint8_t id = (wanted + i) % SP_FX_COUNT;
        if (pgm_read_byte(&kEnabled[id]))
            return id;
    }
    return 0;
}

SPEffects::SPEffects(uint8_t effect, uint8_t speed, uint8_t intensity, uint16_t frameMs)
    : SPAnimation(frameMs), fx(firstEnabled(effect < SP_FX_COUNT ? effect : 0)), spd(speed), inten(intensity), palId(SP_PAL_AUTO),
      easeType(SP_EASE_INOUT_CUBIC), nCustom(0), rev(false), c1(SP_RED), c2(SP_BLUE), c3(SP_GREEN), bg(SP_BLACK), lastNow(0), vt(0), acc(0),
      dtv(0), tickAcc(0), first(true), needInit(true), buf(NULL), bufSize(0), initW(0), initH(0)
{
    memset(&s, 0, sizeof(s));
}

SPEffects::~SPEffects()
{
    free(buf);
}

bool SPEffects::isEnabled(uint8_t id)
{
    return id < SP_FX_COUNT && pgm_read_byte(&kEnabled[id]);
}

SPName SPEffects::name(uint8_t id)
{
    static const char kUnknown[] PROGMEM = "?";
    return SP_NAME(id < SP_FX_COUNT ? (const char *)pgm_read_ptr(&kNames[id]) : kUnknown);
}

int16_t SPEffects::find(const char *n)
{
    if (!n)
        return -1;
    for (uint8_t i = 0; i < SP_FX_COUNT; i++)
        if (isEnabled(i) && sameName(n, (const char *)pgm_read_ptr(&kNames[i])))
            return i;
    return -1;
}

uint8_t SPEffects::defaultPalette(uint8_t id)
{
    return id < SP_FX_COUNT ? pgm_read_byte(&kDefaultPal[id]) : 0;
}

void SPEffects::setEffect(uint8_t id)
{
    if (!isEnabled(id))
        return;
    fx = id;
    needInit = true;
}

void SPEffects::next()
{
    setEffect(firstEnabled((fx + 1) % SP_FX_COUNT));
}

void SPEffects::previous()
{
    for (uint8_t i = 1; i <= SP_FX_COUNT; i++)
    {
        uint8_t id = (fx + SP_FX_COUNT - i) % SP_FX_COUNT;
        if (isEnabled(id))
        {
            setEffect(id);
            return;
        }
    }
}

void SPEffects::randomEffect()
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < SP_FX_COUNT; i++)
        n += isEnabled(i) && i != fx;
    if (!n)
        return;
    uint8_t k = (uint8_t)SmartPixel::rnd(n);
    for (uint8_t i = 0; i < SP_FX_COUNT; i++)
        if (isEnabled(i) && i != fx && !k--)
        {
            setEffect(i);
            return;
        }
}

void SPEffects::start(SmartPixel &g, uint32_t now)
{
    (void)g;
    lastNow = now;
    vt = 0;
    acc = 0;
    dtv = 0;
    tickAcc = 0;
    first = true;
    needInit = true;
}

bool SPEffects::allocBuf(size_t bytes)
{
    if (bytes != bufSize)
    {
        free(buf);
        buf = bytes ? (uint8_t *)calloc(bytes, 1) : NULL;
        bufSize = buf ? bytes : 0;
    }
    else if (buf)
    {
        memset(buf, 0, bytes);
    }
    return buf != NULL || bytes == 0;
}

// Time and colors

float SPEffects::speedFactor() const
{
    float f = spd / 128.0f;
    return f * f;
}

uint8_t SPEffects::ticks(uint16_t period)
{
    if (!period)
        return 0;
    tickAcc += dtv;
    uint8_t n = 0;
    while (tickAcc >= period && n < 8)
    {
        tickAcc -= period;
        n++;
    }
    if (tickAcc >= period)
        tickAcc = 0;
    return n;
}

SPColor SPEffects::col(uint8_t pos) const
{
    if (nCustom)
    {
        uint16_t p = (uint16_t)pos * nCustom;
        uint8_t seg = p >> 8, t = p & 255;
        SPColor a = seg == 0 ? c1 : (seg == 1 ? c2 : c3);
        uint8_t nx = (seg + 1) % nCustom;
        SPColor b = nx == 0 ? c1 : (nx == 1 ? c2 : c3);
        return SmartPixel::mix(a, b, t);
    }
    return SPPalettes::color(getPalette(), pos);
}

SPColor SPEffects::ramp(uint8_t v) const
{
    if (nCustom)
    {
        if (v < 128)
            return SmartPixel::mix(bg, c1, v * 2);
        return SmartPixel::mix(c1, nCustom >= 2 ? c2 : (SPColor)SP_WHITE, (v - 128) * 2);
    }
    return SPPalettes::ramp(getPalette(), v);
}

SPColor SPEffects::mainColor() const
{
    return nCustom ? c1 : col((uint8_t)(vt >> 5));
}

SPColor SPEffects::mainOr(SPColor dflt) const
{
    return (nCustom || palId != SP_PAL_AUTO) ? mainColor() : dflt;
}

SPColor SPEffects::pick(uint32_t n) const
{
    if (nCustom)
    {
        uint8_t i = n % nCustom;
        return i == 0 ? c1 : (i == 1 ? c2 : c3);
    }
    return col((uint8_t)(n * 97));
}

void SPEffects::pairFixed(SPColor &a, SPColor &b) const
{
    if (nCustom)
    {
        a = c1;
        b = nCustom >= 2 ? c2 : c1;
    }
    else
    {
        a = col(0);
        b = col(128);
    }
}

// Drawing helpers

void SPEffects::fadeBy(SmartPixel &g, float keep)
{
    if (!dtv)
        return;
    float k = dtv == 25 ? keep : powf(keep, dtv / 25.0f);
    int a = (int)((1.0f - k) * 256.0f + 0.5f);
    uint8_t amount = a > 255 ? 255 : (a < 0 ? 0 : (uint8_t)a);
    if (!bg)
    {
        g.fade(amount);
        return;
    }
    // trails fade into the background, not into black
    for (uint32_t i = 0; i < g.numPixels(); i++)
        g.setPixelColor(i, SmartPixel::mix(g.getPixelColor(i), bg, amount));
}

void SPEffects::addAt(SmartPixel &g, int32_t i, SPColor c, bool ring)
{
    int32_t n = g.numPixels();
    if (ring)
    {
        i %= n;
        if (i < 0)
            i += n;
    }
    else if (i < 0 || i >= n)
    {
        return;
    }
    g.addPixelColor((uint16_t)i, c);
}

void SPEffects::plot1(SmartPixel &g, float pos, SPColor c, bool ring)
{
    float fl = floorf(pos);
    float fr = pos - fl;
    int32_t i = (int32_t)fl;
    addAt(g, i, SmartPixel::scale(c, spU8((1.0f - fr) * 255.0f)), ring);
    addAt(g, i + 1, SmartPixel::scale(c, spU8(fr * 255.0f)), ring);
}

// A bright head with a fading tail behind it. dir 1 means the head moves toward higher LEDs.
void SPEffects::trail(SmartPixel &g, float head, float len, SPColor c, bool ring, int dir)
{
    if (len < 1.0f)
        len = 1.0f;
    int32_t base = (int32_t)floorf(head);
    float fr = head - base;
    int32_t span = (int32_t)len + 1;
    for (int32_t j = -1; j <= span; j++)
    {
        float d = dir > 0 ? fr + j : j - fr;
        if (d <= -1.0f || d >= len)
            continue;
        float v;
        if (d < 0.0f)
            v = 1.0f + d;
        else
        {
            v = 1.0f - d / len;
            v *= v;
        }
        addAt(g, dir > 0 ? base - j : base + j, SmartPixel::scale(c, spU8(v * 255.0f)), ring);
    }
}

// Light spread over the four pixels around a fractional x,y
void SPEffects::splat(SmartPixel &g, float x, float y, SPColor c)
{
    int16_t ix = (int16_t)floorf(x), iy = (int16_t)floorf(y);
    float fx = x - ix, fy = y - iy;
    g.addPixel(ix, iy, SmartPixel::scale(c, spU8((1 - fx) * (1 - fy) * 255.0f)));
    g.addPixel(ix + 1, iy, SmartPixel::scale(c, spU8(fx * (1 - fy) * 255.0f)));
    g.addPixel(ix, iy + 1, SmartPixel::scale(c, spU8((1 - fx) * fy * 255.0f)));
    g.addPixel(ix + 1, iy + 1, SmartPixel::scale(c, spU8(fx * fy * 255.0f)));
}

void SPEffects::lineDims(const SmartPixel &g, uint16_t &cols, uint16_t &rows) const
{
    if (g.height() == 1 && g.width() > 1)
    {
        cols = 1;
        rows = g.numPixels();
    }
    else
    {
        cols = g.width();
        rows = g.height();
    }
}

void SPEffects::setRC(SmartPixel &g, uint16_t c, int32_t row, SPColor color)
{
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    if (c >= cols || row < 0 || row >= rows)
        return;
    bool up = !rev;
    if (g.height() == 1 && g.width() > 1)
        g.setPixelColor(up ? row : rows - 1 - row, color);
    else
        g.drawPixel(c, up ? g.height() - 1 - row : row, color);
}

void SPEffects::addRC(SmartPixel &g, uint16_t c, int32_t row, SPColor color)
{
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    if (c >= cols || row < 0 || row >= rows)
        return;
    bool up = !rev;
    if (g.height() == 1 && g.width() > 1)
        g.addPixelColor(up ? row : rows - 1 - row, color);
    else
        g.addPixel(c, up ? g.height() - 1 - row : row, color);
}

// Init and dispatch

void SPEffects::init(SmartPixel &g)
{
    uint16_t W = g.width(), H = g.height();
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    initW = W;
    initH = H;
    memset(&s, 0, sizeof(s));
    tickAcc = 0;

    switch (fx)
    {
#if SP_FX_ON_FIRE
    case SP_FX_FIRE:
        allocBuf((size_t)cols * rows);
        break;
#endif
#if SP_FX_ON_MATRIX || SP_FX_ON_RAIN || SP_FX_ON_SNOW
    case SP_FX_MATRIX:
    case SP_FX_RAIN:
    case SP_FX_SNOW:
        if (allocBuf((size_t)cols * 2 * sizeof(float)))
        {
            float *d = (float *)buf;
            for (uint16_t i = 0; i < cols; i++)
                d[i] = -1.0f;
        }
        break;
#endif
#if SP_FX_ON_EQUALIZER
    case SP_FX_EQUALIZER:
        allocBuf((size_t)cols * 6 * sizeof(float));
        break;
#endif
#if SP_FX_ON_LIFE
    case SP_FX_LIFE:
        if (allocBuf((size_t)W * H * 2))
        {
            for (size_t i = 0; i < (size_t)W * H; i++)
                buf[i] = SmartPixel::rnd(100) < 30 ? 1 : 0;
        }
        break;
#endif
#if SP_FX_ON_BALLS
    case SP_FX_BALLS:
        for (uint8_t i = 0; i < 8; i++)
            s.balls.h[i] = 0.3f + 0.7f * randf();
        allocBuf(0);
        break;
#endif
#if SP_FX_ON_BALLS_2D
    case SP_FX_BALLS_2D:
    {
        float M = (float)(W > H ? W : H);
        for (uint8_t i = 0; i < 4; i++)
        {
            s.balls2d.x[i] = W > 1 ? randf() * (W - 1) : 0;
            s.balls2d.y[i] = H > 1 ? randf() * (H - 1) : 0;
            float sp = M * (0.35f + 0.5f * randf());
            float a = randf() * kTau;
            s.balls2d.vx[i] = W > 1 ? cosf(a) * sp : 0;
            s.balls2d.vy[i] = H > 1 ? sinf(a) * sp : 0;
        }
        allocBuf(0);
        break;
    }
#endif
#if SP_FX_ON_LAVA_LAMP
    case SP_FX_LAVA_LAMP:
    {
        float M = (float)(W > H ? W : H);
        for (uint8_t i = 0; i < 3; i++)
        {
            Blob &b = s.blobs.b[i];
            b.x = W > 1 ? randf() * (W - 1) : 0;
            b.y = H > 1 ? randf() * (H - 1) : 0;
            float sp = M * (0.08f + 0.1f * randf());
            float a = randf() * kTau;
            b.vx = cosf(a) * sp;
            b.vy = sinf(a) * sp;
            b.r = maxf(1.5f, M * (0.15f + 0.12f * randf()));
        }
        allocBuf(0);
        break;
    }
#endif
#if SP_FX_ON_FIREWORKS
    case SP_FX_FIREWORKS:
        s.fw.stage = 2;
        s.fw.wait = 0.3f;
        allocBuf(0);
        break;
#endif
#if SP_FX_ON_LIGHTNING
    case SP_FX_LIGHTNING:
        s.lightning.nextAt = vt + 500;
        allocBuf(0);
        break;
#endif
    default:
        allocBuf(0);
        break;
    }
    g.fill(bg);
}

void SPEffects::draw(SmartPixel &g, uint32_t now)
{
    if (!g.getPixels() || !g.numPixels())
        return;

    uint32_t real = first ? 0 : (uint32_t)(now - lastNow);
    lastNow = now;
    if (real > 250)
        real = 250;
    acc += real * speedFactor();
    uint32_t whole = (uint32_t)acc;
    acc -= whole;
    dtv = (uint16_t)whole;
    vt += whole;

    if (needInit || g.width() != initW || g.height() != initH)
    {
        init(g);
        needInit = false;
    }

    switch (fx)
    {
#if SP_FX_ON_SOLID
    case SP_FX_SOLID:
        fxSolid(g);
        break;
#endif
#if SP_FX_ON_BLINK
    case SP_FX_BLINK:
        fxBlink(g);
        break;
#endif
#if SP_FX_ON_BREATHE
    case SP_FX_BREATHE:
        fxBreathe(g);
        break;
#endif
#if SP_FX_ON_STROBE
    case SP_FX_STROBE:
        fxStrobe(g);
        break;
#endif
#if SP_FX_ON_HEARTBEAT
    case SP_FX_HEARTBEAT:
        fxHeartbeat(g);
        break;
#endif
#if SP_FX_ON_COLOR_CYCLE
    case SP_FX_COLOR_CYCLE:
        fxColorCycle(g);
        break;
#endif
#if SP_FX_ON_WIPE
    case SP_FX_WIPE:
        fxWipe(g);
        break;
#endif
#if SP_FX_ON_RAINBOW
    case SP_FX_RAINBOW:
        fxRainbow(g);
        break;
#endif
#if SP_FX_ON_FLOW
    case SP_FX_FLOW:
        fxFlow(g);
        break;
#endif
#if SP_FX_ON_GLITTER
    case SP_FX_GLITTER:
        fxGlitter(g);
        break;
#endif
#if SP_FX_ON_THEATER
    case SP_FX_THEATER:
        fxTheater(g, false);
        break;
#endif
#if SP_FX_ON_THEATER_RAINBOW
    case SP_FX_THEATER_RAINBOW:
        fxTheater(g, true);
        break;
#endif
#if SP_FX_ON_CHASE
    case SP_FX_CHASE:
        fxChase(g);
        break;
#endif
#if SP_FX_ON_COMET
    case SP_FX_COMET:
        fxComet(g);
        break;
#endif
#if SP_FX_ON_SCANNER
    case SP_FX_SCANNER:
        fxScanner(g, false);
        break;
#endif
#if SP_FX_ON_DUAL_SCANNER
    case SP_FX_DUAL_SCANNER:
        fxScanner(g, true);
        break;
#endif
#if SP_FX_ON_RUNNING
    case SP_FX_RUNNING:
        fxRunning(g);
        break;
#endif
#if SP_FX_ON_BOUNCE
    case SP_FX_BOUNCE:
        fxEased(g, SP_EASE_OUT_BOUNCE);
        break;
#endif
#if SP_FX_ON_ELASTIC
    case SP_FX_ELASTIC:
        fxEased(g, SP_EASE_OUT_ELASTIC);
        break;
#endif
#if SP_FX_ON_BACK
    case SP_FX_BACK:
        fxEased(g, SP_EASE_INOUT_BACK);
        break;
#endif
#if SP_FX_ON_EASED
    case SP_FX_EASED:
        fxEased(g, easeType);
        break;
#endif
#if SP_FX_ON_BALLS
    case SP_FX_BALLS:
        fxBalls(g);
        break;
#endif
#if SP_FX_ON_BALLS_2D
    case SP_FX_BALLS_2D:
        fxBalls2D(g);
        break;
#endif
#if SP_FX_ON_EQUALIZER
    case SP_FX_EQUALIZER:
        fxEqualizer(g);
        break;
#endif
#if SP_FX_ON_TWINKLE
    case SP_FX_TWINKLE:
        fxTwinkle(g);
        break;
#endif
#if SP_FX_ON_SPARKLE
    case SP_FX_SPARKLE:
        fxSparkle(g);
        break;
#endif
#if SP_FX_ON_CONFETTI
    case SP_FX_CONFETTI:
        fxConfetti(g);
        break;
#endif
#if SP_FX_ON_SHIMMER
    case SP_FX_SHIMMER:
        fxShimmer(g);
        break;
#endif
#if SP_FX_ON_METEOR
    case SP_FX_METEOR:
        fxMeteor(g);
        break;
#endif
#if SP_FX_ON_FIREWORKS
    case SP_FX_FIREWORKS:
        fxFireworks(g);
        break;
#endif
#if SP_FX_ON_LIGHTNING
    case SP_FX_LIGHTNING:
        fxLightning(g);
        break;
#endif
#if SP_FX_ON_POLICE
    case SP_FX_POLICE:
        fxPolice(g);
        break;
#endif
#if SP_FX_ON_CANDLE
    case SP_FX_CANDLE:
        fxCandle(g);
        break;
#endif
#if SP_FX_ON_RIPPLE
    case SP_FX_RIPPLE:
        fxRipple(g);
        break;
#endif
#if SP_FX_ON_WAVES
    case SP_FX_WAVES:
        fxWaves(g);
        break;
#endif
#if SP_FX_ON_PLASMA
    case SP_FX_PLASMA:
        fxPlasma(g);
        break;
#endif
#if SP_FX_ON_NOISE
    case SP_FX_NOISE:
        fxNoise(g);
        break;
#endif
#if SP_FX_ON_LAVA_LAMP
    case SP_FX_LAVA_LAMP:
        fxLavaLamp(g);
        break;
#endif
#if SP_FX_ON_RADIAL
    case SP_FX_RADIAL:
        fxRadial(g);
        break;
#endif
#if SP_FX_ON_SWIRL
    case SP_FX_SWIRL:
        fxSwirl(g);
        break;
#endif
#if SP_FX_ON_FIRE
    case SP_FX_FIRE:
        fxFire(g);
        break;
#endif
#if SP_FX_ON_MATRIX
    case SP_FX_MATRIX:
        fxDrops(g);
        break;
#endif
#if SP_FX_ON_RAIN
    case SP_FX_RAIN:
        fxDrops(g);
        break;
#endif
#if SP_FX_ON_SNOW
    case SP_FX_SNOW:
        fxDrops(g);
        break;
#endif
#if SP_FX_ON_CHECKERS
    case SP_FX_CHECKERS:
        fxCheckers(g);
        break;
#endif
#if SP_FX_ON_DNA
    case SP_FX_DNA:
        fxDna(g);
        break;
#endif
#if SP_FX_ON_LIFE
    case SP_FX_LIFE:
        fxLife(g);
        break;
#endif
    default:
        break;
    }
    first = false;
}

// Basic presets

void SPEffects::fxSolid(SmartPixel &g)
{
    g.fill(mainColor());
}

void SPEffects::fxBlink(SmartPixel &g)
{
    bool on = ph(1000) < iv(0.15f, 0.85f);
    g.fill(on ? mainColor() : bg);
}

void SPEffects::fxBreathe(SmartPixel &g)
{
    float v = (1.0f - cosf(kTau * ph(3200))) * 0.5f;
    g.fill(SmartPixel::mix(bg, mainColor(), spU8(v * 255.0f)));
}

void SPEffects::fxStrobe(SmartPixel &g)
{
    uint32_t period = (uint32_t)iv(500.0f, 70.0f);
    bool on = (vt % period) < 40;
    g.fill(on ? mainOr(SP_WHITE) : bg);
}

void SPEffects::fxHeartbeat(SmartPixel &g)
{
    float t = ph(1200);
    float a = (t - 0.08f) / 0.05f, b = (t - 0.30f) / 0.06f;
    float v = expf(-a * a) + 0.65f * expf(-b * b);
    g.fill(SmartPixel::mix(bg, mainOr(SP_RED), spU8(clampf(v, 0.0f, 1.0f) * 255.0f)));
}

void SPEffects::fxColorCycle(SmartPixel &g)
{
    g.fill(col(spU8(phr(8000) * 255.0f)));
}

void SPEffects::fxWipe(SmartPixel &g)
{
    int32_t N = g.numPixels();
    uint32_t k = vt / 2000;
    float front = ph(2000) * N;
    SPColor cur = pick(k), prev = k ? pick(k - 1) : bg;
    for (int32_t i = 0; i < N; i++)
        g.setPixelColor((uint16_t)(rev ? N - 1 - i : i), i < front ? cur : prev);
}

void SPEffects::fxRainbow(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float reps = iv(0.4f, 2.5f);
    float shift = phr(6000) * 256.0f;
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float u = (x + 0.5f) / W + (y + 0.5f) / H;
            g.drawPixel(x, y, col(wrap8(u * 0.5f * reps * 256.0f - shift)));
        }
    }
}

void SPEffects::fxFlow(SmartPixel &g)
{
    int32_t N = g.numPixels();
    float reps = iv(0.25f, 3.0f);
    float shift = phr(6000) * 256.0f;
    for (int32_t i = 0; i < N; i++)
        g.setPixelColor(i, col(wrap8((float)i / N * reps * 256.0f - shift)));
}

void SPEffects::fxGlitter(SmartPixel &g)
{
    fxFlow(g);
    int32_t N = g.numPixels();
    int32_t n = 1 + (int32_t)(N * inten / (255 * 20));
    for (int32_t k = 0; k < n; k++)
        g.setPixelColor(SmartPixel::rnd(N), SP_WHITE);
}

void SPEffects::fxTheater(SmartPixel &g, bool rainbow)
{
    int32_t N = g.numPixels();
    int sp = 3 + (inten >> 6);
    int step = (int)((vt / (rainbow ? 100 : 120)) % sp);
    if (rev)
        step = (sp - step) % sp;
    SPColor main = mainColor();
    uint8_t shift = (uint8_t)(vt >> 4);
    for (int32_t i = 0; i < N; i++)
    {
        if ((i + step) % sp == 0)
            g.setPixelColor(i, rainbow ? col((uint8_t)(i * 256 / N + shift)) : main);
        else
            g.setPixelColor(i, bg);
    }
}

// Chase, scanner, eased and bouncing

void SPEffects::fxChase(SmartPixel &g)
{
    int32_t N = g.numPixels();
    int dir = rev ? -1 : 1;
    float head = phr(2400) * N;
    float maxLen = minf(N / 3.0f, 40.0f);
    g.fill(bg);
    trail(g, head, iv(3.0f, maxf(3.0f, maxLen)), mainColor(), true, dir);
}

void SPEffects::fxComet(SmartPixel &g)
{
    int32_t N = g.numPixels();
    float len = iv(4.0f, maxf(6.0f, N * 0.4f));
    float travel = ph(2200) * (N + len);
    int dir = rev ? -1 : 1;
    float head = dir > 0 ? travel : (N - 1) - travel;
    g.fill(bg);
    trail(g, head, len, mainColor(), false, dir);
}

void SPEffects::fxScanner(SmartPixel &g, bool dual)
{
    int32_t N = g.numPixels();
    float p = ph(2000);
    float tri = p < 0.5f ? p * 2.0f : 2.0f - 2.0f * p;
    float head = (0.5f - 0.5f * cosf(kPi * tri)) * (N - 1);
    int dir = p < 0.5f ? 1 : -1;
    if (rev)
    {
        head = (N - 1) - head;
        dir = -dir;
    }
    float len = iv(3.0f, maxf(4.0f, N * 0.25f));
    g.fill(bg);
    if (!dual)
    {
        trail(g, head, len, mainOr(SP_RED), false, dir);
    }
    else
    {
        SPColor a, b;
        pairFixed(a, b);
        trail(g, head, len, a, false, dir);
        trail(g, (N - 1) - head, len, b, false, -dir);
    }
}

void SPEffects::fxRunning(SmartPixel &g)
{
    int32_t N = g.numPixels();
    float lambda = iv(24.0f, 4.0f);
    float shift = ph(1000) * (rev ? 1.0f : -1.0f);
    SPColor c = mainColor();
    for (int32_t i = 0; i < N; i++)
    {
        float v = 0.5f + 0.5f * sinf(kTau * (i / lambda + shift));
        g.setPixelColor(i, SmartPixel::mix(bg, c, spU8(v * 255.0f)));
    }
}

// A dot that travels along the chain following an easing curve, there and back again
void SPEffects::fxEased(SmartPixel &g, uint8_t ease)
{
    if (still())
        return;
    int32_t N = g.numPixels();
    float p = ph(3600);
    float q = p < 0.5f ? p * 2.0f : (p - 0.5f) * 2.0f;
#if SP_FX_ON_ELASTIC || SP_FX_ON_BACK || SP_FX_ON_EASED
    float e = SPEasing::apply(ease, q);
#else
    float e = SPEasing::outBounce(q);
    (void)ease;
#endif
    float x = p < 0.5f ? e : 1.0f - e;
    if (rev)
        x = 1.0f - x;
    float m = (N - 1) * 0.06f;
    float pos = clampf(m + x * ((N - 1) - 2.0f * m), 0.0f, (float)(N - 1));

    fadeBy(g, iv(0.55f, 0.88f));
    SPColor c = mainColor();
    if (!s.prev.valid)
        s.prev.pos = pos;
    float dist = fabsf(pos - s.prev.pos);
    int steps = (int)ceilf(dist);
    if (steps < 1)
        steps = 1;
    for (int k = 1; k <= steps; k++)
        plot1(g, s.prev.pos + (pos - s.prev.pos) * k / steps, c, false);
    s.prev.pos = pos;
    s.prev.valid = true;
}

// Balls dropped with gravity that lose some energy on every bounce
void SPEffects::fxBalls(SmartPixel &g)
{
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    uint8_t n = 1 + inten / 36;
    if (n > 8)
        n = 8;
    const float G = 2.4f;
    float dt = dtv / 1000.0f;
    int steps = (int)ceilf(dt / 0.004f);
    if (steps < 1)
        steps = 1;
    float sdt = dt / steps;
    for (uint8_t i = 0; i < n; i++)
    {
        float restitution = 0.80f + 0.05f * (i % 4);
        float drop = 0.6f + 0.4f * (((i * 37) % 100) / 100.0f);
        float &h = s.balls.h[i];
        float &v = s.balls.v[i];
        for (int k = 0; k < steps && dt > 0; k++)
        {
            v -= G * sdt;
            h += v * sdt;
            if (h <= 0.0f)
            {
                h = 0.0f;
                v = -v * restitution;
                if (v < 0.35f)
                {
                    h = drop;
                    v = 0.0f;
                }
            }
        }
    }
    g.fill(bg);
    for (uint8_t i = 0; i < n; i++)
    {
        uint16_t c = cols > n ? (uint16_t)(((uint32_t)(i * 2 + 1) * cols) / (n * 2)) : (uint16_t)(i % cols);
        float r = s.balls.h[i] * (rows - 1);
        int32_t lo = (int32_t)floorf(r);
        float fr = r - lo;
        SPColor color = pick(i);
        addRC(g, c, lo, SmartPixel::scale(color, spU8((1.0f - fr) * 255.0f)));
        addRC(g, c, lo + 1, SmartPixel::scale(color, spU8(fr * 255.0f)));
    }
}

void SPEffects::fxBalls2D(SmartPixel &g)
{
    if (still())
        return;
    int W = g.width(), H = g.height();
    uint8_t n = 1 + inten / 64;
    if (n > 4)
        n = 4;
    float dt = dtv / 1000.0f;
    for (uint8_t i = 0; i < n; i++)
    {
        float &x = s.balls2d.x[i], &y = s.balls2d.y[i], &vx = s.balls2d.vx[i], &vy = s.balls2d.vy[i];
        x += vx * dt;
        y += vy * dt;
        if (x < 0)
        {
            x = -x;
            vx = -vx;
        }
        if (x > W - 1)
        {
            x = 2.0f * (W - 1) - x;
            vx = -vx;
        }
        if (y < 0)
        {
            y = -y;
            vy = -vy;
        }
        if (y > H - 1)
        {
            y = 2.0f * (H - 1) - y;
            vy = -vy;
        }
        x = clampf(x, 0.0f, (float)(W - 1));
        y = clampf(y, 0.0f, (float)(H - 1));
    }
    fadeBy(g, 0.72f);
    for (uint8_t i = 0; i < n; i++)
        splat(g, s.balls2d.x[i], s.balls2d.y[i], pick(i));
}

// Bars that jump to random heights with a springy overshoot, and a peak marker that falls slowly
void SPEffects::fxEqualizer(SmartPixel &g)
{
    if (!buf)
        return;
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    float *st = (float *)buf;
    float dt = dtv / 1000.0f;
    int steps = (int)ceilf(dt / 0.004f);
    if (steps < 1)
        steps = 1;
    float sdt = dt / steps;
    float top = (float)rows;
    for (uint16_t c = 0; c < cols; c++)
    {
        float *p = st + c * 6;
        p[3] -= dtv;
        if (p[3] <= 0)
        {
            p[2] = top * (0.12f + 0.88f * randf());
            p[3] = 80.0f + 320.0f * (1.0f - inten / 400.0f) * randf();
        }
        for (int k = 0; k < steps && dt > 0; k++)
        {
            p[1] += (220.0f * (p[2] - p[0]) - 14.0f * p[1]) * sdt;
            p[0] += p[1] * sdt;
            if (p[0] < 0)
            {
                p[0] = 0;
                p[1] = -p[1] * 0.4f;
            }
            if (p[0] > top)
            {
                p[0] = top;
                p[1] = -p[1] * 0.4f;
            }
            if (p[0] >= p[4])
            {
                p[4] = p[0];
                p[5] = 0;
            }
            else
            {
                p[5] -= top * 3.0f * sdt;
                p[4] += p[5] * sdt;
                if (p[4] < p[0])
                    p[4] = p[0];
            }
        }
    }
    g.fill(bg);
    for (uint16_t c = 0; c < cols; c++)
    {
        float *p = st + c * 6;
        int32_t full = (int32_t)floorf(p[0]);
        for (int32_t r = 0; r < full && r < rows; r++)
            setRC(g, c, r, ramp((uint8_t)(rows > 1 ? r * 255 / (rows - 1) : 255)));
        if (full < rows)
        {
            float fr = p[0] - full;
            if (fr > 0.02f)
                setRC(g, c, full, SmartPixel::scale(ramp((uint8_t)(rows > 1 ? full * 255 / (rows - 1) : 255)), spU8(fr * 255.0f)));
        }
        int32_t pk = (int32_t)floorf(p[4]);
        if (pk >= full && pk < rows && p[4] > 0.5f)
            setRC(g, c, pk, SmartPixel::mix(ramp(255), SP_WHITE, 128));
    }
}

// Sparkles and light shows

void SPEffects::fxTwinkle(SmartPixel &g)
{
    if (still())
        return;
    int32_t N = g.numPixels();
    fadeBy(g, 0.80f);
    float e = N * iv(0.002f, 0.03f) * dtv / 25.0f;
    int n = (int)e;
    if (SmartPixel::rnd(1000) < (uint16_t)((e - n) * 1000.0f))
        n++;
    for (int k = 0; k < n; k++)
        g.setPixelColor(SmartPixel::rnd(N), col(SmartPixel::rnd(256)));
}

void SPEffects::fxSparkle(SmartPixel &g)
{
    if (still())
        return;
    int32_t N = g.numPixels();
    g.fill(bg);
    int32_t n = 1 + (int32_t)(N * inten / (255 * 24));
    SPColor c = mainOr(SP_WHITE);
    for (int32_t k = 0; k < n; k++)
        g.setPixelColor(SmartPixel::rnd(N), c);
}

void SPEffects::fxConfetti(SmartPixel &g)
{
    if (still())
        return;
    int32_t N = g.numPixels();
    fadeBy(g, 0.88f);
    float e = N * iv(0.003f, 0.04f) * dtv / 25.0f;
    int n = (int)e;
    if (SmartPixel::rnd(1000) < (uint16_t)((e - n) * 1000.0f))
        n++;
    for (int k = 0; k < n; k++)
        g.setPixelColor(SmartPixel::rnd(N), col((uint8_t)((vt >> 4) + SmartPixel::rnd(64))));
}

void SPEffects::fxShimmer(SmartPixel &g)
{
    int32_t N = g.numPixels();
    int expo = 2 + (inten >> 6);
    float t = (vt % 100000UL) / 1000.0f;
    for (int32_t i = 0; i < N; i++)
    {
        uint32_t h = hash32((uint32_t)i + 1u);
        float freq = (3 + (h & 255) * 9 / 255) / 10.0f;
        float phase = ((h >> 8) & 255) / 255.0f;
        float v = 0.5f + 0.5f * sinf(kTau * (t * freq + phase));
        float p = v;
        for (int k = 1; k < expo; k++)
            p *= v;
        g.setPixelColor(i, SmartPixel::mix(bg, col((uint8_t)(h >> 16)), spU8(p * 255.0f)));
    }
}

void SPEffects::fxMeteor(SmartPixel &g)
{
    if (still())
        return;
    int32_t N = g.numPixels();
    uint8_t k8 = spU8(iv(0.45f, 0.9f) * 255.0f);
    for (int32_t i = 0; i < N; i++)
        if (SmartPixel::rnd(10) > 3)
        {
            if (bg)
                g.setPixelColor(i, SmartPixel::mix(bg, g.getPixelColor(i), k8));
            else
                g.scalePixel(i, k8);
        }
    float head = phr(2500) * N;
    SPColor c = SmartPixel::mix(mainColor(), SP_WHITE, 90);
    if (s.prev.valid && fabsf(head - s.prev.pos) < N / 2.0f)
    {
        int steps = (int)ceilf(fabsf(head - s.prev.pos));
        if (steps < 1)
            steps = 1;
        for (int k = 1; k <= steps; k++)
            plot1(g, s.prev.pos + (head - s.prev.pos) * k / steps, c, true);
    }
    else
        plot1(g, head, c, true);
    s.prev.pos = head;
    s.prev.valid = true;
}

void SPEffects::fxFireworks(SmartPixel &g)
{
    if (still())
        return;
    int W = g.width(), H = g.height();
    float dt = dtv / 1000.0f;
    fadeBy(g, 0.78f);
    Fireworks &f = s.fw;
    if (f.stage == 2)
    {
        f.wait -= dt;
        if (f.wait <= 0)
        {
            f.x = (float)SmartPixel::rnd(W);
            f.y = (float)(H - 1);
            f.ty = H > 1 ? (H - 1) * (0.1f + 0.35f * randf()) : 0.0f;
            f.vy = (f.y - f.ty) / 0.8f;
            f.col = (uint8_t)SmartPixel::rnd(256);
            f.stage = 0;
        }
    }
    if (f.stage == 0)
    {
        f.y -= f.vy * dt;
        if (f.y <= f.ty)
        {
            f.y = f.ty;
            f.stage = 1;
            f.t = 0;
        }
        else
            splat(g, f.x, f.y, SmartPixel::mix(SP_WHITE, SP_YELLOW, 100));
    }
    if (f.stage == 1)
    {
        f.t += dt;
        const float life = 1.1f;
        float u = f.t / life;
        if (u >= 1.0f)
        {
            f.stage = 2;
            f.wait = 0.4f + randf();
        }
        else
        {
            float maxR = H > 1 ? maxf(2.0f, minf((float)W, (float)H) * 0.5f) : W * 0.25f;
            float r = maxR * (1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u));
            int K = 8 + inten / 16;
            SPColor c = SmartPixel::scale(col(f.col), spU8((1.0f - u) * 255.0f));
            for (int k = 0; k < K; k++)
            {
                float a = kTau * k / K;
                splat(g, f.x + cosf(a) * r, f.y + sinf(a) * r + (H > 1 ? H * 0.5f * u * u : 0.0f), c);
            }
        }
    }
}

void SPEffects::fxLightning(SmartPixel &g)
{
    int32_t N = g.numPixels();
    Lightning &l = s.lightning;
    SPColor c = mainOr(SmartPixel::Color(210, 220, 255));
    g.fill(bg);
    if (l.flashes == 0 && vt >= l.nextAt)
    {
        l.flashes = 1 + SmartPixel::rnd(4);
        l.on = true;
        l.timer = 20 + SmartPixel::rnd(40);
        l.bright = 140 + SmartPixel::rnd(115);
        l.segLen = (uint16_t)(N / 4 + SmartPixel::rnd(N / 2 + 1));
        if (l.segLen < 1)
            l.segLen = 1;
        l.segStart = (uint16_t)SmartPixel::rnd(N);
    }
    if (l.flashes > 0)
    {
        if (l.on)
        {
            g.fill(SmartPixel::scale(c, l.bright / 8));
            for (int32_t k = 0; k < l.segLen; k++)
                g.setPixelColor((uint16_t)((l.segStart + k) % N), SmartPixel::scale(c, l.bright));
            l.timer -= dtv;
            if (l.timer <= 0)
            {
                l.on = false;
                l.timer = 40 + SmartPixel::rnd(80);
                l.flashes--;
                if (l.flashes == 0)
                    l.nextAt = vt + (uint32_t)iv(3000.0f, 400.0f) + SmartPixel::rnd(1500);
            }
        }
        else
        {
            l.timer -= dtv;
            if (l.timer <= 0)
            {
                l.on = true;
                l.timer = 20 + SmartPixel::rnd(40);
                l.bright = 120 + SmartPixel::rnd(135);
            }
        }
    }
}

void SPEffects::fxPolice(SmartPixel &g)
{
    int32_t N = g.numPixels();
    float p = phr(900);
    int slot = (int)(p * 12);
    bool left = slot < 6 && !(slot & 1), right = slot >= 6 && !(slot & 1);
    SPColor a, b;
    pairFixed(a, b);
    for (int32_t i = 0; i < N; i++)
    {
        bool lowerHalf = i < N / 2;
        g.setPixelColor(i, lowerHalf ? (left ? a : bg) : (right ? b : bg));
    }
}

void SPEffects::fxCandle(SmartPixel &g)
{
    int32_t N = g.numPixels();
    float t = (vt % 1000000UL) * 0.012f;
    for (int32_t i = 0; i < N; i++)
    {
        float x = t + i * 0.61f;
        float v = 0.6f * noise1(x) + 0.4f * noise1(x * 2.3f + 7.0f);
        SPColor c = ramp(spU8(70.0f + 110.0f * v));
        g.setPixelColor(i, SmartPixel::scale(c, spU8(255.0f * (0.45f + 0.55f * v))));
    }
}

// Full panel presets

void SPEffects::fxRipple(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    Ripples &rp = s.ripples;
    float dt = dtv / 1000.0f;
    const float life = 2.0f;
    rp.nextIn -= dt;
    if (rp.nextIn <= 0)
    {
        for (uint8_t i = 0; i < 3; i++)
            if (!rp.r[i].on)
            {
                rp.r[i].on = true;
                rp.r[i].cx = randf() * (W - 1);
                rp.r[i].cy = randf() * (H - 1);
                rp.r[i].age = 0;
                rp.r[i].col = (uint8_t)((vt >> 3) + SmartPixel::rnd(80));
                break;
            }
        rp.nextIn = (0.25f + 1.0f * randf()) * (1.5f - inten / 255.0f);
    }
    g.fill(bg);
    float maxR = H > 1 ? (float)(W > H ? W : H) * 0.8f : W * 0.5f;
    for (uint8_t i = 0; i < 3; i++)
    {
        Rip &r = rp.r[i];
        if (!r.on)
            continue;
        r.age += dt;
        float u = r.age / life;
        if (u >= 1.0f)
        {
            r.on = false;
            continue;
        }
        float radius = maxR * (1.0f - (1.0f - u) * (1.0f - u));
        float fade = 1.0f - u;
        SPColor c = col(r.col);
        const float width = 1.2f;
        for (int y = 0; y < H; y++)
        {
            SP_YIELD();
            for (int x = 0; x < W; x++)
            {
                float d = fabsf(sqrtf((x - r.cx) * (x - r.cx) + (y - r.cy) * (y - r.cy)) - radius);
                if (d < width)
                    g.addPixel(x, y, SmartPixel::scale(c, spU8((1.0f - d / width) * fade * 255.0f)));
            }
        }
    }
}

void SPEffects::fxWaves(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float M = (float)(W > H ? W : H);
    float k = iv(1.0f, 4.0f);
    float t = (rev ? -1.0f : 1.0f) * ph(4000) * kTau;
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float a = sinf(x / M * kTau * k + t);
            float b = sinf(y / M * kTau * k * 0.8f - t * 0.7f + a);
            g.drawPixel(x, y, col(spU8((a + b + 2.0f) / 4.0f * 255.0f)));
        }
    }
}

void SPEffects::fxPlasma(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float M = (float)(W > H ? W : H);
    float k = iv(2.0f, 9.0f);
    float t = (vt % 100000UL) / 1000.0f * (rev ? -1.0f : 1.0f);
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float xs = x / M, ys = y / M;
            float v = sinf(xs * k * kPi + t * 1.1f) + sinf(ys * k * 0.8f * kPi + t * 1.7f) + sinf((xs + ys) * k * 0.6f * kPi + t * 0.9f) +
                      sinf(sqrtf(xs * xs + ys * ys) * k * 1.2f * kPi - t * 1.3f);
            g.drawPixel(x, y, col(spU8((v + 4.0f) / 8.0f * 255.0f)));
        }
    }
}

void SPEffects::fxNoise(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float sc = iv(0.15f, 0.6f);
    float t = (vt % 1000000UL) / 1000.0f * (rev ? -1.0f : 1.0f);
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float v = noise2(x * sc + t * 0.35f, y * sc - t * 0.22f);
            v = clampf((v - 0.5f) * 1.8f + 0.5f, 0.0f, 1.0f);
            g.drawPixel(x, y, col(spU8(v * 255.0f)));
        }
    }
}

void SPEffects::fxLavaLamp(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float dt = dtv / 1000.0f;
    for (uint8_t i = 0; i < 3; i++)
    {
        Blob &b = s.blobs.b[i];
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        if (b.x < 0 || b.x > W - 1)
        {
            b.vx = -b.vx;
            b.x = clampf(b.x, 0.0f, (float)(W - 1));
        }
        if (b.y < 0 || b.y > H - 1)
        {
            b.vy = -b.vy;
            b.y = clampf(b.y, 0.0f, (float)(H - 1));
        }
    }
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float f = 0;
            for (uint8_t i = 0; i < 3; i++)
            {
                Blob &b = s.blobs.b[i];
                float dx = x - b.x, dy = y - b.y;
                f += b.r * b.r / (dx * dx + dy * dy + 0.5f);
            }
            g.drawPixel(x, y, ramp(spU8(clampf(f * 0.5f, 0.0f, 1.0f) * 255.0f)));
        }
    }
}

void SPEffects::fxRadial(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float cx = (W - 1) / 2.0f, cy = (H - 1) / 2.0f;
    float maxD = maxf(1.0f, sqrtf(cx * cx + cy * cy));
    float reps = iv(0.5f, 2.5f);
    float shift = phr(4000) * 256.0f;
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
            g.drawPixel(x, y, col(wrap8(d / maxD * 256.0f * reps - shift)));
        }
    }
}

void SPEffects::fxSwirl(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float cx = (W - 1) / 2.0f, cy = (H - 1) / 2.0f;
    float maxD = maxf(1.0f, sqrtf(cx * cx + cy * cy));
    int arms = 1 + inten / 86;
    float shift = phr(4000) * 256.0f;
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            float dx = x - cx, dy = y - cy;
            float ang = atan2f(dy, dx) / kTau + 0.5f;
            float d = sqrtf(dx * dx + dy * dy);
            g.drawPixel(x, y, col(wrap8(ang * 256.0f * arms + d / maxD * 256.0f - shift)));
        }
    }
}

// Classic flame: cool, drift upward, light new sparks at the bottom (or at LED 0 on a strip)
void SPEffects::fxFire(SmartPixel &g)
{
    if (!buf)
        return;
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    uint8_t n = ticks(33);
    if (!n && !first)
        return;
    uint16_t cooling = (uint16_t)(150.0f - inten * 0.45f);
    uint16_t maxCool = (uint16_t)(cooling * 10 / rows + 2);
    uint8_t sparking = (uint8_t)(50 + inten * 0.4f);
    for (uint8_t step = 0; step < n; step++)
    {
        for (uint16_t c = 0; c < cols; c++)
        {
            uint8_t *h = buf + (size_t)c * rows;
            for (uint16_t r = 0; r < rows; r++)
            {
                uint8_t cool = (uint8_t)SmartPixel::rnd(maxCool);
                h[r] = h[r] > cool ? h[r] - cool : 0;
            }
            for (int32_t r = rows - 1; r >= 2; r--)
                h[r] = (uint8_t)(((uint16_t)h[r - 1] + h[r - 2] + h[r - 2]) / 3);
            if (SmartPixel::rnd(256) < sparking)
            {
                uint16_t r = SmartPixel::rnd(rows < 3 ? rows : 3);
                uint16_t v = h[r] + 160 + SmartPixel::rnd(95);
                h[r] = v > 255 ? 255 : (uint8_t)v;
            }
        }
    }
    for (uint16_t c = 0; c < cols; c++)
        for (uint16_t r = 0; r < rows; r++)
            setRC(g, c, r, ramp(buf[(size_t)c * rows + r]));
    if (cols > 1)
        g.blur(45);
}

// Matrix code, rain and snow all use falling drops, one per column
void SPEffects::fxDrops(SmartPixel &g)
{
    if (!buf)
        return;
    if (still())
        return;
    uint16_t cols, rows;
    lineDims(g, cols, rows);
    float *d = (float *)buf;
    float *speed = d + cols;
    bool matrix = fx == SP_FX_MATRIX, snow = fx == SP_FX_SNOW;
    float dt = dtv / 1000.0f;

    if (snow)
        g.fill(bg);
    else
        fadeBy(g, matrix ? 0.80f : 0.62f);

    float density = matrix ? iv(0.01f, 0.06f) : (snow ? iv(0.004f, 0.03f) : iv(0.02f, 0.1f));
    SPColor head = ramp(255), body = ramp(matrix ? 190 : 130);
    for (uint16_t c = 0; c < cols; c++)
    {
        float prev = d[c];
        if (d[c] < 0)
        {
            if (SmartPixel::rnd(1000) >= (uint16_t)clampf(density * dtv / 25.0f * 1000.0f, 0.0f, 1000.0f))
                continue;
            float secs = matrix ? 1.1f + 1.6f * randf() : (snow ? 3.5f + 3.5f * randf() : 0.6f + 0.6f * randf());
            speed[c] = rows / secs;
            d[c] = 0;
            prev = -1;
        }
        else
        {
            d[c] += speed[c] * dt;
        }
        int32_t r0 = prev < 0 ? 0 : (int32_t)floorf(prev), r1 = (int32_t)floorf(d[c]);
        if (!snow)
            for (int32_t r = r0; r < r1 && r < rows; r++)
                setRC(g, c, rows - 1 - r, body);
        if (r1 >= rows)
            d[c] = -1;
        else
            setRC(g, c, rows - 1 - r1, head);
    }
}

void SPEffects::fxCheckers(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    int blk = 1 + inten / 86;
    int par = (int)((vt / (uint32_t)iv(900.0f, 250.0f)) & 1);
    SPColor a = mainColor(), b = nCustom >= 2 ? c2 : col((uint8_t)((vt >> 5) + 128));
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
            g.drawPixel(x, y, (((x / blk + y / blk) & 1) ^ par) ? a : b);
    }
}

void SPEffects::fxDna(SmartPixel &g)
{
    int W = g.width(), H = g.height();
    float cy = (H - 1) / 2.0f, amp = (H - 1) / 2.0f * 0.9f;
    float lambda = iv(14.0f, 7.0f);
    float shift = (rev ? -1.0f : 1.0f) * ph(2500) * kTau;
    SPColor a, b;
    pairFixed(a, b);
    g.fill(bg);
    for (int x = 0; x < W; x++)
    {
        float ang = kTau * x / lambda + shift;
        float y1 = cy + amp * sinf(ang), y2 = cy - amp * sinf(ang);
        float z = cosf(ang);
        if (x % 3 == 0)
        {
            int lo = (int)floorf(minf(y1, y2)), hi = (int)ceilf(maxf(y1, y2));
            g.drawFastVLine(x, lo, hi - lo + 1, SmartPixel::scale(SmartPixel::mix(a, b, 128), 70));
        }
        splat(g, (float)x, y1, SmartPixel::scale(a, spU8(110.0f + 145.0f * (z + 1.0f) / 2.0f)));
        splat(g, (float)x, y2, SmartPixel::scale(b, spU8(110.0f + 145.0f * (1.0f - z) / 2.0f)));
    }
}

void SPEffects::fxLife(SmartPixel &g)
{
    if (!buf)
        return;
    int W = g.width(), H = g.height();
    size_t cells = (size_t)W * H;
    uint8_t *cur = buf, *nxt = buf + cells;
    uint8_t n = ticks((uint16_t)iv(400.0f, 80.0f));
    if (!n && !first)
        return;
    for (uint8_t step = 0; step < n; step++)
    {
        uint32_t hsh = 2166136261UL;
        int pop = 0;
        for (int y = 0; y < H; y++)
        {
            SP_YIELD();
            for (int x = 0; x < W; x++)
            {
                int cnt = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++)
                    {
                        if (!dx && !dy)
                            continue;
                        int xx = (x + dx + W) % W, yy = (y + dy + H) % H;
                        cnt += cur[yy * W + xx] != 0;
                    }
                uint8_t alive = cur[y * W + x];
                uint8_t v = 0;
                if (alive && (cnt == 2 || cnt == 3))
                    v = alive < 255 ? alive + 1 : 255;
                else if (!alive && cnt == 3)
                    v = 1;
                nxt[y * W + x] = v;
                pop += v != 0;
                hsh = (hsh ^ (v != 0)) * 16777619UL;
            }
        }
        Life &l = s.life;
        if (hsh == l.h1 || hsh == l.h2)
            l.same++;
        else
            l.same = 0;
        l.h2 = l.h1;
        l.h1 = hsh;
        if (l.same > 3 || pop < 3)
        {
            for (size_t i = 0; i < cells; i++)
                nxt[i] = SmartPixel::rnd(100) < 30 ? 1 : 0;
            l.same = 0;
        }
        memcpy(cur, nxt, cells);
    }
    for (int y = 0; y < H; y++)
    {
        SP_YIELD();
        for (int x = 0; x < W; x++)
        {
            uint8_t a = cur[y * W + x];
            g.drawPixel(x, y, a ? col((uint8_t)(a * 6 + (vt >> 6))) : bg);
        }
    }
}

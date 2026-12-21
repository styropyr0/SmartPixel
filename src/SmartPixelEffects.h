#ifndef SMARTPIXEL_EFFECTS_H
#define SMARTPIXEL_EFFECTS_H

#ifdef __cplusplus

#include "SmartPixelAnimations.h"
#include "SmartPixelPalette.h"
#include "SmartPixelEasing.h"
#include "SmartPixelEffectsConfig.h"

// X(id, display name, default palette)
#define SP_EFFECT_LIST(X)                          \
    X(SOLID, "Solid", RAINBOW)                     \
    X(BLINK, "Blink", PARTY)                       \
    X(BREATHE, "Breathe", OCEAN)                   \
    X(STROBE, "Strobe", RAINBOW)                   \
    X(HEARTBEAT, "Heartbeat", LAVA)                \
    X(COLOR_CYCLE, "Color Cycle", RAINBOW)         \
    X(WIPE, "Color Wipe", RAINBOW)                 \
    X(RAINBOW, "Rainbow", RAINBOW)                 \
    X(FLOW, "Palette Flow", PARTY)                 \
    X(GLITTER, "Glitter", RAINBOW)                 \
    X(THEATER, "Theater Chase", PARTY)             \
    X(THEATER_RAINBOW, "Theater Rainbow", RAINBOW) \
    X(CHASE, "Chase", RAINBOW)                     \
    X(COMET, "Comet", SUNSET)                      \
    X(SCANNER, "Scanner", LAVA)                    \
    X(DUAL_SCANNER, "Dual Scanner", POLICE)        \
    X(RUNNING, "Running Lights", OCEAN)            \
    X(BOUNCE, "Bounce", RAINBOW)                   \
    X(ELASTIC, "Elastic", NEON)                    \
    X(BACK, "Swing Back", CANDY)                   \
    X(EASED, "Eased", AURORA)                      \
    X(BALLS, "Bouncing Balls", RAINBOW)            \
    X(BALLS_2D, "Balls 2D", NEON)                  \
    X(EQUALIZER, "Equalizer", VU)                  \
    X(TWINKLE, "Twinkle", PARTY)                   \
    X(SPARKLE, "Sparkle", RAINBOW)                 \
    X(CONFETTI, "Confetti", RAINBOW)               \
    X(SHIMMER, "Shimmer", PASTEL)                  \
    X(METEOR, "Meteor", ICE)                       \
    X(FIREWORKS, "Fireworks", RAINBOW)             \
    X(LIGHTNING, "Lightning", CLOUD)               \
    X(POLICE, "Police", POLICE)                    \
    X(CANDLE, "Candle", HEAT)                      \
    X(RIPPLE, "Ripple", OCEAN)                     \
    X(WAVES, "Waves", OCEAN)                       \
    X(PLASMA, "Plasma", PARTY)                     \
    X(NOISE, "Noise", AURORA)                      \
    X(LAVA_LAMP, "Lava Lamp", LAVA)                \
    X(RADIAL, "Radial", RAINBOW)                   \
    X(SWIRL, "Swirl", RAINBOW)                     \
    X(FIRE, "Fire", HEAT)                          \
    X(MATRIX, "Matrix", MATRIX)                    \
    X(RAIN, "Rain", ICE)                           \
    X(SNOW, "Snow", ICE)                           \
    X(CHECKERS, "Checkers", CANDY)                 \
    X(DNA, "DNA", NEON)                            \
    X(LIFE, "Game of Life", FOREST)

#define SP_FX_ENUM(id, n, p) SP_FX_##id,
enum SPEffectId
{
    SP_EFFECT_LIST(SP_FX_ENUM)
    SP_FX_COUNT
};
#undef SP_FX_ENUM

/**
 * @brief A library of ready made animation presets behind one object and one set of controls.
 *
 * Pick a preset with setEffect() and tune it with the same few knobs, whichever preset it is:
 *  - setSpeed():     0 pauses it, 128 is the normal pace, 255 is about 4 times faster.
 *  - setIntensity(): what "more" means for the preset (longer tails, more sparks, more balls, denser rain...).
 *  - setPalette() or setColors(): the colors it uses.
 *  - setReverse():   runs it the other way (or flips up and down).
 *  - setBackground(): the color behind it, for presets that redraw every frame.
 *
 * Presets that follow the LED chain (chase, scanner, bouncing balls...) work on any strip or panel,
 * the ones that use x and y (plasma, fire, ripple...) also work on a single row, where they spread along the strip.
 * It is an SPAnimation, so it plays in an SPPlayer or on its own through begin() and draw().
 * Speed changes take effect immediately without a jump, it is safe to turn the knobs while running.
 */
class SPEffects : public SPAnimation
{
public:
    /**
     * @param effect Preset to start with, one of the SP_FX_ ids.
     * @param speed 0 pauses it, 128 is the normal pace, 255 is about 4 times faster.
     * @param intensity What "more" means for the preset: longer tails, more sparks, denser rain...
     * @param frameMs Time between frames.
     */
    explicit SPEffects(uint8_t effect = SP_FX_RAINBOW, uint8_t speed = 128, uint8_t intensity = 128, uint16_t frameMs = 25);

    /** Frees the memory the preset was using. */
    ~SPEffects();

    /** @brief Switches to another preset. Ids that are not enabled are ignored, see isEnabled(). */
    void setEffect(uint8_t id);

    /** @brief The preset that is playing. */
    uint8_t effect() const { return fx; }

    /** @brief Switches to the next enabled preset, after the last it goes back to the first. */
    void next();

    /** @brief Switches to the previous enabled preset. */
    void previous();

    /** @brief Switches to a random enabled preset, different from the current one when possible. */
    void randomEffect();

    /** @brief Number of preset ids (SP_FX_COUNT). Some of them may be switched off, see isEnabled(). */
    static uint8_t count() { return SP_FX_COUNT; }

    /**
     * @brief True if the preset is compiled in. On an Uno only a small set is, see SmartPixelEffectsConfig.h
     * to turn others on. setEffect(), next(), previous() and randomEffect() only use presets that are enabled.
     */
    static bool isEnabled(uint8_t id);

    /** @brief Name of any preset. On AVR this is a flash string, which Serial.print() and String accept. */
    static SPName name(uint8_t id);

    /** @brief Finds an enabled preset by name, ignoring case (spaces and underscores are the same). -1 if unknown. */
    static int16_t find(const char *name);

    /** @brief Sets the speed, 0 pauses it, 128 is the normal pace, 255 is about 4 times faster. */
    void setSpeed(uint8_t s) { spd = s; }

    /** @brief The speed set with setSpeed(). */
    uint8_t getSpeed() const { return spd; }

    /** @brief Sets what "more" means for the preset: longer tails, more sparks, more balls, denser rain... */
    void setIntensity(uint8_t i) { inten = i; }

    /** @brief The intensity set with setIntensity(). */
    uint8_t getIntensity() const { return inten; }

    /**
     * @brief Uses one of the SP_PAL_ palettes. SP_PAL_AUTO goes back to the palette the preset was designed for.
     */
    void setPalette(uint8_t id)
    {
        palId = id;
        nCustom = 0;
    }

    /** @brief The palette in use (the preset's own one while the palette is SP_PAL_AUTO). */
    uint8_t getPalette() const { return palId != SP_PAL_AUTO ? palId : defaultPalette(fx); }

    /**
     * @brief Uses your own colors instead of a palette, blended into a loop (a -> b -> a, or a -> b -> c -> a).
     */
    void setColors(SPColor a, SPColor b)
    {
        c1 = a;
        c2 = b;
        nCustom = 2;
    }

    /** @brief Uses your own three colors, blended into a loop (a -> b -> c -> a). */
    void setColors(SPColor a, SPColor b, SPColor c)
    {
        c1 = a;
        c2 = b;
        c3 = c;
        nCustom = 3;
    }

    /** @brief Uses a single color. */
    void setColor(SPColor a)
    {
        c1 = c2 = a;
        nCustom = 1;
    }

    /** @brief Sets the color behind the preset, for presets that redraw the whole frame. */
    void setBackground(SPColor c) { bg = c; }

    /** @brief Runs the preset the other way (or flips it up and down). */
    void setReverse(bool r) { rev = r; }

    /** @brief True if the preset runs reversed. */
    bool getReverse() const { return rev; }

    /**
     * @brief Easing curve used by the EASED preset (see SPEase).
     */
    void setEasing(uint8_t type) { easeType = type; }

    /**
     * @brief Frames per second, 1 to 100.
     */
    void setFrameRate(uint8_t fps)
    {
        if (fps < 1)
            fps = 1;
        if (fps > 100)
            fps = 100;
        interval = (uint16_t)(1000 / fps);
    }

    /** @brief Resets the preset so it begins from the start. */
    void start(SmartPixel &g, uint32_t now) override;

    /** @brief Draws one frame of the current preset. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    SPEffects(const SPEffects &);
    SPEffects &operator=(const SPEffects &);

    static uint8_t defaultPalette(uint8_t id);

    // Time
    float speedFactor() const;
    float ph(uint32_t period) const { return (float)(vt % period) / (float)period; }
    float phr(uint32_t period) const
    {
        float p = ph(period);
        return rev ? 1.0f - p : p;
    }
    uint8_t ticks(uint16_t period);
    bool still() const { return dtv == 0 && !first; }
    float iv(float lo, float hi) const { return lo + (hi - lo) * inten / 255.0f; }

    // Colors
    SPColor col(uint8_t pos) const;
    SPColor ramp(uint8_t v) const;
    SPColor mainColor() const;
    SPColor mainOr(SPColor dflt) const;
    SPColor pick(uint32_t n) const;
    void pairFixed(SPColor &a, SPColor &b) const;

    // Drawing helpers
    void fadeBy(SmartPixel &g, float keepPer25ms);
    void addAt(SmartPixel &g, int32_t i, SPColor c, bool ring);
    void plot1(SmartPixel &g, float pos, SPColor c, bool ring);
    void trail(SmartPixel &g, float head, float len, SPColor c, bool ring, int dir);
    void splat(SmartPixel &g, float x, float y, SPColor c);
    void lineDims(const SmartPixel &g, uint16_t &cols, uint16_t &rows) const;
    void setRC(SmartPixel &g, uint16_t c, int32_t row, SPColor color);
    void addRC(SmartPixel &g, uint16_t c, int32_t row, SPColor color);

    bool allocBuf(size_t bytes);
    void init(SmartPixel &g);

    void fxSolid(SmartPixel &g);
    void fxBlink(SmartPixel &g);
    void fxBreathe(SmartPixel &g);
    void fxStrobe(SmartPixel &g);
    void fxHeartbeat(SmartPixel &g);
    void fxColorCycle(SmartPixel &g);
    void fxWipe(SmartPixel &g);
    void fxRainbow(SmartPixel &g);
    void fxFlow(SmartPixel &g);
    void fxGlitter(SmartPixel &g);
    void fxTheater(SmartPixel &g, bool rainbow);
    void fxChase(SmartPixel &g);
    void fxComet(SmartPixel &g);
    void fxScanner(SmartPixel &g, bool dual);
    void fxRunning(SmartPixel &g);
    void fxEased(SmartPixel &g, uint8_t ease);
    void fxBalls(SmartPixel &g);
    void fxBalls2D(SmartPixel &g);
    void fxEqualizer(SmartPixel &g);
    void fxTwinkle(SmartPixel &g);
    void fxSparkle(SmartPixel &g);
    void fxConfetti(SmartPixel &g);
    void fxShimmer(SmartPixel &g);
    void fxMeteor(SmartPixel &g);
    void fxFireworks(SmartPixel &g);
    void fxLightning(SmartPixel &g);
    void fxPolice(SmartPixel &g);
    void fxCandle(SmartPixel &g);
    void fxRipple(SmartPixel &g);
    void fxWaves(SmartPixel &g);
    void fxPlasma(SmartPixel &g);
    void fxNoise(SmartPixel &g);
    void fxLavaLamp(SmartPixel &g);
    void fxRadial(SmartPixel &g);
    void fxSwirl(SmartPixel &g);
    void fxFire(SmartPixel &g);
    void fxDrops(SmartPixel &g);
    void fxCheckers(SmartPixel &g);
    void fxDna(SmartPixel &g);
    void fxLife(SmartPixel &g);

    // State of the presets that need to remember things (only one is in use at a time)
    struct Balls
    {
        float h[8], v[8];
    };

    struct Balls2D
    {
        float x[4], y[4], vx[4], vy[4];
    };

    struct Rip
    {
        float cx, cy, age;
        uint8_t col;
        bool on;
    };

    struct Ripples
    {
        Rip r[3];

        float nextIn;
    };

    struct Blob
    {
        float x, y, vx, vy, r;
    };

    struct Blobs
    {
        Blob b[3];
    };

    struct Fireworks
    {
        uint8_t stage, col;
        float x, y, ty, vy, t, wait;
    };

    struct Lightning
    {
        uint32_t nextAt;
        int32_t timer;
        int16_t flashes;
        bool on;
        uint16_t segStart, segLen;
        uint8_t bright;
    };

    struct Prev
    {
        float pos;
        bool valid;
    };

    struct Life
    {
        uint32_t h1, h2;
        uint8_t same;
    };

    union State
    {
        Balls balls;
        Balls2D balls2d;
        Ripples ripples;
        Blobs blobs;
        Fireworks fw;
        Lightning lightning;
        Prev prev;
        Life life;
    } s;

    uint8_t fx, spd, inten, palId, easeType, nCustom;
    bool rev;
    SPColor c1, c2, c3, bg;

    uint32_t lastNow, vt;
    float acc;
    uint16_t dtv, tickAcc;
    bool first, needInit;

    uint8_t *buf;
    size_t bufSize;
    uint16_t initW, initH;
};

#endif
#endif

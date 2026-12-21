#ifndef SMARTPIXEL_ANIMATIONS_H
#define SMARTPIXEL_ANIMATIONS_H

#ifdef __cplusplus

#include "SmartPixel.h"

/**
 * @brief Base class for animations. Implement draw() to make your own.
 *
 * draw() renders a single frame into the grid. Do not call show(), the player does that.
 */
class SPAnimation
{
public:
    /**
     * @param frameMs Time between two frames in milliseconds.
     */
    explicit SPAnimation(uint16_t frameMs = 40) : interval(frameMs), done(false) {}

    /** Virtual so animations can be destroyed through a base pointer. */
    virtual ~SPAnimation() {}

    /** @brief Time between two frames in milliseconds. */
    uint16_t getInterval() const { return interval; }

    /** @brief Sets the time between two frames in milliseconds. */
    void setInterval(uint16_t ms) { interval = ms; }

    /**
     * @brief True once an animation that is not looping has played to its end.
     */
    bool finished() const { return done; }

    /** @brief Resets the finished flag and calls start(). The player calls this when the animation takes over. */
    void begin(SmartPixel &g, uint32_t now)
    {
        done = false;
        start(g, now);
    }

    /**
     * @brief Called every time the animation (re)starts. Reset your state here.
     */
    virtual void start(SmartPixel &g, uint32_t now)
    {
        (void)g;
        (void)now;
    }

    /** @brief Renders one frame into the grid. Do not call show(), the player does that. */
    virtual void draw(SmartPixel &g, uint32_t now) = 0;

protected:
    uint16_t interval;
    bool done;
};

#define SP_MAX_PLAYLIST 8

/**
 * @brief Runs one animation, or a looping playlist of them, without blocking.
 *
 * Call update() from loop() as often as you like. It only draws and shows when a
 * new frame is due.
 */
class SPPlayer
{
public:
    /** @param g The grid the animations draw on. */
    explicit SPPlayer(SmartPixel &g)
        : grid(g), count(0), current(0), target(0), running(false), fresh(true), pendingNext(false), shuffleOn(false), phase(0),
          transitionMs(0), startedAt(0), lastFrame(0), phaseStart(0) {}

    /**
     * @brief Adds an animation to the playlist.
     * @param durationMs How long it plays. 0 means until it finishes, or forever if it never does.
     * @return False if the playlist is full.
     */
    bool add(SPAnimation &a, uint32_t durationMs = 0);

    /**
     * @brief Throws away the playlist and plays just this animation.
     */
    void play(SPAnimation &a, uint32_t durationMs = 0);

    /**
     * @brief Moves on to the next animation in the playlist (or a random one with setShuffle).
     * With a transition set, the current one fades out first.
     */
    void next();

    /**
     * @brief Goes back to the previous animation in the playlist.
     */
    void previous();

    /**
     * @brief Fades through black between animations.
     * @param ms Total time of the transition (half fading out, half fading in). 0 switches instantly.
     */
    void setTransition(uint16_t ms) { transitionMs = ms; }

    /**
     * @brief Plays the playlist in random order instead of in sequence.
     */
    void setShuffle(bool on) { shuffleOn = on; }

    /** @brief Position in the playlist of the animation that is playing. */
    uint8_t index() const { return current; }

    /** @brief Number of animations in the playlist. */
    uint8_t size() const { return count; }

    /** @brief Pauses playback, the last frame stays on the LEDs. */
    void stop() { running = false; }

    /** @brief Continues after stop(). */
    void resume() { running = count > 0; }

    /** @brief True while the player is playing. */
    bool isRunning() const { return running; }

    /**
     * @brief Draws the next frame when it is due.
     * @param nowMs Current time in milliseconds.
     * @return True if a frame was drawn and shown.
     */
    bool update(uint32_t nowMs);
#ifdef ARDUINO
    /** @brief Same as update(millis()), for Arduino sketches. */
    bool update() { return update(millis()); }
#endif

private:
    void startCurrent(uint32_t now);
    void goTo(uint8_t index);
    uint8_t pickNext() const;

    SmartPixel &grid;
    SPAnimation *items[SP_MAX_PLAYLIST];
    uint32_t durations[SP_MAX_PLAYLIST];
    uint8_t count, current, target;
    bool running, fresh, pendingNext, shuffleOn;
    // 0 normal, 1 fading out, 2 fading in
    uint8_t phase;
    uint16_t transitionMs;
    uint32_t startedAt, lastFrame, phaseStart;
};

/**
 * @brief Rainbow that slides across the grid.
 * @note speed is in hue steps per millisecond, 20 is about one full cycle in 3 seconds.
 */
class SPRainbow : public SPAnimation
{
public:
    /**
     * @param speed Hue steps per millisecond.
     * @param frameMs Time between frames.
     */
    explicit SPRainbow(uint16_t speed = 20, uint16_t frameMs = 30) : SPAnimation(frameMs), speed(speed) {}

    /** @brief Draws one frame of the rainbow. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    uint16_t speed;
};

/**
 * @brief Classic plasma made from overlapping sine waves.
 */
class SPPlasma : public SPAnimation
{
public:
    /**
     * @param scale Size of the pattern, a higher value gives finer detail.
     * @param frameMs Time between frames.
     */
    explicit SPPlasma(uint8_t scale = 24, uint16_t frameMs = 30) : SPAnimation(frameMs), scale(scale) {}

    /** @brief Draws one frame of the plasma. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    uint8_t scale;
};

/**
 * @brief Flames rising from the bottom row.
 * @note Higher cooling gives shorter flames, sparking (0 to 255) is how often new sparks appear.
 */
class SPFire : public SPAnimation
{
public:
    /**
     * @param cooling How quickly the flames die down, higher gives shorter flames.
     * @param sparking How often new sparks appear, 0 to 255.
     * @param frameMs Time between frames.
     */
    SPFire(uint8_t cooling = 55, uint8_t sparking = 120, uint16_t frameMs = 40)
        : SPAnimation(frameMs), cooling(cooling), sparking(sparking), heat(NULL), w(0), h(0) {}
    /** Frees the heat map. */
    ~SPFire();

    /** @brief Allocates the heat map and clears the grid. */
    void start(SmartPixel &g, uint32_t now) override;

    /** @brief Draws one frame of the flames. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    uint8_t cooling, sparking;
    uint8_t *heat;
    uint16_t w, h;
};

/**
 * @brief Green drops falling down the columns.
 * @note density is the chance in percent that an idle column starts a new drop each frame.
 */
class SPMatrixRain : public SPAnimation
{
public:
    /**
     * @param density Chance in percent that an idle column starts a drop each frame.
     * @param frameMs Time between frames.
     */
    explicit SPMatrixRain(uint8_t density = 12, uint16_t frameMs = 70) : SPAnimation(frameMs), density(density), head(NULL), w(0) {}

    /** Frees the column state. */
    ~SPMatrixRain();

    /** @brief Allocates the column state and clears the grid. */
    void start(SmartPixel &g, uint32_t now) override;

    /** @brief Draws one frame of the falling drops. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    uint8_t density;
    int16_t *head;
    uint16_t w;
};

/**
 * @brief Text that scrolls in from the right.
 * @note The text is not copied, it has to stay valid while playing (a string literal is fine).
 */
class SPScrollText : public SPAnimation
{
public:
    /**
     * @param text The message, not copied.
     * @param color Text color.
     * @param size Text size, 1 is the 5x7 font.
     * @param frameMs Time between frames, the text moves one pixel per frame.
     * @param loop True to start again when the text has left, false to finish.
     * @param bg Background color.
     */
    SPScrollText(const char *text, SPColor color = SP_WHITE, uint8_t size = 1, uint16_t frameMs = 70, bool loop = true, SPColor bg = SP_BLACK)
        : SPAnimation(frameMs), text(text), color(color), bg(bg), size(size), loop(loop), x(0) {}
    /** @brief Changes the message, takes effect from the next start. The text is not copied. */
    void setText(const char *t) { text = t; }

    /** @brief Puts the text just outside the right edge. */
    void start(SmartPixel &g, uint32_t now) override;

    /** @brief Draws the text one pixel further to the left. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    const char *text;
    SPColor color, bg;
    uint8_t size;
    bool loop;
    int16_t x;
};

/**
 * @brief A ball bouncing around the edges and leaving a trail.
 */
class SPBouncingBall : public SPAnimation
{
public:
    /**
     * @param radius Radius of the ball in pixels.
     * @param frameMs Time between frames.
     */
    explicit SPBouncingBall(uint8_t radius = 1, uint16_t frameMs = 40) : SPAnimation(frameMs), radius(radius), x(0), y(0), vx(0.7f), vy(0.45f), hue(0) {}

    /** @brief Puts the ball in the middle and clears the grid. */
    void start(SmartPixel &g, uint32_t now) override;

    /** @brief Moves the ball and draws it with its fading trail. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    uint8_t radius;
    float x, y, vx, vy;
    uint16_t hue;
};

/**
 * @brief Random sparkles that fade away.
 * @note count is how many new sparkles appear each frame.
 */
class SPTwinkle : public SPAnimation
{
public:
    /**
     * @param count How many new sparkles appear each frame.
     * @param frameMs Time between frames.
     */
    explicit SPTwinkle(uint8_t count = 2, uint16_t frameMs = 50) : SPAnimation(frameMs), count(count) {}

    /** @brief Clears the grid. */
    void start(SmartPixel &g, uint32_t now) override
    {
        (void)now;
        g.clear();
    }

    /** @brief Fades the existing sparkles and adds new ones. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    uint8_t count;
};

/**
 * @brief Plays RGB565 frames that are stored one after the other (frame i starts at data + i * w * h).
 * Good for sprites, or frames converted from a GIF. The data may live in PROGMEM.
 */
class SPFrames : public SPAnimation
{
public:
    /**
     * @param data The frames, one after the other.
     * @param frameCount Number of frames.
     * @param w Width of one frame.
     * @param h Height of one frame.
     * @param frameMs Time per frame.
     * @param loop True to repeat, false to finish after the last frame.
     * @param transparentKey RGB565 value that is not drawn, or -1 to draw everything.
     * @param x Left edge on the grid.
     * @param y Top edge on the grid.
     */
    SPFrames(const uint16_t *data, uint8_t frameCount, uint8_t w, uint8_t h, uint16_t frameMs = 100, bool loop = true, int32_t transparentKey = -1, int16_t x = 0, int16_t y = 0)
        : SPAnimation(frameMs), data(data), frames(frameCount), w(w), h(h), loop(loop), key(transparentKey), x(x), y(y), index(0) {}
    /** @brief Goes back to the first frame. */
    void start(SmartPixel &g, uint32_t now) override
    {
        (void)g;
        (void)now;
        index = 0;
    }

    /** @brief Draws the current frame and moves to the next one. */
    void draw(SmartPixel &g, uint32_t now) override;

private:
    const uint16_t *data;
    uint8_t frames, w, h;
    bool loop;
    int32_t key;
    int16_t x, y;
    uint8_t index;
};

#endif
#endif

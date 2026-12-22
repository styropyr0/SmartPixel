#ifndef SPDEVICE_H
#define SPDEVICE_H

// The device side of the remote control protocol: turns messages into changes on the SmartPixel grid and builds the
// answers (see docs/REMOTE_PROTOCOL.md). It never touches the network or the hardware, so it also builds on a PC for testing.

#include <SmartPixel.h>
#include <SmartPixelAnimations.h>
#include <SmartPixelEffects.h>
#include <stdlib.h>
#include <string.h>

#include "SPWire.h"

namespace spx
{
static const uint8_t kProtocolVersion = 1;
static const char kFirmwareVersion[] = "1.3.0";
static const uint8_t kMaxPlaylist = 8;
static const uint8_t kNameSize = 24;
static const uint8_t kTextSize = 64;
static const uint8_t kMaxStops = 8;
static const uint8_t kOrderRgb = 1;
static const uint16_t kMaxTextImage = 1280;
static const uint8_t kMaxTextHeight = 64;
static const uint8_t kPaletteNameSize = 20;
static const size_t kConfigSize = 800;

static const uint32_t kMaxLeds = 65535;
static const uint16_t kMaxSide = 32767;

inline bool gridFits(uint16_t cols, uint16_t rows)
{
    return cols != 0 && rows != 0 && cols <= kMaxSide && rows <= kMaxSide && (uint32_t)cols * rows <= kMaxLeds;
}

// The names of effects and palettes live in flash. On the ESP8266 flash can only be read 32 bits at a time unless the
// core is set up for it, so a name is copied into RAM with strncpy_P before it is used. The copy is static: it is only
// valid until the next call.
inline const char *nameText(SPName name)
{
    static char copy[40];
#if defined(ESP8266)
    strncpy_P(copy, (PGM_P)name, sizeof(copy) - 1);
#else
    strncpy(copy, (const char *)name, sizeof(copy) - 1);
#endif
    copy[sizeof(copy) - 1] = 0;
    return copy;
}
#define SP_NAME_STR(x) nameText(x)

enum Message : uint8_t
{
    kPing = 0x01,
    kGetInfo = 0x02,
    kGetState = 0x03,
    kGetEffects = 0x04,
    kGetPalettes = 0x05,
    kGetPlaylist = 0x06,
    kGetUserPalettes = 0x07,
    kSet = 0x10,
    kSetColors = 0x11,
    kSetBackground = 0x12,
    kSetText = 0x13,
    kSetPlaylist = 0x14,
    kSave = 0x15,
    kSetName = 0x16,
    kSetWifi = 0x17,
    kReboot = 0x18,
    kSetKey = 0x19,
    kFactoryReset = 0x1A,
    kSetGrid = 0x1B,
    kSetLeds = 0x1C,
    kOpenPairing = 0x1D,
    kSetPalette = 0x1E,
    kSetTextImage = 0x1F,
    kPixels = 0x20,
    kFill = 0x21,
    kStreamEnd = 0x22,

    kPong = 0x81,
    kInfo = 0x82,
    kState = 0x83,
    kEffects = 0x84,
    kPalettes = 0x85,
    kPlaylist = 0x86,
    kUserPaletteList = 0x87,
    kAck = 0x8F
};

enum Param : uint8_t
{
    kPower = 1,
    kBrightness = 2,
    kMode = 3,
    kEffect = 4,
    kSpeed = 5,
    kIntensity = 6,
    kPalette = 7,
    kReverse = 8,
    kFps = 9,
    kEasing = 10,
    kGamma = 11,
    kRotation = 12,
    kMirror = 13,
    kShuffle = 14,
    kTransition = 15,
    kStreamTimeout = 16,
    kNext = 17,
    kPrevious = 18,
    kRandom = 19
};

enum Status : uint8_t
{
    kOk = 0,
    kBadArguments = 1,
    kUnsupported = 2,
    kTooBig = 3
};

enum Mode : uint8_t
{
    kModeEffect = 0,
    kModePlaylist = 1,
    kModeStream = 2,
    kModeText = 3
};

enum Action : uint8_t
{
    kNoAction = 0,
    kDoReboot,
    kDoSetKey,
    kDoSetWifi,
    kDoFactoryReset,
    kDoOpenPairing
};

/**
 * @brief Writes bytes into a buffer, remembering if everything fitted.
 */
struct Writer
{
    uint8_t *p;
    size_t cap;
    size_t n;
    bool ok;

    Writer(uint8_t *buf, size_t capacity) : p(buf), cap(capacity), n(0), ok(true) {}

    void u8(uint8_t v)
    {
        if (n < cap)
            p[n++] = v;
        else
            ok = false;
    }

    void u16(uint16_t v)
    {
        u8((uint8_t)(v >> 8));
        u8((uint8_t)v);
    }

    void bytes(const uint8_t *src, size_t count)
    {
        for (size_t i = 0; i < count; i++)
            u8(src[i]);
    }

    // length byte, then the text
    void str(const char *s)
    {
        size_t len = strlen(s);
        if (len > 255)
            len = 255;
        u8((uint8_t)len);
        bytes((const uint8_t *)s, len);
    }
};

/**
 * @brief Reads bytes from a buffer, remembering if it ran out.
 */
struct Reader
{
    const uint8_t *p;
    size_t n;
    size_t i;
    bool ok;

    Reader(const uint8_t *buf, size_t count) : p(buf), n(count), i(0), ok(true) {}

    size_t left() const
    {
        return n - i;
    }

    uint8_t u8()
    {
        if (i < n)
            return p[i++];
        ok = false;
        return 0;
    }

    uint16_t u16()
    {
        uint16_t hi = u8();
        return (uint16_t)((hi << 8) | u8());
    }

    // length byte, then the text, copied into dst (cut to fit) and ended with 0
    void str(char *dst, size_t cap)
    {
        size_t len = u8();
        if (len > left())
        {
            ok = false;
            len = 0;
        }
        size_t copy = len < cap - 1 ? len : cap - 1;
        memcpy(dst, p + i, copy);
        dst[copy] = 0;
        i += len;
    }

    const uint8_t *take(size_t count)
    {
        if (count > left())
        {
            ok = false;
            return 0;
        }
        const uint8_t *r = p + i;
        i += count;
        return r;
    }
};

struct PlaylistItem
{
    uint8_t effect;
    uint16_t seconds;
    uint8_t speed;
    uint8_t intensity;
    uint8_t palette;
};

/**
 * @brief A palette that the user made. Four bytes per color: position, red, green, blue.
 */
struct UserPalette
{
    uint8_t count;
    uint8_t stops[kMaxStops * 4];
    char name[kPaletteNameSize];
};

/**
 * @brief Everything that is kept when the device restarts.
 */
struct Config
{
    char name[kNameSize];
    uint16_t cols, rows;
    uint8_t layout, pin, order, white;
    uint8_t power, brightness, mode, effect, speed, intensity, palette, fps, flags, easing, rotation, mirror;
    uint8_t nColors;
    uint8_t colors[9];
    uint8_t background[3];
    uint16_t transitionMs;
    uint8_t streamTimeout;
    uint8_t playlistCount;
    PlaylistItem playlist[kMaxPlaylist];
    char text[kTextSize];
    uint8_t textColor[3], textBackground[3], textSize, textSpeed, textFlags;
    UserPalette palettes[SP_USER_PALETTES];

    enum
    {
        kFlagReverse = 1,
        kFlagGamma = 2,
        kFlagShuffle = 4
    };

    void defaults(uint16_t c, uint16_t r, uint8_t wiring, uint8_t ledPin)
    {
        memset(this, 0, sizeof(*this));
        strcpy(name, "SmartPixel");
        cols = c;
        rows = r;
        layout = wiring;
        pin = ledPin;
        order = kOrderRgb;
        white = 0;
        power = 1;
        brightness = 40;
        mode = kModeEffect;
        effect = SP_FX_RAINBOW;
        speed = 128;
        intensity = 128;
        palette = SP_PAL_AUTO;
        fps = 40;
        flags = kFlagGamma;
        easing = 0;
        transitionMs = 600;
        streamTimeout = 8;
        strcpy(text, "SmartPixel");
        textColor[0] = 255;
        textColor[1] = 255;
        textColor[2] = 255;
        textSize = 1;
        textSpeed = 128;
        textFlags = 1;
    }

    size_t save(uint8_t *out, size_t cap) const
    {
        Writer w(out, cap);
        w.u8(2);
        w.str(name);
        w.u16(cols);
        w.u16(rows);
        w.u8(layout);
        w.u8(pin);
        w.u8(order);
        w.u8(white);
        const uint8_t simple[] = {power, brightness, mode, effect, speed, intensity, palette, fps, flags, easing, rotation, mirror, nColors};
        w.bytes(simple, sizeof(simple));
        w.bytes(colors, 9);
        w.bytes(background, 3);
        w.u16(transitionMs);
        w.u8(streamTimeout);
        w.u8(playlistCount);
        for (uint8_t i = 0; i < kMaxPlaylist; i++)
        {
            w.u8(playlist[i].effect);
            w.u16(playlist[i].seconds);
            w.u8(playlist[i].speed);
            w.u8(playlist[i].intensity);
            w.u8(playlist[i].palette);
        }
        w.str(text);
        w.bytes(textColor, 3);
        w.bytes(textBackground, 3);
        w.u8(textSize);
        w.u8(textSpeed);
        w.u8(textFlags);
        for (uint8_t i = 0; i < SP_USER_PALETTES; i++)
        {
            w.u8(palettes[i].count);
            w.bytes(palettes[i].stops, sizeof(palettes[i].stops));
            w.str(palettes[i].name);
        }
        return w.ok ? w.n : 0;
    }

    bool load(const uint8_t *data, size_t n)
    {
        Reader r(data, n);
        uint8_t version = r.u8();
        if (version != 1 && version != 2)
            return false;
        Config c;
        c.defaults(1, 1, 0, 0);
        r.str(c.name, sizeof(c.name));
        c.cols = r.u16();
        c.rows = r.u16();
        c.layout = r.u8();
        c.pin = r.u8();
        c.order = r.u8();
        c.white = r.u8();
        uint8_t *simple[] = {&c.power, &c.brightness, &c.mode, &c.effect, &c.speed, &c.intensity, &c.palette,
                             &c.fps, &c.flags, &c.easing, &c.rotation, &c.mirror, &c.nColors};
        for (size_t i = 0; i < sizeof(simple) / sizeof(simple[0]); i++)
            *simple[i] = r.u8();
        for (int i = 0; i < 9; i++)
            c.colors[i] = r.u8();
        for (int i = 0; i < 3; i++)
            c.background[i] = r.u8();
        c.transitionMs = r.u16();
        c.streamTimeout = r.u8();
        c.playlistCount = r.u8();
        for (uint8_t i = 0; i < kMaxPlaylist; i++)
        {
            c.playlist[i].effect = r.u8();
            c.playlist[i].seconds = r.u16();
            c.playlist[i].speed = r.u8();
            c.playlist[i].intensity = r.u8();
            c.playlist[i].palette = r.u8();
        }
        r.str(c.text, sizeof(c.text));
        for (int i = 0; i < 3; i++)
            c.textColor[i] = r.u8();
        for (int i = 0; i < 3; i++)
            c.textBackground[i] = r.u8();
        c.textSize = r.u8();
        c.textSpeed = r.u8();
        c.textFlags = r.u8();
        for (uint8_t i = 0; version >= 2 && i < SP_USER_PALETTES; i++)
        {
            c.palettes[i].count = r.u8();
            for (size_t k = 0; k < sizeof(c.palettes[i].stops); k++)
                c.palettes[i].stops[k] = r.u8();
            r.str(c.palettes[i].name, kPaletteNameSize);
            if (c.palettes[i].count > kMaxStops)
                return false;
        }
        if (!r.ok || !gridFits(c.cols, c.rows) || c.playlistCount > kMaxPlaylist ||
            c.mode > kModeText || c.mode == kModeStream || c.rotation > 3)
            return false;
        *this = c;
        return true;
    }
};

/**
 * @brief Scrolling text in the built-in font, or as a picture of one bit per pixel that the phone has drawn in one of its fonts.
 */
class ScrollingText : public SPAnimation
{
public:
    struct Picture
    {
        uint8_t *bits;
        uint16_t width;
        uint8_t height;
        uint8_t scale;
    };

    /** @note Neither the text nor the picture is copied. */
    ScrollingText(const char *text, uint8_t size, const Picture &picture, SPColor color, uint16_t frameMs, bool loop, SPColor bg)
        : SPAnimation(frameMs), text(text), picture(picture), color(color), bg(bg), size(size), loop(loop) {}

    /** @brief Column of the left edge of the text. */
    int32_t position() const { return x; }

    /** @brief Makes the next start go on from here instead of from the right edge. */
    void continueFrom(int32_t column)
    {
        x = column;
        moved = true;
    }

    /** @brief Puts the text just outside the right edge. */
    void start(SmartPixel &g, uint32_t now) override
    {
        (void)now;
        if (!moved || x > (int32_t)g.width())
            x = g.width();
        moved = false;
        g.fill(bg);
    }

    /** @brief Draws the text one pixel further to the left. */
    void draw(SmartPixel &g, uint32_t now) override
    {
        (void)now;
        g.fill(bg);
        int32_t length;
        if (picture.bits)
        {
            length = (int32_t)picture.width * picture.scale;
            drawPicture(g);
        }
        else
        {
            g.setTextSize(size);
            g.setTextWrap(false);
            g.setTextColor(color);
            g.setCursor((int16_t)x, ((int16_t)g.height() - 7 * size) / 2);
            g.print(text);
            length = g.textWidth(text);
        }
        x--;
        if (x < -length)
        {
            if (loop)
                x = g.width();
            else
                done = true;
        }
    }

private:
    void drawPicture(SmartPixel &g) const
    {
        const uint8_t stride = (uint8_t)((picture.height + 7) / 8), scale = picture.scale;
        const int32_t top = ((int32_t)g.height() - (int32_t)picture.height * scale) / 2;
        for (int32_t c = x < 0 ? -x / scale : 0; c < picture.width && x + c * scale < (int32_t)g.width(); c++)
            for (uint8_t r = 0; r < picture.height; r++)
                if (picture.bits[c * stride + (r >> 3)] >> (r & 7) & 1)
                    g.fillRect((int16_t)(x + c * scale), (int16_t)(top + (int32_t)r * scale), scale, scale, color);
    }

    const char *text;
    Picture picture;
    SPColor color, bg;
    uint8_t size;
    bool loop, moved = false;
    int32_t x = 0;
};

/**
 * @brief Where the answers to a message go.
 */
struct Reply
{
    void (*send)(void *ctx, const uint8_t *msg, size_t n);
    void *ctx;
};

/**
 * @brief Runs the grid, the animations and the commands of one device.
 */
class Device
{
public:
    // Filled in by the sketch, shown in the PONG answer and the announcement
    struct Platform
    {
        int8_t rssi;
        uint32_t freeHeap;
        uint32_t uptimeSeconds;
        uint8_t clients;
        uint8_t id[6];
        // Color order and white channel to the driver's LED type value (NEO_GRB + NEO_KHZ800 and so on)
        uint16_t (*ledType)(uint8_t order, bool white);
        // Optional. Asked after the pixels of a new grid have been allocated: is there memory left to send that many LEDs, to
        // run a preset that needs effectBytes, and for the network? If not, the board keeps its old grid.
        bool (*hasRoom)(uint32_t leds, uint32_t effectBytes);
    };

    Platform platform;
    Config cfg;

    Device(SmartPixel &grid, SmartPixelDriver &leds)
        : screen(grid), driver(leds), player(grid), text(0), overlay(0), previousMode(kModeEffect), lastStream(0), lastChange(0),
          dirty(false), saveNow(false), stateChanged(false), action(kNoAction), actionSsid{0}, actionPass{0}
    {
        memset(&platform, 0, sizeof(platform));
        memset(actionKey, 0, sizeof(actionKey));
        cfg.defaults(grid.width(), grid.height(), SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG, 5);
    }

    ~Device()
    {
        delete text;
        free(picture.bits);
    }

    /** @brief Applies a configuration (loaded from flash, or the defaults) and starts playing. */
    void begin(const Config &config, uint32_t now)
    {
        cfg = config;
        usePalettes();
        applyHardware();
        applyCommon();
        reinitEffects();
        mode = cfg.mode;
        applyMode(now);
        dirty = false;
    }

    /** @brief Runs the animation, call it as often as possible. */
    void loop(uint32_t now)
    {
        if (cfg.power)
        {
            if (mode == kModeStream && (now - lastStream) > (uint32_t)cfg.streamTimeout * 1000UL)
                leaveStream(now);
            else if (mode != kModeStream || overlay)
                player.update(now);
        }
    }

    /** @brief Shows an animation (the pairing code, for example) on top of everything until it is cleared. */
    void showOverlay(SPAnimation *a, uint32_t now)
    {
        overlay = a;
        applyMode(now);
    }

    void clearOverlay(uint32_t now)
    {
        if (overlay)
        {
            overlay = 0;
            applyMode(now);
        }
    }

    bool hasOverlay() const
    {
        return overlay != 0;
    }

    /** @brief True once after anything that the app shows in its controls has changed. */
    bool takeStateChanged()
    {
        bool c = stateChanged;
        stateChanged = false;
        return c;
    }

    /** @brief True when the settings should be written to flash (a moment after the last change, or when asked to). */
    bool wantsSave(uint32_t now)
    {
        if (dirty && (saveNow || (uint32_t)(now - lastChange) > 3000))
        {
            dirty = false;
            saveNow = false;
            return true;
        }
        return false;
    }

    Action takeAction()
    {
        Action a = action;
        action = kNoAction;
        return a;
    }

    const uint8_t *newKey() const
    {
        return actionKey;
    }

    const char *newSsid() const
    {
        return actionSsid;
    }

    const char *newPassword() const
    {
        return actionPass;
    }

    /**
     * @brief Runs one decrypted message from a client.
     * @param now Time in milliseconds.
     */
    void handle(const uint8_t *msg, size_t n, const Reply &reply, uint32_t now)
    {
        if (n == 0)
            return;
        handledAt = now;
        Reader r(msg + 1, n - 1);
        uint8_t type = msg[0];
        switch (type)
        {
        case kPing:
            sendPong(r, reply);
            break;
        case kGetInfo:
            sendInfo(reply);
            break;
        case kGetState:
            sendState(reply);
            break;
        case kGetEffects:
            sendEffects(reply);
            break;
        case kGetPalettes:
            sendPalettes(reply);
            break;
        case kGetPlaylist:
            sendPlaylist(reply);
            break;
        case kGetUserPalettes:
            sendUserPalettes(reply);
            break;
        case kSetPalette:
            finish(type, doSetPalette(r), reply);
            break;
        case kSet:
            finish(type, doSet(r, now), reply);
            break;
        case kSetColors:
            finish(type, doSetColors(r, now), reply);
            break;
        case kSetBackground:
            finish(type, doSetBackground(r), reply);
            break;
        case kSetText:
            finish(type, doSetText(r, now, false), reply);
            break;
        case kSetTextImage:
            finish(type, doSetText(r, now, true), reply);
            break;
        case kSetPlaylist:
            finish(type, doSetPlaylist(r, now), reply);
            break;
        case kSave:
            saveNow = dirty = true;
            ack(type, kOk, reply);
            break;
        case kSetName:
            finish(type, doSetName(r), reply);
            break;
        case kSetWifi:
            finish(type, doSetWifi(r), reply);
            break;
        case kReboot:
            action = kDoReboot;
            ack(type, kOk, reply);
            break;
        case kSetKey:
            finish(type, doSetKey(r), reply);
            break;
        case kOpenPairing:
            action = kDoOpenPairing;
            ack(type, kOk, reply);
            break;
        case kFactoryReset:
            action = kDoFactoryReset;
            ack(type, kOk, reply);
            break;
        case kSetGrid:
            finish(type, doSetGrid(r, now), reply);
            break;
        case kSetLeds:
            finish(type, doSetLeds(r, now), reply);
            break;
        case kPixels:
            if (!doPixels(r, now))
                ack(type, kBadArguments, reply);
            break;
        case kFill:
            if (!doFill(r, now))
                ack(type, kBadArguments, reply);
            break;
        case kStreamEnd:
            leaveStream(now);
            sendState(reply);
            break;
        default:
            ack(type, kUnsupported, reply);
            break;
        }
    }

    /** @brief The STATE message, also used to push changes to clients that are connected over TCP. */
    size_t buildState(uint8_t *out, size_t cap) const
    {
        Writer w(out, cap);
        w.u8(kState);
        const uint8_t head[] = {mode, cfg.power, cfg.brightness, cfg.effect, cfg.speed, cfg.intensity, cfg.palette, cfg.fps,
                                cfg.flags, cfg.easing, cfg.rotation, cfg.mirror, cfg.nColors};
        w.bytes(head, sizeof(head));
        w.bytes(cfg.colors, 9);
        w.bytes(cfg.background, 3);
        w.u16(cfg.transitionMs);
        w.u8(cfg.streamTimeout);
        w.u8(cfg.playlistCount);
        w.u8(player.index());
        w.u16(screen.width());
        w.u16(screen.height());
        return w.n;
    }

    /** @brief The announcement answered to a discovery request (without the 8 byte echo of the request). */
    size_t buildAnnounce(uint8_t *out, size_t cap, bool unpaired, bool accessPoint, bool pairing) const
    {
        Writer w(out, cap);
        w.bytes(platform.id, 6);
        w.u8(kProtocolVersion);
        w.u16(screen.width());
        w.u16(screen.height());
        w.u8((uint8_t)((unpaired ? 1 : 0) | (cfg.white ? 2 : 0) | (accessPoint ? 4 : 0) | (pairing ? 8 : 0)));
        w.str(cfg.name);
        return w.n;
    }

    SmartPixel &grid()
    {
        return screen;
    }

private:
    void ack(uint8_t request, uint8_t status, const Reply &reply) const
    {
        const uint8_t m[3] = {kAck, request, status};
        reply.send(reply.ctx, m, sizeof(m));
    }

    // A change that worked is answered with the new state, one that did not with an error
    void finish(uint8_t request, uint8_t status, const Reply &reply)
    {
        if (status != kOk)
        {
            ack(request, status, reply);
            return;
        }
        dirty = true;
        stateChanged = true;
        lastChange = handledAt;
        sendState(reply);
    }

    void sendState(const Reply &reply) const
    {
        uint8_t buf[64];
        size_t n = buildState(buf, sizeof(buf));
        reply.send(reply.ctx, buf, n);
    }

    void sendPong(Reader &r, const Reply &reply) const
    {
        uint8_t m[16];
        Writer w(m, sizeof(m));
        w.u8(kPong);
        for (int i = 0; i < 4; i++)
            w.u8(r.u8());
        w.u8((uint8_t)(platform.uptimeSeconds >> 24));
        w.u8((uint8_t)(platform.uptimeSeconds >> 16));
        w.u8((uint8_t)(platform.uptimeSeconds >> 8));
        w.u8((uint8_t)platform.uptimeSeconds);
        w.u8((uint8_t)platform.rssi);
        w.u16((uint16_t)(platform.freeHeap > 65535 ? 65535 : platform.freeHeap));
        w.u8(platform.clients);
        reply.send(reply.ctx, m, w.n);
    }

    void sendInfo(const Reply &reply) const
    {
        static uint8_t m[160];
        Writer w(m, sizeof(m));
        w.u8(kInfo);
        w.u8(kProtocolVersion);
        w.u16(cfg.cols);
        w.u16(cfg.rows);
        w.u8(cfg.layout);
        w.u8((uint8_t)((cfg.white ? 1 : 0) | (platform.ledType ? 2 : 0)));
        w.bytes(platform.id, 6);
        w.str(kFirmwareVersion);
        w.str(cfg.name);
        w.u8(SPEffects::count());
        uint8_t bitmap[8] = {0};
        for (uint8_t i = 0; i < SPEffects::count() && i < 64; i++)
            if (SPEffects::isEnabled(i))
                bitmap[i >> 3] |= (uint8_t)(1 << (i & 7));
        w.bytes(bitmap, 8);
        w.u8(SP_PAL_COUNT);
        w.u8(SP_EASE_COUNT);
        w.u8(kMaxPlaylist);
        w.u8(cfg.pin);
        w.u8(cfg.order);
        w.u8(SP_USER_PALETTES);
        w.u8(kMaxStops);
        w.u16(kMaxTextImage);
        reply.send(reply.ctx, m, w.n);
    }

    // The big reply buffers are static: the ESP8266 has only about 4 KB of stack, and one message is handled at a time.
    void sendEffects(const Reply &reply) const
    {
        static uint8_t m[1000];
        Writer w(m, sizeof(m));
        size_t countAt = 0;
        uint8_t count = 0;
        auto begin = [&]()
        {
            w.n = 0;
            w.u8(kEffects);
            countAt = w.n;
            w.u8(0);
            count = 0;
        };
        auto flush = [&]()
        {
            m[countAt] = count;
            reply.send(reply.ctx, m, w.n);
        };
        begin();
        for (uint8_t i = 0; i < SPEffects::count(); i++)
        {
            if (!SPEffects::isEnabled(i))
                continue;
            const char *name = SP_NAME_STR(SPEffects::name(i));
            if (w.n + 2 + strlen(name) > 900)
            {
                flush();
                begin();
            }
            w.u8(i);
            w.str(name);
            count++;
        }
        flush();
    }

    void sendPalettes(const Reply &reply) const
    {
        static uint8_t m[600];
        Writer w(m, sizeof(m));
        w.u8(kPalettes);
        w.u8(SP_PAL_COUNT);
        for (uint8_t i = 0; i < SP_PAL_COUNT; i++)
        {
            w.u8(i);
            w.str(SP_NAME_STR(SPPalettes::name(i)));
        }
        reply.send(reply.ctx, m, w.n);
    }

    void sendPlaylist(const Reply &reply) const
    {
        static uint8_t m[8 + kMaxPlaylist * 6];
        Writer w(m, sizeof(m));
        w.u8(kPlaylist);
        w.u8(cfg.playlistCount);
        for (uint8_t i = 0; i < cfg.playlistCount; i++)
        {
            w.u8(cfg.playlist[i].effect);
            w.u16(cfg.playlist[i].seconds);
            w.u8(cfg.playlist[i].speed);
            w.u8(cfg.playlist[i].intensity);
            w.u8(cfg.playlist[i].palette);
        }
        reply.send(reply.ctx, m, w.n);
    }

    void sendUserPalettes(const Reply &reply) const
    {
        static uint8_t m[2 + SP_USER_PALETTES * (3 + kMaxStops * 4 + kPaletteNameSize)];
        Writer w(m, sizeof(m));
        w.u8(kUserPaletteList);
        w.u8(0);
        for (uint8_t i = 0; i < SP_USER_PALETTES; i++)
        {
            const UserPalette &p = cfg.palettes[i];
            if (!p.count)
                continue;
            m[1]++;
            w.u8(i);
            w.u8(p.count);
            w.bytes(p.stops, (size_t)p.count * 4);
            w.str(p.name);
        }
        reply.send(reply.ctx, m, w.n);
    }

    void usePalettes()
    {
        for (uint8_t i = 0; i < SP_USER_PALETTES; i++)
            SPPalettes::setUser(i, cfg.palettes[i].stops, cfg.palettes[i].count);
    }

    uint8_t doSetPalette(Reader &r)
    {
        uint8_t slot = r.u8();
        UserPalette p;
        memset(&p, 0, sizeof(p));
        p.count = r.u8();
        if (!r.ok || slot >= SP_USER_PALETTES || p.count == 1 || p.count > kMaxStops)
            return kBadArguments;
        if (p.count)
        {
            for (uint8_t i = 0; i < p.count * 4; i++)
                p.stops[i] = r.u8();
            r.str(p.name, sizeof(p.name));
            for (uint8_t i = 1; i < p.count; i++)
                if (p.stops[i * 4] <= p.stops[(i - 1) * 4])
                    return kBadArguments;
            if (!r.ok)
                return kBadArguments;
        }
        cfg.palettes[slot] = p;
        usePalettes();
        if (!p.count)
        {
            uint8_t id = (uint8_t)(SP_PAL_USER + slot);
            for (uint8_t i = 0; i < kMaxPlaylist; i++)
                if (cfg.playlist[i].palette == id)
                {
                    cfg.playlist[i].palette = SP_PAL_AUTO;
                    listFx[i].setPalette(SP_PAL_AUTO);
                }
            if (cfg.palette == id)
            {
                cfg.palette = SP_PAL_AUTO;
                if (!cfg.nColors)
                    fx.setPalette(SP_PAL_AUTO);
            }
        }
        return kOk;
    }

    static SPColor rgb(const uint8_t *c)
    {
        return SmartPixel::Color(c[0], c[1], c[2]);
    }

    void style(SPEffects &e) const
    {
        styleColors(e);
        e.setSpeed(cfg.speed);
        e.setIntensity(cfg.intensity);
        e.setBackground(rgb(cfg.background));
        e.setReverse(cfg.flags & Config::kFlagReverse);
        e.setEasing(cfg.easing);
        e.setFrameRate(cfg.fps);
    }

    // The effect on the panel, which in a playlist is the item that is playing. Its own settings return when the list starts again
    SPEffects &showing()
    {
        return mode == kModePlaylist && player.index() < cfg.playlistCount ? listFx[player.index()] : fx;
    }

    // Settings that all effects share
    template <typename F> void forAll(F change)
    {
        change(fx);
        for (uint8_t i = 0; i < kMaxPlaylist; i++)
            change(listFx[i]);
    }

    void styleColors(SPEffects &e) const
    {
        e.setPalette(cfg.palette);
        if (cfg.nColors == 1)
            e.setColor(rgb(cfg.colors));
        else if (cfg.nColors == 2)
            e.setColors(rgb(cfg.colors), rgb(cfg.colors + 3));
        else if (cfg.nColors >= 3)
            e.setColors(rgb(cfg.colors), rgb(cfg.colors + 3), rgb(cfg.colors + 6));
    }

    void styleEntry(SPEffects &e, const PlaylistItem &item) const
    {
        style(e);
        e.setEffect(item.effect);
        e.setSpeed(item.speed);
        e.setIntensity(item.intensity);
        if (item.palette != SP_PAL_AUTO || cfg.nColors == 0)
            e.setPalette(item.palette);
    }

    void applyHardware()
    {
        if (platform.ledType)
        {
            driver.setPin(cfg.pin);
            driver.updateType(platform.ledType(cfg.order, cfg.white != 0));
        }
        screen.setLayout(cfg.layout);
        screen.setRotation(cfg.rotation);
        screen.updateLength(cfg.cols, cfg.rows);
    }

    void applyCommon()
    {
        screen.setBrightness(cfg.brightness);
        screen.setGamma(cfg.flags & Config::kFlagGamma);
        screen.setMirror(cfg.mirror & 1, cfg.mirror & 2);
    }

    // Presets that keep a buffer sized to the grid have to start again when the grid changes
    void reinitEffects()
    {
        if (!SPEffects::isEnabled(cfg.effect))
            cfg.effect = SP_FX_RAINBOW;
        fx.setEffect(cfg.effect);
        style(fx);
    }

    // goOn: something about the panel or the text has changed, what is playing goes on from where it is
    void applyMode(uint32_t now, bool goOn = false)
    {
        const uint8_t item = goOn && mode == kModePlaylist ? player.index() : 0;
        player.setTransition(0);
        player.setShuffle(false);
        if (!cfg.power)
        {
            player.stop();
            screen.clear();
            screen.show();
            stateChanged = true;
            return;
        }
        if (overlay)
        {
            player.play(*overlay);
            return;
        }
        switch (mode)
        {
        case kModePlaylist:
            if (cfg.playlistCount == 0)
            {
                mode = kModeEffect;
                playEffect();
                break;
            }
            for (uint8_t i = 0; i < cfg.playlistCount; i++)
            {
                styleEntry(listFx[i], cfg.playlist[i]);
                uint32_t ms = (uint32_t)cfg.playlist[i].seconds * 1000UL;
                if (i == 0)
                    player.play(listFx[i], ms);
                else
                    player.add(listFx[i], ms);
            }
            for (uint8_t i = 0; i < item && i + 1 < cfg.playlistCount; i++)
                player.next();
            player.setTransition(cfg.transitionMs);
            player.setShuffle(cfg.flags & Config::kFlagShuffle);
            break;
        case kModeText:
            playText(goOn);
            break;
        case kModeStream:
            player.stop();
            break;
        default:
            playEffect();
            break;
        }
        (void)now;
        stateChanged = true;
    }

    void playEffect()
    {
        player.play(fx);
    }

    void playText(bool goOn)
    {
        player.stop();
        const bool resume = goOn && text && !text->finished();
        const int32_t place = resume ? text->position() : 0;
        delete text;
        uint16_t ms = (uint16_t)(150 - (uint32_t)cfg.textSpeed * 140 / 255);
        text = new ScrollingText(cfg.text, cfg.textSize ? cfg.textSize : 1, picture, rgb(cfg.textColor), ms, cfg.textFlags & 1,
                                 rgb(cfg.textBackground));
        if (resume)
            text->continueFrom(place);
        player.play(*text);
    }

    void enterStream(uint32_t now)
    {
        if (mode != kModeStream)
        {
            previousMode = mode;
            mode = kModeStream;
            player.stop();
            screen.setFade(255);
            stateChanged = true;
        }
        lastStream = now;
    }

    void leaveStream(uint32_t now)
    {
        if (mode == kModeStream)
        {
            mode = previousMode == kModeStream ? (uint8_t)kModeEffect : previousMode;
            applyMode(now);
        }
    }

    void switchTo(uint8_t newMode, uint32_t now)
    {
        if (mode != newMode)
        {
            mode = newMode;
            cfg.mode = newMode;
            applyMode(now);
        }
    }

    uint8_t doSet(Reader &r, uint32_t now)
    {
        uint8_t param = r.u8();
        uint16_t value = (param == kTransition) ? r.u16() : (param >= kNext ? (r.left() ? r.u8() : 0) : r.u8());
        if (!r.ok)
            return kBadArguments;
        switch (param)
        {
        case kPower:
            cfg.power = value ? 1 : 0;
            applyMode(now);
            break;
        case kBrightness:
            cfg.brightness = (uint8_t)value;
            screen.setBrightness(cfg.brightness);
            break;
        case kMode:
            if (value != kModeEffect && value != kModePlaylist && value != kModeText)
                return kBadArguments;
            if (mode == kModeStream)
                mode = (uint8_t)value, cfg.mode = (uint8_t)value, applyMode(now);
            else
                switchTo((uint8_t)value, now);
            break;
        case kEffect:
            if (value >= SPEffects::count() || !SPEffects::isEnabled((uint8_t)value))
                return kBadArguments;
            cfg.effect = (uint8_t)value;
            fx.setEffect(cfg.effect);
            if (mode != kModeEffect)
            {
                mode = cfg.mode = kModeEffect;
                applyMode(now);
            }
            break;
        case kSpeed:
            cfg.speed = (uint8_t)value;
            fx.setSpeed(cfg.speed);
            showing().setSpeed(cfg.speed);
            break;
        case kIntensity:
            cfg.intensity = (uint8_t)value;
            fx.setIntensity(cfg.intensity);
            showing().setIntensity(cfg.intensity);
            break;
        case kPalette:
            if (value != SP_PAL_AUTO && !SPPalettes::exists((uint8_t)value))
                return kBadArguments;
            cfg.palette = (uint8_t)value;
            cfg.nColors = 0;
            fx.setPalette(cfg.palette);
            showing().setPalette(cfg.palette);
            break;
        case kReverse:
            setFlag(Config::kFlagReverse, value);
            forAll([&](SPEffects &e) { e.setReverse(value != 0); });
            break;
        case kFps:
            if (value < 1 || value > 100)
                return kBadArguments;
            cfg.fps = (uint8_t)value;
            forAll([&](SPEffects &e) { e.setFrameRate(cfg.fps); });
            break;
        case kEasing:
            if (value >= SP_EASE_COUNT)
                return kBadArguments;
            cfg.easing = (uint8_t)value;
            forAll([&](SPEffects &e) { e.setEasing(cfg.easing); });
            break;
        case kGamma:
            setFlag(Config::kFlagGamma, value);
            screen.setGamma(value != 0);
            break;
        case kRotation:
            if (value > 3)
                return kBadArguments;
            cfg.rotation = (uint8_t)value;
            screen.setRotation(cfg.rotation);
            reinitEffects();
            applyMode(now, true);
            break;
        case kMirror:
            cfg.mirror = (uint8_t)(value & 3);
            screen.setMirror(cfg.mirror & 1, cfg.mirror & 2);
            break;
        case kShuffle:
            setFlag(Config::kFlagShuffle, value);
            player.setShuffle(value != 0);
            break;
        case kTransition:
            cfg.transitionMs = value;
            if (mode == kModePlaylist)
                player.setTransition(value);
            break;
        case kStreamTimeout:
            if (value < 1)
                return kBadArguments;
            cfg.streamTimeout = (uint8_t)value;
            break;
        case kNext:
            if (mode == kModePlaylist)
                player.next();
            else if (mode == kModeEffect)
            {
                fx.next();
                cfg.effect = fx.effect();
            }
            break;
        case kPrevious:
            if (mode == kModePlaylist)
                player.previous();
            else if (mode == kModeEffect)
            {
                fx.previous();
                cfg.effect = fx.effect();
            }
            break;
        case kRandom:
            if (mode == kModeEffect)
            {
                fx.randomEffect();
                cfg.effect = fx.effect();
            }
            break;
        default:
            return kUnsupported;
        }
        return kOk;
    }

    void setFlag(uint8_t bit, uint16_t on)
    {
        if (on)
            cfg.flags |= bit;
        else
            cfg.flags &= (uint8_t)~bit;
    }

    uint8_t doSetColors(Reader &r, uint32_t)
    {
        uint8_t n = r.u8();
        if (n > 3 || r.left() < (size_t)n * 3)
            return kBadArguments;
        memset(cfg.colors, 0, sizeof(cfg.colors));
        for (uint8_t i = 0; i < n * 3; i++)
            cfg.colors[i] = r.u8();
        cfg.nColors = n;
        styleColors(fx);
        styleColors(showing());
        return kOk;
    }

    uint8_t doSetBackground(Reader &r)
    {
        for (int i = 0; i < 3; i++)
            cfg.background[i] = r.u8();
        if (!r.ok)
            return kBadArguments;
        forAll([&](SPEffects &e) { e.setBackground(rgb(cfg.background)); });
        return kOk;
    }

    // With a picture the text itself is only kept for the next start of the board, which shows it in the built-in font
    uint8_t doSetText(Reader &r, uint32_t now, bool withImage)
    {
        uint8_t flags = r.u8();
        uint8_t size = r.u8();
        uint8_t speed = r.u8();
        uint8_t color[3], bg[3];
        for (int i = 0; i < 3; i++)
            color[i] = r.u8();
        for (int i = 0; i < 3; i++)
            bg[i] = r.u8();
        char buf[kTextSize];
        r.str(buf, sizeof(buf));
        if (!r.ok || size < 1 || size > 4)
            return kBadArguments;
        uint8_t *image = 0;
        uint8_t scale = 1, height = 0;
        uint16_t width = 0;
        if (withImage)
        {
            scale = r.u8();
            height = r.u8();
            width = r.u16();
            size_t bytes = (size_t)width * ((height + 7) / 8);
            if (!r.ok || scale < 1 || scale > 16 || height < 1 || height > kMaxTextHeight || bytes < 1 || bytes > kMaxTextImage ||
                r.left() != bytes)
                return kBadArguments;
            image = (uint8_t *)malloc(bytes);
            if (!image)
                return kTooBig;
            for (size_t i = 0; i < bytes; i++)
                image[i] = r.u8();
        }
        const bool same = mode == kModeText && !strcmp(cfg.text, buf);
        player.stop();
        free(picture.bits);
        picture.bits = image;
        picture.width = width;
        picture.height = height;
        picture.scale = scale;
        cfg.textFlags = flags;
        cfg.textSize = size;
        cfg.textSpeed = speed;
        memcpy(cfg.textColor, color, 3);
        memcpy(cfg.textBackground, bg, 3);
        strcpy(cfg.text, buf);
        mode = cfg.mode = kModeText;
        applyMode(now, same);
        return kOk;
    }

    uint8_t doSetPlaylist(Reader &r, uint32_t now)
    {
        uint8_t n = r.u8();
        if (n > kMaxPlaylist || r.left() < (size_t)n * 6)
            return kBadArguments;
        PlaylistItem items[kMaxPlaylist];
        for (uint8_t i = 0; i < n; i++)
        {
            items[i].effect = r.u8();
            items[i].seconds = r.u16();
            items[i].speed = r.u8();
            items[i].intensity = r.u8();
            items[i].palette = r.u8();
            if (!SPEffects::isEnabled(items[i].effect) || items[i].seconds == 0)
                return kBadArguments;
        }
        for (uint8_t i = 0; i < n; i++)
            cfg.playlist[i] = items[i];
        cfg.playlistCount = n;
        if (mode == kModeStream)
        {
            if (n)
                previousMode = cfg.mode = kModePlaylist;
        }
        else
        {
            if (n)
                mode = cfg.mode = kModePlaylist;
            applyMode(now);
        }
        return kOk;
    }

    uint8_t doSetName(Reader &r)
    {
        char buf[kNameSize];
        r.str(buf, sizeof(buf));
        if (!r.ok || buf[0] == 0)
            return kBadArguments;
        strcpy(cfg.name, buf);
        return kOk;
    }

    uint8_t doSetWifi(Reader &r)
    {
        char ssid[33], pass[65];
        r.str(ssid, sizeof(ssid));
        r.str(pass, sizeof(pass));
        if (!r.ok || ssid[0] == 0 || (pass[0] != 0 && strlen(pass) < 8))
            return kBadArguments;
        strcpy(actionSsid, ssid);
        strcpy(actionPass, pass);
        action = kDoSetWifi;
        return kOk;
    }

    uint8_t doSetKey(Reader &r)
    {
        const uint8_t *k = r.take(kKeySize);
        if (!k)
            return kBadArguments;
        memcpy(actionKey, k, kKeySize);
        action = kDoSetKey;
        return kOk;
    }

    uint8_t doSetGrid(Reader &r, uint32_t now)
    {
        uint16_t c = r.u16(), rws = r.u16();
        uint8_t layout = r.u8();
        if (!r.ok || !gridFits(c, rws))
            return kBadArguments;
        bool ok = screen.updateLength(c, rws) && hasRoomFor(c, rws);
        if (ok)
        {
            cfg.cols = c;
            cfg.rows = rws;
            cfg.layout = layout;
            screen.setLayout(layout);
        }
        else
        {
            screen.updateLength(cfg.cols, cfg.rows);
        }
        reinitEffects();
        applyMode(now, true);
        return ok ? kOk : kTooBig;
    }

    bool hasRoomFor(uint16_t c, uint16_t r) const
    {
        if (!platform.hasRoom)
            return true;
        uint32_t leds = (uint32_t)c * r, bytes = leds * 2;
        uint32_t perColumn = (c > 1 && r > 1) ? 24UL * (c > r ? c : r) : 24UL;
        return platform.hasRoom(leds, bytes > perColumn ? bytes : perColumn);
    }

    uint8_t doSetLeds(Reader &r, uint32_t now)
    {
        uint8_t pin = r.u8(), order = r.u8(), white = r.u8();
        if (!r.ok || order > 5 || !validPin(pin))
            return kBadArguments;
        cfg.pin = pin;
        cfg.order = order;
        cfg.white = white ? 1 : 0;
        applyHardware();
        reinitEffects();
        applyMode(now, true);
        return kOk;
    }

    // GPIO numbers that can drive the LEDs. ESP8266: not the flash pins 6 to 11, not GPIO16. ESP32: not the flash pins
    // 6 to 11 and not the input only pins 34 to 39 (a few chips lack some of the others, the sketch then simply has no output).
    static bool validPin(uint8_t pin)
    {
#if defined(ESP32)
        return pin <= 33 && !(pin >= 6 && pin <= 11);
#else
        return pin <= 5 || (pin >= 12 && pin <= 15);
#endif
    }

    static SPColor color565(uint16_t v)
    {
        uint8_t r = (uint8_t)((v >> 11) & 31), g = (uint8_t)((v >> 5) & 63), b = (uint8_t)(v & 31);
        return SmartPixel::Color((uint8_t)((r << 3) | (r >> 2)), (uint8_t)((g << 2) | (g >> 4)), (uint8_t)((b << 3) | (b >> 2)));
    }

    bool doPixels(Reader &r, uint32_t now)
    {
        uint8_t flags = r.u8();
        uint16_t start = r.u16();
        uint16_t count = r.u16();
        size_t per = (flags & 2) ? 2 : 3;
        uint32_t total = (uint32_t)screen.width() * screen.height();
        if (!r.ok || r.left() < (size_t)count * per || (uint32_t)start + count > total)
            return false;
        if (!cfg.power)
            return true;
        enterStream(now);
        uint16_t w = screen.width();
        for (uint16_t i = 0; i < count; i++)
        {
            SPColor c;
            if (flags & 2)
            {
                uint16_t hi = r.u8();
                c = color565((uint16_t)((hi << 8) | r.u8()));
            }
            else
            {
                uint8_t cr = r.u8(), cg = r.u8(), cb = r.u8();
                c = SmartPixel::Color(cr, cg, cb);
            }
            uint32_t idx = (uint32_t)start + i;
            screen.drawPixel((int16_t)(idx % w), (int16_t)(idx / w), c);
        }
        if (flags & 1)
            screen.show();
        return true;
    }

    bool doFill(Reader &r, uint32_t now)
    {
        uint8_t flags = r.u8();
        uint8_t cr = r.u8(), cg = r.u8(), cb = r.u8();
        if (!r.ok)
            return false;
        if (!cfg.power)
            return true;
        enterStream(now);
        screen.fill(SmartPixel::Color(cr, cg, cb));
        if (flags & 1)
            screen.show();
        return true;
    }

    SmartPixel &screen;
    SmartPixelDriver &driver;
    SPEffects fx;
    SPEffects listFx[kMaxPlaylist];
    SPPlayer player;
    ScrollingText *text;
    ScrollingText::Picture picture = {0, 0, 0, 1};
    SPAnimation *overlay;
    uint8_t mode = kModeEffect;
    uint8_t previousMode;
    uint32_t lastStream;
    uint32_t lastChange;
    uint32_t handledAt = 0;
    bool dirty, saveNow, stateChanged;
    Action action;
    uint8_t actionKey[kKeySize];
    char actionSsid[33];
    char actionPass[65];
};

}

#endif

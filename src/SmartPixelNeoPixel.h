#ifndef SMARTPIXEL_NEOPIXEL_H
#define SMARTPIXEL_NEOPIXEL_H

#ifdef __cplusplus

#include "SmartPixelStrip.h"
#include "SmartPixelDriver.h"

/**
 * @brief Driver for WS2812 / SK6812 style LEDs. The output code is part of the library (SmartPixelStrip.*),
 * nothing else needs to be installed. Include it only when you want to light real LEDs.
 */
class SmartPixelNeoPixel : public SmartPixelDriver
{
public:
    /**
     * @param count Total LEDs (columns * rows).
     * @param pin Data pin.
     * @param type Color order and speed, for example NEO_GRB + NEO_KHZ800 or NEO_GRBW + NEO_KHZ800.
     */
    SmartPixelNeoPixel(uint16_t count, int16_t pin = 6, neoPixelType type = NEO_GRB + NEO_KHZ800)
        : strip(count, pin, type), pixelType(type) {}

    /** @brief Starts the strip and turns every LED off. */
    bool begin() override
    {
        bool ok = strip.begin();
        strip.clear();
        return ok;
    }

    /** @brief Hands out the strip's own pixel memory so SmartPixel can draw straight into it. */
    uint8_t *pixelMemory(uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &w, uint32_t &bytes) override
    {
        r = strip.getROffset();
        g = strip.getGOffset();
        b = strip.getBOffset();
        w = strip.getWOffset();
        bytes = strip.getNumBytes();
        return strip.getPixels();
    }

    /** @brief Stores one pixel in the strip. */
    void setPixel(uint16_t index, uint8_t r, uint8_t g, uint8_t b, uint8_t w) override { strip.setPixelColor(index, r, g, b, w); }

    /** @brief Sends the stored pixels to the LEDs. */
    void show() override { strip.show(); }

    /** @brief True when the LEDs have latched the previous frame. */
    bool canShow() override { return strip.canShow(); }

    /** @brief Changes the number of LEDs on the strip. */
    void setLength(uint16_t count) override { strip.updateLength(count); }

    /** @brief Changes the data pin. */
    void setPin(int16_t pin) override { strip.setPin(pin); }

    /** @brief The data pin. */
    int16_t getPin() const override { return strip.getPin(); }

    /** @brief Changes the color order and speed, for example NEO_GRB + NEO_KHZ800. */
    void updateType(uint16_t type) override
    {
        pixelType = type;
        strip.updateType(type);
    }

    /** @brief True for RGBW LED types. The white offset equals the red offset on RGB only strips. */
    bool hasWhite() const override { return ((pixelType >> 6) & 3) != ((pixelType >> 4) & 3); }

    /**
     * @brief Converts a color order string like "GRB" to the NEO_ constant.
     */
    static neoPixelType str2order(const char *order) { return SmartPixelStrip::str2order(order); }

    /**
     * @brief Access to the underlying strip for anything not covered here.
     */
    SmartPixelStrip &getStrip() { return strip; }

private:
    SmartPixelStrip strip;
    neoPixelType pixelType;
};

#endif
#endif

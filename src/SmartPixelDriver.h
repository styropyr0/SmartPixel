#ifndef SMARTPIXEL_DRIVER_H
#define SMARTPIXEL_DRIVER_H

#ifdef __cplusplus

#include <stdint.h>

/**
 * @brief Output side of SmartPixel.
 *
 * The graphics code never touches the LEDs directly, it hands the finished
 * pixels to a driver. Implement this to drive any LED chip, or to send the
 * frame somewhere else (a simulator, the network, ...).
 */
class SmartPixelDriver
{
public:
    /** Virtual so drivers can be destroyed through a base pointer. */
    virtual ~SmartPixelDriver() {}

    /**
     * @brief Prepares the output (pin mode etc).
     * @return True if the driver is ready, false otherwise.
     */
    virtual bool begin() { return true; }

    /**
     * @brief Stores one pixel to be sent on the next show().
     * @param index Position in the LED chain, 0 is the first LED.
     * @param r,g,b,w Channel values. Drivers without a white LED ignore w.
     */
    virtual void setPixel(uint16_t index, uint8_t r, uint8_t g, uint8_t b, uint8_t w) = 0;

    /**
     * @brief Sends the stored pixels to the LEDs.
     */
    virtual void show() = 0;

    /**
     * @brief Tells if the LEDs have a dedicated white channel (RGBW).
     */
    virtual bool hasWhite() const { return false; }

    /**
     * @brief Tells if show() can start right away without waiting for the previous latch.
     */
    virtual bool canShow() { return true; }

    /**
     * @brief Changes the number of LEDs in the chain.
     */
    virtual void setLength(uint16_t count) { (void)count; }

    /**
     * @brief Optional. Gives SmartPixel the memory the driver keeps its pixels in, so it can draw into it
     * directly instead of holding a second copy (see SP_SHARED_BUFFER).
     * @param r,g,b,w Position of each channel inside one pixel.
     * @param bytes Size of the memory.
     * @return The memory (bytes per pixel is 4 if hasWhite() else 3), or NULL if the driver has none.
     */
    virtual uint8_t *pixelMemory(uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &w, uint32_t &bytes)
    {
        (void)r;
        (void)g;
        (void)b;
        (void)w;
        (void)bytes;
        return 0;
    }

    /** @brief Changes the data pin. Drivers without a pin ignore it. */
    virtual void setPin(int16_t pin) { (void)pin; }

    /** @brief The data pin, or -1 if the driver does not have one. */
    virtual int16_t getPin() const { return -1; }

    /**
     * @brief Changes the LED type (color order, speed). The meaning of type depends on the driver.
     */
    virtual void updateType(uint16_t type) { (void)type; }
};

#endif
#endif

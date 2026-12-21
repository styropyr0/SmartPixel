#ifndef SMARTPIXEL_PALETTE_H
#define SMARTPIXEL_PALETTE_H

#ifdef __cplusplus

#include "SmartPixel.h"

/**
 * @brief Built-in color palettes. A palette is a smooth gradient you can read at any position 0 to 255.
 */
enum SPPaletteId
{
    SP_PAL_RAINBOW = 0,
    SP_PAL_OCEAN,
    SP_PAL_FOREST,
    SP_PAL_LAVA,
    SP_PAL_HEAT,
    SP_PAL_CLOUD,
    SP_PAL_PARTY,
    SP_PAL_SUNSET,
    SP_PAL_ICE,
    SP_PAL_AURORA,
    SP_PAL_CANDY,
    SP_PAL_NEON,
    SP_PAL_PASTEL,
    SP_PAL_MATRIX,
    SP_PAL_POLICE,
    SP_PAL_VU,
    SP_PAL_COUNT,
    SP_PAL_AUTO = 255
};

class SPPalettes
{
public:
    /**
     * @brief Color at a position that can be scrolled forever. 255 flows smoothly back into 0, palettes
     * that do not end where they start are played forward and then backward to hide the seam.
     */
    static SPColor color(uint8_t id, uint8_t pos);

    /**
     * @brief Color along the palette exactly as designed, 0 is the first color and 255 the last.
     * Use it for things that have a natural low to high scale, like heat or a level.
     */
    static SPColor ramp(uint8_t id, uint8_t pos);

    /** @brief Name of a palette. On AVR this is a flash string, which Serial.print() and String accept. */
    static SPName name(uint8_t id);

    /**
     * @brief Finds a palette by name (case does not matter), -1 if there is none.
     */
    static int16_t find(const char *name);
};

#endif
#endif

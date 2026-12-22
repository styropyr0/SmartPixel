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
    SP_PAL_USER = 200, // your own palettes are SP_PAL_USER, SP_PAL_USER + 1 and so on, see SPPalettes::setUser()
    SP_PAL_AUTO = 255
};

/** How many palettes of your own there can be. Each takes a few bytes of RAM, so the small AVR boards start with none. */
#ifndef SP_USER_PALETTES
#if defined(__AVR__)
#define SP_USER_PALETTES 0
#else
#define SP_USER_PALETTES 8
#endif
#endif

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

    /**
     * @brief Makes a palette of your own, which is then used like the others with the id SP_PAL_USER + slot.
     * @param slot 0 to SP_USER_PALETTES - 1.
     * @param stops Four bytes per color: position (0 to 255, rising), red, green, blue. Not copied, it has to stay in memory.
     * @param count Number of colors, 0 takes the palette away.
     */
    static void setUser(uint8_t slot, const uint8_t *stops, uint8_t count);

    /** @brief True if the id is a built-in palette or one of your own that has been set. */
    static bool exists(uint8_t id);

    /** @brief Name of a palette. On AVR this is a flash string, which Serial.print() and String accept. */
    static SPName name(uint8_t id);

    /**
     * @brief Finds a palette by name (case does not matter), -1 if there is none.
     */
    static int16_t find(const char *name);
};

#endif
#endif

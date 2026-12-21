#ifndef SMARTPIXEL_EASING_H
#define SMARTPIXEL_EASING_H

#ifdef __cplusplus

#include <math.h>
#include "SmartPixelConfig.h"

/**
 * @brief Easing curves. They turn a straight 0..1 progress into a motion that speeds up, slows down,
 * overshoots or bounces. Formulas are the usual ones from easings.net.
 */
enum SPEase
{
    SP_EASE_LINEAR = 0,
    SP_EASE_IN_QUAD,
    SP_EASE_OUT_QUAD,
    SP_EASE_INOUT_QUAD,
    SP_EASE_IN_CUBIC,
    SP_EASE_OUT_CUBIC,
    SP_EASE_INOUT_CUBIC,
    SP_EASE_IN_SINE,
    SP_EASE_OUT_SINE,
    SP_EASE_INOUT_SINE,
    SP_EASE_IN_EXPO,
    SP_EASE_OUT_EXPO,
    SP_EASE_INOUT_EXPO,
    SP_EASE_IN_BACK,
    SP_EASE_OUT_BACK,
    SP_EASE_INOUT_BACK,
    SP_EASE_IN_ELASTIC,
    SP_EASE_OUT_ELASTIC,
    SP_EASE_INOUT_ELASTIC,
    SP_EASE_IN_BOUNCE,
    SP_EASE_OUT_BOUNCE,
    SP_EASE_INOUT_BOUNCE,
    SP_EASE_COUNT
};

namespace SPEasing
{
    static inline float outBounce(float t)
    {
        const float n1 = 7.5625f, d1 = 2.75f;
        if (t < 1.0f / d1)
            return n1 * t * t;
        if (t < 2.0f / d1)
        {
            t -= 1.5f / d1;
            return n1 * t * t + 0.75f;
        }
        if (t < 2.5f / d1)
        {
            t -= 2.25f / d1;
            return n1 * t * t + 0.9375f;
        }
        t -= 2.625f / d1;
        return n1 * t * t + 0.984375f;
    }

    /**
     * @brief Applies an easing curve.
     * @param type One of SPEase.
     * @param t Progress from 0 to 1 (values outside are clamped).
     * @return Eased progress. Back and elastic curves go a little below 0 or above 1.
     */
    static inline float apply(uint8_t type, float t)
    {
        if (t <= 0.0f)
            return 0.0f;
        if (t >= 1.0f)
            return 1.0f;
        const float PI_ = 3.14159265f;
        const float c1 = 1.70158f, c2 = c1 * 1.525f, c3 = c1 + 1.0f;
        const float c4 = 2.0f * PI_ / 3.0f, c5 = 2.0f * PI_ / 4.5f;
        switch (type)
        {
        case SP_EASE_IN_QUAD:
            return t * t;
        case SP_EASE_OUT_QUAD:
            return 1.0f - (1.0f - t) * (1.0f - t);
        case SP_EASE_INOUT_QUAD:
            return t < 0.5f ? 2.0f * t * t : 1.0f - powf(-2.0f * t + 2.0f, 2.0f) / 2.0f;
        case SP_EASE_IN_CUBIC:
            return t * t * t;
        case SP_EASE_OUT_CUBIC:
            return 1.0f - powf(1.0f - t, 3.0f);
        case SP_EASE_INOUT_CUBIC:
            return t < 0.5f ? 4.0f * t * t * t : 1.0f - powf(-2.0f * t + 2.0f, 3.0f) / 2.0f;
        case SP_EASE_IN_SINE:
            return 1.0f - cosf(t * PI_ / 2.0f);
        case SP_EASE_OUT_SINE:
            return sinf(t * PI_ / 2.0f);
        case SP_EASE_INOUT_SINE:
            return -(cosf(PI_ * t) - 1.0f) / 2.0f;
        case SP_EASE_IN_EXPO:
            return powf(2.0f, 10.0f * t - 10.0f);
        case SP_EASE_OUT_EXPO:
            return 1.0f - powf(2.0f, -10.0f * t);
        case SP_EASE_INOUT_EXPO:
            return t < 0.5f ? powf(2.0f, 20.0f * t - 10.0f) / 2.0f : (2.0f - powf(2.0f, -20.0f * t + 10.0f)) / 2.0f;
        case SP_EASE_IN_BACK:
            return c3 * t * t * t - c1 * t * t;
        case SP_EASE_OUT_BACK:
            return 1.0f + c3 * powf(t - 1.0f, 3.0f) + c1 * powf(t - 1.0f, 2.0f);
        case SP_EASE_INOUT_BACK:
            return t < 0.5f ? (powf(2.0f * t, 2.0f) * ((c2 + 1.0f) * 2.0f * t - c2)) / 2.0f
                            : (powf(2.0f * t - 2.0f, 2.0f) * ((c2 + 1.0f) * (t * 2.0f - 2.0f) + c2) + 2.0f) / 2.0f;
        case SP_EASE_IN_ELASTIC:
            return -powf(2.0f, 10.0f * t - 10.0f) * sinf((t * 10.0f - 10.75f) * c4);
        case SP_EASE_OUT_ELASTIC:
            return powf(2.0f, -10.0f * t) * sinf((t * 10.0f - 0.75f) * c4) + 1.0f;
        case SP_EASE_INOUT_ELASTIC:
            return t < 0.5f ? -(powf(2.0f, 20.0f * t - 10.0f) * sinf((20.0f * t - 11.125f) * c5)) / 2.0f
                            : (powf(2.0f, -20.0f * t + 10.0f) * sinf((20.0f * t - 11.125f) * c5)) / 2.0f + 1.0f;
        case SP_EASE_IN_BOUNCE:
            return 1.0f - outBounce(1.0f - t);
        case SP_EASE_OUT_BOUNCE:
            return outBounce(t);
        case SP_EASE_INOUT_BOUNCE:
            return t < 0.5f ? (1.0f - outBounce(1.0f - 2.0f * t)) / 2.0f : (1.0f + outBounce(2.0f * t - 1.0f)) / 2.0f;
        default:
            return t;
        }
    }

    /**
     * @brief Name of an easing curve, for menus and serial commands.
     */
    SPName name(uint8_t type);
    // namespace SPEasing
}

#endif
#endif

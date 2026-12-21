#include "SmartPixelAnimations.h"
#include <stdlib.h>
#include <string.h>

bool SPPlayer::add(SPAnimation &a, uint32_t durationMs)
{
    if (count >= SP_MAX_PLAYLIST)
        return false;
    items[count] = &a;
    durations[count] = durationMs;
    count++;
    if (!running)
    {
        running = true;
        current = 0;
        fresh = true;
    }
    return true;
}

void SPPlayer::play(SPAnimation &a, uint32_t durationMs)
{
    count = 0;
    add(a, durationMs);
    current = 0;
    fresh = true;
    running = true;
    phase = 0;
    pendingNext = false;
    grid.setFade(255);
}

uint8_t SPPlayer::pickNext() const
{
    if (shuffleOn && count > 1)
    {
        uint8_t n = (uint8_t)SmartPixel::rnd(count - 1);
        return n >= current ? n + 1 : n;
    }
    return (current + 1) % count;
}

// Switches animation, through a fade if a transition is set
void SPPlayer::goTo(uint8_t index)
{
    target = index;
    if (transitionMs && running && !fresh)
        pendingNext = true;
    else
    {
        current = index;
        fresh = true;
    }
}

void SPPlayer::next()
{
    if (!count)
        return;
    goTo(pickNext());
}

void SPPlayer::previous()
{
    if (!count)
        return;
    goTo((current + count - 1) % count);
}

void SPPlayer::startCurrent(uint32_t now)
{
    items[current]->begin(grid, now);
    startedAt = now;
    fresh = false;
    lastFrame = now - items[current]->getInterval();
}

bool SPPlayer::update(uint32_t now)
{
    if (!running || !count)
        return false;
    if (!fresh && phase == 0)
    {
        SPAnimation *a = items[current];
        bool timeUp = durations[current] && (uint32_t)(now - startedAt) >= durations[current];
        if (a->finished() && count == 1)
        {
            running = false;
            return false;
        }
        if (a->finished() || timeUp)
            next();
        if (pendingNext)
        {
            pendingNext = false;
            phase = 1;
            phaseStart = now;
        }
    }
    uint32_t half = transitionMs / 2 ? transitionMs / 2 : 1;
    if (phase == 1)
    {
        uint32_t el = now - phaseStart;
        if (el >= half)
        {
            current = target;
            fresh = true;
            phase = 2;
            grid.setFade(0);
        }
        else
            grid.setFade((uint8_t)(255 - (el * 255) / half));
    }
    if (fresh)
    {
        startCurrent(now);
        if (phase == 2)
            phaseStart = now;
    }
    else if (phase == 2)
    {
        uint32_t el = now - phaseStart;
        if (el >= half)
        {
            phase = 0;
            grid.setFade(255);
        }
        else
            grid.setFade((uint8_t)((el * 255) / half));
    }
    SPAnimation *a = items[current];
    if ((uint32_t)(now - lastFrame) < a->getInterval())
        return false;
    lastFrame = now;
    a->draw(grid, now);
    grid.show();
    return true;
}

void SPRainbow::draw(SmartPixel &g, uint32_t now)
{
    uint16_t W = g.width(), H = g.height();
    uint16_t base = (uint16_t)(now * speed);
    uint16_t stepX = 65536UL / (W ? W : 1);
    uint16_t stepY = 65536UL / ((H ? H : 1) * 3);
    for (uint16_t y = 0; y < H; y++)
    {
        for (uint16_t x = 0; x < W; x++)
            g.drawPixel(x, y, SmartPixel::ColorHSV((uint16_t)(base + x * stepX + y * stepY)));
    }
}

void SPPlasma::draw(SmartPixel &g, uint32_t now)
{
    uint16_t W = g.width(), H = g.height();
    uint8_t t = (uint8_t)(now / 20);
    for (uint16_t y = 0; y < H; y++)
    {
        for (uint16_t x = 0; x < W; x++)
        {
            uint16_t a = SmartPixel::sine8((uint8_t)(x * scale + t));
            uint16_t b = SmartPixel::sine8((uint8_t)(y * scale - t * 2));
            uint16_t c = SmartPixel::sine8((uint8_t)((x + y) * (scale / 2) + t * 3));
            g.drawPixel(x, y, SmartPixel::ColorHSV((uint16_t)(((a + b + c) / 3) * 257)));
        }
    }
}

SPFire::~SPFire()
{
    free(heat);
}

void SPFire::start(SmartPixel &g, uint32_t now)
{
    (void)now;
    uint16_t W = g.width(), H = g.height();
    if (!heat || W != w || H != h)
    {
        free(heat);
        heat = (uint8_t *)calloc((size_t)W * H, 1);
        w = W;
        h = H;
    }
    else
    {
        memset(heat, 0, (size_t)W * H);
    }
    g.clear();
}

void SPFire::draw(SmartPixel &g, uint32_t now)
{
    (void)now;
    if (!heat)
        return;

    uint16_t maxCool = (uint16_t)(((uint16_t)cooling * 10) / h + 2);
    for (uint32_t i = 0; i < (uint32_t)w * h; i++)
    {
        uint8_t c = (uint8_t)SmartPixel::rnd(maxCool);
        heat[i] = heat[i] > c ? heat[i] - c : 0;
    }

    for (uint16_t y = 0; y < h; y++)
    {
        uint16_t y1 = y + 1 < h ? y + 1 : h - 1;
        uint16_t y2 = y + 2 < h ? y + 2 : h - 1;
        for (uint16_t x = 0; x < w; x++)
        {
            uint16_t xl = x ? x - 1 : x;
            uint16_t xr = x + 1 < w ? x + 1 : x;
            heat[y * w + x] = (uint8_t)(((uint16_t)heat[y1 * w + xl] + heat[y1 * w + x] + heat[y1 * w + xr] + heat[y2 * w + x]) / 4);
        }
    }

    if (SmartPixel::rnd(256) < sparking)
    {
        uint16_t x = SmartPixel::rnd(w);
        uint16_t v = heat[(h - 1) * w + x] + 160 + SmartPixel::rnd(95);
        heat[(h - 1) * w + x] = v > 255 ? 255 : (uint8_t)v;
    }

    for (uint16_t y = 0; y < h; y++)
    {
        for (uint16_t x = 0; x < w; x++)
        {
            uint8_t t192 = (uint8_t)(((uint16_t)heat[y * w + x] * 191) / 255);
            uint8_t ramp = (uint8_t)((t192 & 63) << 2);
            SPColor c;
            if (t192 > 128)
                c = SmartPixel::Color(255, 255, ramp);
            else if (t192 > 64)
                c = SmartPixel::Color(255, ramp, 0);
            else
                c = SmartPixel::Color(ramp, 0, 0);
            g.drawPixel(x, y, c);
        }
    }
}

SPMatrixRain::~SPMatrixRain()
{
    free(head);
}

void SPMatrixRain::start(SmartPixel &g, uint32_t now)
{
    (void)now;
    uint16_t W = g.width();
    if (!head || W != w)
    {
        free(head);
        head = (int16_t *)malloc(sizeof(int16_t) * W);
        w = W;
    }
    if (head)
    {
        for (uint16_t i = 0; i < W; i++)
            head[i] = -1;
    }
    g.clear();
}

void SPMatrixRain::draw(SmartPixel &g, uint32_t now)
{
    (void)now;
    if (!head)
        return;
    int16_t H = (int16_t)g.height();
    g.fade(70);
    for (uint16_t x = 0; x < w; x++)
    {
        if (head[x] < 0)
        {
            if (SmartPixel::rnd(100) < density)
                head[x] = 0;
            continue;
        }
        if (head[x] < H)
            g.drawPixel(x, head[x], SmartPixel::Color(190, 255, 190));
        head[x]++;
        if (head[x] > H + 6)
            head[x] = -1;
    }
}

void SPScrollText::start(SmartPixel &g, uint32_t now)
{
    (void)now;
    x = (int16_t)g.width();
    g.fill(bg);
}

void SPScrollText::draw(SmartPixel &g, uint32_t now)
{
    (void)now;
    g.fill(bg);
    g.setTextSize(size);
    g.setTextWrap(false);
    g.setTextColor(color);
    g.setCursor(x, ((int16_t)g.height() - 7 * size) / 2);
    g.print(text);
    x--;
    if (x < -g.textWidth(text))
    {
        if (loop)
            x = (int16_t)g.width();
        else
            done = true;
    }
}

void SPBouncingBall::start(SmartPixel &g, uint32_t now)
{
    (void)now;
    x = g.width() / 2.0f;
    y = g.height() / 2.0f;
    g.clear();
}

void SPBouncingBall::draw(SmartPixel &g, uint32_t now)
{
    (void)now;
    float maxX = g.width() - 1.0f - radius;
    float maxY = g.height() - 1.0f - radius;
    g.fade(90);
    x += vx;
    y += vy;
    if (x < radius)
    {
        x = radius;
        vx = -vx;
        hue += 9000;
    }
    if (x > maxX)
    {
        x = maxX;
        vx = -vx;
        hue += 9000;
    }
    if (y < radius)
    {
        y = radius;
        vy = -vy;
        hue += 9000;
    }
    if (y > maxY)
    {
        y = maxY;
        vy = -vy;
        hue += 9000;
    }
    g.fillCircle((int16_t)(x + 0.5f), (int16_t)(y + 0.5f), radius, SmartPixel::ColorHSV(hue));
}

void SPTwinkle::draw(SmartPixel &g, uint32_t now)
{
    (void)now;
    g.fade(40);
    for (uint8_t i = 0; i < count; i++)
        g.drawPixel(SmartPixel::rnd(g.width()), SmartPixel::rnd(g.height()), SmartPixel::ColorHSV(SmartPixel::rnd(65535), 120, 255));
}

void SPFrames::draw(SmartPixel &g, uint32_t now)
{
    (void)now;
    if (!frames)
    {
        done = true;
        return;
    }
    g.clear();
    g.drawRGB565(x, y, data + (uint32_t)index * w * h, w, h, key);
    index++;
    if (index >= frames)
    {
        if (loop)
        {
            index = 0;
        }
        else
        {
            index = frames - 1;
            done = true;
        }
    }
}

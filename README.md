# SmartPixel: Advanced Driver for NeoPixel LED Arrays

[![CI](https://github.com/styropyr0/SmartPixel/actions/workflows/ci.yml/badge.svg?branch=master)](https://github.com/styropyr0/SmartPixel/actions/workflows/ci.yml)
[![Remote control](https://github.com/styropyr0/SmartPixel/actions/workflows/remote.yml/badge.svg?branch=master)](https://github.com/styropyr0/SmartPixel/actions/workflows/remote.yml)
[![Examples](https://github.com/styropyr0/SmartPixel/actions/workflows/examples.yml/badge.svg?branch=master)](https://github.com/styropyr0/SmartPixel/actions/workflows/examples.yml)
[![Arduino lint](https://github.com/styropyr0/SmartPixel/actions/workflows/lint.yml/badge.svg?branch=master)](https://github.com/styropyr0/SmartPixel/actions/workflows/lint.yml)

[![Arduino Library Manager](https://www.ardu-badge.com/badge/SmartPixel.svg)](https://www.ardu-badge.com/SmartPixel)
[![Release](https://img.shields.io/github/v/release/styropyr0/SmartPixel)](https://github.com/styropyr0/SmartPixel/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)
[![Boards](https://img.shields.io/badge/boards-AVR%20%7C%20ESP8266%20%7C%20ESP32-00979D)](#install)
[![Last commit](https://img.shields.io/github/last-commit/styropyr0/SmartPixel)](https://github.com/styropyr0/SmartPixel/commits/master)
[![Open issues](https://img.shields.io/github/issues/styropyr0/SmartPixel)](https://github.com/styropyr0/SmartPixel/issues)

<p align="center">
  <em>
    Screenshots from <a href="https://github.com/styropyr0/SmartPixel-App">SmartPixel-App</a>,
    connected to an ESP8266 running the
    <a href="https://github.com/styropyr0/SmartPixel/tree/master/examples/RemoteControl">RemoteControl</a>
    example sketch.
  </em>
</p>

<p align="center">
  <a href="https://pub-3b102de89d7542a8bfd005af12dd955c.r2.dev/SmartPixel.apk">
    <img src="https://img.shields.io/badge/Download-Android%20APK-3DDC84?style=for-the-badge&logo=android&logoColor=white" alt="Download SmartPixel Android APK">
  </a>
</p>

<p align="center">
  <img src="https://raw.githubusercontent.com/styropyr0/SmartPixel-App/main/docs/control.png" width="180" alt="Control">
  <img src="https://raw.githubusercontent.com/styropyr0/SmartPixel-App/main/docs/draw.png" width="180" alt="Draw">
  <img src="https://raw.githubusercontent.com/styropyr0/SmartPixel-App/main/docs/text.png" width="180" alt="Text">
  <img src="https://raw.githubusercontent.com/styropyr0/SmartPixel-App/main/docs/settings.png" width="180" alt="Settings">
</p>

Use a chain of addressable LEDs as a screen. You tell it how many columns and rows there are and how the
chain is wired, then draw with x,y coordinates. It also has the usual NeoPixel strip API, so code written for
NeoPixel strips works on it too.

The graphics part has no dependencies. The frame goes out through a small `SmartPixelDriver` interface, and
`SmartPixelNeoPixel.h` is a ready-made driver for WS2812 / SK6812 LEDs. The LED timing code is part of the
library (`SmartPixelStrip.*`), so no other library needs to be installed.

## Install

Download the repository as a ZIP from GitHub and use *Sketch > Include Library > Add .ZIP Library* in the Arduino IDE,
or clone it into your Arduino `libraries` folder:

    git clone https://github.com/styropyr0/SmartPixel.git

Then open one of the examples under *File > Examples > SmartPixel*. It works on AVR (Uno, Nano, Mega), ESP32,
ESP8266 and other boards that the bundled LED driver supports. The Uno needs a few special settings, see
[Arduino Uno, Nano and other small boards](#arduino-uno-nano-and-other-small-boards).

```cpp
#include <SmartPixel.h>
#include <SmartPixelNeoPixel.h>

SmartPixelNeoPixel driver(16 * 16, 5);
SmartPixel screen(driver, 16, 16, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG);

void setup()
{
    screen.begin();
    screen.setBrightness(40);
    screen.fillCircle(8, 8, 4, SP_ORANGE);
    screen.setCursor(2, 5);
    screen.print("Hi");
    screen.show();
}
```

## What carries over from NeoPixel

| NeoPixel | SmartPixel |
|---|---|
| `begin`, `show`, `clear` | same |
| `setPixelColor(n, r, g, b)` / `(n, r, g, b, w)` / `(n, color)` | same, n counts along the chain |
| `getPixelColor(n)`, `numPixels()` | same |
| `fill(color, first, count)` | same |
| `setBrightness`, `getBrightness` | same, but applied on output so you never lose color quality (on AVR it is applied as colors are drawn, see the Uno section) |
| `Color(r,g,b)`, `Color(r,g,b,w)`, `ColorHSV` | same, same 0xWWRRGGBB packing |
| `gamma8`, `gamma32`, `sine8` | same |
| `rainbow(firstHue, reps, sat, val, gammify)` | same |
| `getPixels()` | same, frame in chain order (always R,G,B,W order, the driver handles the real color order) |
| `canShow`, `setPin`, `getPin`, `updateType`, `str2order` | passed to the driver (`str2order` is on `SmartPixelNeoPixel`) |
| `updateLength(n)` | `updateLength(cols, rows)` |
| RGB and RGBW LEDs | same, the white channel is only stored when the driver says the LEDs have one |

## What it adds

- Grid addressing: `drawPixel(x, y, color)`, `getPixel`, `indexOf`, `blendPixel`
- Wiring layouts: first LED in any corner, row or column first, zigzag or progressive
- Several panels chained together (`setTiles`), rotation (`setRotation`) and flipping (`setMirror`)
- Lines, rectangles, circles, triangles (outline and filled)
- Text with the built in 5x7 font, numbers, 1 bit bitmaps, RGB565 images (PROGMEM works)
- `scroll` (allocates a temporary copy of the frame, avoid it on an Uno), `fade`, `mix`, `scale`, `Wheel`
- Gamma on output (`setGamma`) and a current limit (`setMaxMilliamps`)
- 47 ready-made animation presets (18 of them on an Uno, see below) with speed, intensity, palette, colors and direction controls
  (see [Animation presets](#animation-presets))
- Animations that don't block, with a player that runs a playlist (with fade transitions, shuffle, next and
  previous), plus scrolling text and RGB565 frame sequences. Make your own by extending `SPAnimation` and
  writing `draw()`.
- 16 color palettes (`SPPalettes`) and 22 easing curves (`SPEasing`: quad, cubic, sine, expo, back, elastic,
  bounce, each in/out/in-out)
- More drawing: rounded rectangles, gradients (`fillGradient`), progress bars, additive color (`addPixel`),
  `blur`, `reflect` (mirror one half onto the other) and a master fade (`setFade`)

## Animation presets

```cpp
#include <SmartPixelEffects.h>

SPEffects effects(SP_FX_FIRE);   // pick any preset
SPPlayer player(screen);

void setup() {
    // ...screen.begin() etc
    effects.setSpeed(160);             // 0 pauses, 128 is normal, 255 is about 4x
    effects.setIntensity(200);         // what "more" means depends on the preset (see below)
    effects.setPalette(SP_PAL_OCEAN);  // or effects.setColors(SP_RED, SP_BLUE) for your own colors
    effects.setReverse(true);          // run the other way
    player.play(effects);
}

void loop() { player.update(); }
```

You can change every setting while it runs, speed changes have no jump. `effects.setEffect(SP_FX_PLASMA)`,
`next()`, `previous()` and `randomEffect()` switch preset. `SPEffects::find("bouncing balls")` finds a
preset by name (handy for serial, MQTT or web commands), `SPEffects::name(id)` goes the other way.

| Setting | What it does |
|---|---|
| `setSpeed(0-255)` | 0 pauses, 128 is the normal pace, 255 about 4 times faster |
| `setIntensity(0-255)` | the "amount" of the preset: tail length, number of balls, sparks or drops, wave size, flame height... |
| `setPalette(id)` | one of the `SP_PAL_` palettes; `SP_PAL_AUTO` (default) uses the one each preset was designed with |
| `setColors(a, b[, c])`, `setColor(a)` | your own colors, blended into a loop, instead of a palette |
| `setBackground(color)` | color behind the animation (for presets that redraw every frame) |
| `setReverse(bool)` | other direction, or upside down |
| `setEasing(type)` | curve for the `SP_FX_EASED` preset |
| `setFrameRate(fps)` | how often a frame is drawn, 1-100 (default 40) |

**Presets** (`SP_FX_...`)

| Group | Presets |
|---|---|
| Basic | `SOLID`, `BLINK`, `BREATHE`, `STROBE`, `HEARTBEAT`, `COLOR_CYCLE`, `WIPE` |
| Rainbow and color flow | `RAINBOW`, `FLOW`, `GLITTER`, `THEATER`, `THEATER_RAINBOW`, `RADIAL`, `SWIRL`, `CHECKERS` |
| Chasing and scanning | `CHASE`, `COMET`, `SCANNER` (Larson), `DUAL_SCANNER`, `RUNNING`, `METEOR`, `POLICE` |
| Bouncy | `BOUNCE` (drops and bounces), `ELASTIC` (overshoots and settles), `BACK` (winds up, overshoots), `EASED` (any curve), `BALLS` (gravity, they lose energy and restart), `BALLS_2D` (bounce off the walls), `EQUALIZER` (springy bars with falling peaks) |
| Sparkle and light shows | `TWINKLE`, `SPARKLE`, `CONFETTI`, `SHIMMER`, `FIREWORKS`, `LIGHTNING`, `CANDLE` |
| Panel and organic | `PLASMA`, `WAVES`, `NOISE`, `LAVA_LAMP`, `RIPPLE`, `DNA`, `LIFE` (Conway) |
| Falling | `FIRE`, `MATRIX`, `RAIN`, `SNOW` |

Presets that follow the chain (`CHASE`, `SCANNER`, `BALLS`...) work on any strip or panel. The ones that use x
and y (`PLASMA`, `RIPPLE`...) also work on a single row. `FIRE`, `MATRIX`, `RAIN`, `SNOW`, `EQUALIZER` and
`BALLS` turn a single strip into one column that runs along the strip.

The player can fade between presets and shuffle them. The fade covers the whole frame, so presets that leave
trails fade out cleanly too:

```cpp
player.add(fire, 8000);          // ms each, 0 = until it finishes
player.add(plasma, 8000);
player.setTransition(600);       // fade through black between them
player.setShuffle(true);
// player.next(); player.previous();
```

See the `EffectsShowcase` (control everything from the Serial Monitor) and `EffectsPlaylist` examples.
Each preset keeps a few bytes of state (about 100 bytes per `SPEffects` object), and `FIRE`, `MATRIX`, `RAIN`, `SNOW`, `EQUALIZER` and `LIFE` allocate
a small buffer (about one byte per LED for fire and life, a few bytes per column for the others) while they run.

## Examples

| Example | What it shows |
|---|---|
| `HelloGrid` | shapes and text on a panel |
| `LinearChase` | a chase on a single strip, a good first test of your wiring |
| `AnimationPlayer` | a playlist of scrolling text, rainbow and fire with the classic `SPAnimation` classes |
| `EffectsShowcase` | every preset, controlled from the Serial Monitor (speed, color, palette, direction...) |
| `EffectsPlaylist` | presets with their own settings, fading into each other in random order |
| `NeoPixelCompat` | the NeoPixel strip calls on the same object |

## Wiring layouts

Combine one flag from each group.

| Flag | Meaning |
|---|---|
| `SP_TOP_LEFT`, `SP_TOP_RIGHT`, `SP_BOTTOM_LEFT`, `SP_BOTTOM_RIGHT` | corner where LED 0 sits |
| `SP_ROW_MAJOR`, `SP_COL_MAJOR` | chain runs along rows first, or down columns first |
| `SP_PROGRESSIVE`, `SP_ZIGZAG` | every line goes the same way, or every other line runs backwards |

Not sure how your panel is wired? Call `setPixelColor(0, SP_RED)` and `setPixelColor(1, SP_RED)` and see
where the red LEDs show up.

With several panels, `setTiles(tileW, tileH, tileLayout)` says how the panels are chained and the layout
given to the constructor describes the wiring inside one panel.

## Arduino Uno, Nano and other small boards

An Uno has 32 KB of flash and 2 KB of RAM, so two things work differently there (automatically, nothing to set up):

**Flash: only 18 of the 47 presets are compiled in.** A preset that is switched off costs nothing. The small set is
`SOLID BLINK BREATHE STROBE COLOR_CYCLE RAINBOW FLOW THEATER THEATER_RAINBOW CHASE COMET SCANNER DUAL_SCANNER BOUNCE TWINKLE SPARKLE POLICE FIRE`.
`SPEffects::isEnabled(id)` tells which ones you have, and `setEffect`, `next`, `previous`, `randomEffect` and
`find` only use those. To change the set, edit `src/SmartPixelEffectsConfig.h` in the library folder (a `#define` in your
sketch is not seen by the library, because the library is compiled separately):

```cpp
#define SP_FX_SET 1        // 0 = all presets, 1 = the small set (default on AVR), 2 = none, then pick your own
#define SP_FX_ON_PLASMA 1  // switch single presets on...
#define SP_FX_ON_FIRE 0    // ...or off
```

What each extra preset adds to a sketch, measured with avr-gcc for an Uno (they share code, so it is not a plain sum):

| Preset | Flash | Preset | Flash | Preset | Flash |
|---|---|---|---|---|---|
| `GLITTER` | 0.2 KB | `RUNNING` | 0.5 KB | `RADIAL` | 0.8 KB |
| `HEARTBEAT` | 0.3 KB | `WIPE` | 0.5 KB | `SHIMMER` | 0.7 KB |
| `CONFETTI` | 0.4 KB | `CHECKERS` | 0.5 KB | `METEOR` | 0.8 KB |
| `LIGHTNING` | 0.9 KB | `CANDLE` | 0.9 KB | `PLASMA` | 1.1 KB |
| `WAVES` | 0.7 KB | `LIFE` | 1.2 KB | `MATRIX`, `RAIN`, `SNOW` | 1.3 KB (together) |
| `NOISE` | 1.3 KB | `RIPPLE` | 1.5 KB | `SWIRL` | 1.2 KB |
| `BALLS`, `EQUALIZER` | 1.6 KB each | `ELASTIC`, `BACK`, `EASED` | 1.7 KB (together) | `LAVA_LAMP` | 1.6 KB |
| `DNA` | 1.9 KB | `FIREWORKS` | 2.0 KB | `BALLS_2D` | 2.1 KB |

The default set plus Serial and String (the `EffectsShowcase` example) is about 30 KB, so there is room for about 1.5 KB
more. Names, palettes and tables are kept in flash, not RAM.

**RAM: the frame is drawn straight into the strip's own memory** (`SP_SHARED_BUFFER`, on by default on AVR) instead of
keeping a second copy. A 16x16 panel then needs 768 bytes of RAM instead of 1536. The trade-offs while it is on:
brightness, gamma and the fade of `SPPlayer` transitions are applied when something is *drawn*, so set
`setBrightness()` before drawing; `getPixel()` returns the dimmed value; and `setMaxMilliamps()` has no effect, keep the
brightness low instead. `FIRE` also needs one byte per LED while it runs, the other presets only a few bytes.
Rough RAM use of a 16x16 panel on an Uno: 768 bytes for the frame, 256 for fire, 100 or so for the animation objects, and the
Arduino core and `Serial` take about 250. The Uno has 2048, so a panel much bigger than 16x16 will not fit.

## ESP32 and ESP8266

Nothing blocks for long: animations draw one frame per `update()` call, so keep `update()` in `loop()` and the Wi-Fi
and watchdog tasks keep running. Only `show()` is blocking, it sends the frame with interrupts off. The presets that
touch every pixel (plasma, noise, ripple...) call `yield()` between rows, so a large panel on an ESP8266 does not
starve the Wi-Fi stack. Boards that do not need it compile it away.

## Control from your phone (ESP8266 and ESP32)

`examples/RemoteControl` turns an ESP8266 or an ESP32 into a networked panel that the SmartPixel Controller Android app drives over
Wi-Fi: pick presets and palettes, build playlists, scroll text, paint pixels live and stream images. Set the pin
at the top of the sketch, flash it, and enter the six digit PIN that the serial monitor prints (and a panel at least 7 rows
tall scrolls, once its size is known) in the app. The app then asks for the size of the panel and the board remembers it. The PIN starts an X25519 key exchange that hands the phone a random 128-bit key. From then
on UDP and TCP traffic is encrypted and authenticated with AES-128-GCM and a key derived per session from that key. If the board cannot join a network it opens its own one, `SmartPixel-XXXX`. The wire format is in
[docs/REMOTE_PROTOCOL.md](docs/REMOTE_PROTOCOL.md). The sketch compiles to nothing on other boards.
The default LED pin is GPIO4 on an ESP8266 (D2 on a NodeMCU) and GPIO16 on an ESP32; change `LED_PIN` at the top of the
sketch. On an ESP8266 the crypto is the BearSSL of the core, on an ESP32 it is mbedTLS (hardware accelerated) with the small
X25519 in `SPCurve25519.h`, and both speak the same protocol, so the app does not care which board it finds.

## Memory

The frame lives in RAM: 3 bytes per LED, 4 for RGBW (on AVR it is the strip's own memory, see above). A 16x16 panel needs 768 bytes, a 32x32 about 3 KB.

## Writing your own driver

Anything that can show a frame works: derive from `SmartPixelDriver`, implement `setPixel(index, r, g, b, w)` and
`show()`, and pass it to `SmartPixel` instead of `SmartPixelNeoPixel`. Optional functions cover the white channel,
changing the length, the pin and `pixelMemory()`, which lets a driver hand over its own pixel memory so the frame is
not kept twice. A driver that prints the frame to the Serial Monitor or sends it over the network is a good way to
test a sketch without LEDs.

## Tests

The tests run on the PC with a fake driver, no hardware needed. This builds and runs them in every configuration
(shared buffer on and off, all presets and the small Uno set):

    bash test/run_tests.sh

Extra compiler flags are passed on, for example `bash test/run_tests.sh -fsanitize=address,undefined`.
They run every preset on several grid shapes (including 1x1 and a single strip) with every setting at its
extreme. `test/heap_guard.h` can be added with `-include` when building `SmartPixelEffects.cpp` to catch
buffer overruns on a compiler without sanitizers.

`.github/workflows/ci.yml` runs this on every push and pull request on GitHub, once more with the sanitizers, and
compiles all the examples for the Uno, Mega, ESP32 and ESP8266. A sketch that no longer fits on an Uno fails there.
The remote control firmware has its own PC tests (`bash test/remote/run_tests.sh <esp8266 core folder>`), which use the
BearSSL source from the ESP8266 core and compare the crypto with vectors from `test/remote/vectors.py`.

## Status

The library is tested on a PC with a fake driver and compiles for the Uno, Mega, ESP32 and ESP8266. It has not been
tried on real LEDs yet, so timing and wiring on real hardware are still to be confirmed. Bug reports are welcome.

## License

MIT, see `LICENSE`. The LED output files (`src/SmartPixelStrip*`, `src/rp2040_pio.h`) keep their own license,
the LGPL version 3 or later, as stated at the top of each file (full text in `src/LICENSE-LGPL-3.0.txt`).

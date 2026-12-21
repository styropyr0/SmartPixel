#include <SmartPixel.h>
#include <SmartPixelEffects.h>
#include <SmartPixelNeoPixel.h>

// All the built in presets on one object, controlled from the Serial Monitor (115200 baud, send with "Newline").
//
//   n / p          next / previous preset
//   <name>         jump to a preset by name, for example:  fire   or   bouncing balls
//   s+ / s-        faster / slower              s=200   sets the speed (0 pauses, 128 is normal)
//   i+ / i-        more / less intensity        i=200   sets the intensity
//   c              next palette                 c=ocean selects a palette by name
//   r              reverse direction
//   e=outbounce    easing curve for the "Eased" preset
//   list           print every preset
//
// Works on a strip or a panel, change the size below.
// On an Arduino Uno / Nano only a small set of presets is compiled in (they have 32 KB of flash and 2 KB of RAM),
// 'list' shows which. Edit SmartPixelEffectsConfig.h in the library to choose others.

#define LED_PIN 5
#define COLS 16
#define ROWS 16

SmartPixelNeoPixel driver(COLS * ROWS, LED_PIN, NEO_GRB + NEO_KHZ800);
SmartPixel screen(driver, COLS, ROWS, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG);
SPEffects effects(SP_FX_RAINBOW);
SPPlayer player(screen);

uint8_t paletteIndex = 0;
bool reversed = false;
String line;

void printState()
{
    Serial.print(SPEffects::name(effects.effect()));
    Serial.print("  speed ");
    Serial.print(effects.getSpeed());
    Serial.print("  intensity ");
    Serial.print(effects.getIntensity());
    Serial.print("  palette ");
    Serial.println(SPPalettes::name(effects.getPalette()));
}

void handle(String cmd)
{
    cmd.trim();
    cmd.toLowerCase();
    if (cmd == "n")
        effects.next();
    else if (cmd == "p")
        effects.previous();
    else if (cmd == "s+")
        effects.setSpeed(min(255, effects.getSpeed() + 16));
    else if (cmd == "s-")
        effects.setSpeed(max(0, effects.getSpeed() - 16));
    else if (cmd == "i+")
        effects.setIntensity(min(255, effects.getIntensity() + 16));
    else if (cmd == "i-")
        effects.setIntensity(max(0, effects.getIntensity() - 16));
    else if (cmd.startsWith("s="))
        effects.setSpeed(constrain(cmd.substring(2).toInt(), 0, 255));
    else if (cmd.startsWith("i="))
        effects.setIntensity(constrain(cmd.substring(2).toInt(), 0, 255));
    else if (cmd == "c")
    {
        paletteIndex = (paletteIndex + 1) % SP_PAL_COUNT;
        effects.setPalette(paletteIndex);
    }
    else if (cmd.startsWith("c="))
    {
        int p = SPPalettes::find(cmd.substring(2).c_str());
        if (p >= 0)
            effects.setPalette(p);
    }
    else if (cmd == "r")
    {
        reversed = !reversed;
        effects.setReverse(reversed);
    }
    else if (cmd.startsWith("e="))
    {
        for (uint8_t i = 0; i < SP_EASE_COUNT; i++)
        {
            String n = SPEasing::name(i);
            n.toLowerCase();
            if (n == cmd.substring(2))
            {
                effects.setEasing(i);
                effects.setEffect(SP_FX_EASED);
            }
        }
    }
    else if (cmd == "list")
    {
        for (uint8_t i = 0; i < SPEffects::count(); i++)
            if (SPEffects::isEnabled(i))
                Serial.println(SPEffects::name(i));
        return;
    }
    else
    {
        int id = SPEffects::find(cmd.c_str());
        if (id >= 0)
            effects.setEffect(id);
        else
            Serial.println("unknown command, send 'list' to see the presets");
    }
    printState();
}

void setup()
{
    Serial.begin(115200);
    screen.begin();
    screen.setBrightness(40);
    screen.setMaxMilliamps(1500);
    player.play(effects);
    Serial.println("SmartPixel presets, send 'list' for the names");
    printState();
}

void loop()
{
    player.update();

    while (Serial.available())
    {
        char c = Serial.read();
        if (c == '\n' || c == '\r')
        {
            if (line.length())
                handle(line);
            line = "";
        }
        else
        {
            line += c;
        }
    }
}

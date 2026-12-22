// Control a SmartPixel grid from the SmartPixel Controller Android app, over Wi-Fi.
//
// Needs an ESP8266 (NodeMCU, Wemos D1 mini...) or an ESP32 board. Flash it and open the serial monitor (115200): until it is
// paired the monitor prints a six digit PIN and the address every few seconds (a panel at least 7 rows tall also scrolls the
// PIN). Enter them in the app once, and from then on everything between the app and the board is encrypted and authenticated
// (AES-128-GCM, see docs/REMOTE_PROTOCOL.md).
//
// The app sets the size of the panel, the wiring, LED type, data pin, name and Wi-Fi network, and the board remembers them.
// The values below are only the starting point of a fresh board:
//   LED_PIN      Any output pin. Not 6 to 11 (flash), and on the ESP32 not 34 to 39 (input only). GPIO4 is D2 on a NodeMCU.
//   WIFI_SSID    The network to join, with WIFI_PASSWORD. Put both in a file secrets.h next to this sketch, which git ignores.
//                Without a name, or if it cannot join, the board opens its own network (SmartPixel-XXXX).
//   AP_PASSWORD  Password of the board's own network, at least 8 characters. Change it.
//   RESET_PIN    Hold it low (the FLASH or BOOT button) for 5 seconds to forget the paired phones and show a new PIN.

#if defined(ESP8266) || defined(ESP32)

#if defined(ESP32)
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <WiFi.h>
#else
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>
#endif
#include <SmartPixel.h>
#include <SmartPixelNeoPixel.h>
#include <WiFiUdp.h>

#include "SPServer.h"
#if __has_include("secrets.h")
#include "secrets.h"
#endif

#if defined(ESP32)
#define LED_PIN 16
#else
#define LED_PIN 4
#endif

#ifndef WIFI_SSID
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#endif

#define AP_PASSWORD "smartpixel"

#define UDP_PORT 4210
#define TCP_PORT 4211

#define RESET_PIN 0

using namespace spx;

SmartPixelNeoPixel leds(1, LED_PIN, NEO_RGB + NEO_KHZ800);
SmartPixel screen(leds, 1, 1);
Device device(screen, leds);

WiFiUDP udp;
WiFiServer tcpServer(TCP_PORT);
WiFiClient tcpClients[kMaxTcp];
uint32_t tcpLastRx[kMaxTcp];

uint8_t pairingKey[kKeySize];
bool paired = false;
char pairingText[32];
SPScrollText *pairingAnimation = 0;

uint32_t lastSlowTick = 0;
uint32_t resetHeldSince = 0;

static uint32_t crc32(const uint8_t *data, size_t n)
{
    uint32_t crc = 0xFFFFFFFFUL;
    for (size_t i = 0; i < n; i++)
    {
        crc ^= data[i];
        for (int b = 0; b < 8; b++)
            crc = (crc >> 1) ^ (0xEDB88320UL & (0 - (crc & 1)));
    }
    return ~crc;
}

// A file holds the data and then a CRC of it, so a half written file is noticed
static bool readRecord(const char *path, uint8_t *buf, size_t cap, size_t &n)
{
    File f = LittleFS.open(path, "r");
    if (!f)
        return false;
    size_t size = f.size();
    if (size < 5 || size - 4 > cap)
    {
        f.close();
        return false;
    }
    f.read(buf, size);
    f.close();
    n = size - 4;
    return crc32(buf, n) == getU32(buf + n);
}

static bool writeRecord(const char *path, const uint8_t *data, size_t n)
{
    String tmp = String(path) + ".new";
    File f = LittleFS.open(tmp, "w");
    if (!f)
        return false;
    uint8_t crc[4];
    putU32(crc, crc32(data, n));
    bool ok = f.write(data, n) == n && f.write(crc, 4) == 4;
    f.close();
    return ok && LittleFS.rename(tmp, path);
}

static void saveConfig()
{
    static uint8_t buf[kConfigSize];
    size_t n = device.cfg.save(buf, sizeof(buf));
    if (n)
        writeRecord("/config.bin", buf, n);
}

static void saveKey()
{
    uint8_t buf[kKeySize + 1];
    memcpy(buf, pairingKey, kKeySize);
    buf[kKeySize] = paired ? 1 : 0;
    writeRecord("/key.bin", buf, sizeof(buf));
}

static void fillRandom(uint8_t *out, size_t n)
{
    for (size_t i = 0; i < n; i += 4)
    {
#if defined(ESP32)
        uint32_t r = esp_random();
#else
        uint32_t r = ESP.random() ^ micros();
#endif
        for (size_t j = 0; j < 4 && i + j < n; j++)
            out[i + j] = (uint8_t)(r >> (8 * j));
    }
}

static uint16_t ledType(uint8_t order, bool white)
{
    static const neoPixelType rgb[] = {NEO_GRB, NEO_RGB, NEO_BRG, NEO_RBG, NEO_GBR, NEO_BGR};
    static const neoPixelType rgbw[] = {NEO_GRBW, NEO_RGBW, NEO_BRGW, NEO_RBGW, NEO_GBRW, NEO_BGRW};
    if (order > 5)
        order = spx::kOrderRgb;
    return (white ? rgbw[order] : rgb[order]) + NEO_KHZ800;
}

// Tells if the memory that is left can run a grid of this size, so a grid that is too large is refused instead of leaving
// the LEDs dark or the board without memory for Wi-Fi.
static bool hasRoom(uint32_t ledCount, uint32_t effectBytes)
{
    if (ledCount <= 1024)
        return true;
#if defined(ESP32)
    size_t output = 0;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
    output = (size_t)ledCount * (leds.hasWhite() ? 4 : 3) * 8 * 4;
#endif
    size_t largest = output > effectBytes ? output : effectBytes;
    return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= largest &&
           heap_caps_get_free_size(MALLOC_CAP_8BIT) >= output + effectBytes + 40000;
#else
    return ESP.getMaxFreeBlockSize() >= effectBytes && ESP.getFreeHeap() >= effectBytes + 12000;
#endif
}

class EspNet : public Net
{
public:
    void udpSend(uint32_t ip, uint16_t port, const uint8_t *data, size_t n) override
    {
        udp.beginPacket(IPAddress(ip), port);
        udp.write(data, n);
        udp.endPacket();
    }

    void tcpSend(int conn, const uint8_t *data, size_t n) override
    {
        if (conn >= 0 && conn < kMaxTcp && tcpClients[conn].connected())
            tcpClients[conn].write(data, n);
    }

    void tcpClose(int conn) override
    {
        if (conn >= 0 && conn < kMaxTcp)
            tcpClients[conn].stop();
    }
};

EspNet espNet;
LinkServer server(device, espNet);

/** Prints the PIN and the address to the serial monitor, which is the way to read them on a strip or a small panel. */
static void printPairingHint()
{
    if (!server.wire.pairingOpen(millis()))
        return;
    Serial.printf("\nPairing PIN: %s\n", server.wire.pin());
    Serial.printf("Address: %s\n", (server.accessPoint ? WiFi.softAPIP() : WiFi.localIP()).toString().c_str());
    Serial.println("Enter both in the SmartPixel Controller app.");
}

/** Shows a new PIN on the monitor and, on a panel at least 7 rows tall, as scrolling text. */
static void showPin(uint32_t now)
{
    snprintf(pairingText, sizeof(pairingText), "PIN %s", server.wire.pin());
    device.clearOverlay(now);
    delete pairingAnimation;
    pairingAnimation = 0;
    if (screen.height() >= 7)
    {
        pairingAnimation = new SPScrollText(pairingText, SP_WHITE, 1, 70, true);
        device.showOverlay(pairingAnimation, now);
    }
    printPairingHint();
}

/** Opens pairing with a new PIN for windowMs (0 keeps it open until a phone has paired). The loop then shows the PIN. */
static void openPairing(uint32_t now, uint32_t windowMs)
{
    server.wire.openPairing(now, windowMs);
}

static void onPaired(void *)
{
    paired = true;
    saveKey();
    device.clearOverlay(millis());
    delete pairingAnimation;
    pairingAnimation = 0;
    Serial.println("Paired.");
}

static void startNewKey(uint32_t now)
{
    fillRandom(pairingKey, kKeySize);
    paired = false;
    saveKey();
    server.wire.setKey(pairingKey);
    server.unpaired = true;
    openPairing(now, 0);
}

static bool loadWifi(char *ssid, char *pass)
{
    uint8_t buf[100];
    size_t n;
    if (!readRecord("/wifi.bin", buf, sizeof(buf), n))
        return false;
    Reader r(buf, n);
    r.str(ssid, 33);
    r.str(pass, 65);
    return r.ok && ssid[0];
}

static void saveWifi(const char *ssid, const char *pass)
{
    uint8_t buf[100];
    Writer w(buf, sizeof(buf));
    w.str(ssid);
    w.str(pass);
    writeRecord("/wifi.bin", buf, w.n);
}

static void startAccessPoint()
{
    char name[24];
    snprintf(name, sizeof(name), "SmartPixel-%02X%02X", device.platform.id[4], device.platform.id[5]);
    WiFi.mode(WIFI_AP);
    WiFi.softAP(name, AP_PASSWORD);
    server.accessPoint = true;
    Serial.printf("Access point %s (password %s), address %s\n", name, AP_PASSWORD, WiFi.softAPIP().toString().c_str());
}

static void connectWifi()
{
    char ssid[33] = WIFI_SSID, pass[65] = WIFI_PASSWORD;
    loadWifi(ssid, pass);
    WiFi.persistent(false);
    if (ssid[0] == 0)
    {
        startAccessPoint();
        return;
    }
    WiFi.mode(WIFI_STA);
#if defined(ESP32)
    WiFi.setSleep(false);
#else
    WiFi.setSleepMode(WIFI_NONE_SLEEP);
#endif
    WiFi.begin(ssid, pass);
    Serial.printf("Joining %s", ssid);
    for (int i = 0; i < 40 && WiFi.status() != WL_CONNECTED; i++)
    {
        delay(500);
        Serial.print('.');
    }
    if (WiFi.status() == WL_CONNECTED)
    {
        Serial.printf("\nAddress %s\n", WiFi.localIP().toString().c_str());
        return;
    }
    Serial.println("\nCould not join, starting the access point instead.");
    startAccessPoint();
}

static void startServices()
{
    udp.begin(UDP_PORT);
    tcpServer.begin();
    tcpServer.setNoDelay(true);

    char host[32];
    snprintf(host, sizeof(host), "smartpixel-%02x%02x", device.platform.id[4], device.platform.id[5]);
    if (MDNS.begin(host))
    {
        MDNS.addService("smartpixel", "udp", UDP_PORT);
        MDNS.addServiceTxt("smartpixel", "udp", "name", (const char *)device.cfg.name);
    }
}

static void pollUdp(uint32_t now)
{
    static uint8_t buffer[kMaxPacket + 16];
    for (int i = 0; i < 6; i++)
    {
        int size = udp.parsePacket();
        if (size <= 0)
            return;
        if (size > (int)kMaxPacket)
        {
#if defined(ESP32) && defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
            udp.clear();
#else
            udp.flush();
#endif
            continue;
        }
        int n = udp.read(buffer, sizeof(buffer));
        server.onUdp(buffer, n > 0 ? (size_t)n : 0, (uint32_t)udp.remoteIP(), udp.remotePort(), now);
    }
}

static void pollTcp(uint32_t now)
{
    if (tcpServer.hasClient())
    {
        WiFiClient c = tcpServer.accept();
        int slot = -1;
        for (int i = 0; i < kMaxTcp; i++)
            if (!tcpClients[i].connected())
            {
                slot = i;
                break;
            }
        if (slot < 0)
        {
            c.stop();
        }
        else
        {
            server.tcpClosed(slot);
            tcpClients[slot] = c;
            tcpClients[slot].setNoDelay(true);
            tcpLastRx[slot] = now;
        }
    }
    uint8_t chunk[256];
    for (int i = 0; i < kMaxTcp; i++)
    {
        WiFiClient &c = tcpClients[i];
        int guard = 0;
        while (c.connected() && c.available() > 0 && guard++ < 8)
        {
            int n = c.read(chunk, sizeof(chunk));
            if (n <= 0)
                break;
            tcpLastRx[i] = now;
            server.onTcp(i, chunk, (size_t)n, now);
        }
        if (c.connected() && (now - tcpLastRx[i]) > 90000UL)
            c.stop();
    }
    static bool wasConnected[kMaxTcp];
    for (int i = 0; i < kMaxTcp; i++)
    {
        bool up = tcpClients[i].connected();
        if (wasConnected[i] && !up)
            server.tcpClosed(i);
        wasConnected[i] = up;
    }
}

static void carryOutAction(uint32_t now)
{
    Action a = device.takeAction();
    if (a == kNoAction)
        return;
    delay(150);
    switch (a)
    {
    case kDoReboot:
        saveConfig();
        ESP.restart();
        break;
    case kDoSetKey:
        memcpy(pairingKey, device.newKey(), kKeySize);
        paired = true;
        saveKey();
        server.wire.setKey(pairingKey);
        Serial.println("Key changed. Other phones must pair again.");
        break;
    case kDoOpenPairing:
        openPairing(now, 120000UL);
        break;
    case kDoSetWifi:
        saveConfig();
        saveWifi(device.newSsid(), device.newPassword());
        ESP.restart();
        break;
    case kDoFactoryReset:
        LittleFS.remove("/config.bin");
        LittleFS.remove("/key.bin");
        LittleFS.remove("/wifi.bin");
        ESP.restart();
        break;
    default:
        break;
    }
    (void)now;
}

static void serialCommands(uint32_t now)
{
    while (Serial.available())
    {
        String line = Serial.readStringUntil('\n');
        line.trim();
        if (line == "pair")
            openPairing(now, 120000UL);
        else if (line == "pin")
            printPairingHint();
        else if (line == "newcode")
            startNewKey(now);
        else if (line == "ip")
            Serial.println(server.accessPoint ? WiFi.softAPIP() : WiFi.localIP());
        else if (line == "help")
            Serial.println("pair, pin, newcode, ip");
    }
}

void setup()
{
    Serial.begin(115200);
    delay(50);
    Serial.println("\nSmartPixel remote control");
    pinMode(RESET_PIN, INPUT_PULLUP);

    if (!LittleFS.begin())
    {
        LittleFS.format();
        LittleFS.begin();
    }

#if defined(ESP32)
    uint64_t efuseMac = ESP.getEfuseMac();
    for (int i = 0; i < 6; i++)
        device.platform.id[i] = (uint8_t)(efuseMac >> (8 * i));
#else
    WiFi.macAddress(device.platform.id);
#endif
    device.platform.ledType = ledType;
    device.platform.hasRoom = hasRoom;
    screen.begin();

    static Config config;
    config.defaults(1, 1, SP_TOP_LEFT | SP_ROW_MAJOR | SP_ZIGZAG, LED_PIN);
    static uint8_t buf[kConfigSize + 4];
    size_t n;
    if (readRecord("/config.bin", buf, kConfigSize, n))
        config.load(buf, n);
    uint32_t now = millis();
    device.begin(config, now);

    connectWifi();
    startServices();

    server.wire.begin(fillRandom);
    server.onPaired = onPaired;

    uint8_t keyBuf[kKeySize + 1];
    if (readRecord("/key.bin", keyBuf, sizeof(keyBuf), n) && n == kKeySize + 1)
    {
        memcpy(pairingKey, keyBuf, kKeySize);
        paired = keyBuf[kKeySize] != 0;
    }
    else
    {
        fillRandom(pairingKey, kKeySize);
        paired = false;
        saveKey();
    }
    server.wire.setKey(pairingKey);

    server.unpaired = !paired;
    if (!paired)
        openPairing(millis(), 0);
    Serial.println("Type 'help' for commands.");
}

void loop()
{
    uint32_t now = millis();
    pollUdp(now);
    pollTcp(now);
    device.loop(now);
    server.loop(now);
    carryOutAction(now);
    if (device.wantsSave(now))
        saveConfig();
#if defined(ESP8266)
    MDNS.update();
#endif
    serialCommands(now);
    static uint32_t nextHint = 0;
    if (server.wire.pairingOpen(now) && (int32_t)(now - nextHint) >= 0)
    {
        nextHint = now + 4000;
        printPairingHint();
    }
    if (pairingAnimation && !server.wire.pairingOpen(now))
    {
        device.clearOverlay(now);
        delete pairingAnimation;
        pairingAnimation = 0;
    }
    if (server.wire.takePinFresh() && server.wire.pairingOpen(now))
    {
        showPin(now);
        nextHint = now + 4000;
    }

    if (now - lastSlowTick > 1000)
    {
        lastSlowTick = now;
        device.platform.rssi = (int8_t)WiFi.RSSI();
        device.platform.freeHeap = ESP.getFreeHeap();
        device.platform.uptimeSeconds = now / 1000;
    }

    if (digitalRead(RESET_PIN) == LOW)
    {
        if (!resetHeldSince)
            resetHeldSince = now ? now : 1;
        else if (now - resetHeldSince > 5000)
        {
            resetHeldSince = 0;
            startNewKey(now);
        }
    }
    else
    {
        resetHeldSince = 0;
    }
}

#else

// The remote control needs an ESP8266 or an ESP32, so this sketch does nothing on other boards.
void setup() {}
void loop() {}

#endif

// The link to booster-fans.jhpinder.com: tells it how things are, and gets settings and new firmware from it.
// It has a task of its own, so a slow connection never holds up the thermostat. Without the website everything
// carries on with the last settings, which are kept in flash.
#pragma once
#include <Arduino.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WiFiClientSecure.h>
#include <mutex>
#include "fan_logic.h"

namespace booster {

// What somebody asked a thermostat for on the website
struct Wish {
    uint32_t id = 0;
    int mode = -1;       // as in Mode, or -1 for no change
    float target = NAN;  // °F, or NAN for no change
    float low = NAN, high = NAN;  // the same, for Auto
};

class Cloud {
public:
    // kind is "thermostat" or "supply". Call after homeSpan.begin().
    // Both have to be literals: they are also put in the file as a mark, by which the website tells what it is.
// name is what the website calls it, and has to stay around.
#define CLOUD_BEGIN(cloud, kind, version, name) (cloud).start(kind, version, name, "BOOSTER-FIRMWARE|" kind "|" version "|")
    void start(const char *kind, const char *version, const char *name, const char *mark);
    // Set this before starting: no naps for the radio. It misses less then, but gives off more heat. For what listens
    // to other ESP32s.
    bool alwaysListening = false;
    // What to show on the website, as a JSON object. Cheap: it is sent with the next check-in.
    void report(const String &json);
    // True if the settings changed since the last call
    bool takeConfig(Config &config);
    // The supply temperature as the website last heard it, for when the sensor itself isn't heard. NAN if unknown.
    float relayedSupply();
    // True once for each wish. Call wishGranted() when it is done and reported, and the website hears so right away.
    bool takeWish(Wish &wish);
    void wishGranted(uint32_t id);
    // New firmware is in place. Call ESP.restart() when it suits.
    bool restartWanted() const { return restart; }

private:
    static void run(void *self);
    bool checkIn();
    void install(uint32_t id, const String &version, size_t size, const String &md5);
    void confirmFirmware(bool ok);

    const char *kind = "";
    const char *version = "";
    const char *name = "";
    WiFiClientSecure client;
    HTTPClient http;
    Preferences prefs;
    uint32_t every = 30000;
    uint32_t tried = 0;  // the last update that was started, so one that failed isn't tried for ever
    int rev = 0;
    bool unconfirmed = false;
    String problem;
    volatile bool restart = false;
    TaskHandle_t task = nullptr;

    std::mutex lock;  // for what follows
    String state = "{}";
    Wish wish;
    bool wishWaiting = false;
    uint32_t did = 0;  // the last wish that was granted
    Config config;
    bool configChanged = false;
    float supply = NAN;
    uint32_t supplyAt = 0;
};

}  // namespace booster

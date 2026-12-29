#include "cloud.h"
#include <ArduinoJson.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>
#include <esp_wifi.h>
#include "secrets.h"

#define SITE "https://booster-fans.jhpinder.com"

// The certificate authorities that browsers trust. certs/make-bundle.py makes the file.
extern "C" const uint8_t booster_ca_bundle[];

// New firmware has to reach the website before it is kept. If it can't, or keeps crashing, the old one comes back.
extern "C" bool verifyRollbackLater() { return true; }

namespace booster {

static constexpr uint32_t PROVE_WITHIN_MS = 15 * 60 * 1000;

struct Field { const char *name; float Config::*value; float lo, hi; };
static const Field FIELDS[] = {
    {"startDelta", &Config::startDelta, 0, 20},  {"fullDelta", &Config::fullDelta, 0, 40},
    {"limitedMax", &Config::limitedMax, 0, 100}, {"minSpeed", &Config::minSpeed, 0, 50},
    {"maxSpeed", &Config::maxSpeed, 10, 100},    {"coolSpan", &Config::coolSpan, 1, 30},
    {"heatSpan", &Config::heatSpan, 1, 30},      {"autoBand", &Config::autoBand, 0, 5},
    {"roomOffset", &Config::roomOffset, -10, 10},
};

static void readConfig(JsonVariantConst from, Config &to) {
    for (const Field &f : FIELDS) if (from[f.name].is<float>()) to.*f.value = clampTo(from[f.name].as<float>(), f.lo, f.hi);
}

void Cloud::start(const char *kind_, const char *version_, const char *name_, const char *mark) {
    kind = kind_;
    version = version_;
    name = name_;
    Serial.println(mark);  // printed so that the compiler keeps it

    prefs.begin("booster");
    tried = prefs.getUInt("tried", 0);
    JsonDocument saved;
    if (!deserializeJson(saved, prefs.getString("config", "{}"))) {
        readConfig(saved["config"], config);
        rev = saved["rev"] | 0;
    }
    configChanged = true;

    esp_ota_img_states_t image;
    unconfirmed = esp_ota_get_state_partition(esp_ota_get_running_partition(), &image) == ESP_OK && image == ESP_OTA_IMG_PENDING_VERIFY;
    if (unconfirmed) Serial.println("This firmware is new. It is kept once it has reached the website.");

    client.setCACertBundle(booster_ca_bundle);
    client.setTimeout(15);
    // Checking the certificates is some 8 seconds of arithmetic for this chip. The connection is then kept open, so it is
    // seldom needed. A weak signal makes it much slower still.
    client.setHandshakeTimeout(60);
    http.setReuse(true);
    http.setTimeout(15000);
    http.setConnectTimeout(10000);
    xTaskCreatePinnedToCore(run, "cloud", 12288, this, 1, &task, 0);
}

void Cloud::report(const String &json) { std::lock_guard<std::mutex> hold(lock); state = json; }

bool Cloud::takeConfig(Config &to) {
    std::lock_guard<std::mutex> hold(lock);
    if (!configChanged) return false;
    configChanged = false;
    to = config;
    return true;
}

bool Cloud::takeWish(Wish &to) {
    std::lock_guard<std::mutex> hold(lock);
    if (!wishWaiting) return false;
    wishWaiting = false;
    to = wish;
    return true;
}

void Cloud::wishGranted(uint32_t id) {
    { std::lock_guard<std::mutex> hold(lock); did = id; }
    if (task) xTaskNotifyGive(task);
}

float Cloud::relayedSupply() {
    std::lock_guard<std::mutex> hold(lock);
    return !isnan(supply) && millis() - supplyAt < 3 * 60 * 1000 ? supply : NAN;
}

void Cloud::run(void *self) {
    Cloud &me = *static_cast<Cloud *>(self);
    for (;;) {
        const bool online = WiFi.status() == WL_CONNECTED;
        if (online && me.alwaysListening) esp_wifi_set_ps(WIFI_PS_NONE);
        const bool ok = online && me.checkIn();
        if (ok) me.confirmFirmware(true);
        else if (millis() > PROVE_WITHIN_MS) me.confirmFirmware(false);
        while (me.restart) vTaskDelay(portMAX_DELAY);
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ok ? me.every : online ? 20000 : 2000));  // less if there is news
    }
}

void Cloud::confirmFirmware(bool ok) {
    if (!unconfirmed) return;
    unconfirmed = false;
    if (ok) {
        esp_ota_mark_app_valid_cancel_rollback();
        Serial.println("The new firmware works, so it is kept.");
    } else {
        Serial.println("The new firmware can't reach the website. Going back to the old one.");
        esp_ota_mark_app_invalid_rollback_and_reboot();
    }
}

bool Cloud::checkIn() {
    JsonDocument say;
    say["mac"] = WiFi.macAddress();
    say["kind"] = kind;
    say["name"] = name;
    say["version"] = version;
    say["rev"] = rev;
    say["tried"] = tried;
    say["uptime"] = millis() / 1000;
    say["heap"] = ESP.getMinFreeHeap();
    say["rssi"] = WiFi.RSSI();
    if (problem.length()) say["problem"] = problem;
    { std::lock_guard<std::mutex> hold(lock); say["state"] = serialized(state); say["did"] = did; }
    String body;
    serializeJson(say, body);

    if (!http.begin(client, SITE "/api/device/checkin")) return false;
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", "Bearer " DEVICE_TOKEN);
    const bool fresh = !client.connected();
    const uint32_t began = millis();
    const int status = http.POST(body);
    const String answer = status == 200 ? http.getString() : String();
    http.end();  // the connection stays open for the next one
    if (status != 200) {
        char why[80] = "";
        if (status < 0) client.lastError(why, sizeof why);
        Serial.printf("Check-in with the website failed after %u ms: %d %s %s\n", millis() - began, status, status < 0 ? HTTPClient::errorToString(status).c_str() : "", why);
        client.stop();
        return false;
    }
    Serial.printf("Checked in with the website in %u ms%s.\n", millis() - began, fresh ? ", with a new connection" : "");
    JsonDocument got;
    if (deserializeJson(got, answer)) return false;

    const int newRev = got["rev"] | 0;
    if (got["config"].is<JsonObject>() && newRev != rev) {
        JsonDocument keep;
        keep["rev"] = newRev;
        keep["config"] = got["config"];
        String text;
        serializeJson(keep, text);
        prefs.putString("config", text);
        rev = newRev;
        std::lock_guard<std::mutex> hold(lock);
        readConfig(got["config"], config);
        configChanged = true;
    }
    {
        std::lock_guard<std::mutex> hold(lock);
        supply = got["supply"].is<float>() ? got["supply"].as<float>() : NAN;
        supplyAt = millis();
        // It is sent again until the website knows that it was done
        const uint32_t asked = got["set"]["id"] | 0u;
        if (asked && asked != wish.id) {
            wish.id = asked;
            wish.mode = got["set"]["mode"] | -1;
            const auto number = [&](const char *name) { return got["set"][name].is<float>() ? got["set"][name].as<float>() : NAN; };
            wish.target = number("target");
            wish.low = number("low");
            wish.high = number("high");
            wishWaiting = true;
        }
    }
    every = constrain(got["every"] | 30, 5, 600) * 1000;

    JsonVariant update = got["update"];
    const uint32_t id = update["id"] | 0;
    if (id && id != tried) install(id, update["version"].as<String>(), update["size"] | 0, update["md5"].as<String>());
    return true;
}

void Cloud::install(uint32_t id, const String &wanted, size_t size, const String &md5) {
    Serial.printf("Getting firmware %s...\n", wanted.c_str());
    problem = "";
    if (!http.begin(client, String(SITE "/api/device/firmware/") + kind + "/" + wanted)) return;
    http.addHeader("Authorization", "Bearer " DEVICE_TOKEN);
    const int status = http.GET();
    if (status != 200 || http.getSize() != (int)size) problem = String("Download failed: ") + status;
    else if (!Update.begin(size) || !Update.setMD5(md5.c_str()) || Update.writeStream(http.getStream()) != size) {
        problem = String("Update failed: ") + Update.errorString();
        Update.abort();
    } else {
        prefs.putUInt("tried", tried = id);  // before it can take effect, so an update that fails to start isn't repeated
        if (Update.end()) restart = true;
        else problem = String("Update failed: ") + Update.errorString();
    }
    http.end();
    client.stop();
    Serial.println(restart ? "Done. Restarting into it." : problem.c_str());
}

}  // namespace booster

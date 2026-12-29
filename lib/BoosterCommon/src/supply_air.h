// The supply-air sensor tells everyone on the Wi-Fi network its temperature every few seconds. It works without the
// internet and without the website.
#pragma once
#include <WiFi.h>
#include <WiFiUdp.h>

namespace booster {

constexpr uint16_t SUPPLY_PORT = 47261;
constexpr uint32_t SUPPLY_MAGIC = 0x31415342;  // "BSA1"
constexpr uint32_t SUPPLY_STALE_MS = 2 * 60 * 1000;

struct __attribute__((packed)) SupplyMessage {
    uint32_t magic;
    int16_t centiC;
    uint16_t centiHumidity;
};

inline float toF(float c) { return c * 1.8f + 32; }

inline bool sendSupply(WiFiUDP &udp, float celsius, float humidity) {
    if (WiFi.status() != WL_CONNECTED) return false;
    SupplyMessage m{SUPPLY_MAGIC, (int16_t)lroundf(celsius * 100), (uint16_t)lroundf(humidity * 100)};
    return udp.beginPacket(WiFi.broadcastIP(), SUPPLY_PORT) && udp.write((const uint8_t *)&m, sizeof m) == sizeof m && udp.endPacket();
}

class SupplyListener {
    WiFiUDP udp;
    bool listening = false;
    bool heard = false;
    uint32_t at = 0;
    float fahrenheit = NAN;

public:
    void poll() {
        if (!listening) {
            if (WiFi.status() != WL_CONNECTED) return;
            listening = udp.begin(SUPPLY_PORT);
            if (!listening) return;
        }
        for (int i = 0; i < 4 && udp.parsePacket() > 0; i++) {
            SupplyMessage m;
            const bool whole = udp.read((uint8_t *)&m, sizeof m) == (int)sizeof m;
            udp.flush();
            if (!whole || m.magic != SUPPLY_MAGIC || m.centiC < -3000 || m.centiC > 9000) continue;
            fahrenheit = toF(m.centiC / 100.0f);
            at = millis();
            heard = true;
        }
    }
    // NAN if it hasn't been heard for a while
    float reading() const { return heard && millis() - at < SUPPLY_STALE_MS ? fahrenheit : NAN; }
};

}  // namespace booster

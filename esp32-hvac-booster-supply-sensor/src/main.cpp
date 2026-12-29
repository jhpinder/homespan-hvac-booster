// Measures the air coming out of one register, and tells the thermostats. It is also a sensor in the Home app.
#include <Arduino.h>
#include <HomeSpan.h>
#include <Adafruit_SHT4x.h>
#include "cloud.h"
#include "supply_air.h"

#define FIRMWARE_VERSION "1.0.0"
#define NAME "Supply Air"

static booster::Cloud cloud;

struct SupplyAir : Service::TemperatureSensor {
    SpanCharacteristic *temperature = new Characteristic::CurrentTemperature(20);
    SpanCharacteristic *fault = new Characteristic::StatusFault(0);
    SpanCharacteristic *humidity;
    Adafruit_SHT4x sensor;
    WiFiUDP udp;
    bool found = false;
    uint32_t readAt = 0;

    SupplyAir(SpanCharacteristic *humidity) : humidity(humidity) {
        temperature->setRange(-30, 90);
        Wire.begin();  // SDA is GPIO21, SCL is GPIO22
    }

    void loop() override {
        if (cloud.restartWanted()) ESP.restart();
        if (millis() - readAt < 5000) return;
        readAt = millis();

        if (!found) {
            found = sensor.begin();
            if (found) sensor.setPrecision(SHT4X_HIGH_PRECISION);
        }
        sensors_event_t h, t;
        // Nothing is sent without a good reading. The thermostats notice after two minutes.
        if (!found || !sensor.getEvent(&h, &t) || isnan(t.temperature)) {
            found = false;
            Serial.println("The SHT45 doesn't answer. Check its wires: VIN 3V3, GND, SDA 21, SCL 22.");
            if (!fault->getVal()) fault->setVal(1);
            cloud.report("{\"fault\":true}");
            return;
        }
        if (fault->getVal()) fault->setVal(0);
        const float c = t.temperature, rh = constrain(h.relative_humidity, 0.0f, 100.0f);
        if (fabsf(c - temperature->getVal<float>()) >= 0.1f) temperature->setVal(c);
        if (fabsf(rh - humidity->getVal<float>()) >= 1) humidity->setVal(rh);
        const bool sent = booster::sendSupply(udp, c, rh);
        Serial.printf("Supply air %.1fF, %.0f%%%s\n", booster::toF(c), rh, sent ? "" : " (not sent: no Wi-Fi)");
        char json[80];
        snprintf(json, sizeof json, "{\"supply\":%.2f,\"humidity\":%.1f}", booster::toF(c), rh);
        cloud.report(json);
    }
};

void setup() {
    delay(1000);
    Serial.begin(115200);
    Serial.printf("\n\n%s " FIRMWARE_VERSION ", MAC address %s\n", NAME, WiFi.macAddress().c_str());
    homeSpan.setLogLevel(0);
    homeSpan.enableAutoStartAP();  // with no Wi-Fi saved, it makes its own network to set that up from a phone
    homeSpan.begin(Category::Sensors, NAME);

    new SpanAccessory();
      new Service::AccessoryInformation();
        new Characteristic::Identify();
        new Characteristic::Name(NAME);
        new Characteristic::FirmwareRevision(FIRMWARE_VERSION);
      new Service::HumiditySensor();
        auto *humidity = new Characteristic::CurrentRelativeHumidity(50);
      new SupplyAir(humidity);

    CLOUD_BEGIN(cloud, "supply", FIRMWARE_VERSION, NAME);
}

void loop() { homeSpan.poll(); }

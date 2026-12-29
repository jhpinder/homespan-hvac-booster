// Measures the air coming out of one register, and tells the thermostats. It is also a sensor in the Home app.
//
// An ESP32-C3 SuperMini, with the four pads of the SHT45 board joined straight across to four next to each other:
//
//   SHT45       VIN  GND  SCL  SDA
//   SuperMini   3.3   4    3    2
//
// Pin 4 is the sensor's ground: it is held low, and the sensor takes less than a milliamp. Pin 2 has to be high when the
// chip starts, and the 10k resistor on the sensor's board sees to that. VIN is 3.3 V only: that board has no regulator.
#include <Arduino.h>
#include <HomeSpan.h>
#include <Adafruit_SHT4x.h>
#include "cloud.h"
#include "supply_air.h"

#define FIRMWARE_VERSION "1.0.0"
#define NAME "Supply Air"

static const int GROUND_PIN = 4, SCL_PIN = 3, SDA_PIN = 2;
// Less than full power, since the aerial of many of these boards works badly at that, and it saves heat
static const wifi_power_t RADIO_POWER = WIFI_POWER_15dBm;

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
        pinMode(GROUND_PIN, OUTPUT);
        digitalWrite(GROUND_PIN, LOW);
        delay(10);
        Wire.begin(SDA_PIN, SCL_PIN, 100000);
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
            Serial.println("The SHT45 doesn't answer. Check its wires: VIN to 3.3, GND to 4, SCL to 3, SDA to 2.");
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
    WiFi.onEvent([](WiFiEvent_t) { WiFi.setTxPower(RADIO_POWER); }, ARDUINO_EVENT_WIFI_STA_START);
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

void loop() {
    homeSpan.poll();
    delay(10);  // most of the time there is nothing to do, and idling keeps it cooler
}

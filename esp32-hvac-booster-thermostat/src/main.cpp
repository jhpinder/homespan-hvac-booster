#include <Arduino.h>
#include "DEV_TMO.h"

#define FIRMWARE_VERSION "2.7.0"

static booster::Cloud cloud;

// The fan controller's address: one set by hand with the F command, or else the one in rooms.h
static String fanAddress(const booster::Room *room)
{
  Preferences prefs;
  prefs.begin("booster", true);
  return prefs.getString("fan", room ? room->fan : "");
}

static void setFanAddress(const char *text)
{
  uint8_t mac[6];
  char clean[18] = "";
  if (sscanf(text + 1, " %hhx:%hhx:%hhx:%hhx:%hhx:%hhx", mac, mac + 1, mac + 2, mac + 3, mac + 4, mac + 5) == 6)
    snprintf(clean, sizeof clean, "%02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  Preferences prefs;
  prefs.begin("booster");
  if (*clean)
    prefs.putString("fan", clean);
  else
    prefs.remove("fan");
  Serial.printf("Fan controller: %s. Restarting.\n", *clean ? clean : "the one in rooms.h");
  delay(200);
  ESP.restart();
}

void setup() {
  delay(2000);
  Serial.begin(115200);

  const String mac = WiFi.macAddress();
  const booster::Room *room = booster::findRoom(mac.c_str());
  static const String name = room ? String(room->name) + " Thermostat" : "Booster Thermostat";
  const String fan = fanAddress(room);
  Serial.printf("\n\n%s " FIRMWARE_VERSION ", MAC address %s, fan controller %s\n", name.c_str(), mac.c_str(), fan.length() ? fan.c_str() : "unknown");
  if (!room)
    Serial.println("This MAC address isn't in rooms.h.");

  homeSpan.setLogLevel(0);
  homeSpan.begin(Category::Thermostats, name.c_str());

  new SpanAccessory();
    new Service::AccessoryInformation();
      new Characteristic::Identify();
      new Characteristic::Name(name.c_str());
      // The Home app knows everything by its number. These came later, so they get ones out of the way, and the thermostat
      // keeps number 4, which it always had. Otherwise automations and room assignments could be lost.
      homeSpan.resetIID(100);
      new Characteristic::FirmwareRevision(FIRMWARE_VERSION);
      new Characteristic::Manufacturer("Pinder");
      new Characteristic::Model("Booster Thermostat");
      homeSpan.resetIID(4);
    new DEV_Thermostat(cloud, fan.length() ? fan.c_str() : nullptr);
  new SpanUserCommand('F', "<mac> - use this fan controller, or none for the usual one", setFanAddress);

  cloud.alwaysListening = true;
  CLOUD_BEGIN(cloud, "thermostat", FIRMWARE_VERSION, room ? room->name : "Unknown room");
}

void loop() {
  homeSpan.poll();
}

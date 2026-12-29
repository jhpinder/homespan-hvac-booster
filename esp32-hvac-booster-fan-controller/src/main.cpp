#include <Arduino.h>
#include <HomeSpan.h>

#define CALIBRATION_PERIOD 10

const float frequency = 1250.0f;
const int channel = 0;
const int bitDepth = 8;
const int maxPwmVal = (1 << bitDepth) - 1;
const uint8_t fanPwmPin = GPIO_NUM_13;

int dutyCycle = 100;

// const char* thermostatMacAddress = "C8:2E:18:26:BE:00"; // Erin office
const char* thermostatMacAddress = "CC:DB:A7:3D:A8:78"; // James office
// const char* thermostatMacAddress = "2C:BC:BB:0C:0F:64"; // Main bedroom
SpanPoint *thermostat;
uint32_t calibrateTime = 0;

void setup() {
  delay(2000);
  Serial.begin(115200);
  Serial.printf("\n\nThis is the fan controller with MAC Address = %s\n",WiFi.macAddress().c_str());

  thermostat = new SpanPoint(thermostatMacAddress, sizeof(int), sizeof(float));

  ledcSetup(channel, frequency, bitDepth);
  ledcAttachPin(fanPwmPin, channel);

  homeSpan.setLogLevel(0);
}

void loop() {
  float fanSpeed;
  if (thermostat->get(&fanSpeed)) {
    Serial.printf("Received float: %f\n", fanSpeed);
    dutyCycle = map(constrain(fanSpeed, 0, maxPwmVal), 100, 0, 0, maxPwmVal);
    ledcWrite(channel, dutyCycle);
    Serial.printf("Set duty cycle to: %i\n", dutyCycle);
  }

  if (millis() > calibrateTime) {
    int toSend = rand();
    boolean success = thermostat->send(&toSend);
    Serial.printf("Send int %d %s\n", toSend, success ? "Succeded" : "Failed");
    calibrateTime = millis() + CALIBRATION_PERIOD * 1000;
  }
}

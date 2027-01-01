#include <HomeSpan.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHTesp.h>
#include <Preferences.h>
#include "cloud.h"
#include "digits.h"
#include "rooms.h"
#include "supply_air.h"
#include "tm1637.h"

#define MOCK 0
#define USE_DAIKIN_API 0

#if USE_DAIKIN_API
#include <ArduinoHttpClient.h>
#include <ArduinoJson.h>
#include <WiFiClientSecure.h>
#include "secrets.h"
#endif

// A thermostat has one of these two, on the same two pins
Adafruit_SSD1306 display(128, 32, &Wire, -1);
Tm1637 digitDisplay;

// Asked the TM1637's way. To an OLED that looks like a call to another address, so it stays quiet.
static bool findDigits()
{
    digitDisplay.begin(SCL, SDA);
    for (int i = 0; i < 5; i++, delay(20))
        if (digitDisplay.answers())
            return true;
    return false;
}

// Booster thermostat modes (local)
enum Modes
{
    OFF = 0,
    HEATING = 1,
    COOLING = 2,
    AUTO = 3
};

// Daikin equipment status values from API
enum DaikinEquipmentStatus
{
    DAIKIN_COOLING = 1,
    DAIKIN_OVERCOOL_DEHUM = 2,
    DAIKIN_HEATING = 3,
    DAIKIN_FAN_ONLY = 4,
    DAIKIN_IDLE = 5
};

// Daikin thermostat mode values from API
enum DaikinMode
{
    DAIKIN_MODE_OFF = 0,
    DAIKIN_MODE_HEAT = 1,
    DAIKIN_MODE_COOL = 2,
    DAIKIN_MODE_AUTO = 3,
    DAIKIN_MODE_EMHEAT = 4
};

// Last conditioning mode for fan-only behavior
enum LastConditioningMode
{
    LAST_NONE = 0,
    LAST_HEATING = 1,
    LAST_COOLING = 2
};

struct DEV_Thermostat : Service::Thermostat
{
    SpanCharacteristic *thisCurrentHeatingCoolingState;
    SpanCharacteristic *thisTargetHeatingCoolingState;
    SpanCharacteristic *thisCurrentTemperature;
    SpanCharacteristic *thisTargetTemperature;
    SpanCharacteristic *thisTemperatureDisplayUnits;
    SpanCharacteristic *thisCurrentRelativeHumidity;

    const float increment = (float)5 / (float)9;
    SpanPoint *fanController = nullptr;

    booster::Cloud &cloud;
    booster::SupplyListener supplyAir;
    booster::Config config;
    booster::State fanState;
    booster::Kept kept; // what flash has of it
    Preferences flash;
    booster::Decision fan = {0, booster::Mode::Off, booster::Why::NoReading};
    uint32_t decidedAt = 0;
    float supplyTemp = NAN; // °F

    const int upPin = GPIO_NUM_13;
    const int downPin = GPIO_NUM_12;
    const int modePin = GPIO_NUM_14;
    const int debounceTime = 200;

    bool prevUpState = false;
    bool prevDownState = false;
    bool prevModeState = false;

    unsigned long showModeDuration = 1500;
    unsigned long prevShowModeUntilMillis = 0;

    bool hasDigits = false; // four digits, or else the OLED
    const unsigned long showTargetDuration = 3000;
    unsigned long targetShownAt = 0ul - 3000;
    const int brightLevel = 7, dimLevel = 1; // of the digits, 0 to 7

    unsigned long dimTimeout = 30000;
    unsigned long prevDimMillis = 0;

    DHTesp tempSensor;
    uint16_t tempSensorPin = GPIO_NUM_25;
    unsigned long tempDelay = 5000;
    unsigned long lastTempReadTime = 0;
    unsigned long lastGoodReadTime = 0;
    float roomTemp = NAN; // °F, with the room's offset. NAN until the sensor has answered, and when it stops answering

    float mockTemp = (float)10;
    float mockTempIncrement = (float)5 / (float)9;

#if USE_DAIKIN_API
    float maxCoolingTempDelta = 6.8;
    float maxHeatingTempDelta = 5.0;
    long minimumFanSpeed = 14;

    // Daikin API configuration
    const char *daikinApiHost = "integrator-api.daikinskyport.com";
    const char *daikinApiKey = DAIKIN_API_KEY;
    const char *daikinEmail = DAIKIN_EMAIL;
    const char *daikinDeviceId = DAIKIN_DEVICE_ID;
    const char *daikinIntegratorToken = DAIKIN_INTEGRATOR_TOKEN;

    // Daikin API state
    String daikinAccessToken = "";
    unsigned long daikinTokenExpiresAt = 0;
    unsigned long daikinPollInterval = 180000; // 3 minutes per API rate limit
    unsigned long lastDaikinPollTime = 0;

    // Daikin equipment state
    int daikinEquipmentStatus = DAIKIN_IDLE;
    int daikinMode = DAIKIN_MODE_OFF;
    LastConditioningMode lastConditioningMode = LAST_NONE;

    // Daikin setpoint state (from API)
    float daikinHeatSetpoint = 20.0;
    float daikinCoolSetpoint = 24.0;
    float daikinTempIndoor = 22.0;
    float daikinSetpointDelta = 2.0;
    float daikinSetpointMin = 10.0;
    float daikinSetpointMax = 32.0;

    // Setpoint override configuration
    float overrideTriggerDelta = 1.0;            // How much local temp must differ to trigger override (°C)
    float overrideSetpointOffset = 0.5;          // How much below/above current temp to set (°C)
    unsigned long overrideDuration = 900000;     // 15 minutes in ms
    unsigned long overrideCheckInterval = 60000; // Check every 1 minute
    unsigned long lastOverrideCheckTime = 0;

    // Setpoint override state
    bool overrideActive = false;
    unsigned long overrideStartTime = 0;
    float originalHeatSetpoint = 0;
    float originalCoolSetpoint = 0;
    bool wasScheduleEnabled = false;

    // Multi-thermostat coordination via SpanPoint
    // Message format: { thermostatId (1 byte), overrideType (1 byte), expiresInSeconds (2 bytes) }
    // overrideType: 0 = cleared, 1 = cooling, 2 = heating
    struct OverrideMessage
    {
        uint8_t thermostatId;
        uint8_t overrideType;
        uint16_t expiresInSeconds;
    };

    // Peer thermostats, from rooms.h
    static const int numPeerThermostats = sizeof(booster::ROOMS) / sizeof(booster::ROOMS[0]);
    SpanPoint *peerThermostats[numPeerThermostats];

    // Track when other thermostats have active overrides
    unsigned long peerOverrideExpiry[numPeerThermostats] = {};
    uint8_t peerOverrideType[numPeerThermostats] = {};

    // This thermostat's ID (set based on which MAC matches)
    uint8_t thisThermsotatId = 0;

    // Computed booster state
    int boosterMode = OFF;
    float boosterSpeed = 0;
#endif

    // fanMac may be null: then it works as a thermostat, but has no fan to talk to
    DEV_Thermostat(booster::Cloud &cloud, const char *fanMac) : cloud(cloud)
    {
        thisCurrentHeatingCoolingState = new Characteristic::CurrentHeatingCoolingState();
        thisTargetHeatingCoolingState = new Characteristic::TargetHeatingCoolingState(AUTO, true); // true: kept over restarts
        thisCurrentTemperature = new Characteristic::CurrentTemperature();
        thisTargetTemperature = new Characteristic::TargetTemperature(22.222, true);
        thisTemperatureDisplayUnits = new Characteristic::TemperatureDisplayUnits();
        thisCurrentRelativeHumidity = new Characteristic::CurrentRelativeHumidity();

        hasDigits = findDigits();
        Serial.printf("Display: %s\n", hasDigits ? "digits" : "OLED");
        if (!hasDigits && !display.begin(SSD1306_SWITCHCAPVCC, 0x3C))
        {
            Serial.println(F("SSD1306 allocation failed"));
        }

        thisTargetHeatingCoolingState->setValidValues(4, 0, 1, 2, 3);
        thisTemperatureDisplayUnits->setVal(1);

        // Carry on where it was before the power went. The mode and the set temperature are kept by HomeSpan.
        flash.begin("fan-state");
        if (flash.getBytesLength("kept") == sizeof kept && flash.getBytes("kept", &kept, sizeof kept) == sizeof kept)
        {
            fanState = booster::resume(kept);
            Serial.printf("Before the restart: Auto was doing %d, furnace %s, AC %s\n", kept.direction, kept.warmOn ? "on" : "stopped", kept.coolOn ? "on" : "stopped");
        }

        if (fanMac)
            fanController = new SpanPoint(fanMac, sizeof(float), sizeof(int));

#if USE_DAIKIN_API
        // Initialize peer thermostat SpanPoint connections for coordination
        String myMac = WiFi.macAddress();
        for (int i = 0; i < numPeerThermostats; i++)
        {
            // Don't connect to ourselves
            if (myMac.equalsIgnoreCase(booster::ROOMS[i].thermostat))
            {
                thisThermsotatId = i + 1; // IDs are 1-indexed
                peerThermostats[i] = nullptr;
                Serial.printf("This thermostat is ID %d\n", thisThermsotatId);
            }
            else
            {
                // Create SpanPoint for peer communication (send and receive OverrideMessage)
                peerThermostats[i] = new SpanPoint(booster::ROOMS[i].thermostat, sizeof(OverrideMessage), sizeof(OverrideMessage));
                Serial.printf("Created SpanPoint for peer thermostat %d: %s\n", i + 1, booster::ROOMS[i].thermostat);
            }
        }

#endif

        tempSensor.setup(tempSensorPin, DHTesp::DHT22);
        pinMode(GPIO_NUM_26, OUTPUT);
        pinMode(GPIO_NUM_33, OUTPUT);
        digitalWrite(GPIO_NUM_26, HIGH);
        digitalWrite(GPIO_NUM_33, LOW);

        pinMode(upPin, INPUT_PULLUP);
        pinMode(downPin, INPUT_PULLUP);
        pinMode(modePin, INPUT_PULLUP);
    }

    virtual void loop() override
    {

        if (cloud.restartWanted())
            ESP.restart();
        if (cloud.takeConfig(config))
        {
            Serial.printf("Settings: start at %.1fF, %.0f%% up to %.1fF, %.0f-%.0f%%, offset %.1fF\n",
                          config.startDelta, config.limitedMax, config.fullDelta, config.minSpeed, config.maxSpeed, config.roomOffset);
        }
        supplyAir.poll();

        booster::Wish wish;
        if (cloud.takeWish(wish))
        {
            Serial.printf("The website asks for mode %d, %.1fF\n", wish.mode, wish.target);
            if (wish.mode >= OFF && wish.mode <= AUTO)
            {
                thisTargetHeatingCoolingState->setVal(wish.mode);
                prevShowModeUntilMillis = millis();
            }
            if (!isnan(wish.target))
            {
                thisTargetTemperature->setVal<float>(constrain((wish.target - 32) / 1.8f, 10.0f, 38.0f));
                targetShownAt = millis();
            }
            prevDimMillis = millis();
            sendFanSpeed();
            cloud.wishGranted(wish.id);
        }

#if USE_DAIKIN_API
        // Poll Daikin API at specified interval (3 minutes per rate limit)
        if (millis() - lastDaikinPollTime > daikinPollInterval)
        {
            pollDaikinStatus();
            lastDaikinPollTime = millis();
        }

        // Check for messages from peer thermostats
        receivePeerOverrideMessages();

        // Check if we should override Daikin setpoints
        if (millis() - lastOverrideCheckTime > overrideCheckInterval)
        {
            checkAndManageSetpointOverride();
            lastOverrideCheckTime = millis();
        }

#endif

        int receivedData;
        if (fanController && fanController->get(&receivedData))
        {
            Serial.printf("Received from fan controller: %i\n", receivedData);
        }
        readTempSensor();
        readSwitches();
        updateDisplay();
    }

    boolean update()
    {
        if (thisTargetHeatingCoolingState->updated())
        {
            prevShowModeUntilMillis = millis();
        }
        if (thisTargetTemperature->updated())
        {
            targetShownAt = millis();
            Serial.print("Updated target temperature to ");
            Serial.println(thisTargetTemperature->getNewVal<float>());

            if (MOCK)
            {
                thisCurrentTemperature->setVal<float>(thisTargetTemperature->getNewVal<float>() + 5);
            }
        }
        return true;
    }

    void readSwitches()
    {
        int readValue = digitalRead(modePin);
        if (readValue == LOW)
        {
            if (!prevModeState)
            {
                Serial.println("Mode button pressed");
                const int mode = thisTargetHeatingCoolingState->getVal();
                if (hasDigits)
                    thisTargetHeatingCoolingState->setVal(mode == OFF ? AUTO : OFF); // heat and cool are in the Home app
                else
                    thisTargetHeatingCoolingState->setVal((mode + 1) % 4); // off, heat, cool, auto, and round again
                targetShownAt = millis() - showTargetDuration;
            }
            prevModeState = true;
            prevShowModeUntilMillis = prevDimMillis = millis();
            delay(debounceTime);
        }
        else
        {
            prevModeState = false;
        }

        if (thisTargetHeatingCoolingState->getVal() == OFF)
        {
            // do not respond to temperature set button presses when system is off, other than to say so
            if (hasDigits && (digitalRead(upPin) == LOW || digitalRead(downPin) == LOW))
                prevShowModeUntilMillis = prevDimMillis = millis();
            return;
        }

        readValue = digitalRead(upPin);
        if (readValue == LOW)
        {
            if (!prevUpState && !onlyShowTarget())
            {
                float newTemp = min(thisTargetTemperature->getVal<float>() + increment, 38.0f);
                thisTargetTemperature->setVal<float>(newTemp);
                Serial.printf("Up button pressed, new temp: %f\n", newTemp);
            }
            prevDimMillis = millis();
            prevUpState = true;
            delay(debounceTime);
        }
        else
        {
            prevUpState = false;
        }

        readValue = digitalRead(downPin);
        if (readValue == LOW)
        {
            if (!prevDownState && !onlyShowTarget())
            {
                float newTemp = max(thisTargetTemperature->getVal<float>() - increment, 10.0f);
                Serial.printf("Down button pressed, new temp: %f\n", newTemp);
                thisTargetTemperature->setVal<float>(newTemp);
            }
            prevDimMillis = millis();
            prevDownState = true;
            delay(debounceTime);
        }
        else
        {
            prevDownState = false;
        }
    }

    bool showsTarget() { return millis() - targetShownAt < showTargetDuration; }

    // The digits have room for one temperature, so the first press of up or down only shows the set one. The next ones
    // change it. The OLED always shows both.
    bool onlyShowTarget()
    {
        if (!hasDigits)
            return false;
        const bool only = !showsTarget();
        targetShownAt = millis();
        prevShowModeUntilMillis = millis() - showModeDuration;
        return only;
    }

    void updateDigits()
    {
        const booster::Show show = millis() - prevShowModeUntilMillis < showModeDuration ? booster::Show::Mode
                                   : showsTarget()                                       ? booster::Show::Target
                                                                                         : booster::Show::Room;
        const booster::Digits d = booster::digits(show, thisTargetHeatingCoolingState->getVal(), roomTemp,
                                                  booster::toF(thisTargetTemperature->getVal<float>()), fan.speed);
        digitDisplay.show(d.segments, millis() - prevDimMillis > dimTimeout ? dimLevel : brightLevel);
    }

    void updateDisplay()
    {
        if (hasDigits)
        {
            updateDigits();
            return;
        }

        display.clearDisplay();
        display.setTextColor(SSD1306_WHITE);

        if (millis() - prevShowModeUntilMillis < showModeDuration)
        {
            display.setTextSize(2);
            display.setCursor(25, 14);
            const char *toDisplay;
            switch (thisTargetHeatingCoolingState->getVal())
            {
            case OFF:
            default:
                toDisplay = "FAN OFF";
                break;
            case HEATING:
                toDisplay = "HEATING";
                break;
            case COOLING:
                toDisplay = "COOLING";
                break;
            case AUTO:
                toDisplay = " AUTO";
                break;
            }
            display.print(toDisplay);
            display.display();
            return;
        }

        int currTemp = round(thisCurrentTemperature->getVal<float>() * 1.8 + 32);
        int setTemp = round(thisTargetTemperature->getVal<float>() * 1.8 + 32);
        display.setTextSize(4);
        display.setCursor(0, 4);
        display.print(currTemp);
        display.drawCircle(52, 5, 3, SSD1306_WHITE);

        if (thisTargetHeatingCoolingState->getVal() == OFF)
        {
            display.setTextSize(2);
            display.setCursor(85, 2);
            display.print(F("FAN"));
            display.setCursor(85, 18);
            display.print(F("OFF"));
            display.display();
        }
        else
        {
            display.setCursor(74, 4);
            display.setTextSize(1);
            display.print(statusLine());
            display.setTextSize(2);
            display.setCursor(90, 16);
            display.print(setTemp);
            display.setTextSize(1);
            display.print(F("o"));
        }

        display.dim(millis() - prevDimMillis > dimTimeout);
        display.display();
    }

    // Up to 9 characters: the mode, and how fast the fan runs or why it doesn't
    String statusLine()
    {
        const int mode = thisTargetHeatingCoolingState->getVal();
        String line = mode == HEATING ? "HEAT " : mode == COOLING ? "COOL " : "AUTO ";
        if (fan.speed > 0)
            return line + String((int)round(fan.speed)) + "%";
        switch (fan.why)
        {
        case booster::Why::NoReading:
        case booster::Why::NoSupply:
            return line + "??"; // a sensor isn't heard
        case booster::Why::Waiting:
        case booster::Why::Stopped:
            return line + "wait"; // for useful supply air
        default:
            return line + "ok";
        }
    }

    void readTempSensor()
    {
        if (millis() - lastTempReadTime > tempDelay)
        {
            TempAndHumidity tempAndHumidity = tempSensor.getTempAndHumidity();
            if (isnan(tempAndHumidity.humidity) || isnan(tempAndHumidity.temperature))
            {
                Serial.println("Failed to read from DHT sensor!");
                if (millis() - lastGoodReadTime > 60000)
                    roomTemp = NAN;
            }
            else
            {
                const float celsius = tempAndHumidity.temperature + config.roomOffset / 1.8f;
                roomTemp = booster::toF(celsius);
                lastGoodReadTime = millis();
                thisCurrentTemperature->setVal(constrain(celsius, 0.0f, 100.0f));
                thisCurrentRelativeHumidity->setVal(tempAndHumidity.humidity);
            }

            if (MOCK)
            {
                mockTemp = mockTemp > 30 ? 10 : mockTemp + mockTempIncrement;
                thisCurrentTemperature->setVal(mockTemp);
                roomTemp = booster::toF(mockTemp);
            }

            lastTempReadTime = millis();
            sendFanSpeed();
        }
    }

    void sendFanSpeed()
    {
        float toSend;
        const float targetTemp = booster::toF(thisTargetTemperature->getVal<float>());

        // Straight from the sensor, or by way of the website
        supplyTemp = supplyAir.reading();
        if (isnan(supplyTemp))
            supplyTemp = cloud.relayedSupply();

#if USE_DAIKIN_API
        // Use Daikin-aware fan control logic
        toSend = calculateDaikinAwareFanSpeed();
#else
        booster::follow(config, fanState, supplyTemp, millis());
        const float was = fan.speed;
        fan = booster::decide(config, fanState, (booster::Mode)thisTargetHeatingCoolingState->getVal(), roomTemp, targetTemp, supplyTemp);
        fan.speed = booster::climb(config, was, fan.speed, millis() - decidedAt);
        decidedAt = millis();
        toSend = fan.speed;
        const booster::Kept now = booster::toKeep(fanState);
        if (booster::worthKeeping(kept, now) && flash.putBytes("kept", &now, sizeof now) == sizeof now)
            kept = now;
        if (thisCurrentHeatingCoolingState->getVal() != (int)fan.action)
            thisCurrentHeatingCoolingState->setVal((int)fan.action);
#endif

        const boolean success = fanController && fanController->send(&toSend);
        Serial.printf("Room %.1fF, set %.1fF, supply %.1fF: fan %.0f%% (%s)%s\n", roomTemp, targetTemp, supplyTemp, toSend,
                      booster::whyName(fan.why), success ? "" : fanController ? ", but the fan controller didn't answer" : ", but it has no fan controller");

        char json[240];
        int n = snprintf(json, sizeof json, "{\"mode\":%d,\"target\":%.1f,\"humidity\":%.1f,\"speed\":%.0f,\"action\":%d,\"why\":\"%s\",\"fan\":%s",
                         thisTargetHeatingCoolingState->getVal(), targetTemp, thisCurrentRelativeHumidity->getVal<float>(), toSend,
                         (int)fan.action, booster::whyName(fan.why), success ? "true" : "false");
        if (!isnan(roomTemp))
            n += snprintf(json + n, sizeof json - n, ",\"room\":%.1f", roomTemp);
        if (!isnan(supplyTemp))
            n += snprintf(json + n, sizeof json - n, ",\"supply\":%.1f", supplyTemp);
        snprintf(json + n, sizeof json - n, "}");
        cloud.report(json);
    }

#if USE_DAIKIN_API
    /**
     * Calculate fan speed based on Daikin equipment status
     * See DAIKIN_BOOSTER_BEHAVIOR.md for full behavior specification
     */
    float calculateDaikinAwareFanSpeed()
    {
        float speed = 0;

        // Update last conditioning mode when actively heating or cooling
        if (daikinEquipmentStatus == DAIKIN_COOLING || daikinEquipmentStatus == DAIKIN_OVERCOOL_DEHUM)
        {
            lastConditioningMode = LAST_COOLING;
            boosterMode = COOLING;
        }
        else if (daikinEquipmentStatus == DAIKIN_HEATING)
        {
            lastConditioningMode = LAST_HEATING;
            boosterMode = HEATING;
        }

        switch (daikinEquipmentStatus)
        {
        case DAIKIN_COOLING:
        case DAIKIN_OVERCOOL_DEHUM:
            // Active cooling - run booster fans
            boosterMode = COOLING;
            speed = constrain(mapFloat(
                                  thisCurrentTemperature->getVal(),
                                  thisTargetTemperature->getVal(),
                                  thisTargetTemperature->getVal() + maxCoolingTempDelta,
                                  minimumFanSpeed,
                                  100),
                              minimumFanSpeed, 100);
            thisCurrentHeatingCoolingState->setVal(COOLING);
            thisTargetHeatingCoolingState->setVal(COOLING);
            break;

        case DAIKIN_HEATING:
            // Active heating - run booster fans
            boosterMode = HEATING;
            speed = mapFloat(
                thisCurrentTemperature->getVal(),
                thisTargetTemperature->getVal(),
                thisTargetTemperature->getVal() - maxHeatingTempDelta,
                minimumFanSpeed,
                100);
            speed = constrain(speed, minimumFanSpeed, 100);
            thisCurrentHeatingCoolingState->setVal(HEATING);
            thisTargetHeatingCoolingState->setVal(HEATING);
            break;

        case DAIKIN_FAN_ONLY:
            // Fan only - behavior depends on last conditioning mode
            if (lastConditioningMode == LAST_COOLING)
            {
                // After cooling: run booster fans to distribute remaining cool air
                boosterMode = COOLING;
                speed = constrain(mapFloat(
                                      thisCurrentTemperature->getVal(),
                                      thisTargetTemperature->getVal(),
                                      thisTargetTemperature->getVal() + maxCoolingTempDelta,
                                      minimumFanSpeed,
                                      100),
                                  minimumFanSpeed, 100);
                thisCurrentHeatingCoolingState->setVal(COOLING);
            }
            else if (lastConditioningMode == LAST_HEATING)
            {
                // After heating: do NOT run booster fans (avoid stale hot air)
                boosterMode = HEATING;
                speed = 0;
                thisCurrentHeatingCoolingState->setVal(OFF);
            }
            else
            {
                // No previous conditioning mode
                boosterMode = OFF;
                speed = 0;
                thisCurrentHeatingCoolingState->setVal(OFF);
            }
            break;

        case DAIKIN_IDLE:
        default:
            // System idle - set mode based on Daikin mode, speed 0
            if (daikinMode == DAIKIN_MODE_COOL || daikinMode == DAIKIN_MODE_AUTO)
            {
                boosterMode = COOLING;
            }
            else if (daikinMode == DAIKIN_MODE_HEAT || daikinMode == DAIKIN_MODE_EMHEAT)
            {
                boosterMode = HEATING;
            }
            else
            {
                boosterMode = OFF;
            }
            speed = 0;
            thisCurrentHeatingCoolingState->setVal(OFF);
            break;
        }

        boosterSpeed = speed;
        Serial.printf("Daikin Status: %d, Mode: %d, Last Cond: %d -> Booster Mode: %d, Speed: %.1f\n",
                      daikinEquipmentStatus, daikinMode, lastConditioningMode, boosterMode, speed);

        return speed;
    }

    /**
     * Poll Daikin API for current thermostat status
     */
    void pollDaikinStatus()
    {
        if (WiFi.status() != WL_CONNECTED)
        {
            Serial.println("WiFi not connected, skipping Daikin poll");
            return;
        }

        // Check if we need to refresh the token
        if (daikinAccessToken.length() == 0 || millis() > daikinTokenExpiresAt)
        {
            if (!refreshDaikinToken())
            {
                Serial.println("Failed to refresh Daikin token");
                return;
            }
        }

        // Get device status
        WiFiClientSecure client;
        client.setInsecure(); // Skip certificate verification for simplicity

        HttpClient http = HttpClient(client, daikinApiHost, 443);
        http.setTimeout(10000);

        String endpoint = "/v1/devices/";
        endpoint += daikinDeviceId;

        http.beginRequest();
        http.get(endpoint);
        http.sendHeader("Authorization", String("Bearer ") + daikinAccessToken);
        http.sendHeader("x-api-key", daikinApiKey);
        http.sendHeader("Content-Type", "application/json");
        http.endRequest();

        int statusCode = http.responseStatusCode();
        String response = http.responseBody();

        Serial.printf("Daikin API response code: %d\n", statusCode);

        if (statusCode == 200)
        {
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, response);

            if (!error)
            {
                daikinEquipmentStatus = doc["equipmentStatus"].as<int>();
                daikinMode = doc["mode"].as<int>();

                // Capture setpoint and temperature values for override logic
                daikinHeatSetpoint = doc["heatSetpoint"].as<float>();
                daikinCoolSetpoint = doc["coolSetpoint"].as<float>();
                daikinTempIndoor = doc["tempIndoor"].as<float>();
                daikinSetpointDelta = doc["setpointDelta"].as<float>();
                daikinSetpointMin = doc["setpointMinimum"].as<float>();
                daikinSetpointMax = doc["setpointMaximum"].as<float>();

                Serial.printf("Daikin Equipment Status: %d, Mode: %d\n",
                              daikinEquipmentStatus, daikinMode);
                Serial.printf("  Indoor Temp: %.1f, Humidity: %.0f%%\n",
                              doc["tempIndoor"].as<float>(), doc["humIndoor"].as<float>());
                Serial.printf("  Heat SP: %.1f, Cool SP: %.1f\n",
                              daikinHeatSetpoint, daikinCoolSetpoint);
            }
            else
            {
                Serial.printf("Failed to parse Daikin response: %s\n", error.c_str());
            }
        }
        else if (statusCode == 401 || statusCode == 403)
        {
            // Token expired or invalid, clear it to force refresh
            daikinAccessToken = "";
            Serial.println("Daikin token expired, will refresh on next poll");
        }
        else if (statusCode == 429)
        {
            Serial.println("Daikin API rate limit hit, backing off");
        }
        else
        {
            Serial.printf("Daikin API error: %d\n", statusCode);
        }
    }

    /**
     * Refresh Daikin access token
     */
    bool refreshDaikinToken()
    {
        Serial.println("Refreshing Daikin access token...");

        WiFiClientSecure client;
        client.setInsecure();

        HttpClient http = HttpClient(client, daikinApiHost, 443);
        http.setTimeout(10000);

        // Build request body
        JsonDocument requestDoc;
        requestDoc["email"] = daikinEmail;
        requestDoc["integratorToken"] = daikinIntegratorToken;

        String requestBody;
        serializeJson(requestDoc, requestBody);

        http.beginRequest();
        http.post("/v1/token");
        http.sendHeader("x-api-key", daikinApiKey);
        http.sendHeader("Content-Type", "application/json");
        http.sendHeader("Content-Length", requestBody.length());
        http.beginBody();
        http.print(requestBody);
        http.endRequest();

        int statusCode = http.responseStatusCode();
        String response = http.responseBody();

        Serial.printf("Token refresh response code: %d\n", statusCode);

        if (statusCode == 200)
        {
            JsonDocument doc;
            DeserializationError error = deserializeJson(doc, response);

            if (!error)
            {
                daikinAccessToken = doc["accessToken"].as<String>();
                int expiresIn = doc["accessTokenExpiresIn"].as<int>();
                // Set expiry 5 minutes before actual expiry to be safe
                daikinTokenExpiresAt = millis() + (expiresIn - 300) * 1000;

                Serial.printf("Daikin token refreshed, expires in %d seconds\n", expiresIn);
                return true;
            }
            else
            {
                Serial.printf("Failed to parse token response: %s\n", error.c_str());
            }
        }
        else
        {
            Serial.printf("Token refresh failed with code: %d\n", statusCode);
            Serial.println(response);
        }

        return false;
    }

    float mapFloat(float x, float in_min, float in_max, float out_min, float out_max)
    {
        const float run = in_max - in_min;
        const float rise = out_max - out_min;
        const float delta = x - in_min;
        return (delta * rise) / run + out_min;
    }

    /**
     * Receive and process override messages from peer thermostats
     */
    void receivePeerOverrideMessages()
    {
        for (int i = 0; i < numPeerThermostats; i++)
        {
            if (peerThermostats[i] == nullptr)
                continue;

            OverrideMessage msg;
            if (peerThermostats[i]->get(&msg))
            {
                Serial.printf("Received override message from thermostat %d: type=%d, expires=%d sec\n",
                              msg.thermostatId, msg.overrideType, msg.expiresInSeconds);

                if (msg.overrideType == 0)
                {
                    // Override cleared
                    peerOverrideExpiry[i] = 0;
                    peerOverrideType[i] = 0;
                }
                else
                {
                    // Override active
                    peerOverrideExpiry[i] = millis() + (msg.expiresInSeconds * 1000UL);
                    peerOverrideType[i] = msg.overrideType;
                }
            }
        }
    }

    /**
     * Broadcast our override status to peer thermostats
     */
    void broadcastOverrideStatus(uint8_t overrideType, uint16_t expiresInSeconds)
    {
        OverrideMessage msg;
        msg.thermostatId = thisThermsotatId;
        msg.overrideType = overrideType;
        msg.expiresInSeconds = expiresInSeconds;

        for (int i = 0; i < numPeerThermostats; i++)
        {
            if (peerThermostats[i] == nullptr)
                continue;

            if (peerThermostats[i]->send(&msg))
            {
                Serial.printf("Broadcast override to peer %d: type=%d, expires=%d sec\n",
                              i + 1, overrideType, expiresInSeconds);
            }
        }
    }

    /**
     * Check if any peer thermostat has an active override
     */
    bool isPeerOverrideActive()
    {
        unsigned long now = millis();
        for (int i = 0; i < numPeerThermostats; i++)
        {
            if (peerOverrideExpiry[i] > now && peerOverrideType[i] != 0)
            {
                Serial.printf("Peer thermostat %d has active override (type=%d, expires in %lu ms)\n",
                              i + 1, peerOverrideType[i], peerOverrideExpiry[i] - now);
                return true;
            }
        }
        return false;
    }

    /**
     * Check and manage Daikin setpoint overrides based on local temperature
     */
    void checkAndManageSetpointOverride()
    {
        float localTemp = thisCurrentTemperature->getVal<float>();

        // Check if we should end an active override
        if (overrideActive)
        {
            if (millis() - overrideStartTime > overrideDuration)
            {
                Serial.println("Override duration expired, resetting to schedule");
                resetDaikinToSchedule();
                return;
            }
            // Override still active, don't start a new one
            return;
        }

        // Don't start an override if a peer has one active
        if (isPeerOverrideActive())
        {
            Serial.println("Peer has active override, skipping local override check");
            return;
        }

        // Check if Daikin is already conditioning
        if (daikinEquipmentStatus == DAIKIN_COOLING ||
            daikinEquipmentStatus == DAIKIN_OVERCOOL_DEHUM ||
            daikinEquipmentStatus == DAIKIN_HEATING)
        {
            // Already running, no need to override
            return;
        }

        // Check for cooling need: local temp is significantly above cool setpoint
        if (daikinMode == DAIKIN_MODE_COOL || daikinMode == DAIKIN_MODE_AUTO)
        {
            float tempAboveCoolSetpoint = localTemp - daikinCoolSetpoint;

            if (tempAboveCoolSetpoint > overrideTriggerDelta)
            {
                Serial.printf("Local temp %.1f°C is %.1f°C above cool setpoint %.1f°C - triggering cooling override\n",
                              localTemp, tempAboveCoolSetpoint, daikinCoolSetpoint);

                // Calculate new setpoint based on DAIKIN's indoor temp (so it triggers cooling)
                // Set coolSetpoint just below Daikin's indoor temp to trigger cooling
                float newCoolSetpoint = daikinTempIndoor - overrideSetpointOffset;
                newCoolSetpoint = constrain(newCoolSetpoint,
                                            daikinHeatSetpoint + daikinSetpointDelta,
                                            daikinSetpointMax);

                if (triggerCoolingOverride(newCoolSetpoint))
                {
                    return;
                }
            }
        }

        // Check for heating need: local temp is significantly below heat setpoint
        if (daikinMode == DAIKIN_MODE_HEAT || daikinMode == DAIKIN_MODE_AUTO || daikinMode == DAIKIN_MODE_EMHEAT)
        {
            float tempBelowHeatSetpoint = daikinHeatSetpoint - localTemp;

            if (tempBelowHeatSetpoint > overrideTriggerDelta)
            {
                Serial.printf("Local temp %.1f°C is %.1f°C below heat setpoint %.1f°C - triggering heating override\n",
                              localTemp, tempBelowHeatSetpoint, daikinHeatSetpoint);

                // Calculate new setpoint based on DAIKIN's indoor temp (so it triggers heating)
                // Set heatSetpoint just above Daikin's indoor temp to trigger heating
                float newHeatSetpoint = daikinTempIndoor + overrideSetpointOffset;
                newHeatSetpoint = constrain(newHeatSetpoint,
                                            daikinSetpointMin,
                                            daikinCoolSetpoint - daikinSetpointDelta);

                if (triggerHeatingOverride(newHeatSetpoint))
                {
                    return;
                }
            }
        }
    }

    /**
     * Trigger a cooling override by lowering the cool setpoint
     */
    bool triggerCoolingOverride(float newCoolSetpoint)
    {
        Serial.printf("Triggering cooling override: lowering cool setpoint from %.1f to %.1f\n",
                      daikinCoolSetpoint, newCoolSetpoint);

        // Save original setpoints for restoration
        originalHeatSetpoint = daikinHeatSetpoint;
        originalCoolSetpoint = daikinCoolSetpoint;

        // Update Daikin via API
        if (updateDaikinSetpoints(daikinMode, daikinHeatSetpoint, newCoolSetpoint))
        {
            overrideActive = true;
            overrideStartTime = millis();

            // Broadcast to peers
            uint16_t expiresInSec = overrideDuration / 1000;
            broadcastOverrideStatus(1, expiresInSec); // 1 = cooling override

            // Disable schedule to prevent it overriding our override
            disableDaikinSchedule();

            return true;
        }
        return false;
    }

    /**
     * Trigger a heating override by raising the heat setpoint
     */
    bool triggerHeatingOverride(float newHeatSetpoint)
    {
        Serial.printf("Triggering heating override: raising heat setpoint from %.1f to %.1f\n",
                      daikinHeatSetpoint, newHeatSetpoint);

        // Save original setpoints for restoration
        originalHeatSetpoint = daikinHeatSetpoint;
        originalCoolSetpoint = daikinCoolSetpoint;

        // Update Daikin via API
        if (updateDaikinSetpoints(daikinMode, newHeatSetpoint, daikinCoolSetpoint))
        {
            overrideActive = true;
            overrideStartTime = millis();

            // Broadcast to peers
            uint16_t expiresInSec = overrideDuration / 1000;
            broadcastOverrideStatus(2, expiresInSec); // 2 = heating override

            // Disable schedule to prevent it overriding our override
            disableDaikinSchedule();

            return true;
        }
        return false;
    }

    /**
     * Reset Daikin back to schedule after override expires
     */
    void resetDaikinToSchedule()
    {
        Serial.println("Resetting Daikin to schedule...");

        // Re-enable schedule
        enableDaikinSchedule();

        // Clear override state
        overrideActive = false;
        overrideStartTime = 0;

        // Broadcast override cleared to peers
        broadcastOverrideStatus(0, 0);

        Serial.println("Override cleared, schedule re-enabled");
    }

    /**
     * Update Daikin setpoints via API
     */
    bool updateDaikinSetpoints(int mode, float heatSetpoint, float coolSetpoint)
    {
        if (WiFi.status() != WL_CONNECTED)
        {
            Serial.println("WiFi not connected, cannot update Daikin setpoints");
            return false;
        }

        if (daikinAccessToken.length() == 0 || millis() > daikinTokenExpiresAt)
        {
            if (!refreshDaikinToken())
            {
                Serial.println("Failed to refresh token for setpoint update");
                return false;
            }
        }

        WiFiClientSecure client;
        client.setInsecure();

        HttpClient http = HttpClient(client, daikinApiHost, 443);
        http.setTimeout(10000);

        // Build request body
        JsonDocument requestDoc;
        requestDoc["mode"] = mode;
        requestDoc["heatSetpoint"] = heatSetpoint;
        requestDoc["coolSetpoint"] = coolSetpoint;

        String requestBody;
        serializeJson(requestDoc, requestBody);

        String endpoint = "/v1/devices/";
        endpoint += daikinDeviceId;
        endpoint += "/msp";

        http.beginRequest();
        http.put(endpoint);
        http.sendHeader("Authorization", String("Bearer ") + daikinAccessToken);
        http.sendHeader("x-api-key", daikinApiKey);
        http.sendHeader("Content-Type", "application/json");
        http.sendHeader("Content-Length", requestBody.length());
        http.beginBody();
        http.print(requestBody);
        http.endRequest();

        int statusCode = http.responseStatusCode();
        String response = http.responseBody();

        Serial.printf("Setpoint update response: %d\n", statusCode);

        if (statusCode == 200)
        {
            Serial.printf("Successfully updated setpoints: heat=%.1f, cool=%.1f\n",
                          heatSetpoint, coolSetpoint);
            return true;
        }
        else
        {
            Serial.printf("Failed to update setpoints: %d - %s\n", statusCode, response.c_str());
            return false;
        }
    }

    /**
     * Disable Daikin schedule
     */
    bool disableDaikinSchedule()
    {
        return updateDaikinSchedule(false);
    }

    /**
     * Enable Daikin schedule
     */
    bool enableDaikinSchedule()
    {
        return updateDaikinSchedule(true);
    }

    /**
     * Update Daikin schedule enabled state via API
     */
    bool updateDaikinSchedule(bool enabled)
    {
        if (WiFi.status() != WL_CONNECTED)
        {
            return false;
        }

        if (daikinAccessToken.length() == 0 || millis() > daikinTokenExpiresAt)
        {
            if (!refreshDaikinToken())
            {
                return false;
            }
        }

        WiFiClientSecure client;
        client.setInsecure();

        HttpClient http = HttpClient(client, daikinApiHost, 443);
        http.setTimeout(10000);

        JsonDocument requestDoc;
        requestDoc["scheduleEnabled"] = enabled;

        String requestBody;
        serializeJson(requestDoc, requestBody);

        String endpoint = "/v1/devices/";
        endpoint += daikinDeviceId;
        endpoint += "/schedule";

        http.beginRequest();
        http.put(endpoint);
        http.sendHeader("Authorization", String("Bearer ") + daikinAccessToken);
        http.sendHeader("x-api-key", daikinApiKey);
        http.sendHeader("Content-Type", "application/json");
        http.sendHeader("Content-Length", requestBody.length());
        http.beginBody();
        http.print(requestBody);
        http.endRequest();

        int statusCode = http.responseStatusCode();

        Serial.printf("Schedule %s response: %d\n", enabled ? "enable" : "disable", statusCode);

        return statusCode == 200;
    }
#endif
};

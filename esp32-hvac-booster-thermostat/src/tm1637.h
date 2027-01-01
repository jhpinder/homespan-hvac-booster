// The TM1637 display with four digits and a colon.
// Power it from 3.3V: its board pulls both lines up to its supply, and the ESP32's pins can't take 5V.
#pragma once
#include <Arduino.h>

class Tm1637
{
    int clk = -1, dio = -1;
    uint8_t shown[4] = {};
    int shownLevel = -1;
    uint32_t shownAt = 0;
    bool heard = true;

    static void wait() { delayMicroseconds(5); }

    // Let go of a line, and wait for the pull-up to raise it. Some of these boards have large capacitors on the lines.
    static void release(int pin)
    {
        digitalWrite(pin, HIGH);
        for (int i = 0; i < 40 && !digitalRead(pin); i++)
            wait();
        wait();
    }

    static void pull(int pin)
    {
        digitalWrite(pin, LOW);
        wait();
    }

    void start() { pull(dio); }

    void stop()
    {
        pull(clk);
        pull(dio);
        release(clk);
        release(dio);
    }

    bool write(uint8_t value)
    {
        for (int i = 0; i < 8; i++, value >>= 1)
        {
            pull(clk);
            if (value & 1)
                release(dio);
            else
                pull(dio);
            release(clk);
        }
        pull(clk);
        digitalWrite(dio, HIGH); // the display holds it low now, to say that it heard
        wait();
        release(clk);
        const bool ok = !digitalRead(dio);
        pull(clk);
        return ok;
    }

public:
    void begin(int clkPin, int dioPin)
    {
        clk = clkPin;
        dio = dioPin;
        for (int pin : {clk, dio})
        {
            pinMode(pin, OUTPUT_OPEN_DRAIN | PULLUP);
            release(pin);
        }
    }

    // Is there one?
    bool answers()
    {
        start();
        const bool ok = write(0x40);
        stop();
        return ok;
    }

    // level: 0 to 7. It is sent only when something changed, and every 10 seconds in case the display lost it.
    void show(const uint8_t (&now)[4], int level)
    {
        if (level == shownLevel && !memcmp(now, shown, sizeof now) && millis() - shownAt < 10000)
            return;
        start();
        bool ok = write(0x40); // digits follow, one after another
        stop();
        start();
        ok &= write(0xC0); // from the first
        for (uint8_t segments : now)
            ok &= write(segments);
        stop();
        start();
        ok &= write(0x88 | level);
        stop();
        if (ok != heard)
            Serial.println(ok ? "The display answers again" : "The display doesn't answer");
        heard = ok;
        memcpy(shown, now, sizeof now);
        shownLevel = level;
        shownAt = millis();
    }
};

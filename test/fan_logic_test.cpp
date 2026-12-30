// Run with test/run.sh
#include "fan_logic.h"
#include <cstdio>
#include <initializer_list>
using namespace booster;

static int failed = 0, passed = 0;
#define CHECK(what) do { if (what) passed++; else { failed++; printf("FAILED line %d: %s\n", __LINE__, #what); } } while (0)

static Decision once(Mode mode, float room, float target, float supply, Config c = {}) { State s; return decide(c, s, mode, room, target, supply); }

int main() {
    // Winter, furnace not heating yet: supply 66, room 68. No cold air upstairs, in Heat or in Auto.
    for (Mode m : {Mode::Heat, Mode::Auto}) {
        Decision d = once(m, 68, 72, 66);
        CHECK(d.speed == 0 && d.why == Why::Waiting);
        CHECK(once(m, 68, 72, 69.9f).speed == 0);
        d = once(m, 68, 72, 70);  // the furnace is on, and sends up 70
        CHECK(d.speed == 25 && d.action == Mode::Heat && d.why == Why::Limited);
        CHECK(once(m, 68, 72, 72).speed == 25);  // exactly 4 is not more than 4
        d = once(m, 68, 72, 105);
        CHECK(d.speed > 25 && d.why == Why::Running);
    }

    // Erin's office: 74 from the computer, supply 70, AC not running. Gently, never loudly.
    for (Mode m : {Mode::Cool, Mode::Auto}) {
        Decision d = once(m, 74, 68, 70);
        CHECK(d.speed == 25 && d.action == Mode::Cool && d.why == Why::Limited);
        CHECK(once(m, 74, 68, 55).speed > 25);
        CHECK(once(m, 74, 68, 73).speed == 0);
        CHECK(once(m, 74, 68, 90).speed == 0);  // heat meant for the rest of the house
    }

    { // Auto starts half a degree away, carries on to the set temperature, and doesn't then turn round
        Config c; State s;
        CHECK(decide(c, s, Mode::Auto, 71.6f, 72, 110).why == Why::Satisfied);
        CHECK(decide(c, s, Mode::Auto, 71.5f, 72, 110).speed > 0);
        CHECK(decide(c, s, Mode::Auto, 71.8f, 72, 110).speed > 0);
        CHECK(decide(c, s, Mode::Auto, 72, 72, 110).speed == 0);
        CHECK(decide(c, s, Mode::Auto, 72.4f, 72, 60).speed == 0);
        CHECK(decide(c, s, Mode::Auto, 72.5f, 72, 60).action == Mode::Cool);
    }
    { // No flicking on and off at 2 degrees
        Config c; State s;
        CHECK(decide(c, s, Mode::Heat, 68, 72, 69.8f).speed == 0);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 70).speed > 0);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 69.6f).speed > 0);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 69.4f).speed == 0);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 69.8f).speed == 0);
    }
    { // Nor between quiet and loud at 4. At 4 or less it is always quiet.
        Config c; State s;
        CHECK(decide(c, s, Mode::Heat, 64, 72, 68.3f).speed == 25);
        CHECK(decide(c, s, Mode::Heat, 64, 72, 69).speed > 25);
        CHECK(decide(c, s, Mode::Heat, 64, 72, 68.2f).speed > 25);
        CHECK(decide(c, s, Mode::Heat, 64, 72, 68).speed == 25);
    }

    // Without a supply reading, Auto waits, and Heat and Cool do what they always did.
    CHECK(once(Mode::Auto, 60, 72, NAN).why == Why::NoSupply);
    CHECK(once(Mode::Heat, 60, 72, NAN).speed == 100);
    CHECK(once(Mode::Cool, 72, 72, NAN).speed == 14);
    CHECK(once(Mode::Cool, 60, 72, NAN).speed == 14);
    CHECK(once(Mode::Heat, 80, 72, NAN).speed == 0);
    CHECK(once(Mode::Heat, 40, 72, NAN).speed == 100);  // used to go past 100, which the fan can't follow

    CHECK(once(Mode::Off, 60, 72, 110).speed == 0);
    CHECK(once(Mode::Heat, NAN, 72, 110).why == Why::NoReading);
    { Config c; c.maxSpeed = 40; CHECK(once(Mode::Heat, 50, 72, 110, c).speed == 40); }
    { Config c; c.maxSpeed = 10; CHECK(once(Mode::Heat, 68, 72, 70, c).speed == 10); }
    { Config c; c.autoBand = 0; CHECK(once(Mode::Auto, 72, 72, 60, c).speed == 0); }
    { Config c; c.heatSpan = 0; CHECK(once(Mode::Heat, 68, 72, 110, c).speed == 100); }

    // The furnace stops. One sensor serves every room, and its duct stays warm for a long time.
    {
        Config c; State s; uint32_t t = 0;
        auto at = [&](float supply) { t += 5000; follow(c, s, supply, t); return decide(c, s, Mode::Auto, 68, 72, supply); };
        for (float x = 72; x < 90; x += 0.2f) at(x);                 // it heats up
        for (int i = 0; i < 60; i++) CHECK(at(i % 2 ? 89.5f : 90).speed > 0);  // small ups and downs don't matter
        CHECK(at(88.7f).speed > 0);
        CHECK(at(88.4f).why == Why::Stopped);
        for (float x = 88.4f; x > 74; x -= 0.02f) CHECK(at(x).speed == 0);     // 0.24 a minute, as measured
        CHECK(at(74.5f).speed == 0);
        CHECK(at(78.8f).why == Why::Stopped);                        // the duct's own heat, not the furnace
        CHECK(at(79.2f).speed > 0);                                  // and it heats again
    }
    { // A furnace that only turns down settles at a lower temperature. The fan comes back once that is clear.
        Config c; State s; uint32_t t = 0; Decision d{};
        auto at = [&](float supply) { t += 5000; follow(c, s, supply, t); return decide(c, s, Mode::Heat, 68, 72, supply); };
        at(110); CHECK(at(100).why == Why::Stopped);
        for (int i = 0; i < 58; i++) d = at(100.1f);
        CHECK(d.speed == 0);
        for (int i = 0; i < 4; i++) d = at(100.1f);
        CHECK(d.speed > 0);
    }
    { // The AC, the other way round. The furnace's rule doesn't get in its way.
        Config c; State s; uint32_t t = 4294960000u;                 // millis() starts again from 0 after 50 days
        auto at = [&](float supply) { t += 5000; follow(c, s, supply, t); return decide(c, s, Mode::Cool, 76, 70, supply); };
        for (float x = 76; x > 55; x -= 0.5f) at(x);
        CHECK(at(55).speed > 0);
        CHECK(at(56.4f).speed > 0);
        CHECK(at(56.6f).why == Why::Stopped);
        CHECK(at(NAN).speed > 0);                                    // no reading: Cool does what it always did
        CHECK(at(57).why == Why::Stopped);
        CHECK(at(52.5f).why == Why::Stopped);
        CHECK(at(51.9f).speed > 0);
    }
    { // As recorded in the supply line on 2026-12-29: once the blower had stopped, the reading went up by itself
        for (float rise : {1.0f, 5.0f}) {
            Config c; c.restartRise = rise; State s; uint32_t t = 0; float speed = 0;
            for (float x : {72.8f, 100.4f, 114.5f, 111.1f, 105.0f, 98.9f, 93.9f, 91.7f, 92.9f, 93.3f}) {
                follow(c, s, x, t += 30000);
                speed = decide(c, s, Mode::Heat, 68, 72, x).speed;
            }
            CHECK((speed > 0) == (rise == 1.0f));
        }
    }
    { // It can be switched off, also while it holds a fan back
        Config c; State s;
        follow(c, s, 90, 0); follow(c, s, 85, 5000);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 85).why == Why::Stopped);
        c.stopDrop = 0; follow(c, s, 85, 10000);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 85).speed > 0);
        follow(c, s, 75, 15000);
        CHECK(decide(c, s, Mode::Heat, 68, 72, 75).speed > 0);
    }

    printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}

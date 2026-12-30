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
    // The run recorded on 2026-12-29 and the next one, with one power cut before each reading in turn. From the furnace's stop
    // (at 98.9) until its next start (at 90), the fan stays off, wherever the cut was. Otherwise it runs.
    for (float drop : {1.5f, 10.0f}) for (int cut = 0; cut < 22; cut++) {
        const float supply[] = {80, 95, 110, 114.5f, 111, 104, 98.9f, 93.9f, 91.7f, 92.9f, 93.3f, 90, 85, 80, 76, 72, 70, 68, 90, 105, 112};
        Config c; c.stopDrop = drop; State s; Kept flash; uint32_t t = 0;
        for (int i = 0; i < 21; i++) {
            if (i == cut) { s = resume(flash); t = 0; }                // millis() starts again too
            CHECK(!(i == cut && decide(c, s, Mode::Auto, NAN, 72, NAN).speed > 0));  // before the sensors have answered
            follow(c, s, supply[i], t += 30000);
            const bool runs = decide(c, s, Mode::Auto, 66, 72, supply[i]).speed > 0;
            if (i >= 6 && i < 18) CHECK(!runs);
            if (i < 4 || i > 18 || (i == 18 && cut != 18)) CHECK(runs);  // cut just then, it has nothing to compare 90 with yet
            if (worthKeeping(flash, toKeep(s))) flash = toKeep(s);
        }
    }
    { // The furnace had stopped before the power went, and the duct is still warm
        Config c; State s;
        follow(c, s, 114, 1000); follow(c, s, 100, 2000);
        CHECK(!s.warm.on);
        State r = resume(toKeep(s));
        uint32_t t = 0;
        for (float x = 90; x > 74; x -= 0.1f) { follow(c, r, x, t += 5000); CHECK(decide(c, r, Mode::Heat, 68, 72, x).why == Why::Stopped); }
        follow(c, r, 80, t += 5000); CHECK(decide(c, r, Mode::Heat, 68, 72, 80).speed > 0);
        // It was running when the power went, and the reading is far lower now
        State q; follow(c, q, 114, 1000);
        r = resume(toKeep(q));
        follow(c, r, 90, 5000); CHECK(decide(c, r, Mode::Heat, 68, 72, 90).why == Why::Stopped);
        // Auto was between where it starts and where it stops
        State h; decide(c, h, Mode::Auto, 69, 70, 100);
        r = resume(toKeep(h)); follow(c, r, 100, 5000);
        CHECK(decide(c, r, Mode::Auto, 69.8f, 70, 100).speed > 0);
        // Rubbish in flash
        Kept k; k.direction = 77; CHECK(resume(k).direction == Mode::Off);
        // Small changes aren't written
        Kept was = toKeep(q); follow(c, q, 115, 6000); CHECK(!worthKeeping(was, toKeep(q)));
        follow(c, q, 119.5f, 7000); CHECK(worthKeeping(was, toKeep(q)));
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

    { // It starts gently, from its slowest, and takes its time. Slowing down and stopping are at once.
        Config c; c.climbRate = 10; c.minSpeed = 16;
        float speed = climb(c, 0, 80, 5000);
        CHECK(speed == 16);
        for (int i = 0; i < 12; i++) speed = climb(c, speed, 80, 5000);
        CHECK(std::fabs(speed - 26) < 0.01f);                        // a minute later
        for (int i = 0; i < 12 * 6; i++) { const float next = climb(c, speed, 80, 5000); CHECK(next >= speed && next <= 80); speed = next; }
        CHECK(speed == 80);
        CHECK(climb(c, 80, 31, 5000) == 31);
        CHECK(climb(c, 80, 0, 5000) == 0);
        CHECK(climb(c, 0, 0, 5000) == 0);
        CHECK(climb(c, 0, 10, 5000) == 10);                          // the fastest speed may be set below the slowest
        CHECK(climb(c, 30, 30.5f, 5000) == 30.5f);
        CHECK(climb(c, 16, 80, 3600000) < 18);                       // no leap after a long wait either
        c.climbRate = 0; CHECK(climb(c, 0, 80, 5000) == 80);
        c.climbRate = 10; c.minSpeed = 0;                            // without a slowest speed it still gets going
        speed = climb(c, 0, 80, 5000); CHECK(speed > 0 && speed < 1);
    }

    printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}

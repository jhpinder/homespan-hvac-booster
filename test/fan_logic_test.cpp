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

    printf("%d passed, %d failed\n", passed, failed);
    return failed != 0;
}

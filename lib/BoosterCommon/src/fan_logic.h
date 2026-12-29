// Decides how fast a booster fan runs. Plain C++ with no Arduino in it, so test/run.sh can check it on a computer.
// Every temperature and difference here is in degrees Fahrenheit.
#pragma once
#include <cmath>

namespace booster {

// The same numbers HomeKit uses
enum class Mode { Off = 0, Heat = 1, Cool = 2, Auto = 3 };

enum class Why {
    Off,         // switched off
    NoReading,   // the room sensor isn't answering
    NoSupply,    // Auto, and nobody knows how warm the supply air is
    Satisfied,   // the room is where it should be
    Waiting,     // the room wants air, but the supply air wouldn't help yet
    Limited,     // running, held to the quiet limit because the air helps only a little
    Running,
};

inline const char *whyName(Why why) {
    switch (why) {
        case Why::Off: return "off";
        case Why::NoReading: return "no-reading";
        case Why::NoSupply: return "no-supply";
        case Why::Satisfied: return "satisfied";
        case Why::Waiting: return "waiting";
        case Why::Limited: return "limited";
        case Why::Running: return "running";
    }
    return "off";
}

// Set for each room at booster-fans.jhpinder.com. These defaults are used until a thermostat has heard from it.
struct Config {
    float startDelta = 2;    // the supply air has to be this much warmer (heating) or cooler (cooling) than the room
    float fullDelta = 4;     // up to this difference, the fan is held to limitedMax
    float limitedMax = 25;   // %
    float minSpeed = 14;     // %
    float maxSpeed = 100;    // %
    float coolSpan = 12;     // this far above the set temperature, cooling runs at full speed
    float heatSpan = 9;      // this far below the set temperature, heating runs at full speed
    float autoBand = 0.5f;      // how far from the set temperature the room may drift before Auto does something
    float roomOffset = 0;    // added to the room sensor's reading
};

// What has to be remembered between decisions, so the fan doesn't flick on and off around a limit
struct State {
    Mode direction = Mode::Off;  // what Auto is doing now: Heat, Cool, or Off
    bool open = false;           // the supply air is useful
    bool limited = true;
};

struct Decision {
    float speed;  // %, 0 is off
    Mode action;  // Heat or Cool while the fan runs, otherwise Off
    Why why;
};

constexpr float SLACK = 0.5f;

inline float clampTo(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

// supply is NAN when it isn't known
inline Decision decide(const Config &c, State &s, Mode mode, float room, float target, float supply) {
    auto off = [&](Why why) { s.open = false; s.limited = true; return Decision{0, Mode::Off, why}; };

    if (mode == Mode::Off) { s.direction = Mode::Off; return off(Why::Off); }
    if (std::isnan(room)) return off(Why::NoReading);

    const float above = room - target;
    Mode want = mode;
    if (mode == Mode::Auto) {
        if ((s.direction == Mode::Cool && above <= 0) || (s.direction == Mode::Heat && above >= 0)) s.direction = Mode::Off;
        if (s.direction == Mode::Off) {
            if (above > 0 && above >= c.autoBand) s.direction = Mode::Cool;
            else if (above < 0 && -above >= c.autoBand) s.direction = Mode::Heat;
        }
        if (s.direction == Mode::Off) return off(Why::Satisfied);
        if (std::isnan(supply)) return off(Why::NoSupply);
        want = s.direction;
    } else {
        s.direction = mode;
    }

    // Further from the set temperature is faster. Cooling never drops below the minimum; heating fades out once the
    // room is warm enough. Both are how the thermostats always worked.
    const bool cooling = want == Mode::Cool;
    const float span = std::fmax(cooling ? c.coolSpan : c.heatSpan, 0.1f);
    float speed = c.minSpeed + (cooling ? above : -above) / span * (100 - c.minSpeed);
    speed = clampTo(speed, cooling || mode == Mode::Auto ? c.minSpeed : 0, 100);
    if (speed <= 0) return off(Why::Satisfied);

    // Heat and Cool without a supply reading do what they did before there was a sensor.
    bool limited = false;
    if (!std::isnan(supply)) {
        const float helps = cooling ? room - supply : supply - room;
        s.open = helps >= (s.open ? c.startDelta - SLACK : c.startDelta);
        if (!s.open) return off(Why::Waiting);
        s.limited = helps <= (s.limited ? c.fullDelta + SLACK : c.fullDelta);
        limited = s.limited && speed > c.limitedMax;
        if (limited) speed = c.limitedMax;
    }
    speed = std::fmin(speed, c.maxSpeed);
    return {speed, want, limited ? Why::Limited : Why::Running};
}

}  // namespace booster

// Decides how fast a booster fan runs. Plain C++ with no Arduino in it, so test/run.sh can check it on a computer.
// Every temperature and difference here is in degrees Fahrenheit.
#pragma once
#include <cmath>
#include <cstdint>

namespace booster {

// The same numbers HomeKit uses
enum class Mode { Off = 0, Heat = 1, Cool = 2, Auto = 3 };

enum class Why {
    Off,         // switched off
    NoReading,   // the room sensor isn't answering
    NoSupply,    // Auto, and nobody knows how warm the supply air is
    Satisfied,   // the room is where it should be
    Waiting,     // the room wants air, but the supply air wouldn't help yet
    Stopped,     // the supply air is on its way back to the house's temperature: the furnace or AC has stopped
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
        case Why::Stopped: return "stopped";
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
    float stopDrop = 1.5f;   // the supply air this far back from its warmest or coolest means that the system stopped. 0: never
    float restartRise = 5;   // and this far up again from its lowest since then, that it is on again
    float climbRate = 10;    // % a minute: a fan gets faster no quicker than this. 0: at once
};

// It is also on again when the supply air changes no more than STEADY for STEADY_MS, since a stopped system's ducts keep
// drifting.
constexpr float STEADY = 0.3f;
constexpr uint32_t STEADY_MS = 5 * 60 * 1000;

// Follows the supply air, to tell when the furnace or the AC stops. The duct stays warm or cold for a long time after that,
// and a fan would then blow air that is neither. One sensor serves every room, so this can't wait for the reading to show it.
// Once the blower has stopped, the duct's own heat makes the reading go up again by a degree or two.
struct Flow {
    bool on = true;
    float best = NAN;    // the most useful it has been since it came on
    float worst = NAN;   // the least since it stopped
    float held = NAN;    // for telling whether it is steady
    uint32_t heldAt = 0;

    // useful: higher is more useful, so for cooling it is the temperature with its sign turned round
    void follow(float useful, float drop, float rise, uint32_t now) {
        if (std::isnan(best)) best = useful;
        if (on) {
            best = std::fmax(best, useful);
            if (drop <= 0 || useful > best - drop) return;
            on = false;
            worst = held = useful;
            heldAt = now;
            return;
        }
        worst = std::fmin(worst, useful);
        if (!(std::fabs(useful - held) <= STEADY)) { held = useful; heldAt = now; }  // also when held is NAN, after a restart
        if (drop <= 0 || useful >= worst + rise || now - heldAt >= STEADY_MS) { on = true; best = useful; }
    }
};

// What has to be remembered between decisions, so the fan doesn't flick on and off around a limit
struct State {
    Mode direction = Mode::Off;  // what Auto is doing now: Heat, Cool, or Off
    bool open = false;           // the supply air is useful
    bool limited = true;
    Flow warm, cool;             // the furnace and the AC
};

// The part of the state that is kept in flash, so that a power cut changes nothing. Without it, a fan would take the warm
// air that a stopped furnace left in the duct for a running one.
struct Kept {
    uint8_t direction = 0;
    uint8_t warmOn = 1, coolOn = 1;
    uint8_t unused = 0;
    float warmBest = NAN, coolBest = NAN;
};

inline Kept toKeep(const State &s) {
    Kept k;
    k.direction = (uint8_t)s.direction;
    k.warmOn = s.warm.on; k.coolOn = s.cool.on;
    k.warmBest = s.warm.best; k.coolBest = s.cool.best;
    return k;
}

// Worth writing to flash? The best temperature only counts while it is on, and in steps, to spare the flash.
inline bool worthKeeping(const Kept &was, const Kept &is) {
    auto moved = [](float a, float b) { return std::isnan(a) != std::isnan(b) || std::fabs(a - b) >= 5; };
    return was.direction != is.direction || was.warmOn != is.warmOn || was.coolOn != is.coolOn ||
           (is.warmOn && moved(was.warmBest, is.warmBest)) || (is.coolOn && moved(was.coolBest, is.coolBest));
}

inline State resume(const Kept &k) {
    State s;
    if (k.direction <= (uint8_t)Mode::Cool) s.direction = (Mode)k.direction;
    s.warm.on = k.warmOn; s.warm.best = k.warmBest;
    s.cool.on = k.coolOn; s.cool.best = k.coolBest;
    return s;
}

struct Decision {
    float speed;  // %, 0 is off
    Mode action;  // Heat or Cool while the fan runs, otherwise Off
    Why why;
};

constexpr float SLACK = 0.5f;

// Call with each supply reading, whether or not the room wants air
inline void follow(const Config &c, State &s, float supply, uint32_t now) {
    if (std::isnan(supply)) return;
    s.warm.follow(supply, c.stopDrop, c.restartRise, now);
    s.cool.follow(-supply, c.stopDrop, c.restartRise, now);
}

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
        if (!(cooling ? s.cool : s.warm).on) return off(Why::Stopped);
        s.limited = helps <= (s.limited ? c.fullDelta + SLACK : c.fullDelta);
        limited = s.limited && speed > c.limitedMax;
        if (limited) speed = c.limitedMax;
    }
    speed = std::fmin(speed, c.maxSpeed);
    return {speed, want, limited ? Why::Limited : Why::Running};
}

// A fan that goes from nothing to loud at once is startling, so it starts at its slowest and climbs from there. Slowing down
// and stopping are never held back. was: the speed until now, ms: how long ago that was decided
inline float climb(const Config &c, float was, float want, uint32_t ms) {
    if (c.climbRate <= 0 || want <= was) return want;
    if (was < c.minSpeed) return std::fmin(want, c.minSpeed);
    return std::fmin(want, was + c.climbRate * std::fmin((float)ms, 10000.0f) / 60000);
}

}  // namespace booster

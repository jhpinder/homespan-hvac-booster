// What the wall thermostat's four digits show: two for the temperature, a degree sign, and bars for the fan's speed. Nothing here needs an ESP32, so test/run.sh can check it on a computer.
#pragma once
#include <math.h>
#include <stdint.h>

namespace booster {

// Segments a to g are bits 0 to 6. Bit 7 of the second digit is the colon, which isn't used.
inline uint8_t segments(char c) {
    switch (c) {
    case '0': return 0x3F;
    case '1': return 0x06;
    case '2': return 0x5B;
    case '3': return 0x4F;
    case '4': return 0x66;
    case '5': return 0x6D;
    case '6': return 0x7D;
    case '7': return 0x07;
    case '8': return 0x7F;
    case '9': return 0x6F;
    case 'A': return 0x77;
    case 'C': return 0x39;
    case 'E': return 0x79;
    case 'F': return 0x71;
    case 'H': return 0x76;
    case 'L': return 0x38;
    case 'o': return 0x5C;
    case 't': return 0x78;
    case 'u': return 0x1C;
    case '*': return 0x63; // the degree sign
    case '-': return 0x40;
    default: return 0;
    }
}

enum class Show { Room, Target, Mode };

struct Digits {
    uint8_t segments[4];
};

// The fan's speed in percent, as none to three horizontal bars, from the bottom up
inline uint8_t bars(float speed) {
    const uint8_t bottom = 0x08, middle = 0x40, top = 0x01;
    if (!(speed > 0)) return 0;
    if (speed <= 33) return bottom;
    if (speed <= 66) return bottom | middle;
    return bottom | middle | top;
}

// The temperatures are in °F. NAN shows as two dashes: the sensor isn't heard.
inline Digits digits(Show show, int mode, float room, float target, float speed) {
    if (show == Show::Mode) {
        const char *name = mode == 1 ? "HEAt" : mode == 2 ? "CooL" : mode == 3 ? "Auto" : "oFF ";
        return {{segments(name[0]), segments(name[1]), segments(name[2]), segments(name[3])}};
    }
    const float t = show == Show::Target ? target : room;
    if (isnan(t)) return {{segments('-'), segments('-'), 0, bars(speed)}};
    const int whole = t < 0 ? 0 : t > 99 ? 99 : (int)lroundf(t);
    return {{segments(whole > 9 ? '0' + whole / 10 : ' '), segments('0' + whole % 10), segments('*'), bars(speed)}};
}

}  // namespace booster

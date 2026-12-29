// Which thermostat is in which room, and the fan controller it talks to. The same firmware goes on every thermostat:
// it finds its room by its own MAC address, so one update fits all of them.
#pragma once
#include <strings.h>

namespace booster {

struct Room {
    const char *name;
    const char *thermostat;
    const char *fan;
};

static const Room ROOMS[] = {
    {"James' Office", "CC:DB:A7:3D:A8:78", "08:A6:F7:BC:55:A4"},
    {"Erin's Office", "08:A6:F7:BC:77:94", "C8:2E:18:26:AE:84"},
    {"Main Bedroom", "2C:BC:BB:0C:0F:64", "C8:2E:18:25:4C:5C"},
};

inline const Room *findRoom(const char *mac) {
    for (const Room &room : ROOMS) if (strcasecmp(room.thermostat, mac) == 0) return &room;
    return nullptr;
}

}  // namespace booster

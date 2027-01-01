#include <stdio.h>
#include "digits.h"
using namespace booster;

static int failed = 0;
// text: three characters, and the number of bars, or four characters
static void check(const char *what, Digits d, const char *text) {
    const uint8_t fan[] = {0, 0x08, 0x48, 0x49};
    for (int i = 0; i < 4; i++) {
        const uint8_t want = i == 3 && text[3] >= '0' && text[3] <= '3' ? fan[text[3] - '0'] : segments(text[i]);
        if (d.segments[i] == want) continue;
        failed++;
        printf("FAILED: %s: digit %d is %02X, not %02X\n", what, i + 1, d.segments[i], want);
    }
}

int main() {
    check("the room", digits(Show::Room, 3, 70.4f, 72, 0), "70*0");
    check("rounded up", digits(Show::Room, 3, 69.5f, 72, 0), "70*0");
    check("the slowest fan", digits(Show::Room, 3, 70, 72, 1), "70*1");
    check("a slow fan", digits(Show::Room, 3, 70, 72, 33), "70*1");
    check("a middling fan", digits(Show::Room, 3, 70, 72, 34), "70*2");
    check("still middling", digits(Show::Room, 3, 70, 72, 66), "70*2");
    check("a fast fan", digits(Show::Room, 3, 70, 72, 67), "70*3");
    check("the fastest fan", digits(Show::Room, 3, 70, 72, 100), "70*3");
    check("an unknown speed", digits(Show::Room, 3, 70, 72, NAN), "70*0");
    check("the set temperature", digits(Show::Target, 3, 70, 72, 50), "72*2");
    check("no sensor", digits(Show::Room, 3, NAN, 72, 0), "-- 0");
    check("no sensor, set temperature", digits(Show::Target, 3, NAN, 72, 0), "72*0");
    check("one digit", digits(Show::Room, 3, 7, 72, 0), " 7*0");
    check("too hot for two digits", digits(Show::Target, 3, 70, 100.4f, 0), "99*0");
    check("below zero", digits(Show::Room, 3, -4, 72, 0), " 0*0");
    check("off", digits(Show::Mode, 0, 70, 72, 0), "oFF ");
    check("heat", digits(Show::Mode, 1, 70, 72, 0), "HEAt");
    check("cool", digits(Show::Mode, 2, 70, 72, 0), "CooL");
    check("auto", digits(Show::Mode, 3, 70, 72, 100), "Auto");
    // Everything that is shown has a shape, and no two are alike
    const char all[] = "0123456789ACEFHLotu-*";
    for (int i = 0; all[i]; i++) {
        if (!segments(all[i])) failed++, printf("FAILED: %c is blank\n", all[i]);
        for (int j = 0; j < i; j++) if (segments(all[i]) == segments(all[j])) failed++, printf("FAILED: %c looks like %c\n", all[i], all[j]);
    }
    printf(failed ? "%d display checks failed\n" : "Display: all checks passed\n", failed);
    return failed != 0;
}

// Runs the display's driver against a simulated TM1637, with lines that rise slowly, as on boards with large capacitors.
#include <stdio.h>
#include <string>
#include <vector>
#include "tm1637.h"

static const int CLK = 22, DIO = 21;
static int failed = 0, now_us = 0, rise = 0, messages = 0;
static bool present = true, chipHolds = false, opened = false;
static bool out[40], level[40];
static int raisedAt[40], bits = 0;
static uint8_t value = 0;
static std::vector<std::vector<uint8_t>> heard;
FakeSerial Serial;
void FakeSerial::println(const char *) { messages++; }
unsigned long millis() { return now_us / 1000; }

// Stopping raises the clock once, which looks like the first bit of a byte. More than that is a byte cut short.
static void edge(int pin, bool up) {
    if (!present) return;
    if (pin == DIO && level[CLK]) {
        if (!up) opened = true, bits = 0, heard.push_back({});
        else if (opened) { opened = false; if (bits > 1) failed++, printf("FAILED: stopped after %d bits\n", bits); }
    } else if (pin == CLK && opened) {
        if (up && bits < 8) value = value >> 1 | (level[DIO] ? 0x80 : 0), bits++;
        else if (up) bits = 9;
        else if (bits == 8) heard.back().push_back(value), chipHolds = true;
        else if (bits == 9) chipHolds = false, bits = 0;
    }
}
static void settle() {
    for (int again = 0; again < 3; again++)
        for (int pin : {CLK, DIO}) {
            const bool high = out[pin] && !(pin == DIO && chipHolds);
            if (!high) raisedAt[pin] = -1;
            else if (raisedAt[pin] < 0) raisedAt[pin] = now_us;
            const bool is = high && now_us - raisedAt[pin] >= rise;
            if (is != level[pin]) level[pin] = is, edge(pin, is);
        }
}
void pinMode(int pin, int) { out[pin] = true; settle(); }
void digitalWrite(int pin, int v) { out[pin] = v; settle(); }
int digitalRead(int pin) { settle(); return level[pin]; }
void delayMicroseconds(int us) { while (us--) now_us++, settle(); }

static void expect(const char *what, std::vector<std::vector<uint8_t>> wanted) {
    if (heard != wanted) {
        failed++;
        printf("FAILED: %s:", what);
        for (auto &m : heard) { printf(" ["); for (int b : m) printf(" %02X", b); printf(" ]"); }
        printf("\n");
    }
    heard.clear();
}

int main() {
    const uint8_t seventy[4] = {0x07, 0x3F, 0x63, 0x48};
    for (int r : {0, 1, 100}) {
        rise = r;
        Tm1637 d;
        d.begin(CLK, DIO);
        delayMicroseconds(500);
        heard.clear();
        if (!d.answers()) failed++, printf("FAILED: the display wasn't found\n");
        heard.clear();
        d.show(seventy, 7);
        expect("70 degrees and two bars", {{0x40}, {0xC0, 0x07, 0x3F, 0x63, 0x48}, {0x8F}});
        const int t = now_us;
        d.show(seventy, 7);
        expect("nothing new", {});
        d.show(seventy, 1);
        expect("dimmer", {{0x40}, {0xC0, 0x07, 0x3F, 0x63, 0x48}, {0x89}});
        if (r == 100) printf("Display driver: one update takes up to %.1f ms\n", (now_us - t) / 1000.0);
        delayMicroseconds(10100000);
        d.show(seventy, 1);
        expect("again after 10 s", {{0x40}, {0xC0, 0x07, 0x3F, 0x63, 0x48}, {0x89}});
    }
    if (messages) failed++, printf("FAILED: it said that the display doesn't answer\n");
    present = false;
    Tm1637 none;
    none.begin(CLK, DIO);
    if (none.answers()) failed++, printf("FAILED: found a display that isn't there\n");
    none.show(seventy, 3);
    if (messages != 1) failed++, printf("FAILED: a missing display wasn't noticed\n");
    printf(failed ? "%d driver checks failed\n" : "Display driver: all checks passed\n", failed);
    return failed != 0;
}

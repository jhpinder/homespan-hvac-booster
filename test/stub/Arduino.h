// Just enough of Arduino for tm1637_test.cpp
#pragma once
#include <stdint.h>
#include <string.h>
#define HIGH 1
#define LOW 0
#define PULLUP 0x04
#define OUTPUT_OPEN_DRAIN 0x13
void pinMode(int pin, int mode);
void digitalWrite(int pin, int value);
int digitalRead(int pin);
void delayMicroseconds(int us);
unsigned long millis();
struct FakeSerial { void println(const char *text); };
extern FakeSerial Serial;

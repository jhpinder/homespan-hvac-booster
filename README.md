# ESP32 HVAC Booster Fan Control System

### Problem:
Many houses built in the 1960s were designed without air conditioning but included ducts for central heat. Some of these ducts run through the exterior walls to supply second story rooms. The result is less CFM is supplied to the second story than the first story. In the winter, this is not an issue due to the nature of heating two stories. However in the summer this becomes a large issue with cooling. Left untreated this can result in a temperature difference of over 4 degrees F on hot days.

### Solution:

Without running new ducts, there are two solutions:

1. Decrease airflow to the lower level registers
2. Increase airflow to the upper level registers

Option 1 is simpler but it can cause the air handler blower to overheat and run at reduced capacity. It also decreases efficiency overall and increases costs.

Option 2 is more complicated but it allows the air handler blower to function at full capacity without any issues. For each of the four ducts that run to bedrooms on the second story, an inline booster fan is installed. The booster fans must be able to increase airflow when called for and also not restrict airflow from the air handler.


## How it decides

Every rule is in `lib/BoosterCommon/src/fan_logic.h`, and `test/run.sh` checks it on a computer. With the usual settings:

- The fan starts only when the supply air is at least **2 °F** warmer (heating) or cooler (cooling) than the room. So with 66 °F in the duct and 68 °F in the room, it waits for the furnace.
- Until the difference is more than **4 °F**, it is held to **25%**, so it isn't loud for little gain.
- Beyond that it goes faster the further the room is from the set temperature.
- It starts at its slowest speed and gets faster by at most **10%** a minute, so it never bursts out. Slowing down and stopping are at once.
- **Auto** heats or cools, whichever the room needs, from half a degree (F) away until it reaches the set temperature.
- If the supply air isn't known, Auto keeps the fan off. Heat and Cool go by room temperature alone.

All of it can be set for each room at **booster-fans.jhpinder.com** (its code is a project of its own, `booster-fans`).

## Thermostat
### Hardware

- ESP-WROOM-32
- DHT22/AM2302 on GPIO25, powered from GPIO26 and GPIO33
- 0.91 Inch I2C 128x32 OLED on GPIO21 (SDA) and GPIO22 (SCL), or a TM1637 display with four digits on GPIO21 (DIO) and GPIO22 (CLK). The firmware finds out which one it has. **Power the TM1637 from 3.3V**, not 5V: its board pulls both lines up to its supply.
- Buttons to ground: up GPIO13, down GPIO12, mode GPIO14

### Implementation

The thermostat is based on the HomeSpan library for the ESP32. This enables the thermostat to connect to HomeKit for automation and remote access. Using the DHT22/AM2302 is optimal due to its simplicity as well as its inclusion of a humidity sensor in addition to a temperature sensor.

The display dims after 30 seconds of no button presses. It shows the room's temperature, the set temperature, the mode, and what the fan does: its speed, `wait` (for useful supply air), `ok` (the room is where it should be) or `??` (a sensor isn't heard).

With the TM1637, the first two digits show the room's temperature, and the third a degree sign. The last one shows the fan's speed as horizontal bars: none when it is off, one up to 33%, two up to 66%, and three above that. The first press of up or down shows the set temperature for 3 seconds, and more presses change it. Mode switches between `Auto` and `oFF`, and shows which for a moment. Heat and cool are in the Home app. Two dashes mean that the room's sensor isn't heard.

All thermostats run the same firmware. Each finds its room, name and fan controller by its own MAC address, in `lib/BoosterCommon/src/rooms.h`. To try another fan controller without a new build, type `@F AA:BB:CC:DD:EE:FF` in the serial monitor.

HomeSpan has a `SpanPoint` object for communication between ESP32 boards without the requirement for a centralized wifi network. The thermostat receives a heartbeat/sync int message from the fan controller to determine the correct wireless channel to use for reliability. The thermostat sends a float message to the fan controller every time the thermometer is updated (5 second interval).

### Wall case

For the TM1637, the DHT22 on its small board, three 16 mm push buttons and a 50 x 30 mm ESP32 with its pins on. It is in `esp32-hvac-booster-wall-panel/enclosure`, drawn by `wall_unit.py`. The front and back have been printed, so don't change them without need.

- Print `button-test.stl` first, to check the hole. Then `mask.stl` in black, `front.stl` and `back.stl`, all as they are, without supports.
- The window is tinted acrylic, 44 x 28 x 3 mm. It goes in from behind, so its edges don't show.
- Screws: six M3, 8 or 10 mm long, and four M2 x 6 for the display. Heads up to 3.5 mm tall fit.

![The wall case](esp32-hvac-booster-wall-panel/enclosure/preview.png)

## Supply-air sensor
### Hardware

- ESP32-C3 SuperMini, powered over USB-C
- SHT45 breakout, joined straight across by four wires of about 60 mm:

| SHT45 | VIN | GND | SCL | SDA |
|---|---|---|---|---|
| SuperMini | 3.3 | 4 | 3 | 2 |

With the chips facing up on both, the four pads are in the same order. Pin 4 is held low to be the sensor's ground. VIN must never go to 5V, since that board has no regulator. Use wires and not a header: a header would carry the SuperMini's heat into the sensor.

The sensor is in the supply line, in the mount for a round duct below. There is also a case for lying on a register, which isn't in use. Both are in `esp32-hvac-booster-supply-sensor/enclosure`. For the register case, print `base.stl` and `lid.stl` as they are, without supports, in PETG or ASA. PLA can go soft on a heating register. Zip ties round the neck hold it to the register and the lid on.

![The register case, not in use](esp32-hvac-booster-supply-sensor/enclosure/preview.png)

### In the supply line: a 6" round duct

This mount measures the air inside a round metal duct, just before a booster fan. The box with the SuperMini stays outside, and a printed probe goes in through one hole, with the SHT45 near its tip. Bare metal doesn't give a good reading from outside, since it sits between the temperatures on its two sides.

Print `duct-base.stl`, `duct-probe.stl`, `duct-saddle.stl` and `duct-lid.stl` as they are, without supports. It is made for the 60 mm wires above. Also needed: six #8 x 1/2" sheet-metal screws, and foil tape or silicone.

PLA softens at about 130 °F, so it is only for a duct well away from the furnace, and never for the plenum. Watch the temperature through the first heating cycle. Above about 120 °F, print it again in ASA.

1. Put the probe into the base from inside, with the flat side of its collar against the rib.
2. Slide the SHT45 down the probe's two grooves, chip end first, until it stops.
3. Set the SuperMini on its four feet, USB socket in the opening. The wires bend down into the probe. Put a bit of foam or tape round them there, so air doesn't blow into the box.
4. Close the lid with two screws, plug it in, and check the reading.
5. With the system off, drill a 3/4" hole in the top or side of the duct with a step bit. The long side of the box runs along the duct.
6. Seal round the hole, and screw the box on through the saddle.

![The mount for a round duct](esp32-hvac-booster-supply-sensor/enclosure/duct-mount.png)

### Implementation

It measures every 5 seconds and broadcasts the temperature on the Wi-Fi network (UDP port 47261), where the thermostats listen. That needs neither the internet nor the website. If a thermostat doesn't hear it, it uses the reading that the website passes on, up to a few minutes old. It is also a temperature and humidity sensor in the Home app.

One sensor serves every room, and its duct stays warm long after the furnace has stopped, while the other rooms' ducts may already carry cold air. So each thermostat follows the reading, and stops its fan once it has come back 1.5 °F from its warmest (or its coolest, for the AC). The fan may run again when the reading turns round by 5 °F, or holds still for 5 minutes, as it does when a furnace only turns down. It has to be that much because the duct's own heat raises the reading by 1 to 2 °F once the blower stops. Both numbers are settings on the website.

A power cut changes nothing. The mode, the set temperature, the settings, what Auto was doing, and whether the furnace or AC had stopped are all in flash.

## Building and updating

Copy `secrets.example.h` to `secrets.h` and fill it in. Then, in `esp32-hvac-booster-thermostat` or `esp32-hvac-booster-supply-sensor`:

```bash
pio run
```

- **The first time**, over USB: `pio run -t upload`. This keeps the Wi-Fi settings and the HomeKit pairing. Never use `erase`, which loses both.
- **After that**, over Wi-Fi: raise `FIRMWARE_VERSION` in `src/main.cpp`, build, and add `.pio/build/<name>/firmware.bin` at booster-fans.jhpinder.com. Each device then has an Update button. New firmware has 15 minutes to reach the website, or the ESP32 goes back to what it had.

A thermostat that loses many packets can answer a ping and still fail at this. Try `ping -s 1400` with its address: it should lose next to none.

The firmware holds the token from `secrets.h`, so don't publish `firmware.bin`.

## Fan Controller
### Hardware

- AC Infinity CLOUDLINE PRO S6
- ESP-WROOM-32
- L298N

### Implementation

AC Infinity CLOUDLINE PRO S6 is controlled by a 10VDC PWM signal. The ESP32 supplies 3.3VDC so an L298N is required to pull up and down the signal to the 10VDC level. When a duty cycle of 100% is applied, the fan is turned off. When a 0% duty cycle is applied, the fan runs at 100% speed.

The ESP32 is a `HomeSpan` `SpanPoint` node and receives a float from the thermostat every time the fan speed is changed. It constrains the values from 0 to the max PWM value based on the bit depth and reverses the duty cycle.



## Device Info

The fan controllers have no Wi-Fi settings and no updates over Wi-Fi. Only the thermostats and the supply-air sensor do.

### Erin's Office
#### MAC Addresses:
- Thermostat: `C8:2E:18:26:BE:00`
- Fan controller: `C8:2E:18:26:AE:84`

---
### James' Office
#### MAC Addresses:
- Thermostat: `CC:DB:A7:3D:A8:78`
- Fan controller: `08:A6:F7:BC:55:A4`

---
### Main Bedroom
#### MAC Addresses:
- Thermostat: `2C:BC:BB:0C:0F:64`
- Fan controller: `C8:2E:18:25:4C:5C`

---
### Guest Bedroom
#### MAC Addresses:
- Thermostat:
- Fan controller:

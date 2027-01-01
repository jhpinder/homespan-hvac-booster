#!/usr/bin/env python3
"""The wall thermostat's case. Needs `pip install build123d`. Running it writes front.stl, mask.stl, back.stl,
button-test.stl and wall-unit.step.

The front holds a tinted acrylic window (put in from behind, so its cut edges are hidden), the TM1637 display behind a
black mask, three 16 mm buttons, and the DHT22 at the bottom, in a
compartment of its own. The ESP32 is on the back plate, at the top, so its heat rises away from the sensor.

All in mm. x to the right and y up as you look at it, z out from the wall.
Screws: M3 x 8 or x 10 (6 of them) and M2 x 6 (4, for the display). They cut their own thread. There is room for hex socket
heads up to 3.5 mm tall and 6.6 mm wide.
"""
from pathlib import Path
from build123d import *

W, H = 106.0, 90.0
WALL, FRONT, BACK = 2.4, 3.0, 2.4
GAP = 0.3                       # between the back plate and the front's walls

ESP = (50.0, 30.0, 1.6)         # James' size; the thickness is typical
ESP_PINS = 9.0                  # room under it for header pins. 3 if its pins are cut off, and the case gets 6 thinner
ESP_TOP = 3.2                   # its tallest part
PLUG = (28.0, 11.5, 8.0)        # a micro-USB plug

ACRYLIC = (44.0, 28.0, 3.0)
SLACK = 0.5                     # round the acrylic, for hand cutting
SEEN = (36.0, 20.0)             # what shows of it
LIP = 1.6

TM = (42.0, 24.0)               # the display's board
TM_HOLES = (38.0, 20.0)
TM_BLOCK = (30.2, 14.2)         # its four digits
TM_BLOCK_H = 6.6                # at least this far out of the board
TM_DEEP = 12.0                  # all of it
SKIN = 0.8                      # the mask in front of the digits

BUTTON = (16.3, 15.3)           # hole, and across its flats
BUTTON_RIM, BUTTON_NUT, BUTTON_DEEP = 19.0, 22.0, 19.3
DHT = (28.0, 15.1, 7.7)         # the white part, with its tab

M3, M3_PILOT, M2_PILOT = 3.4, 2.6, 1.6
HEAD = (6.6, 3.5)               # an M3 screw's head, at most
SINK = 3.7                      # how deep the bottom screws' heads go in
RIB = SINK + 2.0 - WALL         # the bottom wall is this much thicker there

esp_z = BACK + ESP_PINS
D = max(esp_z + ESP[2] + 1.3 + PLUG[2] / 2 + 1.0 + TM_DEEP + SKIN + ACRYLIC[2] + 0.2 + LIP, 30.0)
IX, IY = W / 2 - WALL, H / 2 - WALL
IN = D - FRONT                  # the front's inside

WY = 21.5                       # the window's middle
BY, BX = -9.0, (-28.0, 0.0, 28.0)
BAFFLE = -23.4                  # top of the wall over the sensor
SY = (BAFFLE - 1.6 - IY) / 2    # the sensor's middle
SX = -35.0                      # its left end
Z1 = D - LIP - ACRYLIC[2] - 0.2 # the mask's front
Z2 = Z1 - SKIN                  # the digits' front
EARS = [(x, WY + y) for x in (-33, 33) for y in (-12, 12)]
EAR = (Z1 - 7.0, Z1 - 4.5)
tm_x = 0.0                      # the display's middle
block_x = tm_x - TM_BLOCK[0] / 2
esp_x, esp_y = -IX + 2.6, IY - 3.6 - ESP[1]
TABS = (-42.0, 42.0)            # the screws at the bottom
TAB_Z = 8.0
HOOKS = (-39.0, 39.0)
ROUTE = (30.0, 44.0)            # the sensor's wires go through the baffle here


def box(x0, x1, y0, y1, z0, z1):
    return Pos((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2) * Box(x1 - x0, y1 - y0, z1 - z0)


def mid(x, y, w, h, z0, z1):
    return box(x - w / 2, x + w / 2, y - h / 2, y + h / 2, z0, z1)


def peg(x, y, r, z0, z1):
    return Pos(x, y, (z0 + z1) / 2) * Cylinder(r, z1 - z0)


def rounded(x, y, w, h, r, z0, z1):
    return extrude(Pos(x, y, z0) * RectangleRounded(w, h, r), z1 - z0)


def button_hole(x, y, z0, z1):
    return peg(x, y, BUTTON[0] / 2, z0, z1) & mid(x, y, BUTTON[1], 30, z0, z1)


def make_front():
    f = rounded(0, 0, W, H, 6, 0, D)
    f = chamfer(f.faces().sort_by(Axis.Z)[-1].edges(), 1.2)
    f -= rounded(0, 0, 2 * IX, 2 * IY, 3.6, -1, IN)

    # The window, and a frame that keeps the acrylic in its place
    aw, ah = ACRYLIC[0] + SLACK, ACRYLIC[1] + SLACK
    f += mid(0, WY, aw + 3.2, ah + 3.2, Z1, IN + 0.2)
    f -= mid(0, WY, aw, ah, 0, D - LIP)
    f -= mid(0, WY, *SEEN, 0, D + 1)
    for x, y in EARS:
        f += peg(x, y, 3.6, EAR[1], IN + 0.2)
        f -= peg(x, y, M3_PILOT / 2, 0, D - 1.6)

    for x in BX: f -= button_hole(x, BY, 0, D + 1)
    # Marks over the buttons: mode, down, up
    y = BY + BUTTON_RIM / 2 + 4.2
    f -= Pos(BX[0], y, D - 0.5) * extrude(Text("MODE", 3.6, font="Arial", font_style=FontStyle.BOLD), 1)
    f -= Pos(BX[1], y, D - 0.5) * extrude(make_face(Polyline((-2.2, 1.6), (2.2, 1.6), (0, -1.8), close=True)), 1)
    f -= Pos(BX[2], y, D - 0.5) * extrude(make_face(Polyline((-2.2, -1.6), (2.2, -1.6), (0, 1.8), close=True)), 1)

    # The sensor's compartment
    f += box(-IX - 0.2, IX + 0.2, BAFFLE - 1.6, BAFFLE, BACK + 0.5, IN + 0.2)
    f -= box(*ROUTE, BAFFLE - 2, BAFFLE + 1, 0, BACK + 9)
    lo, hi = SY - DHT[1] / 2 - 0.3, SY + DHT[1] / 2 + 0.3
    for x in (SX + 3, SX + DHT[0] - 5):
        f += box(x, x + 1.6, -IY - 0.2, lo, IN - 7, IN + 0.2) + box(x, x + 1.6, hi, BAFFLE - 1.4, IN - 7, IN + 0.2)
    f += box(SX - 1.8, SX - 0.3, lo - 0.5, hi + 0.5, IN - 7, IN + 0.2)
    for i in range(19):         # in the front and the bottom
        x = -36 + i * 4
        f -= rounded(x, SY, 1.8, 12, 0.85, IN - 0.5, D + 1)
        f -= box(x - 0.9, x + 0.9, -H / 2 - 1, -IY + 0.1, BACK + 12, IN - 3)
    for i in range(5):          # in the sides, and at the top for the ESP32's heat
        z = BACK + 10 + i * 4
        for s in (-1, 1): f -= box(*sorted((s * (IX - 0.1), s * (W / 2 + 1))), SY - 5, SY + 5, z - 0.9, z + 0.9)
    for i in range(17):
        x = -32 + i * 4
        f -= box(x - 0.9, x + 0.9, IY - 0.1, H / 2 + 1, BACK + 6, BACK + 18)

    for x in TABS:              # all the way from the front, so it prints without support
        f += box(x - 5, x + 5, -IY - 0.2, -IY + RIB, BACK + 0.4, IN + 0.2) & rounded(0, 0, 2 * IX + 1, 2 * IY + 1, 3.6, 0, D)
        f -= Pos(x, -H / 2, TAB_Z) * Rot(90, 0, 0) * Cylinder(M3 / 2, 14)
        f -= Pos(x, -H / 2 + SINK / 2 - 1, TAB_Z) * Rot(90, 0, 0) * Cylinder(HEAD[0] / 2 + 0.3, SINK + 2)
    for x in HOOKS: f -= mid(x, IY + 0.6, 12.8, 1.8, BACK + 0.9, BACK + 3.5)
    return f


def make_mask():
    aw, ah = ACRYLIC[0] - 1, ACRYLIC[1] - 1
    m = mid(0, WY, aw, ah, EAR[0], Z1)
    for x, y in EARS:
        m += peg(x, y, 3.6, *EAR) + box(min(x, 0), max(x, 0), y - 3.6, y + 3.6, EAR[0], EAR[1] - 0.3) - mid(0, WY, aw - 2, ah - 2, 0, Z1 - 0.1)
    m += mid(0, WY, aw, ah, EAR[0], Z1)
    # Posts for the display's screws, a little short, so they pull the digits against the mask
    post = Z2 - TM_BLOCK_H + 0.4
    holes = [(tm_x + x * TM_HOLES[0] / 2, WY + y * TM_HOLES[1] / 2) for x in (-1, 1) for y in (-1, 1)]
    for x, y in holes: m += peg(x, y, 2.4, post, EAR[1] - 0.3)
    m -= mid(tm_x, WY, TM_BLOCK[0] + 0.6, TM_BLOCK[1] + 0.6, 0, Z2)
    m -= mid(tm_x, WY, TM_BLOCK[0] - 1.6, 12, 0, D)     # all four digits show
    m -= box(tm_x + 15, ACRYLIC[0], WY - 6.3, WY + 6.3, 0, Z2 - 1.5)     # the display's pins and their plug
    for x, y in holes: m -= peg(x, y, M2_PILOT / 2, 0, Z1 - 1.2)
    for x, y in EARS: m -= peg(x, y, M3 / 2, 0, Z1 + 1)
    return m


def make_back():
    b = rounded(0, 0, 2 * (IX - GAP), 2 * (IY - GAP), 3.3, 0, BACK)
    for x in (-42, 42):         # to the wall, with some room to level it
        b -= rounded(x, BY, 9, 4.4, 2.1, -1, BACK + 1)
    b -= rounded(40, 24, 16, 22, 5, -1, BACK + 1)      # the USB cable, plug and all
    # The ESP32: feet under its ends, between the two rows of pins, with a stop behind each, and stops along its sides.
    # A zip tie holds it down.
    ex, ey = esp_x + ESP[0], esp_y + ESP[1]
    for y in (esp_y + 4, ey - 8.5):
        for x, s in ((esp_x, 1), (ex, -1)):
            b += box(*sorted((x - s * 0.3, x + s * 1.8)), y, y + 4.5, BACK - 0.2, esp_z)
            b += box(*sorted((x - s * 0.3, x - s * 1.9)), y, y + 4.5, BACK - 0.2, esp_z + 2.4)
    cx = esp_x + 33
    for x in (esp_x + 8, esp_x + 40):
        b += box(x, x + 5, esp_y - 1.9, esp_y - 0.3, BACK - 0.2, esp_z + 1.6) + box(x, x + 5, ey + 0.3, ey + 1.9, BACK - 0.2, esp_z + 1.6)
    for y in (esp_y - 1.6, ey + 1.6): b -= mid(cx, y, 4.4, 2.0, -1, BACK + 1)
    b -= box(cx - 2.2, cx + 2.2, esp_y - 2.6, ey + 2.6, -1, 1.1)

    # A finger that keeps the sensor against the front
    b += mid(SX + 13, SY, 8, 5, BACK - 0.2, IN - DHT[2] - 0.6)
    for x in TABS:
        b += box(x - 4, x + 4, -IY + RIB + GAP, -IY + RIB + GAP + 9, BACK - 0.2, TAB_Z + 4)
        b -= Pos(x, -IY + RIB + 4, TAB_Z) * Rot(90, 0, 0) * Cylinder(M3_PILOT / 2, 12)
    for x in HOOKS: b += mid(x, IY - 0.9, 12, 1.4, 0.5, BACK + 3) + box(x - 6, x + 6, IY - 1.0, IY + 1.1, BACK + 1.4, BACK + 3)
    return b


def parts():
    """Stand-ins for what goes in, to check that it fits"""
    p = {}
    p["acrylic"] = mid(0, WY, *ACRYLIC[:2], D - LIP - ACRYLIC[2], D - LIP)
    pcb = Z2 - TM_BLOCK_H - 0.6
    p["display"] = mid(tm_x, WY, *TM_BLOCK, pcb, Z2) + mid(tm_x, WY, *TM, pcb - 1.6, pcb) + mid(tm_x, WY, 30, 18, Z2 - TM_DEEP, pcb)
    for x, y in [(x, y) for x in (-1, 1) for y in (-1, 1)]: p["display"] -= peg(tm_x + x * 19, WY + y * 10, 1.1, 0, D)
    p["display plug"] = box(tm_x + 15.6, tm_x + 37, WY - 5.4, WY + 5.4, pcb + 0.01, pcb + 3)
    for i, x in enumerate(BX):
        p[f"button {i + 1}"] = peg(x, BY, BUTTON_NUT / 2, IN - 3, IN) + (peg(x, BY, 8, IN - 1, D) & mid(x, BY, 15, 30, 0, D)) + peg(x, BY, 7.4, D - BUTTON_DEEP, IN) + peg(x, BY, BUTTON_RIM / 2, D, D + 5.5)
    p["sensor"] = box(SX, SX + DHT[0], SY - DHT[1] / 2, SY + DHT[1] / 2, IN - DHT[2] - 0.1, IN - 0.1) + box(SX + DHT[0], SX + 62, SY - 7.5, SY + 7.5, IN - 6, IN - 3)
    p["ESP32"] = box(esp_x, esp_x + ESP[0], esp_y, esp_y + ESP[1], esp_z, esp_z + ESP[2]) + box(esp_x + 1, esp_x + 27, esp_y + 5, esp_y + 23.3, esp_z, esp_z + ESP[2] + ESP_TOP)
    for y in (esp_y + 1.4, esp_y + ESP[1] - 1.4): p["ESP32"] += box(esp_x + 1, esp_x + ESP[0] - 1, y - 1.3, y + 1.3, esp_z - ESP_PINS + 0.4, esp_z)
    z, y, x = esp_z + ESP[2] + 1.3, esp_y + ESP[1] / 2, esp_x + ESP[0]
    p["USB plug"] = box(x + 0.5, x + 0.5 + PLUG[0], y - PLUG[1] / 2, y + PLUG[1] / 2, z - PLUG[2] / 2, z + PLUG[2] / 2)
    heads = [peg(x, y, HEAD[0] / 2, EAR[0] - HEAD[1], EAR[0]) for x, y in EARS]
    heads += [peg(tm_x + x * 19, WY + y * 10, 2.1, pcb - 1.6 - 3, pcb - 1.6) for x in (-1, 1) for y in (-1, 1)]
    heads += [Pos(x, -H / 2 + SINK - HEAD[1] / 2, TAB_Z) * Rot(90, 0, 0) * Cylinder(HEAD[0] / 2, HEAD[1]) for x in TABS]
    heads += [peg(x, BY, 4.5, BACK, BACK + 4) for x in (-42, 42)]
    for i, h in enumerate(heads): p[f"screw head {i + 1}"] = h
    return p


if __name__ == "__main__":
    here = Path(__file__).parent
    made = {"front": make_front(), "mask": make_mask(), "back": make_back()}
    inside = parts()
    bad = 0
    for name, part in made.items():
        n = len(part.solids())
        if not part.is_valid or n != 1: bad += 1; print(f"{name}: valid {part.is_valid}, {n} pieces {[round(s.volume, 1) for s in part.solids()]}")
    every = list(made.items()) + list(inside.items())
    for i, (a, pa) in enumerate(every):
        for b, pb in every[i + 1:]:
            hit = pa & pb
            v = hit.volume if hit else 0
            if v > 0.05: bad += 1; bb = hit.bounding_box(); print(f"{a} runs into {b}: {v:.1f} mm3 at {bb.min} .. {bb.max}")
    print("Fits." if not bad else f"{bad} problems.", f"{W:.0f} x {H:.0f} x {D:.1f} mm")
    flip = lambda p: Rot(180, 0, 0) * p
    out = {"front": Pos(0, 0, D) * flip(made["front"]), "mask": Pos(0, 0, Z1) * flip(made["mask"]), "back": made["back"]}
    out["button-test"] = rounded(0, 0, 28, 28, 3, 0, FRONT) - button_hole(0, 0, -1, FRONT + 1)
    for name, part in out.items(): export_stl(part, str(here / f"{name}.stl"))
    export_step(Compound(children=list(made.values())), str(here / "wall-unit.step"))
    raise SystemExit(bool(bad))

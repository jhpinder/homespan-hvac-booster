#!/usr/bin/env python3
"""The case of the supply-air sensor. Needs `pip install build123d`. Running it writes base.stl, lid.stl and case.step.

The SuperMini sits at one end and the SHT45 in an open pod at the other, 30 mm apart, so the board's heat stays out of the
reading. The thin neck between them carries the four wires, and zip ties go round it to hold the case, lid included, to
the register.

All in mm. x runs from the USB end to the sensor, y across, z up from the side that lies on the register.
"""
from pathlib import Path
from build123d import *

WALL = 1.6
FLOOR = 1.6
INSIDE_H = 9.5
GAP = 0.15            # between the lid's lip and the walls: more if the lid is too tight
LIP = 2.5

MCU = (23.17, 18.08, 1.2)      # measured; the thickness is typical
MCU_ROOM = (24.0, 22.0)        # the rest of the width is for the wires, on the side of pins 5V to 0
MCU_LIFT = 2.5                 # for the solder under the USB socket
SENSOR = (13.25, 10.48, 1.6)   # measured
SENSOR_HOLE = (2.5, 2.5)       # from its chip end and from its VIN side, off a photo
POD_ROOM = (20.0, 16.5)        # wider than the sensor, so air goes past it on both sides
SENSOR_LIFT = 3.5
NECK = (30.0, 9.0)
USB = (13.0, 7.4)              # room for the plug's plastic too

mcu_out = (MCU_ROOM[0] + 2 * WALL, MCU_ROOM[1] + 2 * WALL)
pod_out = (POD_ROOM[0] + 2 * WALL, POD_ROOM[1] + 2 * WALL)
X1 = mcu_out[0]                # where the neck starts
X2 = X1 + NECK[0]              # and ends
X3 = X2 + pod_out[0]
TOP = FLOOR + INSIDE_H

mcu_x, mcu_y = WALL + 0.2, -MCU_ROOM[1] / 2 + 0.25                  # the corner by the USB socket, away from the wires
sen_x, sen_y = X3 - WALL - 2.0 - SENSOR[0], -SENSOR[1] / 2          # pads towards the neck, chip towards the far end
hole = (sen_x + SENSOR[0] - SENSOR_HOLE[0], sen_y + SENSOR[1] - SENSOR_HOLE[1])


def box(x0, x1, y0, y1, z0, z1):
    return Pos((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2) * Box(x1 - x0, y1 - y0, z1 - z0)


def peg(x, y, r, z0, z1):
    return Pos(x, y, (z0 + z1) / 2) * Cylinder(r, z1 - z0)


def outline(z0, z1):
    h = z1 - z0
    a = extrude(Pos(X1 / 2, 0, z0) * RectangleRounded(*mcu_out, 2.5), h)
    b = extrude(Pos((X2 + X3) / 2, 0, z0) * RectangleRounded(*pod_out, 2.5), h)
    return a + b + box(X1 - 3, X2 + 3, -NECK[1] / 2, NECK[1] / 2, z0, z1)


def slots(x0, x1, y0, y1, z0, z1, wide=1.8, bar=1.6):
    """Slots across y, spread evenly from x0 to x1"""
    n = int((x1 - x0 + bar) // (wide + bar))
    start = (x0 + x1 - n * wide - (n - 1) * bar) / 2
    return [box(start + i * (wide + bar), start + i * (wide + bar) + wide, y0, y1, z0, z1) for i in range(n)]


def make_base():
    b = outline(0, TOP)
    b -= box(WALL, WALL + MCU_ROOM[0], -MCU_ROOM[1] / 2, MCU_ROOM[1] / 2, FLOOR, TOP)
    b -= box(X2 + WALL, X3 - WALL, -POD_ROOM[1] / 2, POD_ROOM[1] / 2, FLOOR, TOP)
    # The wires' trough. Its ends stay closed below the wires, so air doesn't drift from one end to the other.
    b -= box(X1 - WALL - 1, X2 + WALL + 1, -NECK[1] / 2 + WALL, NECK[1] / 2 - WALL, FLOOR + 4, TOP)

    # The SuperMini: a foot under each corner, two stops behind it, and one beside it on the wires' side
    for x in (mcu_x, mcu_x + MCU[0] - 2):
        for y in (mcu_y, mcu_y + MCU[1] - 2):
            b += box(x, x + 2, y, y + 2, FLOOR - 0.2, FLOOR + MCU_LIFT)
    back = mcu_x + MCU[0] + 0.25
    for y in (mcu_y + 1, mcu_y + MCU[1] - 4):
        b += box(back, WALL + MCU_ROOM[0] + 0.2, y, y + 3, FLOOR - 0.2, FLOOR + MCU_LIFT + 2)
    side = mcu_y + MCU[1] + 0.25
    b += box(back - 2.2, WALL + MCU_ROOM[0] + 0.2, side, side + 1.4, FLOOR - 0.2, FLOOR + MCU_LIFT + 2)
    # Open to the top, so it prints without support. The lid closes it.
    usb_y, usb_z = mcu_y + MCU[1] / 2, FLOOR + MCU_LIFT + MCU[2] + 1.6
    b -= box(-1, WALL + 0.01, usb_y - USB[0] / 2, usb_y + USB[0] / 2, usb_z - USB[1] / 2, TOP + 1)
    for s in slots(WALL + 4, X1 - WALL - 4, -6.5, 6.5, -1, FLOOR + 1): b -= s

    # The sensor: a peg through its hole, and a foot under each of the other corners
    b += peg(*hole, 2.3, FLOOR - 0.2, FLOOR + SENSOR_LIFT) + peg(*hole, 1.25, FLOOR, FLOOR + SENSOR_LIFT + SENSOR[2] + 1)
    feet = [(sen_x + SENSOR[0] - 1.2, sen_y + 0.9), (sen_x + 3.6, sen_y + 0.9), (sen_x + 3.6, sen_y + SENSOR[1] - 0.9)]
    keep = [box(x - 1.2, x + 1.2, y - 1.2, y + 1.2, 0, FLOOR + SENSOR_LIFT) for x, y in feet] + [peg(*hole, 2.3, 0, FLOOR)]
    y = POD_ROOM[1] / 2 - 1
    for s in slots(X2 + WALL + 1, X3 - WALL - 1, -y, y, -1, FLOOR + 0.01): b -= s
    for s in slots(X2 + WALL + 2, X3 - WALL - 2, -pod_out[1], pod_out[1], FLOOR + 1.5, TOP - LIP - 1.2): b -= s & box(X2, X3, -pod_out[1], -POD_ROOM[1] / 2, 0, TOP) ; b -= s & box(X2, X3, POD_ROOM[1] / 2, pod_out[1], 0, TOP)
    for i in range(4):
        c = -5.1 + i * 3.4
        b -= box(X3 - WALL - 0.01, X3 + 1, c - 0.9, c + 0.9, FLOOR + 1.5, TOP - LIP - 1.2)
    for k in keep: b += k
    return b


def make_lid():
    z = TOP
    lid = outline(z, z + WALL)
    def lip(x0, x1, half):
        g, t = GAP, 1.2
        ring = box(x0 + g, x1 - g, -half + g, half - g, z - LIP, z + 0.2) - box(x0 + g + t, x1 - g - t, -half + g + t, half - g - t, z - LIP - 1, z)
        return ring
    a, c = lip(WALL, X1 - WALL, MCU_ROOM[1] / 2), lip(X2 + WALL, X3 - WALL, POD_ROOM[1] / 2)
    wires = box(X1 - WALL - 4, X2 + WALL + 4, -NECK[1] / 2 + WALL - 0.3, NECK[1] / 2 - WALL + 0.3, 0, z)
    usb_y = mcu_y + MCU[1] / 2
    lid += a - wires - box(0, WALL + 3, usb_y - USB[0] / 2 - 0.3, usb_y + USB[0] / 2 + 0.3, 0, z)
    lid += c - wires
    # Fingers that keep the boards down, 0.3 mm above them
    top = FLOOR + MCU_LIFT + MCU[2] + 0.3
    for y in (mcu_y + 1.2, mcu_y + MCU[1] - 1.2):
        lid += peg(mcu_x + MCU[0] - 1.3, y, 1.0, top, z + 0.2)
        lid += peg(mcu_x + 1.3, y, 1.0, top, z + 0.2)
    lid += peg(sen_x + 3.6, sen_y + 0.9, 1.0, FLOOR + SENSOR_LIFT + SENSOR[2] + 0.3, z + 0.2)
    for s in slots(WALL + 5, X1 - WALL - 5, -6, 6, z - 0.01, z + WALL + 1): lid -= s
    y = POD_ROOM[1] / 2 - 2
    for s in slots(X2 + WALL + 2, X3 - WALL - 2, -y, y, z - 0.01, z + WALL + 1):
        lid -= s
    lid += peg(sen_x + 3.6, sen_y + 0.9, 1.0, z, z + WALL)
    return lid


def boards():
    """Stand-ins for the two boards, to check that they fit"""
    z = FLOOR + MCU_LIFT
    mcu = box(mcu_x, mcu_x + MCU[0], mcu_y, mcu_y + MCU[1], z, z + MCU[2])
    c = mcu_y + MCU[1] / 2
    mcu += box(mcu_x - 1.3, mcu_x + 6, c - 4.5, c + 4.5, z + MCU[2], z + MCU[2] + 3.2)
    z = FLOOR + SENSOR_LIFT
    sensor = box(sen_x, sen_x + SENSOR[0], sen_y, sen_y + SENSOR[1], z, z + SENSOR[2]) - peg(*hole, 1.5, 0, 20)
    chip = box(sen_x + SENSOR[0] - 2.4, sen_x + SENSOR[0] - 0.9, sen_y + 2.9, sen_y + 4.4, z + SENSOR[2], z + SENSOR[2] + 0.6)
    return mcu, sensor + chip


if __name__ == "__main__":
    here = Path(__file__).parent
    base, lid = make_base(), make_lid()
    mcu, sensor = boards()
    for name, part in (("base", base), ("lid", lid)):
        assert part.is_valid and len(part.solids()) == 1, f"{name}: {len(part.solids())} pieces"
        for what, other in (("SuperMini", mcu), ("SHT45", sensor)):
            hit = part & other
            assert not hit or hit.volume < 0.01, f"{name} runs into the {what}: {hit.volume:.2f} mm3"
    hit = base & lid
    assert not hit or hit.volume < 0.01, f"the lid runs into the base: {hit.volume:.2f} mm3"
    size = (base + lid).bounding_box().size
    print(f"Fits. {size.X:.1f} x {size.Y:.1f} x {size.Z:.1f} mm")
    export_stl(base, str(here / "base.stl"))
    export_stl(Pos(0, 0, TOP + WALL) * Rot(180, 0, 0) * lid, str(here / "lid.stl"))   # flat side down, as it prints
    export_step(Compound(children=[base, lid]), str(here / "case.step"))

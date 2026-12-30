#!/usr/bin/env python3
"""The supply-air sensor's mount for a 6" round metal duct. Needs `pip install build123d`. Running it writes
duct-base.stl, duct-probe.stl, duct-saddle.stl, duct-lid.stl and duct-mount.step.

The box stays outside with the SuperMini. The probe goes from it through one 3/4" hole, with the SHT45 in two grooves near
its tip. Its collar stays inside the box, so it can't fall into the duct. Made for wires of 60 mm between the two boards.

All in mm. z is the probe's axis, up out of the duct. y runs along the duct, x across it. The USB socket is at -x.
Every screw is a #8 x 1/2" sheet-metal screw.
"""
from pathlib import Path
from build123d import *
from enclosure import MCU, SENSOR, USB, box, peg, slots

DUCT = 6 * 25.4
WIRE = 60.0                    # as cut
WIRE_USED = 9.0                # in the pads at both ends, and slack
WALL, FLOOR, LID = 2.0, 2.4, 2.0
GAP, LIP = 0.2, 2.5
SADDLE = 1.2                   # its thinnest part
MCU_LIFT = 4.0
TOP = FLOOR + 12.0
FLANGE = 15.0
SCREW, PILOT, POST = 4.6, 3.3, 4.4

PROBE = 9.0                    # radius. The hole in the duct is 9.5.
BORE = 7.4
COLLAR = (11.0, 1.6)           # radius, thickness
KEY = 9.5                      # the collar is flat here, so the probe can't turn

pins = 11.6                    # from the USB end to the middle of 3.3, 4, 3 and 2
mcu_x, edge = -pins, -6.0      # the probe is beside the pins, so the wires bend straight down into it
mcu_y = edge - MCU[1]
usb_y = mcu_y + MCU[1] / 2
X0, X1 = mcu_x - 0.2 - WALL, 16.0
Y0, Y1 = -35.4, 18.6
posts = [(0.0, mcu_y - 0.5 - POST), (9.4, 12.4)]
flange_holes = [(x, y) for x in (-9, 9) for y in (Y0 - 8.4, Y1 + 8.4)]

across = -edge + 1.3           # from the pins to the probe's axis
sen_top = FLOOR + MCU_LIFT + MCU[2] - (WIRE - WIRE_USED - across) + 1.5
sen_end = sen_top - SENSOR[0]
tip = sen_end - 5.0


def plate(x0, x1, y0, y1, r, z0, z1):
    return extrude(Pos((x0 + x1) / 2, (y0 + y1) / 2, z0) * RectangleRounded(x1 - x0, y1 - y0, r), z1 - z0)


def make_base():
    b = plate(X0, X1, Y0, Y1, 2.5, 0, TOP) - box(X0 + WALL, X1 - WALL, Y0 + WALL, Y1 - WALL, FLOOR, TOP + 1)
    b += plate(X0, X1, Y0 - FLANGE, Y1 + FLANGE, 4, 0, FLOOR)
    for x, y in flange_holes: b -= peg(x, y, SCREW / 2, -1, FLOOR + 1)
    b -= peg(0, 0, PROBE + 0.2, -1, FLOOR + 1)
    b += box(-6, 4, KEY + 0.2, KEY + 1.8, FLOOR - 0.2, FLOOR + 3)
    for x, y in posts:
        b += peg(x, y, POST, FLOOR - 0.2, TOP) & box(X0 + 0.5, X1 - 0.5, Y0 + 0.5, Y1 - 0.5, 0, TOP)
        b -= peg(x, y, PILOT / 2, 1.2, TOP + 1)

    # The SuperMini: a foot under each corner, two stops behind it, and two beside it on the wires' side
    for x in (mcu_x, mcu_x + MCU[0] - 2):
        for y in (mcu_y, edge - 2): b += box(x, x + 2, y, y + 2, FLOOR - 0.2, FLOOR + MCU_LIFT)
    back, high = mcu_x + MCU[0] + 0.25, FLOOR + MCU_LIFT + 2
    for y in (mcu_y + 1, edge - 4): b += box(back, back + 1.8, y, y + 3, FLOOR - 0.2, high)
    b += box(back - 1.3, back + 1.8, edge + 0.25, edge + 1.8, FLOOR - 0.2, high)
    b += box(X0 + WALL - 0.2, mcu_x + 1.1, edge + 0.25, edge + 1.8, FLOOR - 0.2, high)
    for x in (mcu_x + 2, mcu_x + MCU[0] - 4): b += box(x, x + 2, mcu_y - 1.85, mcu_y - 0.25, FLOOR - 0.2, high)
    usb_z = FLOOR + MCU_LIFT + MCU[2] + 1.6
    b -= box(X0 - 1, X0 + WALL + 0.01, usb_y - USB[0] / 2, usb_y + USB[0] / 2, usb_z - USB[1] / 2, TOP + 1)
    return b


def make_probe():
    """Stands on its collar to print"""
    p = peg(0, 0, PROBE, tip, FLOOR + 0.1) + peg(0, 0, COLLAR[0], FLOOR, FLOOR + COLLAR[1])
    p -= box(-20, 20, KEY, 20, FLOOR - 1, 10)
    inside = peg(0, 0, BORE, tip - 1, 10)
    p -= inside
    # Two grooves for the sensor's long edges, closed below it
    w, t = SENSOR[1] / 2 + 0.25, SENSOR[2] / 2 + 0.2
    for s in (-1, 1):
        rail = box(min(s * 4.9, s * 8), max(s * 4.9, s * 8), -t - 1.3, t + 1.3, sen_end - 2, FLOOR + COLLAR[1])
        rail -= box(-w, w, -t, t, sen_end, 10)
        p += rail & peg(0, 0, BORE + 0.2, tip, 10)
    # A window on both sides, along the duct, pointed so that it prints without support
    half, z0, z1 = 4.0, sen_end - 2.5, sen_top - 1
    hole = Polyline((-half, z1), (-half, z0 + half), (0, z0), (half, z0 + half), (half, z1), close=True)
    return p - extrude(Plane.XZ * make_face(hole), 20, both=True)


def make_saddle():
    s = plate(X0, X1, Y0 - FLANGE, Y1 + FLANGE, 4, -8, 0) - Pos(0, 0, -SADDLE - DUCT / 2) * Rot(90, 0, 0) * Cylinder(DUCT / 2, 300)
    for x, y in flange_holes: s -= peg(x, y, SCREW / 2, -9, 1)
    return s - peg(0, 0, PROBE + 0.5, -9, 1)


def make_lid():
    z, g, t = TOP, GAP, 1.2
    x0, x1, y0, y1 = X0 + WALL + g, X1 - WALL - g, Y0 + WALL + g, Y1 - WALL - g
    inside = box(x0, x1, y0, y1, 0, z + 0.2)
    lid = plate(X0, X1, Y0, Y1, 2.5, z, z + LID)
    lip = box(x0, x1, y0, y1, z - LIP, z + 0.2) - box(x0 + t, x1 - t, y0 + t, y1 - t, 0, z)
    lip -= box(X0, x0 + 3, usb_y - USB[0] / 2 - 0.3, usb_y + USB[0] / 2 + 0.3, 0, z)
    for x, y in posts: lip -= peg(x, y, POST + 0.4, 0, z)
    lid += lip
    # Fingers that keep the SuperMini and the probe's collar down
    for x in (mcu_x + 1.3, mcu_x + MCU[0] - 1.3):
        for y in (mcu_y + 1.2, edge - 1.2): lid += peg(x, y, 1.0, FLOOR + MCU_LIFT + MCU[2] + 0.3, z + 0.2) & inside
    for x in (-10, 10): lid += peg(x, 1, 1.3, FLOOR + COLLAR[1] + 0.2, z + 0.2) & inside
    for x, y in posts: lid -= peg(x, y, SCREW / 2, z - 1, z + LID + 1)
    for s in slots(-8, 8, mcu_y + 3, edge - 4, z - 0.01, z + LID + 1): lid -= s
    return lid


def parts():
    """Stand-ins for what goes in it, to check that it fits"""
    z = FLOOR + MCU_LIFT
    mcu = box(mcu_x, mcu_x + MCU[0], mcu_y, edge, z, z + MCU[2])
    mcu += box(mcu_x - 1.3, mcu_x + 6, usb_y - 4.5, usb_y + 4.5, z + MCU[2], z + MCU[2] + 3.2)
    middle = z + MCU[2] + 1.6
    plug = box(X0 - 25, X0, usb_y - 6, usb_y + 6, middle - 3.2, middle + 3.2)
    w, t = SENSOR[1] / 2, SENSOR[2] / 2
    sensor = box(-w, w, -t, t, sen_end + 0.05, sen_top) + box(-0.8, 0.8, -t - 0.6, -t, sen_end + 1, sen_end + 2.5)
    way = Polyline((0, edge - 1.3, z + MCU[2] + 1), (0, edge + 1.5, z + MCU[2] + 1.2), (0, -1.5, z - 1), (0, 0, z - 8), (0, 0, sen_top - 1.5))
    wires = Compound(children=[Pos((i - 1.5) * 2.54, 0, 0) * p for i in range(4) for p in [sweep(Plane(way @ 0, z_dir=way % 0) * Circle(0.6), way, transition=Transition.ROUND)]])
    drivers = Compound(children=[peg(x, y, 5.5, FLOOR + 0.1, TOP + 20) for x, y in flange_holes])
    return {"SuperMini": mcu, "USB plug": plug, "SHT45": sensor, "wires": wires, "screwdriver": drivers}, way.length


if __name__ == "__main__":
    here = Path(__file__).parent
    made = {"base": make_base(), "probe": make_probe(), "saddle": make_saddle(), "lid": make_lid()}
    others, way = parts()
    for name, part in made.items():
        assert part.is_valid and len(part.solids()) == 1, f"{name}: {len(part.solids())} pieces"
        for what, other in {**others, **{k: v for k, v in made.items() if k != name}}.items():
            hit = part & other
            assert not hit or hit.volume < 0.01, f"{name} runs into the {what}: {hit.volume:.2f} mm3"
    assert way <= WIRE - 5, f"the wires need {way:.0f} mm between the pads"
    size = (made["base"] + made["lid"]).bounding_box().size
    print(f"Fits. Box {size.X:.0f} x {size.Y:.0f} x {size.Z:.0f} mm. In the duct: chip at {-sen_end - 1.7 - SADDLE:.0f} mm, tip at {-tip - SADDLE:.0f} of {DUCT:.0f}. Wires: {way:.0f} of {WIRE:.0f} mm")
    flat = {"base": made["base"], "probe": Rot(180, 0, 0) * made["probe"], "saddle": Rot(180, 0, 0) * made["saddle"], "lid": Rot(180, 0, 0) * made["lid"]}
    for name, part in flat.items():
        export_stl(Pos(0, 0, -part.bounding_box().min.Z) * part, str(here / f"duct-{name}.stl"))
    export_step(Compound(children=list(made.values())), str(here / "duct-mount.step"))

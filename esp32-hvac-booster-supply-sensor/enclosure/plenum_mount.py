#!/usr/bin/env python3
"""The supply-air sensor's mount for a plenum or a round metal duct. Needs `pip install build123d`. Running it writes
plenum-base.stl, plenum-lid.stl, saddle-*in.stl and plenum-mount.step.

The printed box screws to the outside of the plenum and holds the SuperMini. A piece of 1/2" EMT (steel conduit) goes
from it through one 3/4" hole, with the SHT45 inside its far end. No printed part is in the airstream.
On a round duct, the saddle of its size goes under the box, whose long side then runs along the duct.

All in mm. x runs from the USB end to the tube, y across, z up from the side that lies on the plenum. Every screw is
a #8 x 1/2" sheet-metal screw.
"""
from pathlib import Path
from build123d import *
from enclosure import MCU, USB, box, peg, slots

TUBE = (17.93, 15.80)          # 1/2" EMT, outside and inside
TUBE_LENGTH = 114.3            # 4 1/2": puts the sensor in the middle of a 6" duct
TUBE_FIT = 0.35                # on the diameter
WALL = 2.0
FLOOR = 2.6
LID = 2.0
INSIDE = (62.0, 26.0, 30.0)
FLANGE = 15.0                  # beyond the box at both ends
GAP = 0.2                      # between the lid's lip and the walls
LIP = 2.5
DUCTS = (6,)                   # inches
SADDLE = 1.2                   # the saddle's thinnest part
MCU_LIFT = 5.0                 # off the warm side
BOSS_H = 24.5                  # above the floor
WIRES = 13.0                   # opening for the wires above the tube
PILOT = 3.3                    # for a #8 screw in plastic
SCREW = 4.6                    # for a #8 screw to pass
GRIP = 9.0                     # plastic under the head of the screw that holds the tube: 1/2" then goes 2.6 mm into it

bore = TUBE[0] + TUBE_FIT
X1 = INSIDE[0] + 2 * WALL
Y = INSIDE[1] / 2
TOP = FLOOR + INSIDE[2]
tube_x = X1 - GRIP - bore / 2
tube_top = FLOOR + BOSS_H - 1 - (bore - WIRES) / 2             # where the tube stops
mcu_x, mcu_y = WALL + 0.2, -Y + 0.25
usb_y = mcu_y + MCU[1] / 2
posts = [(33.0, s * (Y - 4.0)) for s in (-1, 1)]
flange_holes = [(x, s * 10.0) for x in (-8.5, X1 + 8.5) for s in (-1, 1)]
POST = 4.4


def plate(size, x, r, z0, z1):
    return extrude(Pos(x, 0, z0) * RectangleRounded(*size, r), z1 - z0)


def make_base():
    b = plate((X1, 2 * (Y + WALL)), X1 / 2, 2.5, 0, TOP) - box(WALL, X1 - WALL, -Y, Y, FLOOR, TOP + 1)
    b += plate((X1 + 2 * FLANGE, 2 * (Y + WALL)), X1 / 2, 4, 0, FLOOR)
    for x, y in flange_holes: b -= peg(x, y, SCREW / 2, -1, FLOOR + 1)

    # The tube's socket. It joins the end wall, so its screw goes in from outside.
    b += peg(tube_x, 0, bore / 2 + 2.8, 0, FLOOR + BOSS_H)
    b += box(tube_x, X1 - 0.5, -7, 7, FLOOR - 0.2, FLOOR + BOSS_H)
    b -= peg(tube_x, 0, bore / 2, -1, tube_top)
    b -= Pos(tube_x, 0, tube_top + (bore - WIRES) / 4) * Cone(bore / 2, WIRES / 2, (bore - WIRES) / 2)
    b -= peg(tube_x, 0, WIRES / 2, tube_top, TOP)
    b -= Pos(X1 - GRIP / 2, 0, FLOOR + 10) * Rot(0, 90, 0) * Cylinder(SCREW / 2, GRIP + 2)

    for x, y in posts:
        b += peg(x, y, POST, FLOOR - 0.2, TOP) & box(0, X1, -Y - 0.5, Y + 0.5, 0, TOP)
        b -= peg(x, y, PILOT / 2, TOP - 14, TOP + 1)

    # The SuperMini: a foot under each corner, two stops behind it, and one beside it on the wires' side
    for x in (mcu_x, mcu_x + MCU[0] - 2):
        for y in (mcu_y, mcu_y + MCU[1] - 2):
            b += box(x, x + 2, y, y + 2, FLOOR - 0.2, FLOOR + MCU_LIFT)
    back, high = mcu_x + MCU[0] + 0.25, FLOOR + MCU_LIFT + 2
    for y in (mcu_y + 1, mcu_y + MCU[1] - 4): b += box(back, back + 2, y, y + 3, FLOOR - 0.2, high)
    side = mcu_y + MCU[1] + 0.25
    b += box(back - 2.2, back + 2, side, side + 2, FLOOR - 0.2, high)
    # Open to the top, so it prints without support. The lid fills it down to the plug.
    usb_z = FLOOR + MCU_LIFT + MCU[2] + 1.6
    b -= box(-1, WALL + 0.01, usb_y - USB[0] / 2, usb_y + USB[0] / 2, usb_z - USB[1] / 2, TOP + 1)
    for s in slots(6, 26, -Y - WALL - 1, Y + WALL + 1, 13, TOP - LIP - 3): b -= s
    return b


def make_lid():
    z, g, t = TOP, GAP, 1.2
    inside = box(WALL + g, X1 - WALL - g, -Y + g, Y - g, 0, z + 0.2)
    lid = plate((X1, 2 * (Y + WALL)), X1 / 2, 2.5, z, z + LID)
    lip = (inside & box(0, X1, -Y, Y, z - LIP, z + 0.2)) - box(WALL + g + t, X1 - WALL - g - t, -Y + g + t, Y - g - t, 0, z)
    for x, y in posts: lip -= peg(x, y, POST + 0.4, 0, z)
    lid += lip
    # The part above the plug
    plug_top = FLOOR + MCU_LIFT + MCU[2] + 1.6 + USB[1] / 2
    lid += box(0, WALL + g + t, usb_y - USB[0] / 2 + g, usb_y + USB[0] / 2 - g, plug_top, z + 0.2)
    # Fingers that keep the SuperMini down, 0.3 mm above its corners
    tip = FLOOR + MCU_LIFT + MCU[2] + 0.3
    for x in (mcu_x + 1.3, mcu_x + MCU[0] - 1.3):
        for y in (mcu_y + 1.2, mcu_y + MCU[1] - 1.2):
            lid += Pos(x, y, (tip + z + 0.2) / 2) * Cone(1.0, 2.6, z + 0.2 - tip) & inside
    for x, y in posts: lid -= peg(x, y, SCREW / 2, z - 1, z + LID + 1)
    for s in slots(7, 20, -7, 7, z - 0.01, z + LID + 1): lid -= s
    return lid


def make_saddle(inches):
    """Lies on its flat side here, under the box: the duct's top is SADDLE below it"""
    radius = inches * 25.4 / 2
    size = (X1 + 2 * FLANGE, 2 * (Y + WALL))
    s = plate(size, X1 / 2, 4, -8, 0) - Pos(X1 / 2, 0, -SADDLE - radius) * Rot(0, 90, 0) * Cylinder(radius, 200)
    for x, y in flange_holes: s -= peg(x, y, SCREW / 2, -9, 1)
    return s - peg(tube_x, 0, bore / 2, -9, 1)


def parts():
    """Stand-ins for what goes in it, to check that it fits"""
    z = FLOOR + MCU_LIFT
    mcu = box(mcu_x, mcu_x + MCU[0], mcu_y, mcu_y + MCU[1], z, z + MCU[2])
    mcu += box(mcu_x - 1.3, mcu_x + 6, usb_y - 4.5, usb_y + 4.5, z + MCU[2], z + MCU[2] + 3.2)
    plug = box(-25, 0, usb_y - 6, usb_y + 6, z + MCU[2] + 1.6 - 3.2, z + MCU[2] + 1.6 + 3.2)
    tube = peg(tube_x, 0, TUBE[0] / 2, tube_top - TUBE_LENGTH, tube_top) - peg(tube_x, 0, TUBE[1] / 2, -200, 200)
    far = tube_top - TUBE_LENGTH
    for deep in (8, 20):       # 1/4" holes, straight through both ways
        for turn in (0, 90): tube -= Pos(tube_x, 0, far + deep) * Rot(0, 0, turn) * Rot(0, 90, 0) * Cylinder(3.2, 40)
    # 1/4" hex drivers on the flange's screws
    drivers = Compound(children=[peg(x, y, 5.5, FLOOR + 0.1, TOP + 20) for x, y in flange_holes])
    return {"SuperMini": mcu, "USB plug": plug, "tube": tube, "screwdriver": drivers}


if __name__ == "__main__":
    here = Path(__file__).parent
    base, lid = make_base(), make_lid()
    for name, part in (("base", base), ("lid", lid)):
        assert part.is_valid and len(part.solids()) == 1, f"{name}: {len(part.solids())} pieces"
        for what, other in parts().items():
            hit = part & other
            assert not hit or hit.volume < 0.01, f"{name} runs into the {what}: {hit.volume:.2f} mm3"
    saddles = {d: make_saddle(d) for d in DUCTS}
    for d, saddle in saddles.items():
        assert saddle.is_valid and len(saddle.solids()) == 1, f"saddle for {d} inches: {len(saddle.solids())} pieces"
        deep = TUBE_LENGTH - tube_top - SADDLE
        print(f"{d} inch duct: saddle {SADDLE} to {-saddle.bounding_box().min.Z:.1f} mm thick, tube {deep:.0f} of {d * 25.4:.0f} mm across, sensor {deep - 15:.0f}")
        export_stl(Rot(180, 0, 0) * saddle, str(here / f"saddle-{d}in.stl"))
    hit = base & lid
    assert not hit or hit.volume < 0.01, f"the lid runs into the base: {hit.volume:.2f} mm3"
    size = (base + lid).bounding_box().size
    print(f"Fits. {size.X:.1f} x {size.Y:.1f} x {size.Z:.1f} mm, {TUBE_LENGTH - tube_top:.0f} mm of tube in the plenum")
    export_stl(base, str(here / "plenum-base.stl"))
    export_stl(Pos(0, 0, TOP + LID) * Rot(180, 0, 0) * lid, str(here / "plenum-lid.stl"))   # flat side down, as it prints
    export_step(Compound(children=[base, lid]), str(here / "plenum-mount.step"))

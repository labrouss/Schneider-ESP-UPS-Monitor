#!/usr/bin/env python3
"""
Parametric enclosure for the UPS monitor:
  ESPC3-12 (ESP32-C3) dev board  +  TTL<->RS-485 auto-direction module.

Outputs (Bambu Studio / any slicer):
  ups_monitor_base.stl   print open side up, no supports
  ups_monitor_lid.stl    print flat (outer face on the bed), no supports
  ups_monitor_plate.stl  both parts laid out on one plate

    pip install manifold3d trimesh numpy
    python3 enclosure.py

All dimensions in mm. Board sizes below are ESTIMATES from photos —
measure your boards with calipers and adjust the BOARD section.
"""
import os

import numpy as np
import trimesh
from manifold3d import CrossSection, JoinType, Manifold

# ----------------------------------------------------------------- BOARDS ---
ESP_W, ESP_L = 24.5, 47.0      # measured: ~24 x 40.7 PCB + ~6 mm antenna overhang + USB-C lip
ESP_UNDER = 6.0                # no header pins: solder joints + wire bend below PCB
ESP_TOP = 4.0                  # tallest part above PCB (module shield / USB-C)
ESP_PCB = 1.6
USB_W, USB_H = 14.0, 8.0       # cutout for USB-C plug overmold
USB_FROM_PCB_TOP = 1.6         # USB-C centre height above PCB top surface

RS_W, RS_L = 23.0, 53.0        # measured: ~23.2 x 53 (JST housing overhangs ~4 mm more)
RS_UNDER = 3.0                 # through-hole solder points below PCB
RS_PCB = 1.6
RS_TERM_TOP = 10.5             # screw terminal height above PCB
RS_WIRE_ENTRY = 4.0            # terminal wire-entry centre above PCB top
RS_JST_CLEAR = 15.0            # room past the module's TTL end for the JST plug + wire bend
RS_LED_FROM_JST_END = 19.0     # TXD/RXD LED pair centre, measured from the JST end
RS_LED_FROM_EDGE = 3.0         # ... from the long edge with the pin-header holes

# ------------------------------------------------------------------- CASE ---
CLR = 0.6          # clearance around boards
WALL = 2.4
FLOOR = 3.2        # thick enough for 10x2 mm magnet pockets
GAP = 5.0          # space between the boards (cable from ESP underside runs here)
INNER_H = 21.0     # interior height (floor top -> wall top)
LID_PLATE = 2.0
LID_LIP = 4.0      # lip that plugs into the base
LID_FIT = 0.25     # lip clearance per side (friction fit on Bambu printers)
CORNER_R = 3.0
LED_WINDOW_T = 0.6 # remaining lid thickness over LEDs (glows through in white/natural)
CABLE_SLOT_W = 8.0 # UPS cable slot in the terminal-end wall
MAGNET_D, MAGNET_H = 10.3, 2.2   # pockets for 10x2 mm neodymium discs (steel cabinet)
TAB_L, TAB_T, TAB_SLOT_W = 10.0, 3.0, 4.5   # mounting tabs (screw / zip tie)
SEG = 64

# ----------------------------------------------------------------- derived ---
IN_X = max(ESP_L, RS_L + RS_JST_CLEAR) + 2 * CLR
IN_Y = ESP_W + RS_W + GAP + 4 * CLR
OUT_X, OUT_Y = IN_X + 2 * WALL, IN_Y + 2 * WALL
OUT_Z = FLOOR + INNER_H

# board placement (interior coordinates, origin = inner corner at floor top)
ESP_Y0 = CLR                               # ESP along the y=0 side, USB-C at x=0 wall
RS_Y0 = ESP_W + 2 * CLR + GAP + CLR        # RS-485 along the far side, terminal at x=max wall
ESP_PCB_Z = ESP_UNDER                      # PCB bottom above floor
RS_PCB_Z = RS_UNDER

assert ESP_UNDER + ESP_PCB + ESP_TOP < INNER_H - 1, "INNER_H too small for ESP"
assert RS_UNDER + RS_PCB + RS_TERM_TOP < INNER_H - 1, "INNER_H too small for RS-485"


def rbox(x, y, z, r):
    """Rounded-corner box with corner at origin."""
    r = min(r, x / 2 - 0.01, y / 2 - 0.01)
    cs = CrossSection.square([x - 2 * r, y - 2 * r]).translate([r, r]).offset(r, JoinType.Round, circular_segments=SEG)
    return cs.extrude(z)


def box(x, y, z):
    return Manifold.cube([x, y, z])


def cyl(h, d, segs=SEG):
    return Manifold.cylinder(h, d / 2, d / 2, segs)


def inner(m):
    """Translate from interior coords to case coords."""
    return m.translate([WALL, WALL, FLOOR])


# ==================================================================== BASE ===
def make_base():
    shell = rbox(OUT_X, OUT_Y, OUT_Z, CORNER_R)
    cavity = rbox(IN_X, IN_Y, INNER_H + 1, max(CORNER_R - WALL, 0.5)).translate([WALL, WALL, FLOOR])
    base = shell - cavity

    # --- ESP cradle: two end blocks support the PCB's short edges; pins hang free
    blk = 6.0
    esp_end = CLR + ESP_L + CLR             # x of the ESP's antenna end (+clearance)
    for x0 in (0, esp_end - blk):
        b = box(blk, ESP_W + 2 * CLR, ESP_PCB_Z).translate([x0, 0, 0])
        base += inner(b)
    # end stop behind the antenna end so the board can't slide away from the USB wall
    base += inner(box(2.0, ESP_W * 0.6, ESP_PCB_Z + ESP_PCB + 2.5).translate([esp_end, ESP_W * 0.2, 0]))
    # side guides on the gap side (kept clear of header pins 4/5/3V3/GND, ~19-27 mm from USB end)
    for x0 in (blk + 2, esp_end - blk - 6):
        g = box(3, 1.2, ESP_PCB_Z + ESP_PCB + 2).translate([x0, ESP_Y0 + ESP_W + CLR, 0])
        base += inner(g)

    # --- RS-485 cradle: perimeter ledge it rests on
    led = box(RS_L + 2 * CLR, RS_W + 2 * CLR, RS_PCB_Z).translate([IN_X - RS_L - 2 * CLR, RS_Y0 - CLR, 0])
    hole = box(RS_L - 6, RS_W - 6, RS_PCB_Z + 1).translate([IN_X - RS_L - 2 * CLR + 3 + CLR, RS_Y0 + 3 - CLR, -0.5])
    base += inner(led - hole)
    # retaining fence on the open (inner) side
    fence = box(RS_L - 10, 1.2, RS_PCB_Z + RS_PCB + 2.5).translate([IN_X - RS_L - CLR + 5, RS_Y0 - CLR - 1.2, 0])
    base += inner(fence)

    # --- USB-C cutout in x=0 wall, centred on the ESP
    usb_zc = FLOOR + ESP_PCB_Z + ESP_PCB + USB_FROM_PCB_TOP
    usb_yc = WALL + ESP_Y0 + ESP_W / 2
    # profile drawn as (x = height, y = width), extruded along z, then rotated so
    # the extrusion runs along x through the wall (rotation maps x -> -z)
    usb = (CrossSection.square([USB_H - 3, USB_W - 3]).translate([1.5, 1.5])
           .offset(1.5, JoinType.Round, circular_segments=32).extrude(WALL + 2))
    usb = usb.rotate([0, 90, 0]).translate([-1, usb_yc - USB_W / 2, usb_zc + USB_H / 2])
    base -= usb

    # --- UPS cable slot from top in x=max wall, centred on the RS-485 terminal
    slot_yc = WALL + RS_Y0 + RS_W / 2
    slot_bottom = FLOOR + RS_PCB_Z + RS_PCB + RS_WIRE_ENTRY - CABLE_SLOT_W / 2
    slot = box(WALL + 2, CABLE_SLOT_W, OUT_Z).translate([OUT_X - WALL - 1, slot_yc - CABLE_SLOT_W / 2, slot_bottom + CABLE_SLOT_W / 2])
    slot += cyl(WALL + 2, CABLE_SLOT_W).rotate([0, 90, 0]).translate([OUT_X - WALL - 1, slot_yc, slot_bottom + CABLE_SLOT_W / 2])
    base -= slot

    # --- zip-tie slots through the floor next to the cable entry (strain relief)
    for dy in (-5.5, 5.5):
        zt = box(1.8, 3.2, FLOOR + 2).translate([OUT_X - WALL - 6, slot_yc + dy - 1.6, -1])
        base -= zt

    # --- vents low on the long walls
    for i in range(6):
        vx = WALL + 8 + i * (IN_X - 16) / 5 - 1
        for y0 in (-1, OUT_Y - WALL - 1):
            base -= box(2, WALL + 2, 8).translate([vx, y0, FLOOR + 3])

    # --- magnet pockets (open to the bottom face; glue magnets in)
    mx, my = 9.0, 9.0
    for x in (mx, OUT_X - mx):
        for y in (my, OUT_Y - my):
            base -= cyl(MAGNET_H + 0.01, MAGNET_D).translate([x, y, -0.01])

    # --- mounting tabs on both short ends (screw or zip tie)
    for side in (0, 1):
        tab = rbox(TAB_L + CORNER_R, OUT_Y * 0.6, TAB_T, 2.5)
        x0 = -TAB_L if side == 0 else OUT_X - CORNER_R
        tab = tab.translate([x0, OUT_Y * 0.2, 0])
        sx = -TAB_L / 2 if side == 0 else OUT_X + TAB_L / 2
        slot_t = (CrossSection.square([TAB_SLOT_W, OUT_Y * 0.3]).translate([-TAB_SLOT_W / 2, 0])
                  .extrude(TAB_T + 2).translate([sx, OUT_Y * 0.35, -1]))
        ends = cyl(TAB_T + 2, TAB_SLOT_W).translate([sx, OUT_Y * 0.35, -1]) + \
            cyl(TAB_T + 2, TAB_SLOT_W).translate([sx, OUT_Y * 0.65, -1])
        base += tab - slot_t - ends
        # keep USB / cable openings clear of the tab (tabs are below them)

    return base


# ===================================================================== LID ===
def make_lid():
    plate = rbox(OUT_X, OUT_Y, LID_PLATE, CORNER_R)
    lip_out = rbox(IN_X - 2 * LID_FIT, IN_Y - 2 * LID_FIT, LID_LIP, max(CORNER_R - WALL, 0.5)) \
        .translate([WALL + LID_FIT, WALL + LID_FIT, LID_PLATE])
    lip_in = rbox(IN_X - 2 * LID_FIT - 3.2, IN_Y - 2 * LID_FIT - 3.2, LID_LIP + 1, 0.5) \
        .translate([WALL + LID_FIT + 1.6, WALL + LID_FIT + 1.6, LID_PLATE])
    lid = plate + (lip_out - lip_in)

    # Lid is modelled printed outer-face-down; when flipped onto the base,
    # y is mirrored. Positions below are given in BASE coordinates and mirrored.
    def mirror_y(y):
        return OUT_Y - y

    # notch in the lip where the cable slot is (base x=max wall)
    slot_yc = mirror_y(WALL + RS_Y0 + RS_W / 2)
    lid -= box(6, CABLE_SLOT_W + 2, LID_LIP + 2).translate([OUT_X - WALL - 4, slot_yc - CABLE_SLOT_W / 2 - 1, LID_PLATE - 0.5])
    # tongue that closes the top of the cable slot down to the cable
    tongue_h = INNER_H - (RS_PCB_Z + RS_PCB + RS_WIRE_ENTRY + CABLE_SLOT_W / 2)
    tongue = box(WALL - 0.3, CABLE_SLOT_W - 0.4, LID_PLATE + max(tongue_h, 0)).translate(
        [OUT_X - WALL + 0.15, slot_yc - (CABLE_SLOT_W - 0.4) / 2, 0])
    lid += tongue
    # notch for USB-C side? (USB cutout is below wall top, no notch needed)

    # LED window over the RS-485 RXD/TXD LEDs: thin the lid from the inside
    led_x = WALL + IN_X - CLR - RS_L + RS_LED_FROM_JST_END
    # window spans from 5 mm before the LEDs up to (not into) the lid's locating lip
    led_y_base = WALL + RS_Y0 + RS_W - RS_LED_FROM_EDGE
    lip_inner = OUT_Y - WALL - LID_FIT - 1.6 - 0.3
    y_lo, y_hi = led_y_base - 5, min(led_y_base + 5, lip_inner)
    win = rbox(14, y_hi - y_lo, LID_PLATE, 1.2).translate([led_x - 7, mirror_y(y_hi), LED_WINDOW_T])
    lid -= win

    # vent slots over the ESP
    esp_y_mid = mirror_y(WALL + ESP_Y0 + ESP_W / 2)
    for i in range(7):
        vx = WALL + 10 + i * 5.0
        lid -= rbox(2.0, 16, LID_PLATE + 2, 0.9).translate([vx, esp_y_mid - 8, -1])

    return lid


# ================================================================== EXPORT ===
def to_trimesh(m):
    mesh = m.to_mesh()
    return trimesh.Trimesh(vertices=np.asarray(mesh.vert_properties)[:, :3], faces=np.asarray(mesh.tri_verts),
                           process=False)


def main(out_dir=None):
    out_dir = out_dir or os.path.dirname(os.path.abspath(__file__))
    base, lid = make_base(), make_lid()
    tb, tl = to_trimesh(base), to_trimesh(lid)
    for name, t in (("base", tb), ("lid", tl)):
        assert t.is_watertight, f"{name} not watertight"
        t.export(os.path.join(out_dir, f"ups_monitor_{name}.stl"))
    plate = trimesh.util.concatenate([tb, tl.copy().apply_translation([0, OUT_Y + 12, 0])])
    plate.export(os.path.join(out_dir, "ups_monitor_plate.stl"))
    print(f"outer: {OUT_X + 2 * TAB_L:.1f} x {OUT_Y:.1f} x {OUT_Z + LID_PLATE:.1f} mm (incl. tabs, closed)")
    print(f"body : {OUT_X:.1f} x {OUT_Y:.1f} mm, interior {IN_X:.1f} x {IN_Y:.1f} x {INNER_H:.1f}")
    print(f"base vol {tb.volume / 1000:.1f} cm3, lid vol {tl.volume / 1000:.1f} cm3")
    return tb, tl


if __name__ == "__main__":
    main()

# Khari case and desk stand

A 3D-printable case for the Guition JC8048W550C. The glass sits flush in a thin rim. The sides run straight back past the
board, then taper in to a smaller back, so the case looks slimmer than its 17.4 mm depth. A separate open-frame stand
holds it at 55° on the desk.

**[Download and print it on MakerWorld](https://makerworld.com/en/models/3815185-khari-jc8048w550c-5-esp32-s3-case-w-desk-stand)**: print-ready plates with settings for Bambu Lab printers.

| On the stand | Back | Side |
|---|---|---|
| ![On the stand](../docs/case/assembled.png) | ![Back](../docs/case/assembled-back.png) | ![Side](../docs/case/side.png) |

## Parts

| Part | What it is | Size | Print it |
|---|---|---|---|
| Front shell | The rim around the glass, the ledge the board rests on, and an opening for every port | 139 × 88 × 12 mm | Face down |
| Back | Tapered back with screw bosses, slanted vents, RST/BOOT pin holes and the खरी logo | 139 × 88 × 10 mm | Outer face down |
| Stand | Open-frame stand; the case sits in it and lifts out | 90 × 63 × 40 mm | On its side |

Get the print files from [MakerWorld](https://makerworld.com/en/models/3815185-khari-jc8048w550c-5-esp32-s3-case-w-desk-stand).

All three print without supports. PLA or PETG, 0.2 mm layers, 3 walls, 15% infill.

![Inside](../docs/case/exploded.png)

## Ports

Every connector on the board has a rounded opening, placed from Guition's drawing (as seen from the front):

| Edge | Opening |
|---|---|
| Left | USB-C (power and flashing), P1 (5 V in and UART, JST 1.25 4-pin) |
| Bottom | Battery power switch, P5 (SH 1.0) and P4 (I2C) together, P3 (UART1/USB), P2 (SPI), microSD card |
| Top | P7 battery (JST 1.25), P6 speaker (JST 1.25) |
| Back | Pin holes for **RST** and **BOOT**: press with a paperclip |

![Ports](../docs/case/ports.png)

The stand covers the bottom edge, so lift the case out to use the bottom connectors or the card slot.

## Fit

The outline, holes and connector positions come from Guition's drawing (134 × 80 mm board, M3 holes at 128 × 74 mm).
The drawing doesn't give the depth from the glass to the board, so the glass window (121.1 × 76.5 mm) and the ledge
depth (5.3 mm, `stack`) are taken from a case that's known to fit this board. If your glass sits proud of the rim or
below it, change `stack` and export again. If the board rattles, a strip of thin foam tape on the bosses takes up the gap.

## Assembly

You need 4 × M3×12 screws. Self-tapping screws go straight into the front's ledge. For machine screws, set `pilot_d` to
suit your heat-set inserts (3.8–4.0 mm) and export again.

1. Lay the front face down and drop the board in, glass first, with the USB-C port on the left.
2. Put the back on. Its lip drops inside the front's walls and its bosses land on the board's corner ears.
3. Screw through the back, the ears and into the ledge. Stop when snug; the holes don't go through to the front.
4. Set it in the stand. The USB-C cable comes out the left side.

## Changing the design

`khari_case.scad` is parametric. Open it in OpenSCAD to change the tilt (`tilt`), the taper (`taper`), the fit (`clr`),
the openings (`port_cuts`) or the logo, then export each part:

```
openscad --export-format binstl -D 'part="front"' -o stl/khari-front.stl khari_case.scad
openscad --export-format binstl -D 'part="back"'  -o stl/khari-back.stl  khari_case.scad
openscad --export-format binstl -D 'part="stand"' -o stl/khari-stand.stl khari_case.scad
```

`part="all"` shows it on the stand, `part="exploded"` the front and back apart, `part="profile"` the stand's side
profile with the case outlined, and `part="section"` a cut through the USB-C opening.

To rebuild the 3MF after exporting the STLs, run `python3 tools/make_3mf.py` from the repo root.

The board's dimension drawing is in Guition's data pack (mirrored in
[wegi1/ESP32S3-JC8048W550C-I](https://github.com/wegi1/ESP32S3-JC8048W550C-I/tree/main/3-Structure_Diagram)).

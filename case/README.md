# Khari case and desk stand

A 3D-printable case for the Guition JC8048W550C, with a separate stand that holds it at 55° on the desk.

| On the stand | Back | Inside |
|---|---|---|
| ![On the stand](../docs/case/assembled.png) | ![Back](../docs/case/assembled-back.png) | ![Exploded](../docs/case/exploded.png) |

## Parts

| File | What it is | Print it |
|---|---|---|
| `stl/khari-front.stl` | Bezel tray: holds the screen, with an opening for every port (below) | Face down |
| `stl/khari-back.stl` | Back plate with screw bosses, vents, RST/BOOT pin holes and the खरी logo | Outer face down |
| `stl/khari-stand.stl` | Desk stand; the case sits in it and lifts out | On its side, as exported |

All three print without supports. PLA or PETG, 0.2 mm layers, 3 walls, 15% infill.
On a Bambu P1S, open the STLs in Bambu Studio and they're already in the right orientation.

## Ports

Every connector on the board has an opening, placed from Guition's drawing (as seen from the front):

| Edge | Opening |
|---|---|
| Left | USB-C (power and flashing), P1 (5 V in and UART, JST 1.25 4-pin) |
| Bottom | Battery power switch, P5 (SH 1.0) and P4 (I2C) together, P3 (UART1/USB), P2 (SPI), microSD card |
| Top | P7 battery (JST 1.25), P6 speaker (JST 1.25) |
| Back | Pin holes for **RST** and **BOOT**: press with a paperclip |

![Ports](../docs/case/ports.png)

The stand covers the bottom edge, so lift the case out to use the bottom connectors or the card slot.

## Before you print: check one number

The case is built from Guition's drawing (134 × 80 mm board, M3 holes at 128 × 74 mm,
active area 108 × 64.8 mm). The drawing doesn't give the depth from the glass front to
the board's front face. It's set to **5.5 mm** (`stack` in `khari_case.scad`).

Measure yours with calipers: from the front of the glass to the front of the board at
one of the corner ears. If it's different, change `stack` and export again (below). If the
bezel ends up a little loose, a strip of thin foam tape on the bosses takes up the gap.

## Assembly

You need 4 × M3×12 screws: self-tapping, or machine screws into M3 heat-set inserts in the front's posts.

1. Put the board in the front part face down, with the USB-C port toward the notch on the left.
2. Lay the back on top. Its lip drops inside the front's walls.
3. Screw through the back's corner holes, the board's ears, and into the posts. Stop when snug.
4. Stand it in the stand. The USB-C cable comes out the left side; the microSD slot is on the bottom.

## Changing the design

`khari_case.scad` is parametric. Open it in OpenSCAD to change the tilt (`tilt`), the
screen opening, the fit (`clr`) or the logo, then export each part:

```
openscad -D 'part="front"' -o stl/khari-front.stl khari_case.scad
openscad -D 'part="back"'  -o stl/khari-back.stl  khari_case.scad
openscad -D 'part="stand"' -o stl/khari-stand.stl khari_case.scad
```

`part="all"` shows it assembled on the stand, `part="exploded"` shows the front and back apart,
and `part="section"` cuts through the USB-C opening.

The board's dimension drawing is in Guition's data pack (mirrored in
[wegi1/ESP32S3-JC8048W550C-I](https://github.com/wegi1/ESP32S3-JC8048W550C-I/tree/main/3-Structure_Diagram)).

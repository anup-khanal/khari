// Khari (खरी): case and desk stand for the Guition JC8048W550C (5" ESP32-S3 display).
//
// Three parts, each prints without supports:
//   front  - bezel tray. Print face down.
//   back   - flat back with screw bosses. Print outer face down.
//   stand  - angled desk cradle; the case sits in it. Print on its side.
// Assembly: drop the board into the front face down, lay the back on top, and fix
// it with 4 × M3×12 screws (self-tapping, or machine screws into M3 heat-set inserts) through the board's own corner holes into the front's posts.
//
// Dimensions come from Guition's drawing (134 × 80 mm board, M3 holes at 128 × 74 mm,
// active area 108 × 64.8 mm). The one number the drawing doesn't give is the depth
// from the glass front to the board's front face (`stack`): measure yours and set it.
//
// Coordinates: X to the right and Y up, as seen from the front, with the board's
// bottom-left corner at (0, 0). Z runs from the front face (z = 0) toward the back.
//
// Export one part:  openscad -D 'part="front"' -o front.stl khari_case.scad

part = "all";            // "front", "back", "stand", "all" (assembled), "exploded"

/* [Board] */
pcb_w = 134;             // outline including the corner ears
pcb_h = 80;
pcb_t = 1.6;
hole_inset = 3;          // hole centres 3 mm in from each edge (128 × 74 mm apart)
stack = 5.5;             // glass front to the board's front face: MEASURE THIS
back_parts = 6.5;        // tallest part on the back of the board (headers ~5.5 mm)

// Active area (108 × 64.8) centre, from the front view.
aa_w = 108;
aa_h = 64.8;
aa_cx = 67.9;
aa_cy = 42.4;
window_margin = 1.0;     // extra opening around the active area on every side

// USB-C on the left edge, on the back of the board; its face sits ~5 mm in from the ears.
usb_cy = 39.5;
usb_w = 12.8;            // opening for the plug's moulded grip
usb_h = 7.4;
usb_z_off = 1.65;        // its centre, behind the board's back face

// Openings for the connectors along the edges, from Guition's drawing (front view).
// [edge, from, to]: edge "bottom"/"top" give X ranges, "left" gives a Y range.
// Each is a notch from just behind the board to the rim; the back's lip closes the top.
port_cuts = [
  ["bottom", 12.0, 16.7],   // SW1, battery power switch
  ["bottom", 18.4, 41.3],   // P5 (SH 1.0, I2C) and P4 (I2C: GND 3V3 IO17 IO18)
  ["bottom", 43.8, 55.9],   // P3 (UART1 / USB: IO17 IO18 IO19 IO20)
  ["bottom", 58.7, 70.9],   // P2 (SPI: IO19 IO11 IO12 IO13)
  ["bottom", 74.0, 92.0],   // microSD slot (sticks out ~2 mm past the board)
  ["top",     7.5, 17.7],   // P7, battery (JST 1.25)
  ["top",    27.9, 39.3],   // P6, speaker (JST 1.25)
  ["left",   15.3, 28.1],   // P1, 5 V power and UART (JST 1.25, 4 pin)
];
port_z0 = 0.5;            // notches start this far in front of the board's back face

// RST and BOOT buttons, pressed through pin holes in the back.
buttons = [["RST", 126.0, 24.8], ["BOOT", 126.0, 18.3]];
button_hole_d = 2.8;

// The LCD's ribbon wraps around the bottom edge here.
fpc_x0 = 103;
fpc_x1 = 125;

/* [Case] */
clr = 0.35;              // gap between the board and the case, each side
wall = 2.4;
face = 1.6;              // bezel thickness in front of the glass
back_t = 2.4;
corner_r = 5;
edge_ch = 1.2;           // chamfer on the outer front and back edges
lip_h = 1.6;             // locating lip on the back that slips inside the front
lip_t = 1.2;
lip_gap = 0.25;
post_r = 2.8;
pilot_d = 2.5;           // for M3 self-tapping into PLA/PETG
screw_d = 3.4;
head_d = 6.4;
head_depth = 2.0;
logo_y = 58;             // logo centre on the back (board coordinates)

/* [Stand] */
tilt = 55;               // screen angle from the desk, in degrees
stand_w = 100;
stand_base = 4;          // material under the case
stand_rest = 46;         // how far up the case's back the rest reaches
stand_lip = 7;           // how far the front lip rises over the bezel
stand_depth = 48;        // footprint behind the case's back edge

$fn = 64;

// Derived
in_w = pcb_w + 2 * clr;
in_h = pcb_h + 2 * clr;
out_w = in_w + 2 * wall;
out_h = in_h + 2 * wall;
pcb_front = face + stack;                 // z of the board's front face
pcb_back = pcb_front + pcb_t;
tray_d = pcb_back + back_parts;           // front part depth (interior is open at the back)
case_t = tray_d + back_t;                 // overall thickness
holes = [[hole_inset, hole_inset], [pcb_w - hole_inset, hole_inset],
         [hole_inset, pcb_h - hole_inset], [pcb_w - hole_inset, pcb_h - hole_inset]];

// ---------------------------------------------------------------------------
module rrect(w, h, r) {  // rounded rectangle, bottom-left at the origin
  translate([r, r]) offset(r = r) square([w - 2 * r, h - 2 * r]);
}

// Outer body of the case between z0 and z1, centred on the board, with chamfered ends.
module body(z0, z1, ch0 = 0, ch1 = 0) {
  translate([-clr - wall, -clr - wall, 0])
    hull() {
      translate([0, 0, z0 + ch0]) linear_extrude(z1 - z0 - ch0 - ch1) rrect(out_w, out_h, corner_r);
      if (ch0 > 0) translate([ch0, ch0, z0]) linear_extrude(0.01) rrect(out_w - 2 * ch0, out_h - 2 * ch0, corner_r - ch0);
      if (ch1 > 0) translate([ch1, ch1, z1 - 0.01]) linear_extrude(0.01) rrect(out_w - 2 * ch1, out_h - 2 * ch1, corner_r - ch1);
    }
}

module pocket(z0, z1) {
  translate([-clr, -clr, z0]) linear_extrude(z1 - z0) rrect(in_w, in_h, 1);
}

// ---------------------------------------------------------------------------
module front() {
  difference() {
    union() {
      difference() {
        body(0, tray_d, edge_ch, 0);
        pocket(face, tray_d + 1);
      }
      // Posts that hold the board's corner ears.
      for (h = holes) translate([h[0], h[1], face - 0.01]) cylinder(r = post_r, h = stack + 0.01);
    }
    // Screen window, bevelled toward the front.
    wx = aa_w + 2 * window_margin;
    wy = aa_h + 2 * window_margin;
    hull() {
      translate([aa_cx - wx / 2, aa_cy - wy / 2, face - 0.01]) linear_extrude(0.02) rrect(wx, wy, 1.5);
      translate([aa_cx - wx / 2 - face, aa_cy - wy / 2 - face, -0.01]) linear_extrude(0.02) rrect(wx + 2 * face, wy + 2 * face, 1.5 + face);
    }
    translate([0, 0, -1]) linear_extrude(face + 2)
      translate([aa_cx - wx / 2, aa_cy - wy / 2]) rrect(wx, wy, 1.5);
    // Pilot holes for the screws.
    for (h = holes) translate([h[0], h[1], face + 0.8]) cylinder(d = pilot_d, h = stack + 1);
    // USB-C: a notch in the left wall for the plug's grip, open at the rim (the back
    // closes it), so there's no thin bridge over it.
    usb_z = pcb_back + usb_z_off;
    translate([-clr - wall - 1, usb_cy, usb_z]) rotate([0, 90, 0])
      linear_extrude(wall + clr + 4) offset(r = 2) square([usb_h - 4, usb_w - 4], center = true);
    translate([-clr - wall - 1, usb_cy - usb_w / 2, usb_z]) cube([wall + clr + 4, usb_w, tray_d]);
    // Connector openings along the edges.
    for (c = port_cuts) {
      z0 = pcb_back - port_z0;
      if (c[0] == "bottom") translate([c[1], -clr - wall - 1, z0]) cube([c[2] - c[1], wall + 1.5, tray_d]);
      if (c[0] == "top") translate([c[1], pcb_h + clr - 0.5, z0]) cube([c[2] - c[1], wall + 1.5, tray_d]);
      if (c[0] == "left") translate([-clr - wall - 1, c[1], z0]) cube([wall + 1.5, c[2] - c[1], tray_d]);
    }
    // Room for the LCD ribbon where it wraps around the bottom edge.
    translate([fpc_x0, -clr - 1.2, pcb_front - 1]) cube([fpc_x1 - fpc_x0, 1.3, pcb_t + 3]);
  }
}

// ---------------------------------------------------------------------------
module back() {
  difference() {
    union() {
      body(tray_d, case_t, 0, edge_ch);
      // Lip that slips inside the front's walls.
      translate([0, 0, tray_d - lip_h])
        difference() {
          translate([-clr + lip_gap, -clr + lip_gap, 0]) linear_extrude(lip_h + 0.01) rrect(in_w - 2 * lip_gap, in_h - 2 * lip_gap, 1);
          translate([-clr + lip_gap + lip_t, -clr + lip_gap + lip_t, -1]) linear_extrude(lip_h + 2) rrect(in_w - 2 * (lip_gap + lip_t), in_h - 2 * (lip_gap + lip_t), 0.5);
        }
      // Bosses that press the board's ears against the posts.
      for (h = holes) translate([h[0], h[1], pcb_back]) cylinder(r = 3, h = back_parts + 0.01);
    }
    // Screw holes, counterbored from the outside.
    for (h = holes) {
      translate([h[0], h[1], pcb_back - 1]) cylinder(d = screw_d, h = case_t);
      translate([h[0], h[1], case_t - head_depth]) cylinder(d = head_d, h = head_depth + 1);
    }
    // Keep the lip clear of the USB-C plug and the microSD opening.
    translate([-clr - wall - 1, usb_cy - usb_w / 2 - 1, tray_d - lip_h - 1]) cube([wall + clr + 3, usb_w + 2, lip_h + 1]);
    // Pin holes for the RST and BOOT buttons, labelled.
    for (b = buttons) {
      translate([b[1], b[2], tray_d - 1]) cylinder(d = button_hole_d, h = back_t + 2);
      translate([b[1] - 3.2, b[2], case_t - 0.5]) linear_extrude(1) mirror([1, 0])
        text(b[0], size = 2.6, font = "Helvetica Neue:style=Bold", halign = "left", valign = "center");
    }
    // Vents along the top.
    for (i = [0:8]) translate([pcb_w / 2 - 36 + i * 9, pcb_h - 7.5, tray_d - 1])
      linear_extrude(back_t + 2) offset(r = 1.2) square([3.6 - 2.4, 9 - 2.4], center = true);
    // Logo, debossed into the outer face, above where the stand's rest ends.
    translate([pcb_w / 2, logo_y, case_t - 0.6])
      linear_extrude(1) mirror([1, 0]) text("खरी", size = 13, font = "Kohinoor Devanagari:style=Semibold",
                                           halign = "center", valign = "center");
  }
}

// ---------------------------------------------------------------------------
// The stand's side profile, in the stand's own frame: x runs back from the case's
// back-bottom edge, y up from the desk.
function u() = [cos(tilt), sin(tilt)];          // up along the case's back
function f() = [-sin(tilt), cos(tilt)];         // across the case's bottom, toward the front

module case_profile(grow = 0) {
  p0 = [0, stand_base];
  p1 = p0 + case_t * f();
  p2 = p1 + out_h * u();
  p3 = p0 + out_h * u();
  offset(delta = grow) polygon([p0, p1, p2, p3]);
}

module stand_profile() {
  p0 = [0, stand_base];
  p1 = p0 + case_t * f();
  lip_out = p1 + 3 * f();
  rest = p0 + stand_rest * u();
  rest_out = rest - 5 * f();
  difference() {
    offset(r = 1.5) offset(delta = -1.5) polygon([
      [lip_out[0], 0],
      lip_out,
      lip_out + stand_lip * u(),
      p1 + stand_lip * u(),
      p1, p0, rest,
      rest_out,
      [stand_depth, 0]]);
    case_profile(0.3);
  }
}

module stand() {
  rotate([90, 0, 0]) translate([0, 0, -stand_w / 2]) linear_extrude(stand_w) stand_profile();
}

// ---------------------------------------------------------------------------
// The modules above are built with z as depth from the front face, which is a mirror
// image when seen from the front. true_frame() turns that into the real part: front
// face at z = case_t facing +Z, X to the right and Y up as you look at the screen.
module true_frame() { translate([0, 0, case_t]) mirror([0, 0, 1]) children(); }

// Puts the real case on the stand: back-bottom edge on the stand's seat, screen
// tilted `tilt` degrees from the desk, facing -X (the user sits at -X).
module on_stand() {
  multmatrix([[0, cos(tilt), -sin(tilt), 0],
              [-1, 0, 0, 0],
              [0, sin(tilt), cos(tilt), stand_base],
              [0, 0, 0, 1]])
    translate([-pcb_w / 2, clr + wall, 0]) true_frame() children();
}

if (part == "front") mirror([1, 0, 0]) front();          // face down on the bed
else if (part == "back") true_frame() back();             // outer face down on the bed
else if (part == "stand") rotate([-90, 0, 0]) stand();    // side profile on the bed
else if (part == "section") {   // cut through the USB-C opening, seen from the side
  intersection() {
    union() { color("#2b2d33") true_frame() front(); color("#3a3d45") true_frame() back(); }
    translate([-20, usb_cy - 0.5, -5]) cube([60, 1, 40]);
  }
} else if (part == "port_slice") {   // slice through the walls at connector height
  intersection() {
    true_frame() front();
    translate([-20, -20, case_t - (pcb_back + 2) - 0.5]) cube([pcb_w + 40, pcb_h + 40, 1]);
  }
} else if (part == "front_view") {   // the real front part, assembled orientation
  color("#2b2d33") true_frame() front();
} else if (part == "exploded") {
  color("#2b2d33") true_frame() front();
  color("#3a3d45") translate([0, 0, -30]) true_frame() back();
} else {
  color("#2b2d33") on_stand() front();
  color("#3a3d45") on_stand() back();
  color("#1f6feb") on_stand() translate([aa_cx - aa_w / 2, aa_cy - aa_h / 2, face - 0.25]) cube([aa_w, aa_h, 0.2]);
  color("#5a5f6a") stand();
}

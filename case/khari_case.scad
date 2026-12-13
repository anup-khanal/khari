// Khari (खरी): case and desk stand for the Guition JC8048W550C (5" ESP32-S3, 800x480).
//
// The glass sits flush in a thin rim; the sides run straight back past the board,
// then taper in to a smaller back, so the case looks thinner than it is. The front
// shell holds the board against a ledge; the back pod screws through the board's
// own corner holes into that ledge (4 x M3x12). A separate open-frame stand holds
// it at `tilt` degrees.
//
// Coordinates: x right and y up as you look at the screen, in board coordinates
// (the board's bottom-left corner is 0,0). z points at you; the front face is z=0
// and depth d into the case is z = -d.
//
// Export:  openscad -D 'part="front"' -o stl/khari-front.stl khari_case.scad
// Parts:   front | back | stand | all | exploded | section | case

part = "all";

/* [Board, from Guition's drawing and a case known to fit] */
pcb_w = 134;             // including the corner ears
pcb_h = 80;
pcb_t = 1.6;
holes = [[3, 3], [131, 3], [3, 77], [131, 77]];   // M3, 3.2 mm
ear_r = 3;

// The glass (with the LCD behind it) passes through the window and sits flush;
// the board's front face rests on a ledge `stack` behind the front.
glass = [121.1, 76.5];
glass_c = [67, 40.25];
stack = 5.3;
back_room = 5.5;         // tallest parts on the back of the board (USB-C, JSTs)

// Openings, as you look at the screen. [edge, from, to, depth from, depth to]:
// "bottom"/"top" give an x range, "left" a y range; depths are from the front.
pb = stack + pcb_t;      // the board's back face
port_cuts = [
  ["left",    34.1, 47.5, stack - 0.5, stack + 6.5],  // USB-C (plug grip)
  ["left",    15.3, 28.1, pb - 0.3, pb + 4.6],        // P1: 5 V in and UART (JST 1.25)
  ["bottom",  12.0, 16.7, pb - 0.3, pb + 4.0],        // SW1: battery power switch
  ["bottom",  18.4, 41.3, pb - 0.3, pb + 4.6],        // P5 (SH 1.0) and P4 (I2C)
  ["bottom",  43.8, 55.9, pb - 0.3, pb + 4.6],        // P3: UART1 / USB
  ["bottom",  58.7, 70.9, pb - 0.3, pb + 4.6],        // P2: SPI
  ["bottom",  74.0, 92.0, pb - 0.2, pb + 3.6],        // microSD
  ["top",      7.5, 17.7, pb - 0.3, pb + 4.6],        // P7: battery
  ["top",     27.9, 39.3, pb - 0.3, pb + 4.6],        // P6: speaker
];
fpc = [102, 126];        // the LCD's ribbon wraps the bottom edge here

buttons = [["RST", 126.0, 24.8], ["BOOT", 126.0, 18.3]];
button_hole_d = 2.8;

/* [Case] */
clr = 0.3;               // around the board's ears
clr_bottom = 2.3;        // room for the microSD card, which sticks out ~2 mm
clr_top = 1.2;
wall = 2.4;
pocket_r = 5;
front_ch = 1.0;          // 45-degree chamfer on the front edge (prints face down cleanly)
split = pb + back_room;  // where the front shell meets the back pod
taper = 3.5;             // how far the back pod steps in, each side
pod = 5.0;               // depth of the back pod
back_ch = 1.0;           // 45-degree chamfer on the back edge
back_t = 2.0;
lip_h = 1.0;
lip_t = 1.2;
lip_gap = 0.25;
groove_d = 3.0;          // accent line around the side, this far back
groove_depth = 0.45;
groove_h = 0.65;         // each flank's height: steeper than 45 degrees
pilot_d = 2.5;           // M3 self-tapping; 3.8-4.0 for heat-set inserts
pilot_skin = 1.6;        // material left in front of the pilot hole
screw_len = 12;
screw_d = 3.4;
head_d = 6.4;
boss_r = ear_r;
logo_c = [67, 52];

/* [Stand] */
tilt = 55;               // screen angle from the desk
stand_w = 90;
stand_base = 4;          // material under the case
stand_lip = 7;           // how far the front lip rises up the glass
stand_lip_t = 3.4;
rest_at = 46;            // where the back rests, from the case's bottom edge
stand_band = 5;          // thickness of the open frame
stand_round = 1.4;

$fn = 64;

depth = split + pod;
x0 = -clr - wall;  x1 = pcb_w + clr + wall;
y0 = -clr_bottom - wall;  y1 = pcb_h + clr_top + wall;
outer_r = pocket_r + wall;

// ---------- helpers ----------

module rrect(a, b, r) {   // rounded rectangle from corner a to corner b
  translate([a[0] + r, a[1] + r]) offset(r = r) square([b[0] - a[0] - 2 * r, b[1] - a[1] - 2 * r]);
}
module outline() rrect([x0, y0], [x1, y1], outer_r);
module pocket_outline() rrect([-clr, -clr_bottom], [pcb_w + clr, pcb_h + clr_top], pocket_r);
module slab(d0, d1) translate([x0 - 5, y0 - 5, -d1]) cube([x1 - x0 + 10, y1 - y0 + 10, d1 - d0]);

// How far the outline steps in at depth d: a chamfer at the front, straight
// sides to the split, a taper to the back and a small chamfer there.
function inset(d) =
  d < front_ch ? front_ch - d :
  d <= split ? 0 :
  taper * (d - split) / pod +
    (d > depth - back_ch ? d - depth + back_ch : 0);

samples = concat([0, front_ch], [split],
                 [depth - back_ch, depth]);

module body(grow = 0) {   // the whole outer shape, grown or shrunk
  hull() for (d = samples)
    translate([0, 0, -d - 0.005]) linear_extrude(0.01) offset(delta = grow - inset(d)) outline();
}

// The outline between two depths, grown by g0 at the first and g1 at the second.
module ring_slice(d0, g0, d1, g1) hull() {
  translate([0, 0, -d0 - 0.005]) linear_extrude(0.01) offset(delta = g0) outline();
  translate([0, 0, -d1 - 0.005]) linear_extrude(0.01) offset(delta = g1) outline();
}

// A rounded slot through a wall, in the plane of that wall.
module slot(edge, a, b, d0, d1) {
  r = min(1.5, (d1 - d0) / 2, (b - a) / 2);
  hull() for (u = [a + r, b - r], d = [d0 + r, d1 - r]) {
    if (edge == "bottom") translate([u, -clr_bottom + 1, -d]) rotate([90, 0, 0]) cylinder(r = r, h = wall + 3);
    if (edge == "top") translate([u, pcb_h + clr_top - 1, -d]) rotate([-90, 0, 0]) cylinder(r = r, h = wall + 3);
    if (edge == "left") translate([-clr + 1, u, -d]) rotate([0, -90, 0]) cylinder(r = r, h = wall + 3);
  }
}

// ---------- front shell ----------

module front() {
  difference() {
    intersection() { body(); slab(0, split); }
    // Window for the glass, with a small chamfer at the face.
    hull() {
      translate([glass_c[0], glass_c[1], -stack - 0.01]) linear_extrude(stack - 0.4)
        square(glass, center = true);
      translate([glass_c[0], glass_c[1], -0.41]) linear_extrude(0.42)
        offset(delta = 0.5) square(glass, center = true);
    }
    // The board's pocket behind the ledge.
    translate([0, 0, -split - 1]) linear_extrude(split + 1 - stack) pocket_outline();
    // Relief for the LCD ribbon where it wraps the board's bottom edge.
    translate([fpc[0], -clr_bottom, -stack - 0.01]) cube([fpc[1] - fpc[0], glass_c[1] - glass[1] / 2 + clr_bottom, 0.8]);
    // Pilot holes in the ledge for the screws, blind so nothing shows in front.
    for (h = holes) translate([h[0], h[1], -stack - 0.01]) cylinder(d = pilot_d, h = stack - pilot_skin);
    for (c = port_cuts) slot(c[0], c[1], c[2], c[3], c[4]);
    // Accent groove around the side: a V with steep flanks, so it needs no support.
    difference() {
      intersection() { body(1); slab(groove_d, groove_d + 2 * groove_h); }
      ring_slice(groove_d, 0, groove_d + groove_h, -groove_depth);
      ring_slice(groove_d + groove_h, -groove_depth, groove_d + 2 * groove_h, 0);
    }
  }
}

// ---------- back pod ----------

module vents() {
  w = 2.4; h = 11; lean = 4; pitch = 6.2; n = 11;
  start = logo_c[0] - (n - 1) * pitch / 2;
  for (i = [0:n - 1]) translate([start + i * pitch - (w + lean) / 2, 63])
    polygon([[0, 0], [w, 0], [w + lean, h], [lean, h]]);
}

module back() {
  seat = pilot_skin + screw_len;      // depth of the screw-head seat
  difference() {
    union() {
      difference() {
        intersection() { body(); slab(split, depth); }
        // Hollow, leaving the wall thick enough that the lip stands on it when printed.
        intersection() { body(-wall - lip_gap - lip_t); slab(split - 1, depth - back_t); }
      }
      // Lip that drops inside the front shell.
      translate([0, 0, -split]) linear_extrude(lip_h)
        difference() {
          offset(delta = -lip_gap) pocket_outline();
          offset(delta = -lip_gap - lip_t) pocket_outline();
        }
      // Bosses that press the board's ears onto the ledge.
      for (h = holes) translate([h[0], h[1], -(depth - back_t + 0.5)])
        cylinder(r = boss_r, h = depth - back_t + 0.5 - pb - 0.1);
    }
    for (h = holes) {
      translate([h[0], h[1], -depth - 1]) cylinder(d = screw_d, h = depth);
      translate([h[0], h[1], -depth - 1]) cylinder(d = head_d, h = depth + 1 - seat);
    }
    // Pin holes for RST and BOOT, labelled.
    for (b = buttons) {
      translate([b[1], b[2], -depth - 1]) cylinder(d = button_hole_d, h = back_t + 2);
      translate([b[1] - 3.2, b[2], -depth - 0.01]) linear_extrude(0.6) mirror([1, 0])
        text(b[0], size = 2.6, font = "Helvetica Neue:style=Bold", halign = "left", valign = "center");
    }
    translate([0, 0, -depth - 1]) linear_extrude(back_t + 2) vents();
    // The logo, mirrored so it reads from behind.
    translate([logo_c[0], logo_c[1], -depth - 0.01]) linear_extrude(0.7) mirror([1, 0])
      text("खरी", size = 12, font = "Kohinoor Devanagari:style=Semibold", halign = "center", valign = "center");
  }
}

// ---------- stand ----------

ct = cos(tilt); st = sin(tilt);
case_h = y1 - y0;

// The case's side profile: (height from its bottom edge, depth).
case_profile_pts = concat(
  [for (d = samples) [inset(d), d]],
  [for (i = [len(samples) - 1:-1:0]) [case_h - inset(samples[i]), samples[i]]]);
function place(p) = [p[0] * ct + p[1] * st, p[0] * st - p[1] * ct];
lowest = min([for (p = case_profile_pts) place(p)[1]]);
lift = stand_base - lowest;
function at(p) = place(p) + [0, lift];

module case_side(grow = 0)
  offset(r = grow) polygon([for (p = case_profile_pts) at(p)]);

lip_pt = at([stand_lip, 0]) + (stand_lip_t / 2 + 0.3) * [-st, ct];
tip_r = 4;
tip_pt = at([rest_at, depth]) + (tip_r + 0.3) * [st, -ct];
front_foot = [at([0, 0])[0] - stand_lip_t - 1.5, 3];
back_foot = [tip_pt[0] + 8, 3];

module stand_hull() hull() {
  translate(lip_pt) circle(d = stand_lip_t);
  translate(front_foot) circle(r = 3);
  translate(tip_pt) circle(r = tip_r);
  translate(back_foot) circle(r = 3);
}

module stand_profile() {
  difference() {
    stand_hull();
    case_side(0.3);
    // Open the frame up.
    difference() {
      offset(r = 5) offset(delta = -stand_band - 5) stand_hull();
      case_side(0.3 + stand_band);
    }
  }
}

// A rounded window through the back leg, so the stand reads as an open frame.
module back_window() {
  dir = (back_foot - tip_pt) / norm(back_foot - tip_pt);
  nrm = [dir[1], -dir[0]];
  len_ = norm(back_foot - tip_pt);
  r = 9; m = stand_w * 0.2;
  hull() for (t = [len_ * 0.22 + r, len_ * 0.78 - r], x = [m + r, stand_w - m - r]) {
    c = tip_pt + t * dir;
    translate([x, c[0], c[1]]) multmatrix([[1, 0, 0, 0], [0, nrm[0], dir[0], 0], [0, nrm[1], dir[1], 0], [0, 0, 0, 1]])
      rotate([-90, 0, 0]) cylinder(r = r, h = 30, center = true);
  }
}

module stand() {   // in the assembled frame: x across, y back, z up
  translate([pcb_w / 2 - stand_w / 2, 0, 0]) difference() {
    translate([stand_round, 0, 0]) rotate([90, 0, 90])
      minkowski() {
        linear_extrude(stand_w - 2 * stand_round) offset(delta = -stand_round) stand_profile();
        sphere(r = stand_round, $fn = 16);
      }
    back_window();
  }
}

// The case in the stand's frame: a rotation, not a mirror.
module on_stand() {
  multmatrix([[1, 0, 0, 0],
              [0, ct, -st, -y0 * ct],
              [0, st, ct, -y0 * st + lift],
              [0, 0, 0, 1]]) children();
}

module glass_mock() color("#0b0d12")
  translate([glass_c[0], glass_c[1], -stack]) linear_extrude(stack - 0.05) offset(delta = -0.1) square(glass, center = true);

// ---------- parts ----------

if (part == "front") rotate([180, 0, 0]) front();               // face down
else if (part == "back") translate([0, 0, depth]) back();        // outer face down
else if (part == "stand")                                        // on its side
  translate([0, 0, -(pcb_w / 2 - stand_w / 2)]) rotate([0, -90, 0]) stand();
else if (part == "profile") {   // stand side profile, with the case in outline
  color("#3a3d45") stand_profile();
  color("red") translate([0, 0, 1]) difference() { case_side(0.6); case_side(0); }
}
else if (part == "section") {   // cut through the USB-C opening, left end, seen from below
  color("#3a3d45") projection(cut = true) rotate([-90, 0, 0]) translate([0, -40.8, 0]) front();
  color("#8a8e98") projection(cut = true) rotate([-90, 0, 0]) translate([0, -40.8, 0]) back();
}
else if (part == "exploded") {
  color("#2b2d33") front();
  color("#3a3d45") translate([0, 0, -30]) back();
}
else if (part == "case") { color("#2b2d33") front(); color("#2b2d33") back(); glass_mock(); }
else {   // all: assembled on the stand
  on_stand() { color("#2b2d33") front(); color("#24262b") back(); glass_mock(); }
  color("#3a3d45") stand();
}

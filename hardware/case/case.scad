// espressolog case — DRAFT. Only the rail clip has been printed and fitted;
// the base and lid have not. Render one part at a time, e.g.
//   mkdir -p out && openscad -D 'part="base"' -o out/base.stl case.scad
// out/ is ignored by git; an STL exported anywhere else is not.
//
// The PCB (hardware/pcb) stands upright in a box that hangs from the back
// bar of the Ascaso Dream's top rail, BEHIND the machine, centred on the
// bar's centre stub (the stub points toward the machine, the box sits on
// the wall side, so the two never meet, and the stub between the two hooks
// stops the box sliding along the bar).
//
//   - connector edge UP: the devkit's antenna end is at that edge, so it
//     sits above the machine's top surface, clear of the metal body
//   - component side faces the WALL (+Y); the lid is on that side
//   - USB-C at the bottom, exits through a slot open to the lid edge
//   - harness cables leave through the slot in the top wall
//   - two snap hooks on the 5 mm bar carry the weight; two feet at the bottom
//     rest against the machine's back panel and stop the box swinging
//   - clear windows in the lid over the jumpers (JP1/JP2 drive legs, JP3
//     LED supply, JP4 selftest): glue a clear sheet into each recess
//
// Hardware rules from hardware/pcb/README.md:
//   - H2 (machine corner, top right seen from the component side) gets
//     NYLON hardware, no brass insert
//   - nothing conductive along the board's right edge
// This design's own choices:
//   - H2: a nylon M3 screw into a nylon nut in a hex pocket
//   - the lid screws sit in ears OUTSIDE the walls
//   - H1, H3, H4: M3 brass heat-set inserts (d 4.0) in the standoffs
//
// Coordinates: X along the bar, Y from the machine (-) to the wall (+),
// Z up. Box bottom at Z = 0, back plate's outer face at Y = 0.
//
// Print: base standing on its bottom wall (the feet and the plate's bottom
// edge sit on the bed); lid flat, outside face down. PETG.

part = "assembly";   // [assembly, base, lid, clip]

/* [Measured 2026-11-27] */
rail_d        = 5.0;   // rail rod diameter
bar_above_top = 25;    // machine top surface up to the back bar (taken as to its underside)
bar_to_wall   = 70;    // back bar to the wall

/* [Measured roughly 2026-12-01 — re-measure, the feet take up little] */
bar_to_machine_back = 25;  // horizontally, bar centre to the machine's back panel at the foot's height

/* [NOT measured — check before printing] */
stub_clear          = 60;  // hook spacing, centre to centre; the stub sits between them

/* [Anti-rattle] */
// Hooks clamp the bar: the bore is hook_clamp smaller than the rod (on the
// diameter). With a TPU sleeve or tape on the bar, set hook_liner to its
// wall thickness and the bore grows to match.

hook_clamp = 0.2;
hook_liner = 0;
snap_bite  = 0.7;     // the clip's opening is this much narrower than the (lined) rod
// Feet: an M4 button-head screw in a heat-set insert at the tip of a printed
// boss, rubber bumper on the head. Screw it out until the box hangs a few
// degrees off vertical and presses on the machine back: that preload is what
// stops the hooks rattling. At the defaults (boss 26.8 mm, M4 x 30) the screw
// shows 4 mm fully screwed in, so the feet reach only ~1 mm CLOSER than
// bar_to_machine_back; further out they have plenty of travel. If the back
// panel is nearer than measured, lower bar_to_machine_back and re-render.

bumper_t    = 2.5;    // rubber bumper (e.g. 3M SJ5302) or printed TPU cap
m4_head_h   = 2.2;    // ISO 7380 button head
adjust_mid  = 5;      // screw showing when the foot sits at bar_to_machine_back
m4_insert_d = 5.6;    // check your insert's datasheet
m4_insert_l = 5;

/* [Design] */
bar_below_box_top = 60;    // box top sits this far above the bar centre
wall   = 2.4;
plate  = 2.5;              // back plate (machine side)
lid_t  = 2.4;
board  = 100;
board_t = 1.6;
standoff_h  = 5;           // plate to the board's solder face
front_clear = 27;          // board component face to the lid: devkit on sockets, OUT plugs + bend
side_clear  = 1.5;
bottom_clear = 4;
top_clear   = 26;          // above the connector edge: IN plugs + cable bend

/* [Hidden] */
// Not for the customizer: everything below is derived, tied to the PCB (hole
// positions, which hole is H2, jumper windows) or fixed clip and ear geometry.
// Edit the file to change those.
$fn = 48;

inner_x = board + 2*side_clear;
inner_z = bottom_clear + board + top_clear;
inner_y = standoff_h + board_t + front_clear;
W = inner_x + 2*wall;
H = inner_z + 2*wall;
D = plate + inner_y;              // base is open at Y = D; the lid closes it

board_y = plate + standoff_h;     // solder face of the board

// KiCad board coords (x right, y down, seen from the component side) -> box.
// Seen from +Y looking toward the machine, the viewer's right is -X.
function bx2x(bx) = wall + side_clear + (board - bx);
function by2z(by) = wall + bottom_clear + (board - by);

holes = [[3.5, 3.5], [96.5, 3.5], [3.5, 96.5], [96.5, 96.5]];
H2    = [96.5, 3.5];

// jumper windows, board coords [x0, y0, x1, y1]; positions from gen_pcb.py,
// generous because the header orientation is not modelled here
windows = [[84, 4, 97, 15],    // JP1 (a1), JP2 (a2) — pos 1 drive legs
           [84, 84, 96, 94],   // JP3 LED supply
           [33, 88, 42, 97]];  // JP4 selftest

devkit_usb_bx = (6.0 + 31.4) / 2;   // between the J11 and J12 columns
devkit_end_by = 27;                 // module/antenna end, ~5 mm past pin 1

// rail geometry
rail_r  = rail_d/2 + hook_liner - hook_clamp/2;   // bore: grips the (lined) rod
ring_t  = 2.4;
bar_gap = 0.6;                       // clip flange face to the bar's surface
// The hooks are separate CLIPS, printed flat (a ring printed upright would
// start its machine-side lip in mid-air, and flex across its layers when it
// snaps on). Each clip screws to a pad on the back plate: two M3 screws from
// the machine side into heat-set inserts in the pad, away from the board.

pad_t       = 5;                     // pad on the plate's outer face
clip_flange = 3.5;
clip_dz     = 9;                     // screws this far above and below the bar
clip_h      = 2*(clip_dz + 4);
bar_y   = -(pad_t + clip_flange + bar_gap + rail_r);
bar_z   = H - bar_below_box_top;
snap    = rail_d + 2*hook_liner - snap_bite;   // opening narrower than the rod: snaps on
hook_len = 12;
hook_x  = [W/2 - stub_clear/2, W/2 + stub_clear/2];

top_z   = bar_z - rail_d/2 - bar_above_top;   // machine top surface
wall_y  = bar_y + rail_d/2 + bar_to_wall;
mback_y = bar_y - bar_to_machine_back;
foot_len = -mback_y;                          // plate face to the machine back
boss_len = foot_len - bumper_t - m4_head_h - adjust_mid;
// longest standard M4 that still bottoms out short of the plate at full retraction
function pick(l, c = [30, 25, 20, 16, 12, 10, 8]) = [for (x = c) if (x <= l) x][0];
m4_len   = pick(boss_len + adjust_mid - 1);

ear_w = 9; ear_h = 10;
ear_z = [18, H - 18];

assert(D + lid_t + 10 < wall_y, "box too deep for the gap to the wall");
assert(foot_len > 0, "machine back panel is behind the plate: re-measure");
assert(boss_len >= m4_insert_l + 3, "machine back too close for the adjustable foot: shorten adjust_mid or re-measure");
assert(m4_len != undef && m4_len - adjust_mid >= m4_insert_l, "no standard M4 length fits the foot boss");
assert(abs(hook_x[1] - hook_x[0]) > hook_len + 6, "hooks overlap the stub");

echo(str("box ", W, " x ", D + lid_t, " x ", H, " mm (X x Y x Z)"));
echo(str("box top ", H - top_z, " mm above the machine top; antenna end ~",
         by2z(devkit_end_by) - top_z, " mm above it"));
echo(str("box bottom ", top_z, " mm below the machine top; ",
         wall_y - (D + lid_t), " mm to the wall; foot ", foot_len, " mm"));
echo(str("feet: boss ", boss_len, " mm, M4 x ", m4_len, " button head + ",
         bumper_t, " mm bumper; hook bore ", 2*rail_r, " mm on a ", rail_d, " mm rod"));
echo(str("clips: 2 x M3 x 8 button head each, into M3 inserts (d 4.0) in the pads"));

module rbox(s, r = 2) {
    hull() for (x = [r, s[0]-r], z = [r, s[2]-r])
        translate([x, 0, z]) rotate([-90, 0, 0]) cylinder(r = r, h = s[1]);
}

// clip in box coordinates, at x along the bar
module clip(x) {
    R = rail_r + ring_t;
    fy = -pad_t - clip_flange;           // flange's machine-side face
    translate([x - hook_len/2, 0, 0]) difference() {
        union() {
            translate([0, fy, bar_z - clip_h/2]) cube([hook_len, clip_flange, clip_h]);
            translate([0, bar_y, bar_z]) rotate([0, 90, 0]) cylinder(r = R, h = hook_len);
            translate([0, bar_y, bar_z - R]) cube([hook_len, fy - bar_y + 0.01, 2*R]);
        }
        translate([-1, bar_y, bar_z]) rotate([0, 90, 0])
            cylinder(r = rail_r, h = hook_len + 2);
        // opening faces down and toward the machine: push the box onto the
        // bar from behind and slightly below
        translate([-1, bar_y, bar_z]) rotate([-45, 0, 0])
            translate([0, -snap/2, -20]) cube([hook_len + 2, snap, 20]);
        for (dz = [-clip_dz, clip_dz])
            translate([hook_len/2, fy - 1, bar_z + dz]) rotate([-90, 0, 0])
                cylinder(d = 3.4, h = clip_flange + 2);
    }
}

// pad on the plate for one clip; 45° underside so the base prints upright
module clip_pad(x) {
    w = hook_len + 2;
    difference() {
        hull() {
            translate([x - w/2, -pad_t, bar_z - clip_h/2]) cube([w, pad_t + 0.5, clip_h]);
            translate([x - w/2, -0.01, bar_z - clip_h/2 - pad_t]) cube([w, 0.51, 0.01]);
        }
        for (dz = [-clip_dz, clip_dz])
            translate([x, -pad_t - 0.1, bar_z + dz]) rotate([-90, 0, 0])
                cylinder(d = 4.0, h = 6.1);      // M3 heat-set insert
    }
}

module foot(x) {
    // boss from the plate toward the machine; sits on the bed when printing.
    // M4 heat-set insert at its tip, blind clearance hole behind it so the
    // screw can retract; the plate itself stays solid.
    fz = 6;
    difference() {
        translate([x - 7, -boss_len, 0]) cube([14, boss_len + 0.5, 12]);
        translate([x, -boss_len - 0.1, fz]) rotate([-90, 0, 0])
            cylinder(d = m4_insert_d, h = m4_insert_l + 0.1);
        translate([x, -boss_len, fz]) rotate([-90, 0, 0])
            cylinder(d = 4.4, h = boss_len - 0.8);
    }
}

module foot_screw(x) {   // preview only: screw at adjust_mid, bumper on the head
    translate([x, -boss_len, 6]) rotate([90, 0, 0]) {
        color("silver") cylinder(d = 4, h = adjust_mid);
        color("silver") translate([0, 0, adjust_mid]) cylinder(d = 7.6, h = m4_head_h);
        color("black")  translate([0, 0, adjust_mid + m4_head_h]) cylinder(d = 8, h = bumper_t);
    }
}

module ear(side, z) {
    x0 = side < 0 ? -ear_w : W;
    difference() {
        hull() {
            translate([x0, D - 10, z - ear_h/2]) cube([ear_w, 10, ear_h]);
            // 45° gusset under it, so it prints standing up without support
            translate([side < 0 ? -0.01 : W, D - 10, z - ear_h/2 - ear_w])
                cube([0.01, 10, 0.01]);
        }
        translate([x0 + ear_w/2, D + 0.1, z]) rotate([90, 0, 0])
            cylinder(d = 4.0, h = 6.5);          // M3 heat-set insert
    }
}

module standoff(h) {
    x = bx2x(h[0]); z = by2z(h[1]);
    is_h2 = h == H2;
    difference() {
        translate([x, 0, z]) rotate([-90, 0, 0]) cylinder(d = 8, h = board_y);
        if (is_h2) {
            translate([x, -0.1, z]) rotate([-90, 0, 0]) cylinder(d = 3.4, h = board_y + 1);
            translate([x, -0.1, z]) rotate([-90, 0, 0]) cylinder(d = 6.4, h = 3.2, $fn = 6);
        } else {
            translate([x, board_y + 0.1, z]) rotate([90, 0, 0]) cylinder(d = 4.0, h = 6);
        }
    }
}

module base() {
    difference() {
        union() {
            difference() {
                rbox([W, D, H]);
                translate([wall, plate, wall]) cube([inner_x, inner_y + 1, inner_z]);
            }
            for (x = hook_x) clip_pad(x);
            for (x = hook_x) foot(x);
            for (s = [-1, 1], z = ear_z) ear(s, z);
        }
        // H2's nut pocket goes through the plate from outside
        translate([bx2x(H2[0]), -0.1, by2z(H2[1])]) rotate([-90, 0, 0])
            cylinder(d = 6.4, h = 3.2, $fn = 6);
        // cable slot in the top wall, over the connector span
        translate([bx2x(97), plate + 1, H - wall - 1])
            cube([bx2x(5) - bx2x(97), inner_y - 5, wall + 2]);
        // USB-C slot in the bottom wall, open to the lid edge
        translate([bx2x(devkit_usb_bx) - 14, board_y + 3, -1])
            cube([28, D, wall + 2]);
    }
    for (h = holes) standoff(h);
}

module lid() {
    difference() {
        union() {
            translate([0, D, 0]) rbox([W, lid_t, H]);
            for (s = [-1, 1], z = ear_z)
                translate([s < 0 ? -ear_w : W, D, z - ear_h/2]) cube([ear_w, lid_t, ear_h]);
            // locating rims inside the side walls
            for (x = [wall + 0.3, W - wall - 0.3 - 1.2])
                translate([x, D - 3, wall + 10]) cube([1.2, 3, inner_z - 20]);
        }
        for (s = [-1, 1], z = ear_z)
            translate([(s < 0 ? -ear_w : W) + ear_w/2, D - 1, z]) rotate([-90, 0, 0])
                cylinder(d = 3.4, h = lid_t + 2);
        for (w = windows) {
            x0 = bx2x(w[2]); x1 = bx2x(w[0]);
            z0 = by2z(w[3]); z1 = by2z(w[1]);
            translate([x0, D - 1, z0]) cube([x1 - x0, lid_t + 2, z1 - z0]);
            // 1 mm recess on the inside for the clear insert
            translate([x0 - 2, D - 0.01, z0 - 2]) cube([x1 - x0 + 4, 1.01, z1 - z0 + 4]);
        }
    }
}

module context() {
    // the board and devkit, the rail, the machine and the wall — preview only
    color("green", 0.5) translate([bx2x(board), board_y, by2z(board)])
        cube([board, board_t, board]);
    color("black", 0.5)
        translate([bx2x(31.4 + 2), board_y + board_t, by2z(90)])
            cube([31.4 - 6 + 4, 10 + 3.2, 63]);
    color("silver") translate([-40, bar_y, bar_z]) rotate([0, 90, 0])
        cylinder(d = rail_d, h = W + 80);
    color("silver") translate([W/2, bar_y, bar_z]) rotate([90, 0, 0])
        cylinder(d = rail_d, h = 15);   // centre stub, toward the machine
    for (x = hook_x) foot_screw(x);
    color("white", 0.3) translate([-60, mback_y - 150, top_z - 300])
        cube([W + 120, 150, 300]);
    color("tan", 0.3) translate([-60, wall_y, top_z - 300]) cube([W + 120, 5, 450]);
}

// one clip, laid flat for printing (ring axis vertical); print two
module clip_print() {
    rotate([0, -90, 0]) translate([0, 0, 0]) clip(hook_len/2);
}

if (part == "base") base();
else if (part == "clip") translate([0, 0, 0]) clip_print();
else if (part == "lid") lid();
else { base(); lid(); for (x = hook_x) clip(x); %context(); }

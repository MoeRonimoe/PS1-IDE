// The table of the pinball template UHRWERK: geometry, playfield art and the walls as a mesh.
//   node tools/gen-assets/pinball-table.js <template-dir>          writes the files below
//   node tools/gen-assets/pinball-table.js <template-dir> --sim    also tries shots in a small
//                                                                   simulation and prints where they go
//            ... --angles   shots straight from the flippers at -40..40 degrees, where they end
//            ... --stuck    400 random balls: does one come to rest anywhere?
//            ... --sim-only only the tests, write nothing
//   node tools/gen-assets/pinball-table.js <out.png> --map         top view of the collision data
//                                                                   (PIN_SHOTS="L23,R-19" draws shots)
// writes
//   src/table.h         walls, posts, bumpers, triggers, lamps, the ramp path and a grid that lists
//                       the walls near every cell (for the collision test of src/main.c)
//   assets/tisch.png    the playfield, 256 x 512 pixels (2 units per pixel), 8 bpp
//   assets/waende.obj   walls, rails, posts, slingshots, lane guides and the apron (baked light)
//   assets/rampe.obj    the wire ramp from the right lane over the bumpers into the left inlane
//
// Units: the table is 512 wide (x, 0 = left) and 1024 long (z, 0 = bottom at the flippers, the top
// arch is at z ~ 1010). The ball has the radius 12. The meshes use the OBJ conventions (y up, 1 = 100
// units); the game draws the table with y = -height.
'use strict';
const fs = require('fs');
const path = require('path');
const { Canvas, region, mix, hash } = require('./pixel');

const W = 512;
const L = 1024;
const BALL_R = 12;
const LANE_X = 474; // inner wall of the shooter lane: the playfield is 0..474, the shooter lane 474..512
const MID = LANE_X / 2;

// kinds of collision (same order as the K_ enum in src/table.h)

const K = { WALL: 0, RUBBER: 1, METAL: 2, SLING: 3, GATE: 4, DROP: 5, STAND: 6, POST: 7, BUMPER: 8 };

// ------------------------------------------------------------------------------------------
// geometry
// ------------------------------------------------------------------------------------------

const segs = []; // {a, b, r, k, id, look}
const circs = []; // {x, z, r, k, id, look}
const look = []; // things only drawn: {type, ...}

/** polyline of walls; look: how it is drawn ('wood', 'rail', 'rubber', 'plastic', 'none') */
function wall(pts, k, r, lk, id = 0) {
  for (let i = 0; i + 1 < pts.length; i++) segs.push({ a: pts[i], b: pts[i + 1], r, k, id, look: lk });
}
function post(x, z, r, k = K.POST, lk = 'post', id = 0) {
  circs.push({ x, z, r, k, id, look: lk });
}

/** points on an ellipse arc, angles in degrees (0 = +x, 90 = +z) */
function arc(cx, cz, rx, rz, a0, a1, n) {
  const p = [];
  for (let i = 0; i <= n; i++) {
    const a = ((a0 + ((a1 - a0) * i) / n) * Math.PI) / 180;
    p.push([Math.round((cx + Math.cos(a) * rx) * 4) / 4, Math.round((cz + Math.sin(a) * rz) * 4) / 4]);
  }
  return p;
}
const mirror = (pts) => pts.map(([x, z]) => [LANE_X - x, z]);

// the cabinet: left side, the top arch, the right side (outside of the shooter lane)
const ARCH = { cx: W / 2, cz: 790, rx: W / 2, rz: 220 };
const archPts = arc(ARCH.cx, ARCH.cz, ARCH.rx, ARCH.rz, 180, 0, 28);
wall([[0, 0], ...archPts, [W, 0]], K.WALL, 0, 'wood');
// shooter lane wall and the one-way gate at its top (lets the ball out, never back in)
wall([[LANE_X, 0], [LANE_X, 720]], K.METAL, 3, 'rail');
segs.push({ a: [LANE_X, 720], b: [W, 762], r: 2, k: K.GATE, id: 0, look: 'gate' });

// deflector on the left side: a ball coming down the side wall is sent back to the middle; the
// standups ("Glocken") sit on its lower face
const DEFL = [[0, 700], [44, 640], [0, 584]];
wall([DEFL[0], DEFL[1]], K.RUBBER, 0, 'rubber');
wall([DEFL[1], DEFL[2]], K.WALL, 0, 'wood');
look.push({ type: 'block', pts: DEFL, h: 30, col: 'wood' });

// inlanes and outlanes: separator with a post on top, then the guide down to the flipper
const sepL = [[34, 380], [34, 236], [122, 166]];
wall(sepL, K.METAL, 4, 'rail');
wall(mirror(sepL), K.METAL, 4, 'rail');
post(34, 380, 6, K.RUBBER, 'post');
post(LANE_X - 34, 380, 6, K.RUBBER, 'post');

// slingshots: the long side kicks
const slingL = [[78, 345], [126, 222], [78, 250]];
function sling(p, id) {
  segs.push({ a: p[0], b: p[1], r: 5, k: K.SLING, id, look: 'rubber' });
  wall([p[1], p[2], p[0]], K.RUBBER, 5, 'rubber');
  look.push({ type: 'sling', pts: p, id });
}
sling(slingL, 0);
sling(mirror(slingL), 1);

// top lanes Z E I T: guides with round ends
const LANE_SEP = [120, 190, 260, 330, 400];
const LANE_Z0 = 850;
const LANE_Z1 = 905;
for (const x of LANE_SEP) {
  wall([[x, LANE_Z0], [x, LANE_Z1]], K.METAL, 4, 'guide');
}

// pop bumpers (gears)
const BUMPERS = [[182, 770], [300, 770], [241, 692]];
const BUMPER_R = 24;
BUMPERS.forEach(([x, z], i) => post(x, z, BUMPER_R, K.BUMPER, 'bumper', i));

// the ramp lane and the spinner lane on the right: parallel, leaning 15 degrees to the right, so a
// ball that comes back down slides along the right wall and leaves towards the left flipper
const LEAN = (15 * Math.PI) / 180;
const U = [Math.sin(LEAN), Math.cos(LEAN)]; // up the lanes
const N = [-Math.cos(LEAN), Math.sin(LEAN)]; // to the left, across the lanes
const at = (p, t, w = 0) => [Math.round((p[0] + U[0] * t + N[0] * w) * 4) / 4, Math.round((p[1] + U[1] * t + N[1] * w) * 4) / 4];
const SPIN_A = [432, 520]; // bottom of the right wall of the spinner lane
const SPIN_W = 52;
const RAMP_W = 48;
const spinR1 = at(SPIN_A, (LANE_X - SPIN_A[0]) / U[0]); // ends at the shooter lane wall
wall([SPIN_A, spinR1], K.METAL, 3, 'rail');
const SPIN_C = at(SPIN_A, 0, SPIN_W); // bottom of the left wall
const spinL1 = at(SPIN_C, (780 - SPIN_C[1]) / U[1]);
wall([SPIN_C, spinL1], K.METAL, 3, 'rail');
const RAMP_E = at(SPIN_C, 0, RAMP_W); // bottom of the left wall of the ramp lane
const rampF = at(RAMP_E, 110);
const rampG = at(SPIN_C, 150);
wall([RAMP_E, rampF, rampG], K.METAL, 3, 'rail'); // left wall and the cap (falls to the left: nothing rests on it)
const RAMP_T = 60; // the ramp contact lies this far up the lane
const SPIN_T = 100;
const SPIN_Z = Math.round(at(SPIN_A, SPIN_T, SPIN_W / 2)[1]);
const SPIN_X0 = Math.round(at(SPIN_A, SPIN_T, SPIN_W / 2)[0]);
const RAMP_IN = at(RAMP_E, RAMP_T, -RAMP_W / 2);

// the cuckoo clock: house with a gabled roof, the saucer in front of it
const HOUSE = [[76, 652], [152, 652], [152, 718], [114, 748], [76, 718]];
wall([...HOUSE, HOUSE[0]], K.WALL, 0, 'none');
const SAUCER = { x: 114, z: 622, r: 15 };

// drop targets: four in a row that rises to the right (nothing can rest on top)
const DROP = [];
{
  const a = [180, 548];
  const b = [292, 572];
  const n = 4;
  const gap = 4;
  const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
  const w = (len - gap * (n - 1)) / n;
  for (let i = 0; i < n; i++) {
    const t0 = (i * (w + gap)) / len;
    const t1 = (i * (w + gap) + w) / len;
    const p0 = [a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0];
    const p1 = [a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1];
    DROP.push({ p0, p1 });
    segs.push({ a: p0.map((v) => Math.round(v)), b: p1.map((v) => Math.round(v)), r: 4, k: K.DROP, id: i, look: 'none' });
  }
}

// standups ("Glocken") just in front of the lower face of the deflector
const STAND = [];
{
  const [a, b] = [DEFL[1], DEFL[2]];
  const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
  const d = [(b[0] - a[0]) / len, (b[1] - a[1]) / len];
  const nrm = [-d[1], d[0]]; // points away from the block (down-right)
  for (const [t0, t1] of [[0.08, 0.46], [0.54, 0.92]]) {
    const p = (t) => [Math.round((a[0] + d[0] * len * t + nrm[0] * 3) * 4) / 4, Math.round((a[1] + d[1] * len * t + nrm[1] * 3) * 4) / 4];
    STAND.push([p(t0), p(t1)]);
  }
}
STAND.forEach(([p0, p1], i) => segs.push({ a: p0, b: p1, r: 3, k: K.STAND, id: i, look: 'none' }));

// flippers
const FLIP = {
  len: 88, r1: 12, r2: 7,
  left: { x: 135, z: 150, rest: 122, up: 54 }, // compass angles in degrees: 0 = +z, 90 = +x
};
FLIP.right = { x: LANE_X - FLIP.left.x, z: FLIP.left.z, rest: 360 - FLIP.left.rest, up: 360 - FLIP.left.up };

// plunger: the ball waits at (493, PLUNGE_Z)
const PLUNGE_X = (LANE_X + W) / 2;
const PLUNGE_Z = 84;
const DRAIN_Z = 70;

// triggers: lines the ball centre crosses (id order = T_ enum in src/main.c)
const TRIG = [];
function trig(name, a, b) { TRIG.push({ name, a, b }); }
for (let i = 0; i < 4; i++) trig('LANE' + i, [LANE_SEP[i] + 4, 878], [LANE_SEP[i + 1] - 4, 878]);
trig('INLANE_L', [34, 300], [78, 300]);
trig('OUTLANE_L', [0, 300], [34, 300]);
trig('INLANE_R', [LANE_X - 78, 300], [LANE_X - 34, 300]);
trig('OUTLANE_R', [LANE_X - 34, 300], [LANE_X, 300]);
trig('RAMP', at(RAMP_E, RAMP_T), at(SPIN_C, RAMP_T));
trig('SPINNER', at(SPIN_C, SPIN_T), at(SPIN_A, SPIN_T));
trig('SHOOTER', [LANE_X, 700], [W, 700]);

// the wire ramp: path of the ball centre (x, z, height of the ramp floor)
const RAMP_PATH = [
  [RAMP_IN[0], RAMP_IN[1], 0], [390, 660, 14], [400, 720, 30], [386, 780, 44], [344, 822, 54], [292, 842, 60], [232, 848, 62],
  [170, 838, 60], [112, 810, 56], [72, 762, 50], [52, 692, 42], [48, 612, 32], [50, 530, 20], [54, 450, 8], [56, 392, 0],
];

// lamps: inserts in the playfield that light up (id order = L_ enum in src/main.c)
const LAMPS = [];
function lamp(name, x, z, size, col, shape = 'disc', dir = 0) { LAMPS.push({ name, x, z, size, col, shape, dir }); }
const COL = {
  amber: [255, 170, 40], red: [255, 60, 40], green: [70, 255, 90], blue: [70, 150, 255], white: [255, 240, 210],
  yellow: [255, 230, 60], violet: [200, 90, 255], cyan: [80, 230, 255],
};
'ZEIT'.split('').forEach((ch, i) => lamp('LANE' + i, (LANE_SEP[i] + LANE_SEP[i + 1]) / 2, 878, 26, COL.yellow, 'letter:' + ch));
const CLOCK = { x: MID, z: 440, r: 44 };
for (let h = 0; h < 12; h++) {
  const a = ((h + 1) * 30 * Math.PI) / 180;
  lamp('HOUR' + h, CLOCK.x + Math.sin(a) * 60, CLOCK.z + Math.cos(a) * 60, 14, COL.amber);
}
DROP.forEach((d, i) => lamp('DROP' + i, (d.p0[0] + d.p1[0]) / 2 + 5, (d.p0[1] + d.p1[1]) / 2 - 26, 16, COL.green, 'arrow', -12));
lamp('RAMP', ...at(RAMP_E, -36, -RAMP_W / 2), 26, COL.blue, 'arrow', 15);
lamp('SPINNER', ...at(SPIN_C, -40, -SPIN_W / 2), 24, COL.cyan, 'arrow', 15);
lamp('EXTRA', SAUCER.x + 2, 586, 16, COL.red);
lamp('MIDNIGHT', SAUCER.x + 6, 556, 20, COL.violet, 'arrow');
for (let i = 0; i < 4; i++) lamp('MULT' + i, MID - 54 + i * 36, 318, 18, COL.white, 'mult:' + (i + 2));
lamp('AGAIN', MID, 262, 22, COL.red, 'again');
lamp('INLANE_L', 56, 270, 14, COL.yellow);
lamp('OUTLANE_L', 17, 270, 14, COL.red);
lamp('INLANE_R', LANE_X - 56, 270, 14, COL.yellow);
lamp('OUTLANE_R', LANE_X - 17, 270, 14, COL.red);
lamp('JACKPOT', ...at(RAMP_E, -74, -RAMP_W / 2), 22, COL.violet);
lamp('STAND', 52, 600, 18, COL.white, 'bell');
// flashes under the bumpers, slingshots and the saucer (no insert painted)
BUMPERS.forEach(([x, z], i) => lamp('BUMP' + i, x, z, 76, [255, 150, 50], 'none'));
lamp('SLING_L', 96, 270, 64, [255, 70, 50], 'none');
lamp('SLING_R', LANE_X - 96, 270, 64, [255, 70, 50], 'none');
lamp('SAUCER', SAUCER.x, SAUCER.z, 44, [255, 230, 160], 'none');

// ------------------------------------------------------------------------------------------
// collision grid
// ------------------------------------------------------------------------------------------

const CELL = 64;
const GX = Math.ceil((W + 1) / CELL);
const GZ = Math.ceil((L + 1) / CELL);

function segDist(px, pz, a, b) {
  const dx = b[0] - a[0];
  const dz = b[1] - a[1];
  const t = Math.max(0, Math.min(1, ((px - a[0]) * dx + (pz - a[1]) * dz) / (dx * dx + dz * dz || 1)));
  return Math.hypot(px - (a[0] + dx * t), pz - (a[1] + dz * t));
}
function rectSegDist(x0, z0, x1, z1, s) {
  // distance between a cell (rectangle) and a segment: sample along the segment, good enough with a margin
  const n = Math.ceil(Math.hypot(s.b[0] - s.a[0], s.b[1] - s.a[1]) / 4) + 1;
  let d = Infinity;
  for (let i = 0; i <= n; i++) {
    const x = s.a[0] + ((s.b[0] - s.a[0]) * i) / n;
    const z = s.a[1] + ((s.b[1] - s.a[1]) * i) / n;
    const dx = Math.max(x0 - x, 0, x - x1);
    const dz = Math.max(z0 - z, 0, z - z1);
    d = Math.min(d, Math.hypot(dx, dz));
  }
  return d;
}
function buildGrid() {
  const cells = [];
  const margin = BALL_R + 6;
  for (let gz = 0; gz < GZ; gz++)
    for (let gx = 0; gx < GX; gx++) {
      const x0 = gx * CELL;
      const z0 = gz * CELL;
      const list = [];
      segs.forEach((s, i) => {
        if (rectSegDist(x0, z0, x0 + CELL, z0 + CELL, s) <= s.r + margin) list.push(i);
      });
      circs.forEach((c, i) => {
        const dx = Math.max(x0 - c.x, 0, c.x - x0 - CELL);
        const dz = Math.max(z0 - c.z, 0, c.z - z0 - CELL);
        if (Math.hypot(dx, dz) <= c.r + margin) list.push(0x8000 | i);
      });
      cells.push(list);
    }
  return cells;
}

// ------------------------------------------------------------------------------------------
// simulation (floating point, same steps as src/main.c) to try the layout
// ------------------------------------------------------------------------------------------

const PHYS = {
  grav: 0.31, // units per step^2 (one step = 1/60 s)
  drag: 0.9988,
  vmax: 46,
  flipUp: (20 * Math.PI) / 180, // radians per step
  flipDown: (12 * Math.PI) / 180,
  e: { [K.WALL]: 0.42, [K.RUBBER]: 0.66, [K.METAL]: 0.32, [K.SLING]: 0.6, [K.GATE]: 0.3, [K.DROP]: 0.3, [K.STAND]: 0.4, [K.POST]: 0.6, [K.BUMPER]: 0.5 },
  eFlip: 0.2,
  muFlip: 0.15, // grip of the flipper rubber
  bumperKick: 11,
  slingKick: 9,
  rampMin: 7, // speed needed to get onto the ramp
};



function simulate(ball, ctrl, steps, log, flipUp0 = [0, 0]) {
  const grid = buildGrid();
  const fl = [FLIP.left, FLIP.right].map((f, i) => ({ ...f, a: ((flipUp0[i] ? f.up : f.rest) * Math.PI) / 180, w: 0 }));
  const drop = [1, 1, 1, 1];
  const ev = [];
  const b = { ...ball };
  for (let step = 0; step < steps; step++) {
    const hold = ctrl(step, b);
    // flippers: target angle and speed for this step
    fl.forEach((f, i) => {
      const target = ((hold[i] ? f.up : f.rest) * Math.PI) / 180;
      const d = target - f.a;
      const sp = hold[i] ? PHYS.flipUp : PHYS.flipDown;
      f.w = Math.abs(d) < sp ? d : Math.sign(d) * sp;
    });
    b.vz -= PHYS.grav;
    b.vx *= PHYS.drag;
    b.vz *= PHYS.drag;
    const sp = Math.hypot(b.vx, b.vz);
    if (sp > PHYS.vmax) { b.vx *= PHYS.vmax / sp; b.vz *= PHYS.vmax / sp; }
    const moving = fl.some((f) => f.w !== 0);
    const n = Math.max(moving ? 4 : 1, Math.ceil(sp / 5));
    for (let s = 0; s < n; s++) {
      fl.forEach((f) => { f.a += f.w / n; });
      const px = b.x;
      const pz = b.z;
      b.x += b.vx / n;
      b.z += b.vz / n;
      // walls and posts of this cell
      const gx = Math.max(0, Math.min(GX - 1, Math.floor(b.x / CELL)));
      const gz = Math.max(0, Math.min(GZ - 1, Math.floor(b.z / CELL)));
      for (const e of grid[gz * GX + gx]) {
        if (e & 0x8000) {
          const c = circs[e & 0x7fff];
          const dx = b.x - c.x;
          const dz = b.z - c.z;
          const d = Math.hypot(dx, dz);
          if (d >= BALL_R + c.r || d < 0.01) continue;
          const nx = dx / d;
          const nz = dz / d;
          b.x = c.x + nx * (BALL_R + c.r);
          b.z = c.z + nz * (BALL_R + c.r);
          const vn = b.vx * nx + b.vz * nz;
          if (vn < 0) {
            let out = -vn * PHYS.e[c.k];
            if (c.k === K.BUMPER) { out += PHYS.bumperKick; ev.push(`${step}: Bumper ${c.id}`); }
            b.vx += (out - vn) * nx;
            b.vz += (out - vn) * nz;
          }
          continue;
        }
        const sg = segs[e];
        if (sg.k === K.DROP && !drop[sg.id]) continue;
        const dx = sg.b[0] - sg.a[0];
        const dz = sg.b[1] - sg.a[1];
        const t = Math.max(0, Math.min(1, ((b.x - sg.a[0]) * dx + (b.z - sg.a[1]) * dz) / (dx * dx + dz * dz)));
        const qx = sg.a[0] + dx * t;
        const qz = sg.a[1] + dz * t;
        const ddx = b.x - qx;
        const ddz = b.z - qz;
        const d = Math.hypot(ddx, ddz);
        if (d >= BALL_R + sg.r || d < 0.01) continue;
        const nx = ddx / d;
        const nz = ddz / d;
        const vn = b.vx * nx + b.vz * nz;
        if (sg.k === K.GATE) {
          // blocks only from above-left (normal (-dz, dx) of the gate's direction)
          const bn = -dz * nx + dx * nz;
          if (bn <= 0 || vn >= 0) continue;
        }
        b.x = qx + nx * (BALL_R + sg.r);
        b.z = qz + nz * (BALL_R + sg.r);
        if (vn < 0) {
          let out = -vn * PHYS.e[sg.k];
          if (sg.k === K.SLING && -vn > 1.5) { out += PHYS.slingKick; ev.push(`${step}: Schleuder ${sg.id}`); }
          if (sg.k === K.DROP) { drop[sg.id] = 0; ev.push(`${step}: Fallziel ${sg.id}`); }
          if (sg.k === K.STAND) ev.push(`${step}: Glocke ${sg.id}`);
          b.vx += (out - vn) * nx;
          b.vz += (out - vn) * nz;
        }
      }
      // flippers
      fl.forEach((f, i) => {
        const tx = f.x + Math.sin(f.a) * FLIP.len;
        const tz = f.z + Math.cos(f.a) * FLIP.len;
        const dx = tx - f.x;
        const dz = tz - f.z;
        const t = Math.max(0, Math.min(1, ((b.x - f.x) * dx + (b.z - f.z) * dz) / (dx * dx + dz * dz)));
        const qx = f.x + dx * t;
        const qz = f.z + dz * t;
        const rr = FLIP.r1 + (FLIP.r2 - FLIP.r1) * t;
        const ddx = b.x - qx;
        const ddz = b.z - qz;
        const d = Math.hypot(ddx, ddz);
        if (d >= BALL_R + rr || d < 0.01) return;
        const nx = ddx / d;
        const nz = ddz / d;
        const cx = qx + nx * rr - f.x;
        const cz = qz + nz * rr - f.z;
        const w = f.w; // radians per step
        const sx = w * cz;
        const sz = -w * cx;
        b.x = qx + nx * (BALL_R + rr);
        b.z = qz + nz * (BALL_R + rr);
        const vn = (b.vx - sx) * nx + (b.vz - sz) * nz;
        if (vn < 0) {
          b.vx -= (1 + PHYS.eFlip) * vn * nx;
          b.vz -= (1 + PHYS.eFlip) * vn * nz;
          if (PHYS.muFlip) {
            // grip of the rubber: the sliding along the flipper is slowed
            const tx = -nz;
            const tz = nx;
            const vt = (b.vx - sx) * tx + (b.vz - sz) * tz;
            b.vx -= vt * PHYS.muFlip * tx;
            b.vz -= vt * PHYS.muFlip * tz;
          }

          if (w !== 0) ev.push(`${step}: Flipper ${i ? 'R' : 'L'} schlaegt (${Math.hypot(b.vx, b.vz).toFixed(1)})`);
        }
      });
      // triggers
      TRIG.forEach((tr) => {
        const side = (x, z) => (tr.b[0] - tr.a[0]) * (z - tr.a[1]) - (tr.b[1] - tr.a[1]) * (x - tr.a[0]);
        const s0 = side(px, pz);
        const s1 = side(b.x, b.z);
        if ((s0 < 0) === (s1 < 0)) return;
        const dx = tr.b[0] - tr.a[0];
        const dz = tr.b[1] - tr.a[1];
        const t = ((b.x - tr.a[0]) * dx + (b.z - tr.a[1]) * dz) / (dx * dx + dz * dz);
        if (t < 0 || t > 1) return;
        if (tr.name === 'RAMP' && b.vz > PHYS.rampMin) { ev.push(`${step}: RAMPE (${b.vz.toFixed(1)})`); b.done = 'Rampe'; }
        else ev.push(`${step}: ${tr.name} (${b.vz.toFixed(1)})`);
      });
      if (Math.hypot(b.x - SAUCER.x, b.z - SAUCER.z) < 10 && Math.hypot(b.vx, b.vz) < 30) { ev.push(`${step}: KUCKUCK`); b.done = 'Kuckuck'; }
      if (b.done) break;
    }
    if (log) log(step, b, fl);
    if (b.done) break;
    if (b.z < DRAIN_Z) { ev.push(`${step}: Aus`); b.done = 'Aus'; break; }
  }
  return { ev, ball: b };
}

function runAngles() {
  const out = [];
  for (const side of [0, 1]) {
    let line = side ? 'R:' : 'L:';
    for (let deg = -40; deg <= 40; deg += 2) {
      const a = (deg * Math.PI) / 180;
      const r = simulate({ x: side ? LANE_X - 200 : 200, z: 150, vx: Math.sin(a) * 30, vz: Math.cos(a) * 30 }, () => [0, 0], 300);
      const first = r.ev.find((e) => !/Flipper|INLANE|OUTLANE|Schleuder/.test(e)) || r.ev[0] || '';
      line += ` ${deg}:${first.replace(/^\d+: /, '').replace(/ \(.*\)/, '').replace('Fallziel ', 'F').replace('Glocke ', 'G').replace('Bumper ', 'B').replace('SPINNER', 'SPIN').replace('KUCKUCK', 'KU').replace('RAMPE', 'RAMP')}`;
    }
    out.push(line);
  }
  return out;
}

function runSims() {
  const out = [];
  // plunger strengths
  for (const v of [16, 20, 24, 27, 30, 34, 38]) {
    const r = simulate({ x: PLUNGE_X, z: PLUNGE_Z, vx: 0, vz: v }, () => [0, 0], 600);
    out.push(`Abschuss ${v}: ` + r.ev.slice(0, 6).join(', '));
  }
  // the ball lies still on the flipper at t (0 = pivot, 1 = tip) and is hit at once
  for (const side of [0, 1]) {
    const f = side ? FLIP.right : FLIP.left;
    const a = (f.rest * Math.PI) / 180;
    for (let t = 0.1; t <= 1.001; t += 0.1) {
      const rr = FLIP.r1 + (FLIP.r2 - FLIP.r1) * t;
      const nx = side ? Math.cos(a) * -1 : -Math.cos(a);
      const nz = side ? Math.sin(a) : Math.sin(a);
      // normal of the top side: left flipper (sin a, cos a) turned by -90 degrees
      const ux = Math.sin(a);
      const uz = Math.cos(a);
      let px = -uz;
      let pz = ux;
      if (pz < 0) { px = -px; pz = -pz; }
      void nx; void nz;
      const bx = f.x + ux * FLIP.len * t + px * (BALL_R + rr + 0.5);
      const bz = f.z + uz * FLIP.len * t + pz * (BALL_R + rr + 0.5);
      let dir = '';
      const r = simulate({ x: bx, z: bz, vx: 0, vz: 0 }, (step, b) => {
        if (step === 6) dir = `${Math.round((Math.atan2(b.vx, b.vz) * 180) / Math.PI)} Grad ${Math.hypot(b.vx, b.vz).toFixed(1)}`;
        return side ? [0, step < 25 ? 1 : 0] : [step < 25 ? 1 : 0, 0];
      }, 500);
      out.push(`${side ? 'R' : 'L'} t=${t.toFixed(1)} -> ${dir}: ` + r.ev.filter((e) => !/Flipper|INLANE/.test(e)).slice(0, 4).join(', '));
    }
  }
  // the ball comes down the inlane and the flipper is hit k steps after the ball passed the rollover

  for (const side of [0, 1]) {
    const x = side ? LANE_X - 56 : 56;
    for (let k = 0; k <= 40; k += 3) {
      let t0 = -1;
      const r = simulate({ x, z: 330, vx: 0, vz: -2 }, (step, b) => {
        if (t0 < 0 && b.z < 300) t0 = step;
        const hold = t0 >= 0 && step >= t0 + k && step < t0 + k + 25;
        return side ? [0, hold ? 1 : 0] : [hold ? 1 : 0, 0];
      }, 500);
      out.push(`${side ? 'R' : 'L'}-Inlane +${k}: ` + r.ev.filter((e) => !/Flipper|LANE[LR]|INLANE/.test(e)).slice(0, 5).join(', '));
    }
  }
  // cradled: the ball lies in the crook of the raised flipper; let go, hit again after k steps
  for (const side of [0, 1]) {
    const f = side ? FLIP.right : FLIP.left;
    const x = f.x + (side ? -1 : 1) * 30;
    for (let k = 4; k <= 30; k += 2) {
      let rel = -1;
      const r = simulate({ x, z: f.z + 60, vx: 0, vz: 0 }, (step) => {
        if (step < 60) return side ? [0, 1] : [1, 0];
        if (rel < 0) rel = step;
        const hold = step >= rel + k && step < rel + k + 25;
        return side ? [0, hold ? 1 : 0] : [hold ? 1 : 0, 0];
      }, 500, null, side ? [0, 1] : [1, 0]);
      out.push(`${side ? 'R' : 'L'}-Wiege +${k}: ` + r.ev.filter((e) => !/Flipper|INLANE/.test(e)).slice(0, 5).join(', '));
    }
  }
  return out;
}


// ------------------------------------------------------------------------------------------
// table.h
// ------------------------------------------------------------------------------------------

/** the ramp path smoothed (Catmull-Rom, `sub` points per piece); the game and the mesh use the same */
function rampSmooth(sub = 3) {
  const P = RAMP_PATH;
  const out = [];
  for (let i = 0; i + 1 < P.length; i++) {
    const p0 = P[Math.max(0, i - 1)];
    const p1 = P[i];
    const p2 = P[i + 1];
    const p3 = P[Math.min(P.length - 1, i + 2)];
    for (let k = 0; k < sub; k++) {
      const t = k / sub;
      const t2 = t * t;
      const t3 = t2 * t;
      out.push([0, 1, 2].map((c) => 0.5 * (2 * p1[c] + (-p0[c] + p2[c]) * t + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t2 + (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * t3)));
    }
  }
  out.push(P[P.length - 1].slice());
  return out.map((p) => p.map((v) => Math.round(v)));
}

const deg4096 = (rad) => Math.round((((rad * 2048) / Math.PI) % 4096 + 4096) % 4096);

function header() {
  const grid = buildGrid();
  const L_ = [];
  const def = (name, v, c) => L_.push(`#define ${name.padEnd(10)} ${String(v).padEnd(6)}${c ? ' /* ' + c + ' */' : ''}`);
  L_.push('/* Der Tisch UHRWERK - erzeugt von tools/gen-assets/pinball-table.js, nicht von Hand aendern.');
  L_.push(' * Einheiten: x 0..512 von links nach rechts, z 0..1024 von unten (Flipper) nach oben (Bogen). */');
  L_.push('');
  L_.push('typedef struct { short x, z, ux, uz, len; u_char r, k, id, pad; } TSeg;   /* x, z, len in 1/16 */');
  L_.push('typedef struct { short x, z; u_char r, k, id, pad; } TCirc;');
  L_.push('typedef struct { short x0, z0, x1, z1; } TTrig;');
  L_.push('typedef struct { short x, z; u_char size, r, g, b, pad; } TLamp;');
  L_.push('');
  L_.push('/* Arten der Waende und Pfosten */');
  L_.push('enum { ' + Object.keys(K).map((k) => 'K_' + k).join(', ') + ' };');
  L_.push('/* Kontakte im Boden */');
  L_.push('enum { ' + TRIG.map((t) => 'T_' + t.name).join(', ') + ', T_COUNT };');
  L_.push('/* Lampen */');
  for (let i = 0; i < LAMPS.length; i += 8) L_.push((i ? '       ' : 'enum { ') + LAMPS.slice(i, i + 8).map((l) => 'L_' + l.name).join(', ') + (i + 8 >= LAMPS.length ? ', L_COUNT };' : ','));
  L_.push('');
  def('TABLE_W', W, 'Breite des Tisches');
  def('TABLE_L', L, 'Laenge');
  def('LANE_X', LANE_X, 'Wand der Abschussbahn (rechts davon: die Bahn)');
  def('PLUNGE_X', PLUNGE_X, 'hier wartet die Kugel auf den Abschuss');
  def('PLUNGE_Z', PLUNGE_Z);
  def('DRAIN_Z', DRAIN_Z, 'darunter ist die Kugel verloren');
  def('FL_LEN', FLIP.len, 'Flipper: Laenge, Radius am Drehpunkt und an der Spitze');
  def('FL_R1', FLIP.r1);
  def('FL_R2', FLIP.r2);
  def('FL_LX', FLIP.left.x, 'Drehpunkte');
  def('FL_RX', FLIP.right.x);
  def('FL_Z', FLIP.left.z);
  def('FL_REST', deg4096((FLIP.left.rest * Math.PI) / 180), 'Winkel unten / oben links (rechts: 4096 - Winkel)');
  def('FL_UP', deg4096((FLIP.left.up * Math.PI) / 180));
  def('SAUCER_X', SAUCER.x, 'Mulde vor der Kuckucksuhr');
  def('SAUCER_Z', SAUCER.z);
  def('HOUSE_X', 114, 'Kuckucksuhr: Mitte der Vorderseite');
  def('HOUSE_Z', 652);
  def('CLOCK_X', CLOCK.x, 'Zifferblatt');
  def('CLOCK_Z', CLOCK.z);
  def('CLOCK_R', CLOCK.r);
  const sp = at(SPIN_A, SPIN_T, SPIN_W / 2);
  def('SPIN_X', Math.round(sp[0]), 'Unruh (Drehscheibe) in der rechten Gasse');
  def('SPIN_Z', Math.round(sp[1]));
  def('SPIN_W', SPIN_W);
  def('LANE_ANG', deg4096(LEAN), 'Richtung der beiden schraegen Gassen');
  def('GATE_X0', LANE_X, 'Klappe oben an der Abschussbahn');
  def('GATE_Z0', 720);
  def('GATE_X1', W);
  def('GATE_Z1', 762);
  def('BUMPER_R', BUMPER_R);
  L_.push('');
  L_.push('/* Waende: Strecke ab (x, z) in Richtung (ux, uz) (4096 = 1) mit der Laenge len, Dicke r,');
  L_.push(' * Art k und Nummer id (welche Schleuder, welches Ziel) */');
  L_.push(`#define NSEGS ${segs.length}`);
  L_.push('static const TSeg tSegs[NSEGS] = {');
  for (const sg of segs) {
    const dx = sg.b[0] - sg.a[0];
    const dz = sg.b[1] - sg.a[1];
    const len = Math.hypot(dx, dz);
    L_.push(`    { ${Math.round(sg.a[0] * 16)}, ${Math.round(sg.a[1] * 16)}, ${Math.round((dx / len) * 4096)}, ${Math.round((dz / len) * 4096)}, ${Math.round(len * 16)}, ${sg.r}, K_${Object.keys(K)[sg.k]}, ${sg.id} },`);
  }
  L_.push('};');
  L_.push('');
  L_.push('/* Pfosten und Bumper: Mitte, Radius, Art, Nummer */');
  L_.push(`#define NCIRCS ${circs.length}`);
  L_.push('static const TCirc tCircs[NCIRCS] = {');
  for (const c of circs) L_.push(`    { ${c.x}, ${c.z}, ${c.r}, K_${Object.keys(K)[c.k]}, ${c.id} },`);
  L_.push('};');
  L_.push('');
  L_.push(`/* Raster aus ${CELL} x ${CELL} Einheiten: tList[tCell[i]] .. tList[tCell[i + 1] - 1] sind die Waende`);
  L_.push(' * (0x8000 | n: Pfosten n) nahe der Zelle i = gz * GRID_X + gx */');
  L_.push(`#define CELL_SHIFT ${Math.log2(CELL)}`);
  L_.push(`#define GRID_X ${GX}`);
  L_.push(`#define GRID_Z ${GZ}`);
  const starts = [];
  const list = [];
  for (const c of grid) { starts.push(list.length); list.push(...c); }
  starts.push(list.length);
  L_.push('static const u_short tCell[GRID_X * GRID_Z + 1] = {');
  for (let i = 0; i < starts.length; i += 16) L_.push('    ' + starts.slice(i, i + 16).join(', ') + ',');
  L_.push('};');
  L_.push(`static const u_short tList[${list.length}] = {`);
  for (let i = 0; i < list.length; i += 14) L_.push('    ' + list.slice(i, i + 14).map((v) => (v & 0x8000 ? '0x' + v.toString(16) : String(v))).join(', ') + ',');
  L_.push('};');
  L_.push('');
  L_.push('/* Kontakte im Boden: Linien, die die Kugelmitte kreuzt */');
  L_.push('static const TTrig tTrigs[T_COUNT] = {');
  for (const t of TRIG) L_.push(`    { ${Math.round(t.a[0])}, ${Math.round(t.a[1])}, ${Math.round(t.b[0])}, ${Math.round(t.b[1])} },   /* ${t.name} */`);
  L_.push('};');
  L_.push('');
  L_.push('/* Lampen im Spielfeld: Mitte, Groesse, Farbe */');
  L_.push('static const TLamp tLamps[L_COUNT] = {');
  for (const l of LAMPS) L_.push(`    { ${Math.round(l.x)}, ${Math.round(l.z)}, ${l.size}, ${l.col[0]}, ${l.col[1]}, ${l.col[2]} },   /* ${l.name} */`);
  L_.push('};');
  L_.push('');
  const rp = rampSmooth();
  L_.push('/* die Drahtrampe: Weg der Kugelmitte (x, z, Hoehe des Rampenbodens) */');
  L_.push(`#define NRAMP ${rp.length}`);
  L_.push('static const short tRamp[NRAMP][3] = {');
  for (let i = 0; i < rp.length; i += 6) L_.push('    ' + rp.slice(i, i + 6).map((p) => `{ ${p[0]}, ${p[1]}, ${p[2]} }`).join(', ') + ',');
  L_.push('};');
  L_.push('');
  L_.push('/* Fallziele und Glocken: Mitte und Richtung der Vorderseite (zum Zeichnen) */');
  L_.push('static const short tDrop[4][3] = {');
  for (const d of DROP) {
    const a = Math.atan2(d.p1[1] - d.p0[1], -(d.p1[0] - d.p0[0])); // front faces down: normal (dz, -dx)
    L_.push(`    { ${Math.round((d.p0[0] + d.p1[0]) / 2)}, ${Math.round((d.p0[1] + d.p1[1]) / 2)}, ${deg4096(a)} },`);
  }
  L_.push('};');
  L_.push('static const short tStand[2][3] = {');
  for (const [p0, p1] of STAND) {
    const a = Math.atan2(-(p1[1] - p0[1]), p1[0] - p0[0]); // facing away from the deflector
    L_.push(`    { ${Math.round((p0[0] + p1[0]) / 2)}, ${Math.round((p0[1] + p1[1]) / 2)}, ${deg4096(a)} },`);
  }
  L_.push('};');
  return L_.join('\n') + '\n';
}

// ------------------------------------------------------------------------------------------
// the playfield: 256 x 512 pixels, one pixel = 2 x 2 units, row 0 = the top of the table
// ------------------------------------------------------------------------------------------

const FONT = {
  A: ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  E: ['#####', '#....', '#....', '####.', '#....', '#....', '#####'],
  H: ['#...#', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
  I: ['###', '.#.', '.#.', '.#.', '.#.', '.#.', '###'],
  K: ['#...#', '#..#.', '#.#..', '##...', '#.#..', '#..#.', '#...#'],
  R: ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#'],
  T: ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
  U: ['#...#', '#...#', '#...#', '#...#', '#...#', '#...#', '.###.'],
  W: ['#...#', '#...#', '#...#', '#.#.#', '#.#.#', '##.##', '#...#'],
  Z: ['#####', '....#', '...#.', '..#..', '.#...', '#....', '#####'],
};
// 3 x 5 for the small inserts
const MINI = {
  2: ['###', '..#', '###', '#..', '###'], 3: ['###', '..#', '###', '..#', '###'], 4: ['#.#', '#.#', '###', '..#', '..#'],
  5: ['###', '#..', '###', '..#', '###'], X: ['#.#', '#.#', '.#.', '#.#', '#.#'], 1: ['.#.', '##.', '.#.', '.#.', '###'],
  '+': ['...', '.#.', '###', '.#.', '...'],
};

const PX = (x) => x / 2;
const PY = (z) => (L - z) / 2;

function insideTable(x, z) {
  if (x < 0 || x > W || z < 0) return false;
  if (z <= ARCH.cz) return true;
  const dx = (x - ARCH.cx) / ARCH.rx;
  const dz = (z - ARCH.cz) / ARCH.rz;
  return dx * dx + dz * dz <= 1;
}

/** a gear: ring between r0 and r1 with n teeth of height th; fn(x, y) gets the colour */
function gearMask(cx, cz, r0, r1, n, th, phase = 0) {
  return (x, z) => {
    const d = Math.hypot(x - cx, z - cz);
    const a = Math.atan2(z - cz, x - cx) + phase;
    const tooth = Math.cos(a * n) > 0.2 ? th : 0;
    return d >= r0 && d <= r1 + tooth;
  };
}

function paintPlayfield() {
  const cv = new Canvas(256, 512);
  const R = region(cv, 0, 0, 256, 512);
  const midnight = [16, 26, 64, 255];
  const night = [26, 42, 96, 255];
  const brass = [206, 156, 66, 255];
  const brassDark = [124, 86, 34, 255];
  const brassHi = [252, 220, 130, 255];
  const ivory = [238, 228, 196, 255];
  const ink = [34, 26, 22, 255];

  // the cabinet outside the arch (wood), the shooter lane (lighter wood), the night sky inside
  R.fill((px, py) => {
    const x = px * 2 + 1;
    const z = L - (py * 2 + 1);
    const grain = Math.sin(px * 0.9 + Math.sin(py * 0.07) * 3) * 0.5 + hash(px, py, 3) * 0.6;
    if (!insideTable(x, z)) return mix([96, 54, 26], [70, 38, 18], grain * 0.6);
    if (x > LANE_X + 2 && z < 720) return mix([138, 86, 44], [112, 66, 32], Math.abs(Math.sin(py * 0.21 + Math.sin(px * 0.6))) * 0.7 + hash(px, py, 4) * 0.2);
    const t = z / L;
    let c = mix(midnight, night, Math.min(1, t * 1.3));
    // rays from the clock
    const a = Math.atan2(z - CLOCK.z, x - CLOCK.x);
    if (Math.cos(a * 16) > 0.82 && Math.hypot(x - CLOCK.x, z - CLOCK.z) > 70) c = mix(c, [44, 66, 132], 0.35);
    // a few stars
    const h = hash(px, py, 9);
    if (h > 0.992) c = mix(c, [220, 230, 255], 0.4 + (h - 0.992) * 60);
    return c;
  });

  const T = (fn) => (x, z) => fn(x, z); // keep it readable: masks in table units
  const paint = (mask, col) => R.fill((px, py) => (mask(px * 2 + 1, L - (py * 2 + 1)) ? (typeof col === 'function' ? col(px * 2 + 1, L - (py * 2 + 1), px, py) : col) : null));
  void T;

  // big gears: behind the bumpers, round the clock and two small ones low on the sides
  const gear = (cx, cz, r0, r1, n, th, col, phase) => paint(gearMask(cx, cz, r0, r1, n, th, phase), col);
  gear(241, 748, 92, 112, 18, 10, [30, 48, 104, 255], 0.1);
  gear(241, 748, 60, 66, 10, 0, [30, 48, 104, 255], 0);
  gear(CLOCK.x, CLOCK.z, 70, 82, 14, 8, [36, 56, 118, 255], 0.2);
  gear(330, 420, 22, 34, 9, 6, [30, 46, 100, 255], 0.3);
  gear(146, 404, 16, 26, 8, 5, [30, 46, 100, 255], 0.0);
  gear(60, 760, 18, 30, 8, 6, [30, 46, 100, 255], 0.5);

  // lanes: darker floors in the inlanes, outlanes, top lanes and the two lanes on the right
  const laneCol = (x, z, px, py) => mix([12, 18, 44], [18, 26, 58], hash(px, py, 5) * 0.4);
  paint((x, z) => z > 190 && z < 380 && ((x > 2 && x < 34) || (x > 34 && x < 78 && z > 236 + (34 - x) * 0) || (x > LANE_X - 34 && x < LANE_X - 2) || (x > LANE_X - 78 && x < LANE_X - 34)), laneCol);
  paint((x, z) => z > LANE_Z0 - 6 && z < LANE_Z1 + 10 && x > LANE_SEP[0] && x < LANE_SEP[4], laneCol);
  const inLane = (base, w, t0, t1) => (x, z) => {
    const dx = x - base[0];
    const dz = z - base[1];
    const t = dx * U[0] + dz * U[1];
    const s = dx * N[0] + dz * N[1];
    return t > t0 && t < t1 && s > 0 && s < w;
  };
  paint(inLane(SPIN_A, SPIN_W, -10, 250), laneCol);
  paint(inLane(SPIN_C, RAMP_W, -10, 104), mix([16, 30, 80], [20, 40, 100], 0.5));

  // the clock: brass rim, ivory dial, ticks and a little brass centre
  paint((x, z) => Math.hypot(x - CLOCK.x, z - CLOCK.z) < CLOCK.r + 7, (x, z) => (Math.hypot(x - CLOCK.x, z - CLOCK.z) > CLOCK.r + 4 ? brassDark : z - CLOCK.z > x - CLOCK.x ? brassHi : brass));
  paint((x, z) => Math.hypot(x - CLOCK.x, z - CLOCK.z) < CLOCK.r, (x, z) => mix(ivory, [214, 200, 160], (CLOCK.z - z + CLOCK.r) / (CLOCK.r * 4)));
  for (let k = 0; k < 60; k++) {
    const a = (k * 6 * Math.PI) / 180;
    const big = k % 5 === 0;
    const r0 = CLOCK.r - (big ? 12 : 5);
    R.line(PX(CLOCK.x + Math.sin(a) * r0), PY(CLOCK.z + Math.cos(a) * r0), PX(CLOCK.x + Math.sin(a) * (CLOCK.r - 2)), PY(CLOCK.z + Math.cos(a) * (CLOCK.r - 2)), ink, big ? 2 : 1);
  }
  paint((x, z) => Math.abs(Math.hypot(x - CLOCK.x, z - CLOCK.z) - 18) < 1.5, [180, 160, 120, 255]);
  R.disc(PX(CLOCK.x), PY(CLOCK.z), 3, brass);

  // brass plate under the drop targets, rim of the saucer, shadow of the house
  {
    const a = DROP[0].p0;
    const b = DROP[3].p1;
    R.line(PX(a[0]) - 1, PY(a[1] - 6), PX(b[0]) + 1, PY(b[1] - 6), brassDark, 7);
    R.line(PX(a[0]), PY(a[1] - 5), PX(b[0]), PY(b[1] - 5), brass, 4);
  }
  R.poly(HOUSE.map(([x, z]) => [PX(x + 6), PY(z - 6)]), [10, 14, 30, 255]);
  R.disc(PX(SAUCER.x), PY(SAUCER.z), SAUCER.r / 2 + 2, brassDark);
  R.disc(PX(SAUCER.x), PY(SAUCER.z), SAUCER.r / 2 + 1, brass);
  R.disc(PX(SAUCER.x), PY(SAUCER.z), SAUCER.r / 2 - 1, [8, 6, 10, 255]);
  // gears under the bumpers (the caps cover the middle)
  for (const [x, z] of BUMPERS) gear(x, z, 0, BUMPER_R + 6, 10, 4, brassDark, 0);

  // slingshot and inlane art: red triangles, gold lines along the guides
  for (const p of [slingL, mirror(slingL)]) R.poly(p.map(([x, z]) => [PX(x), PY(z)]), [150, 30, 26, 255]);
  for (const sep of [sepL, mirror(sepL)])
    for (let i = 0; i + 1 < sep.length; i++) R.line(PX(sep[i][0]), PY(sep[i][1]), PX(sep[i + 1][0]), PY(sep[i + 1][1]), brassDark, 5);

  // the name between the bonus inserts and the clock
  drawWord(R, 'UHRWERK', PX(MID), PY(352), 2, brass, brassHi, [40, 24, 10, 255]);

  // inserts (unlit); the game lays a glow over a lamp when it is on
  for (const l of LAMPS) {
    if (l.shape === 'none') continue;
    const cx = PX(l.x);
    const cy = PY(l.z);
    const r = l.size / 4;
    const dark = mix(l.col, [0, 0, 0], 0.55);
    const mid = mix(l.col, [0, 0, 0], 0.3);
    const rim = [20, 16, 24, 255];
    if (l.shape === 'arrow') {
      const a = (l.dir * Math.PI) / 180;
      const f = [Math.sin(a), -Math.cos(a)]; // up the screen = up the table
      const s = [-f[1], f[0]];
      const pts = [[cx + f[0] * r * 1.4, cy + f[1] * r * 1.4], [cx - f[0] * r + s[0] * r, cy - f[1] * r + s[1] * r], [cx - f[0] * r * 0.4, cy - f[1] * r * 0.4], [cx - f[0] * r - s[0] * r, cy - f[1] * r - s[1] * r]];
      const grow = (p, k) => p.map(([x, y]) => [cx + (x - cx) * k, cy + (y - cy) * k]);
      R.poly(grow(pts, 1.3), rim);
      R.poly(pts, dark);
      R.poly(grow(pts, 0.55), mid);
      continue;
    }
    if (l.shape.startsWith('mult:')) {
      R.rect(Math.round(cx - r - 1), Math.round(cy - r * 0.7 - 1), Math.round(r * 2 + 2), Math.round(r * 1.4 + 2), rim);
      R.rect(Math.round(cx - r), Math.round(cy - r * 0.7), Math.round(r * 2), Math.round(r * 1.4), dark);
      drawMini(R, l.shape.slice(5) + 'X', cx, cy, [240, 230, 210, 255]);
      continue;
    }
    R.disc(cx, cy, r + 1, rim);
    R.disc(cx, cy, r, dark);
    R.disc(cx - r * 0.25, cy - r * 0.25, r * 0.45, mid);
    if (l.shape.startsWith('letter:')) drawWord(R, l.shape.slice(7), cx, cy, 1, [30, 22, 10, 255], [30, 22, 10, 255], null);
    if (l.shape === 'again') drawMini(R, '+1', cx, cy, [255, 236, 220, 255]);
    if (l.shape === 'bell') {
      R.poly([[cx - 2, cy + 2], [cx - 1.5, cy - 2], [cx + 1.5, cy - 2], [cx + 2, cy + 2]], [250, 240, 220, 255]);
      R.rect(Math.round(cx - 3), Math.round(cy + 2), 6, 1, [250, 240, 220, 255]);
    }
  }
  return cv;
}

/** 5 x 7 letters, centred at (cx, cy), scale s, top half light, with an outline */
function drawWord(R, text, cx, cy, s, col, hi, outline) {
  const glyphs = [...text].map((ch) => FONT[ch]);
  const w = glyphs.reduce((n, g) => n + g[0].length * s + s, -s);
  const h = 7 * s;
  const x0 = Math.round(cx - w / 2);
  const y0 = Math.round(cy - h / 2);
  const on = new Set();
  let x = x0;
  for (const g of glyphs) {
    g.forEach((row, gy) => [...row].forEach((p, gx) => {
      if (p !== '#') return;
      for (let j = 0; j < s; j++) for (let i = 0; i < s; i++) on.add(`${x + gx * s + i},${y0 + gy * s + j}`);
    }));
    x += g[0].length * s + s;
  }
  if (outline)
    for (const k of on) {
      const [px, py] = k.split(',').map(Number);
      for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1], [1, 1]]) if (!on.has(`${px + dx},${py + dy}`)) R.set(px + dx, py + dy, outline);
    }
  for (const k of on) {
    const [px, py] = k.split(',').map(Number);
    R.set(px, py, py - y0 < h / 2 ? hi : col);
  }
}

function drawMini(R, text, cx, cy, col) {
  const w = text.length * 4 - 1;
  let x = Math.round(cx - w / 2);
  const y = Math.round(cy - 2.5);
  for (const ch of text) {
    MINI[ch].forEach((row, gy) => [...row].forEach((p, gx) => { if (p === '#') R.set(x + gx, y + gy, col); }));
    x += 4;
  }
}

// ------------------------------------------------------------------------------------------
// meshes: walls and the wire ramp (OBJ, y up, 1 = 100 units; OBJ z = -table z)
// ------------------------------------------------------------------------------------------

class ObjOut {
  constructor(name) {
    this.name = name;
    this.v = [];
    this.vi = new Map();
    this.body = [];
    this.mats = {};
    this.cur = null;
  }
  mat(name, kd) { this.mats[name] = kd; return this; }
  vert(x, h, z) {
    const p = [x / 100, h / 100, -z / 100].map((v) => +v.toFixed(4));
    const k = p.join(' ');
    if (!this.vi.has(k)) { this.v.push(p); this.vi.set(k, this.v.length); }
    return this.vi.get(k);
  }
  /** face from table points [x, h, z]; turned so that it faces `toward` (a table point) */
  face(pts, mat, toward) {
    let p = pts;
    if (toward) {
      // normal in OBJ space (z mirrored) must point towards `toward`
      const O = (q) => [q[0], q[1], -q[2]];
      const [a, b, c] = p.slice(0, 3).map(O);
      const t = O(toward);
      const u = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
      const v = [c[0] - a[0], c[1] - a[1], c[2] - a[2]];
      const n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]];
      if (n[0] * (t[0] - a[0]) + n[1] * (t[1] - a[1]) + n[2] * (t[2] - a[2]) < 0) p = p.slice().reverse();
    }
    if (this.cur !== mat) { this.body.push(`usemtl ${mat}`); this.cur = mat; }
    this.body.push('f ' + p.map(([x, h, z]) => this.vert(x, h, z)).join(' '));
    return this;
  }
  text() {
    const L_ = [`# ${this.name} - generated by PS1 IDE (tools/gen-assets/pinball-table.js), y up, 1 = 100 units`, `mtllib ${this.name}.mtl`];
    for (const p of this.v) L_.push(`v ${p.join(' ')}`);
    L_.push(...this.body);
    return L_.join('\n') + '\n';
  }
  mtl() {
    return Object.entries(this.mats).map(([n, kd]) => `newmtl ${n}\nKd ${kd.map((v) => v.toFixed(3)).join(' ')}\n`).join('\n');
  }
}

/** a box along the segment a-b (table points), half width r, from height h0 to h1; sides face away from the axis */
function slab(o, a, b, r, h0, h1, mat, topMat = mat, caps = true) {
  const dx = b[0] - a[0];
  const dz = b[1] - a[1];
  const len = Math.hypot(dx, dz) || 1;
  const nx = (-dz / len) * r;
  const nz = (dx / len) * r;
  const A1 = [a[0] + nx, a[1] + nz];
  const A2 = [a[0] - nx, a[1] - nz];
  const B1 = [b[0] + nx, b[1] + nz];
  const B2 = [b[0] - nx, b[1] - nz];
  const mid = [(a[0] + b[0]) / 2, (h0 + h1) / 2, (a[1] + b[1]) / 2];
  const P = (p, h) => [p[0], h, p[1]];
  o.face([P(A1, h1), P(B1, h1), P(B2, h1), P(A2, h1)], topMat, [mid[0], h1 + 100, mid[2]]);
  o.face([P(A1, h0), P(B1, h0), P(B1, h1), P(A1, h1)], mat, [mid[0] + nx * 50, mid[1], mid[2] + nz * 50]);
  o.face([P(A2, h0), P(B2, h0), P(B2, h1), P(A2, h1)], mat, [mid[0] - nx * 50, mid[1], mid[2] - nz * 50]);
  if (caps) {
    o.face([P(A1, h0), P(A2, h0), P(A2, h1), P(A1, h1)], mat, [a[0] - (dx / len) * 50, mid[1], a[1] - (dz / len) * 50]);
    o.face([P(B1, h0), P(B2, h0), P(B2, h1), P(B1, h1)], mat, [b[0] + (dx / len) * 50, mid[1], b[1] + (dz / len) * 50]);
  }
}

/** an n-sided post round (x, z) */
function postMesh(o, x, z, r, h0, h1, n, mat, topMat = mat) {
  const ring = [];
  for (let i = 0; i < n; i++) {
    const a = ((i + 0.5) / n) * Math.PI * 2;
    ring.push([x + Math.cos(a) * r, z + Math.sin(a) * r]);
  }
  for (let i = 0; i < n; i++) {
    const p = ring[i];
    const q = ring[(i + 1) % n];
    const m = [(p[0] + q[0]) / 2, (p[1] + q[1]) / 2];
    o.face([[p[0], h0, p[1]], [q[0], h0, q[1]], [q[0], h1, q[1]], [p[0], h1, p[1]]], mat, [x + (m[0] - x) * 3, (h0 + h1) / 2, z + (m[1] - z) * 3]);
  }
  o.face(ring.map(([px, pz]) => [px, h1, pz]), topMat, [x, h1 + 100, z]);
}

function wallsMesh() {
  const o = new ObjOut('waende')
    .mat('holz', [0.5, 0.29, 0.14]).mat('holz2', [0.66, 0.42, 0.22]).mat('chrom', [0.78, 0.8, 0.86]).mat('chrom2', [0.95, 0.96, 1])
    .mat('gummi', [0.1, 0.1, 0.11]).mat('gummi2', [0.2, 0.2, 0.22]).mat('rot', [0.75, 0.12, 0.1]).mat('gold', [0.86, 0.62, 0.22])
    .mat('blech', [0.24, 0.18, 0.14]).mat('blech2', [0.42, 0.32, 0.2]);
  const inner = [W / 2, 0, 520];
  for (const s of segs) {
    if (s.look === 'wood') {
      // cabinet wall: inner face and a broad top; the outside is never seen
      const dx = s.b[0] - s.a[0];
      const dz = s.b[1] - s.a[1];
      const len = Math.hypot(dx, dz);
      let nx = -dz / len;
      let nz = dx / len;
      if ((inner[0] - s.a[0]) * nx + (inner[2] - s.a[1]) * nz < 0) { nx = -nx; nz = -nz; }
      const th = 14;
      const A = s.a;
      const B = s.b;
      const A2 = [A[0] - nx * th, A[1] - nz * th];
      const B2 = [B[0] - nx * th, B[1] - nz * th];
      o.face([[A[0], 0, A[1]], [B[0], 0, B[1]], [B[0], 44, B[1]], [A[0], 44, A[1]]], 'holz', [A[0] + nx * 50, 20, A[1] + nz * 50]);
      o.face([[A[0], 44, A[1]], [B[0], 44, B[1]], [B2[0], 44, B2[1]], [A2[0], 44, A2[1]]], 'holz2', [A[0], 200, A[1]]);
    } else if (s.look === 'rail') {
      slab(o, s.a, s.b, Math.max(2, s.r), 0, 22, 'chrom', 'chrom2');
    } else if (s.look === 'guide') {
      slab(o, s.a, s.b, Math.max(2, s.r), 0, 18, 'chrom', 'chrom2', false);
      postMesh(o, s.a[0], s.a[1], 5, 0, 20, 6, 'gummi', 'gold');
      postMesh(o, s.b[0], s.b[1], 5, 0, 20, 6, 'gummi', 'gold');
    } else if (s.look === 'rubber') {
      slab(o, s.a, s.b, Math.max(3, s.r), 0, 16, 'gummi', 'gummi2');
    }
  }
  for (const c of circs) if (c.look === 'post') postMesh(o, c.x, c.z, c.r, 0, 22, 8, 'gummi', 'gold');
  for (const b of look) {
    if (b.type === 'block') {
      const top = b.h;
      const mat = b.col === 'wood' ? 'holz' : 'chrom';
      const cx = b.pts.reduce((s, p) => s + p[0], 0) / b.pts.length;
      const cz = b.pts.reduce((s, p) => s + p[1], 0) / b.pts.length;
      for (let i = 0; i < b.pts.length; i++) {
        const p = b.pts[i];
        const q = b.pts[(i + 1) % b.pts.length];
        const m = [(p[0] + q[0]) / 2, (p[1] + q[1]) / 2];
        o.face([[p[0], 0, p[1]], [q[0], 0, q[1]], [q[0], top, q[1]], [p[0], top, p[1]]], mat, [m[0] + (m[0] - cx), top / 2, m[1] + (m[1] - cz)]);
      }
      o.face(b.pts.map(([x, z]) => [x, top, z]), b.col === 'wood' ? 'holz2' : 'chrom2', [cx, top + 100, cz]);
    }
    if (b.type === 'sling') {
      // plastic cover over the slingshot, a little smaller than the rubber
      const c = [(b.pts[0][0] + b.pts[1][0] + b.pts[2][0]) / 3, (b.pts[0][1] + b.pts[1][1] + b.pts[2][1]) / 3];
      const pts = b.pts.map(([x, z]) => [c[0] + (x - c[0]) * 0.86, 30, c[1] + (z - c[1]) * 0.86]);
      o.face(pts, 'rot', [c[0], 200, c[1]]);
      for (const p of b.pts) postMesh(o, p[0], p[1], 4, 0, 30, 5, 'chrom', 'chrom2');
    }
  }
  // the apron at the bottom (the ball vanishes under it) and the housing of the plunger
  o.face([[0, 6, 0], [LANE_X, 6, 0], [LANE_X, 6, 76], [0, 6, 76]], 'blech', [MID, 200, 40]);
  o.face([[0, 0, 76], [LANE_X, 0, 76], [LANE_X, 6, 76], [0, 6, 76]], 'blech2', [MID, 3, 200]);
  o.face([[LANE_X, 10, 0], [W, 10, 0], [W, 10, 40], [LANE_X, 10, 40]], 'blech', [493, 200, 20]);
  o.face([[LANE_X, 0, 40], [W, 0, 40], [W, 10, 40], [LANE_X, 10, 40]], 'blech2', [493, 5, 200]);
  return o;
}

function rampMesh() {
  const o = new ObjOut('rampe').mat('draht', [0.82, 0.84, 0.9]).mat('draht2', [0.6, 0.62, 0.7]).mat('plastik', [0.3, 0.5, 0.9]).mat('stuetze', [0.5, 0.5, 0.55]);
  const p = rampSmooth();
  // every second point is enough for the wires
  const pts = p.filter((_, i) => i % 2 === 0 || i === p.length - 1);
  const wires = [[-15, 2], [15, 2], [-6, -11], [6, -11]]; // side offset, height relative to the ball centre
  for (let i = 0; i + 1 < pts.length; i++) {
    const a = pts[i];
    const b = pts[i + 1];
    const dx = b[0] - a[0];
    const dz = b[1] - a[1];
    const len = Math.hypot(dx, dz) || 1;
    const sx = -dz / len;
    const sz = dx / len;
    for (const [off, hh] of wires) {
      const A = [a[0] + sx * off, a[2] + 12 + hh, a[1] + sz * off];
      const B = [b[0] + sx * off, b[2] + 12 + hh, b[1] + sz * off];
      // a flat ribbon 3 units wide, seen from above, and a narrow side
      const w = 1.5;
      o.face([[A[0] - sx * w, A[1], A[2] - sz * w], [B[0] - sx * w, B[1], B[2] - sz * w], [B[0] + sx * w, B[1], B[2] + sz * w], [A[0] + sx * w, A[1], A[2] + sz * w]], 'draht', [(A[0] + B[0]) / 2, A[1] + 100, (A[2] + B[2]) / 2]);
      o.face([[A[0], A[1] - 3, A[2]], [B[0], B[1] - 3, B[2]], [B[0], B[1], B[2]], [A[0], A[1], A[2]]], 'draht2', [(A[0] + B[0]) / 2 + sx * off * 10, A[1], (A[2] + B[2]) / 2 + sz * off * 10]);
    }
    // supports: thin posts down to the playfield every few pieces where the ramp is high
    if (i % 4 === 2 && a[2] > 20) {
      for (const off of [-15, 15]) {
        const x = a[0] + sx * off;
        const z = a[1] + sz * off;
        o.face([[x - 1.5, 0, z], [x + 1.5, 0, z], [x + 1.5, a[2] + 14, z], [x - 1.5, a[2] + 14, z]], 'stuetze', [x, 10, z - 50]);
      }
    }
  }
  // the plastic entrance in the lane: from the contact up to the first wires
  {
    const a = at(RAMP_E, RAMP_T - 10);
    const b = at(SPIN_C, RAMP_T - 10);
    const c = at(SPIN_C, 110);
    const d = at(RAMP_E, 110);
    o.face([[a[0], 1, a[1]], [b[0], 1, b[1]], [c[0], 18, c[1]], [d[0], 18, d[1]]], 'plastik', [(a[0] + c[0]) / 2, 200, (a[1] + c[1]) / 2]);
  }
  return o;
}

function writeObj(dir, o) {
  fs.writeFileSync(path.join(dir, o.name + '.obj'), o.text());
  fs.writeFileSync(path.join(dir, o.name + '.mtl'), o.mtl());
  console.log(`${o.name}.obj: ${o.v.length} Punkte, ${o.body.filter((l) => l.startsWith('f ')).length} Flaechen`);
}

// ------------------------------------------------------------------------------------------
// top view of the collision data (for checking the layout)
// ------------------------------------------------------------------------------------------

function mapPng(sim) {
  const S = 1;
  const cv = new Canvas(W * S, L * S);
  const R = region(cv, 0, 0, cv.w, cv.h);
  R.fill(() => [24, 30, 48, 255]);
  const P = (x, z) => [x * S, (L - z) * S];
  for (const l of LAMPS) R.disc(...P(l.x, l.z), (l.size / 2) * S, mix(l.col, [0, 0, 0], 0.5));
  R.disc(...P(SAUCER.x, SAUCER.z), SAUCER.r * S, [90, 60, 30, 255]);
  R.ell(...P(CLOCK.x, CLOCK.z), CLOCK.r, CLOCK.r, [70, 70, 90, 255]);
  for (const t of TRIG) R.line(...P(...t.a), ...P(...t.b), [90, 200, 90, 255]);
  const kc = { [K.WALL]: [200, 160, 110, 255], [K.RUBBER]: [40, 40, 40, 255], [K.METAL]: [200, 200, 210, 255], [K.SLING]: [255, 80, 60, 255], [K.GATE]: [255, 255, 0, 255], [K.DROP]: [60, 255, 60, 255], [K.STAND]: [255, 255, 255, 255] };
  for (const s of segs) R.line(...P(...s.a), ...P(...s.b), kc[s.k], Math.max(1, s.r * 2 * S));
  for (const c of circs) R.disc(...P(c.x, c.z), c.r * S, c.k === K.BUMPER ? [230, 170, 40, 255] : [60, 60, 60, 255]);
  for (const f of [FLIP.left, FLIP.right])
    for (const deg of [f.rest, f.up]) {
      const a = (deg * Math.PI) / 180;
      R.line(...P(f.x, f.z), ...P(f.x + Math.sin(a) * FLIP.len, f.z + Math.cos(a) * FLIP.len), deg === f.rest ? [255, 255, 255, 255] : [150, 150, 150, 255], 14 * S);
    }
  for (let i = 0; i + 1 < RAMP_PATH.length; i++) R.line(...P(RAMP_PATH[i][0], RAMP_PATH[i][1]), ...P(RAMP_PATH[i + 1][0], RAMP_PATH[i + 1][1]), [120, 170, 255, 255], 2);
  if (sim) for (const tr of sim) for (const [x, z] of tr) R.set(...P(x, z), [255, 120, 255, 255]);
  return cv;
}

// ------------------------------------------------------------------------------------------
// main
// ------------------------------------------------------------------------------------------

const args = process.argv.slice(2);
if (!args[0]) {
  console.error('Aufruf: node tools/gen-assets/pinball-table.js <Vorlagen-Ordner> [--sim] | <bild.png> --map');
  process.exit(1);
}
if (args.includes('--map')) {
  // traces of a few shots
  const traces = [];
  const shots = (process.env.PIN_SHOTS || 'L32,L26,R-20').split(',');
  for (const sh of shots) {
    const tr = [];
    const side = sh[0] === 'R';
    const a = (parseFloat(sh.slice(1)) * Math.PI) / 180;
    simulate({ x: side ? LANE_X - 200 : 200, z: 150, vx: Math.sin(a) * 30, vz: Math.cos(a) * 30 }, () => [0, 0], 200, (s, b) => tr.push([b.x, b.z]));
    traces.push(tr);
  }

  fs.writeFileSync(args[0], mapPng(traces).png());
  console.log(args[0]);
  process.exit(0);
}
if (args.includes('--sim')) for (const l of runSims()) console.log(l);
if (args.includes('--angles')) for (const l of runAngles()) console.log(l);
if (args.includes('--stuck')) {
  // drop balls everywhere with random speeds: does one come to rest above the drain?
  let rs = 7;
  const rnd = () => ((rs = (rs * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
  let stuck = 0;
  for (let i = 0; i < 400; i++) {
    const x = 20 + rnd() * 440;
    const z = 200 + rnd() * 780;
    let still = 0;
    let where = null;
    const r = simulate({ x, z, vx: (rnd() - 0.5) * 30, vz: (rnd() - 0.5) * 30 }, (step, b) => {
      // the flippers move now and then, like a player would
      const k = Math.floor(step / 40) % 3;
      return [k === 1 && b.z < 260 ? 1 : 0, k === 2 && b.z < 260 ? 1 : 0];
    }, 3000, (step, b) => {
      if (Math.hypot(b.vx, b.vz) < 0.08 && b.z > 230) { if (++still === 180 && !where) where = [b.x.toFixed(0), b.z.toFixed(0)]; } else still = 0;
    });
    if (where) { stuck++; console.log(`liegt still bei ${where} (Start ${x.toFixed(0)}, ${z.toFixed(0)})`); }
    void r;
  }
  console.log(`${stuck} von 400 Kugeln liegen irgendwo still`);
}


module.exports = { header };
const dir = args[0];
if (!args.includes('--sim-only')) {
  fs.mkdirSync(path.join(dir, 'src'), { recursive: true });
  fs.writeFileSync(path.join(dir, 'src', 'table.h'), header());
  console.log(path.join(dir, 'src', 'table.h'));
  const assets = path.join(dir, 'assets');
  fs.mkdirSync(assets, { recursive: true });
  const pf = paintPlayfield();
  fs.writeFileSync(path.join(assets, 'tisch.png'), pf.png());
  console.log(`tisch.png ${pf.w}x${pf.h}, ${pf.colours()} Farben`);
  writeObj(assets, wallsMesh());
  writeObj(assets, rampMesh());
}

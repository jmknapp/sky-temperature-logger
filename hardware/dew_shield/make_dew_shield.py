"""Dew shield for the MLX90614ESF-DCI barrel. Writes dew_shield.stl for Tinkercad.

Run: python make_dew_shield.py   (needs: pip install manifold3d numpy)
All sizes in millimetres. Z = 0 is the top of the enclosure lid.
"""

import math
import struct
from pathlib import Path

import numpy as np
from manifold3d import CrossSection, Manifold

BARREL_D = 9.1          # measured barrel diameter
BORE_D = 9.6            # slip fit over the barrel; adjust after a test print
PROTRUDE = 12.7         # barrel height above the lid, lid surface to lens
HOOD = 25.0             # shield length above the lens
LENS_GAP_R = 6.0        # inner radius at lens height, leaves a drain ledge
FLARE_DEG = 10.0        # inner wall half-angle above the lens
WALL = 1.6
FLANGE_D = 22.0
FLANGE_T = 1.2
SLOTS = 4
SLOT_W = 2.5
SLOT_BELOW = 1.0        # drain slot extends this far below lens height
SLOT_ABOVE = 2.0
SEGMENTS = 128


def profile():
    top = PROTRUDE + HOOD
    inner_top = LENS_GAP_R + HOOD * math.tan(math.radians(FLARE_DEG))
    bore = BORE_D / 2
    sleeve_out = bore + WALL
    return [
        (bore, 0.0),
        (FLANGE_D / 2, 0.0),
        (FLANGE_D / 2, FLANGE_T),
        (sleeve_out, FLANGE_T),
        (sleeve_out, PROTRUDE - WALL),
        (LENS_GAP_R + WALL, PROTRUDE),
        (inner_top + WALL, top),
        (inner_top, top),
        (LENS_GAP_R, PROTRUDE),
        (bore, PROTRUDE),
    ]


def build():
    body = Manifold.revolve(CrossSection([profile()]), SEGMENTS)
    slot_h = SLOT_BELOW + SLOT_ABOVE
    reach = FLANGE_D
    for i in range(SLOTS):
        cut = (
            Manifold.cube([reach, SLOT_W, slot_h])
            .translate([BORE_D / 2 - 0.5, -SLOT_W / 2, PROTRUDE - SLOT_BELOW])
            .rotate([0, 0, 360.0 * i / SLOTS + 45.0])
        )
        body = body - cut
    return body


def write_stl(manifold, path):
    mesh = manifold.to_mesh()
    verts = np.asarray(mesh.vert_properties)[:, :3]
    tris = np.asarray(mesh.tri_verts)
    with open(path, "wb") as f:
        f.write(b"MLX90614 DCI dew shield".ljust(80, b" "))
        f.write(struct.pack("<I", len(tris)))
        for a, b, c in tris:
            p0, p1, p2 = verts[a], verts[b], verts[c]
            n = np.cross(p1 - p0, p2 - p0)
            length = np.linalg.norm(n)
            n = n / length if length else n
            f.write(struct.pack("<12fH", *n, *p0, *p1, *p2, 0))


def main():
    shield = build()
    out = Path(__file__).with_name("dew_shield.stl")
    write_stl(shield, out)
    lo, hi = shield.bounding_box()[:3], shield.bounding_box()[3:]
    print(f"wrote {out}")
    print(f"size {hi[0] - lo[0]:.1f} x {hi[1] - lo[1]:.1f} x {hi[2] - lo[2]:.1f} mm")
    print(f"volume {shield.volume() / 1000:.2f} cm^3, genus {shield.genus()}")


if __name__ == "__main__":
    main()

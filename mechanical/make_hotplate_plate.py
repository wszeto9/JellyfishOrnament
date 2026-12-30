"""Hot-plate carrier plate for the JellyfishOrnament (0.3 mm PCB).

A metal plate that sits under the board on the hot plate, with relief cutouts
where the USB-C (J?, GCT USB4105) shell tabs and locating posts poke through
the back of the board.

DXF units: mm. Origin at the plate's lower-left corner, Y up.
Run: python make_hotplate_plate.py <out_dir>
"""
import sys
import ezdxf

OUT_DIR = sys.argv[1] if len(sys.argv) > 1 else "."

# plate in KiCad coordinates (Y down), centred on the board horizontally
BOARD_CX = 130.7
PLATE_W, PLATE_H = 56.0, 70.0
PLATE_TOP = 46.0                     # KiCad Y of the plate's top edge
X0, X1 = BOARD_CX - PLATE_W / 2, BOARD_CX + PLATE_W / 2
Y0, Y1 = PLATE_TOP, PLATE_TOP + PLATE_H

CLR = 0.5                            # relief clearance per side around each pad/post

# USB-C footprint at (130.7, 58) rotated 180 deg: abs = (130.7 - x, 58 - y)
USB_AT = (130.7, 58.0)
features = [  # (local x, local y, width, height, name)
    (-4.32, -3.105, 1.00, 2.10, "S1 tab, long"),
    ( 4.32, -3.105, 1.00, 2.10, "S1 tab, long"),
    (-4.32,  1.075, 1.00, 1.80, "S1 tab, short"),
    ( 4.32,  1.075, 1.00, 1.80, "S1 tab, short"),
    (-2.89, -2.605, 0.65, 0.65, "locating post"),
    ( 2.89, -2.605, 0.65, 0.65, "locating post"),
]

def to_dxf(xk, yk):
    """KiCad (Y down) -> DXF (origin plate lower-left, Y up)."""
    return (round(xk - X0, 4), round(Y1 - yk, 4))

doc = ezdxf.new("R2010", setup=True)
doc.units = ezdxf.units.MM
msp = doc.modelspace()
doc.layers.add("CUT", color=1)

def rect(cx, cy, w, h):
    pts = [(cx - w / 2, cy - h / 2), (cx + w / 2, cy - h / 2),
           (cx + w / 2, cy + h / 2), (cx - w / 2, cy + h / 2)]
    msp.add_lwpolyline([to_dxf(*p) for p in pts], close=True, dxfattribs={"layer": "CUT"})

rect(BOARD_CX, (Y0 + Y1) / 2, PLATE_W, PLATE_H)

# reliefs: one rectangle per feature, merged where they overlap (the long tab and
# the locating post beside it are only 0.6 mm apart) so every cut path is a single
# closed outline
from shapely.geometry import box
from shapely.ops import unary_union
reliefs = []
for lx, ly, w, h, name in features:
    ax, ay = USB_AT[0] - lx, USB_AT[1] - ly
    reliefs.append(box(ax - w / 2 - CLR, ay - h / 2 - CLR, ax + w / 2 + CLR, ay + h / 2 + CLR))
    print(f"{name:14s} centre KiCad ({ax:.3f}, {ay:.3f})  DXF {to_dxf(ax, ay)}")
merged = unary_union(reliefs)
polys = list(merged.geoms) if merged.geom_type == "MultiPolygon" else [merged]
for g in polys:
    g = g.simplify(1e-6)
    msp.add_lwpolyline([to_dxf(*p) for p in list(g.exterior.coords)[:-1]], close=True,
                       dxfattribs={"layer": "CUT"})
    x0, y0, x1, y1 = g.bounds
    print(f"cutout {x1 - x0:.2f} x {y1 - y0:.2f} mm, {len(g.exterior.coords) - 1} corners")

out = f"{OUT_DIR}/JellyfishOrnament-hotplate-plate.dxf"
doc.saveas(out)
print("plate", PLATE_W, "x", PLATE_H, "mm ->", out)

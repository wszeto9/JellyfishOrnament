"""Heart stencil for the back of the JellyfishOrnament: a flat rectangle
0.1 or 0.2 mm thick with a heart the size of U3 (QFN-28, 4 x 4 mm) cut out of it,
plus a relief for the USB-C shell tabs and locating posts that poke through
the back of the board, so the stencil lies flat.

Placed in board coordinates (KiCad STEP export: X = KiCad X, Y = -KiCad Y,
board bottom at Z = 0), centred under U3 and sitting against the board's
back face (Z = -THICK .. 0), so it lines up in an assembly with the board STEP.
Also writes a 2D DXF of the same outline.
Run: python make_heart_stencil.py <out_dir>
"""
import math, sys
from build123d import *

OUT_DIR = sys.argv[1] if len(sys.argv) > 1 else "."

THICKNESSES = (0.10, 0.20)   # mm, one STEP/STL per thickness
RECT_W  = 40.0          # rectangle width (X)
RECT_H  = 40.0          # rectangle height (Y)
HEART_W = 4.0           # heart width = QFN body
U3      = (130.7, 68.6)          # KiCad coordinates (Y down)

# USB-C relief: one rectangle around the four S1 shell-tab pads (which also takes
# in the two locating posts), with clearance on every side. KiCad coordinates.
USB_CLR = 0.5
USB_X0, USB_X1 = 126.38 - 0.5 - USB_CLR, 135.02 + 0.5 + USB_CLR    # pad centres -/+ half pad width
USB_Y0, USB_Y1 = 56.925 - 0.9 - USB_CLR, 61.105 + 1.05 + USB_CLR   # top pad 1.8 tall, bottom pad 2.1 tall
# relative to U3, Y up
USB_C = ((USB_X0 + USB_X1) / 2 - U3[0], U3[1] - (USB_Y0 + USB_Y1) / 2)
USB_W, USB_H = USB_X1 - USB_X0, USB_Y1 - USB_Y0

# heart: two round lobes meeting in a cusp, straight sides to the tip (see heart_shape.py).
# NOTCH = depth of the cusp below the lobe tops; 0.343 is the classic heart.
NOTCH = 0.70
sys.path.insert(0, __import__("os").path.dirname(__import__("os").path.abspath(__file__)))
from heart_shape import heart as heart_outline
H = heart_outline(width=HEART_W, height=HEART_W * 3.657 / 4.0, notch=NOTCH)
V = lambda p: Vector(*p)
heart = make_face(Wire([Line(V(H["tip"]), V(H["tL"])),
                        ThreePointArc(V(H["tL"]), V(H["mL"]), V(H["cusp"])),
                        ThreePointArc(V(H["cusp"]), V(H["mR"]), V(H["tR"])),
                        Line(V(H["tR"]), V(H["tip"]))]))
hb = heart.bounding_box()
print(f"heart {hb.size.X:.3f} x {hb.size.Y:.3f} mm, notch {H['notch']:.3f} mm, area {heart.area:.3f} mm2")
print(f"USB-C relief {USB_W:.2f} x {USB_H:.2f} mm, centre {USB_C[0]:.3f}, {USB_C[1]:.3f} from U3")

sketch = Rectangle(RECT_W, RECT_H) - heart - Pos(*USB_C) * Rectangle(USB_W, USB_H)

# ---- 3D stencils -----------------------------------------------------------
for THICK in THICKNESSES:
    plate = Pos(U3[0], -U3[1], -THICK) * extrude(sketch, THICK)
    bb = plate.bounding_box()
    print(f"plate {bb.size.X:.2f} x {bb.size.Y:.2f} x {bb.size.Z:.2f} mm, z {bb.min.Z:.2f}..{bb.max.Z:.2f},"
          f" solids {len(plate.solids())}, valid {plate.is_valid}")
    name = f"{OUT_DIR}/JellyfishOrnament-heart-stencil-{THICK:.1f}mm"
    export_step(plate, name + ".step")
    export_stl(plate, name + ".stl", tolerance=0.005, angular_tolerance=0.1)
    print("written", name)

# ---- 2D DXF (mm, origin at the rectangle's lower-left corner, Y up) ----------
# Heart drawn exactly as one closed polyline: straight sides from the tip and true
# clockwise arcs for the lobes. Each lobe is over 180 deg once the notch is deeper
# than the classic heart, and some DXF readers cap a polyline arc at a half circle,
# so each lobe is split into equal arcs of at most 90 deg (bulge = -tan(arc / 4)).
import ezdxf
cx, cy = RECT_W / 2, RECT_H / 2      # = U3
def hp(p): return (round(cx + p[0], 6), round(cy + p[1], 6))
N_ARC = math.ceil(math.degrees(H["sweep"]) / 90 - 1e-9)
bulge = -math.tan(H["sweep"] / N_ARC / 4)
def lobe(c, a0):       # N_ARC arc start points, going clockwise from angle a0
    return [(*hp((c[0] + H["R"] * math.cos(a0 - i * H["sweep"] / N_ARC),
                  c[1] + H["R"] * math.sin(a0 - i * H["sweep"] / N_ARC))), 0, 0, bulge)
            for i in range(N_ARC)]
a_cusp_R = math.atan2(H["cusp"][1] - H["cR"][1], H["cusp"][0] - H["cR"][0])
heart_verts = ([(*hp(H["tip"]), 0, 0, 0)]                 # tip -> left side: straight
               + lobe(H["cL"], H["phi_tL"])               # left lobe, from the side to the cusp
               + lobe(H["cR"], a_cusp_R)                  # right lobe, from the cusp to the side
               + [(*hp(H["tR"]), 0, 0, 0)])               # right side -> tip: straight

doc = ezdxf.new("R2010", setup=True)
doc.units = ezdxf.units.MM
doc.layers.add("OUTLINE", color=7)
doc.layers.add("HEART", color=1)
doc.layers.add("USB_RELIEF", color=5)
msp = doc.modelspace()
msp.add_lwpolyline([(0, 0), (RECT_W, 0), (RECT_W, RECT_H), (0, RECT_H)], close=True,
                   dxfattribs={"layer": "OUTLINE"})
msp.add_lwpolyline(heart_verts, format="xyseb", close=True, dxfattribs={"layer": "HEART"})
ux, uy = cx + USB_C[0], cy + USB_C[1]
msp.add_lwpolyline([(ux - USB_W / 2, uy - USB_H / 2), (ux + USB_W / 2, uy - USB_H / 2),
                    (ux + USB_W / 2, uy + USB_H / 2), (ux - USB_W / 2, uy + USB_H / 2)],
                   close=True, dxfattribs={"layer": "USB_RELIEF"})
out = f"{OUT_DIR}/JellyfishOrnament-heart-stencil.dxf"
doc.saveas(out)
print("written", out)

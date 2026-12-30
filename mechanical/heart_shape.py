"""Heart outline with an adjustable top notch.

The heart is two circular lobes that overlap at the top centre (a sharp cusp)
and two straight sides from the tip, each tangent to its lobe. Every edge is a
straight line or a single circular arc, so the outline is always round and
convex everywhere except the cusp and the tip. Moving the lobe centres apart
(and shrinking the lobes to keep the width) deepens the notch.

With notch = 0.343 mm at 4.0 x 3.657 mm this is exactly the classic heart
(a square turned 45 deg with a half circle on each upper side).
Coordinates: mm, Y up, origin at the centre of the bounding box.
"""
import math


def heart(width=4.0, height=3.657, notch=0.343):
    """Return the outline as a dict of points (x, y) and arc data.

    notch: depth of the cusp below the top of the lobes.
    """
    W = width / 2
    # lobes at (+-a, 0) with radius R; width fixes R = W - a, notch fixes a:
    #   notch = R - sqrt(R^2 - a^2)  ->  solve for a by bisection
    def depth(a):
        R = W - a
        return R - math.sqrt(max(R * R - a * a, 0.0))
    lo, hi = 0.0, W / 2 - 1e-9          # a < R keeps the lobes overlapping
    for _ in range(200):
        mid = (lo + hi) / 2
        lo, hi = (mid, hi) if depth(mid) < notch else (lo, mid)
    a = (lo + hi) / 2
    R = W - a
    cusp_y = math.sqrt(R * R - a * a)
    tip_y = R - height                  # lobe tops at y = R

    # left side: tangent from the tip to the left lobe (outer tangent point)
    cx, cy = -a, 0.0
    vx, vy = 0 - cx, tip_y - cy
    L = math.hypot(vx, vy)
    if L <= R:
        raise ValueError("tip is inside the lobe: make the heart taller or the notch shallower")
    base = math.atan2(vy, vx)
    off = math.acos(R / L)
    phi_t = base - off                  # outer tangent point (clockwise side)
    tL = (cx + R * math.cos(phi_t), cy + R * math.sin(phi_t))
    phi_c = math.atan2(cusp_y - cy, 0 - cx)
    # clockwise from the tangent point, over the top, to the cusp
    start = phi_t % (2 * math.pi)
    end = phi_c % (2 * math.pi)
    sweep = (start - end) % (2 * math.pi)
    mid_ang = start - sweep / 2
    mL = (cx + R * math.cos(mid_ang), cy + R * math.sin(mid_ang))

    # shift so the bounding box is centred on the origin
    y_off = -(R + tip_y) / 2
    sh = lambda p: (p[0], p[1] + y_off)
    mir = lambda p: (-p[0], p[1])
    tip, cusp = sh((0.0, tip_y)), sh((0.0, cusp_y))
    tL, mL, cL = sh(tL), sh(mL), sh((cx, cy))
    return dict(tip=tip, tL=tL, mL=mL, cusp=cusp, mR=mir(mL), tR=mir(tL),
                cL=cL, cR=mir(cL), phi_tL=start,          # lobe centres; left arc start angle

                sweep=sweep, R=R, a=a, notch=R - cusp_y,
                side_angle=math.degrees(math.atan2(tL[1] - tip[1], tL[0] - tip[0])))


if __name__ == "__main__":
    for n in (0.343, 0.5, 0.6, 0.7):
        h = heart(notch=n)
        print(f"notch {h['notch']:.3f}  lobe R {h['R']:.3f}  lobe centres +-{h['a']:.3f}  "
              f"arc {math.degrees(h['sweep']):.1f} deg  tip {h['tip']}  tangent {h['tL']}")

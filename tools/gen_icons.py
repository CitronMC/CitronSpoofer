#!/usr/bin/env python3
"""Flatten Lucide icon SVG paths into polylines and emit a C++ header.

ImGui cannot stroke an SVG path, and hand-approximating these read as wrong at 16 px. This flattens
the real paths once, offline, including curves and arcs, preserving each subpath and whether it
closes, because these glyphs are open strokes rather than filled outlines.

    python tools/gen_icons.py
"""
import math
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "include", "citron", "icons_path.h")

# Lucide, 24x24 box, stroke 1.8-2, round caps and joins.
# The copy glyph's front <rect x=9 y=9 w=12 h=12 rx=2> is written out as its equivalent path.
ICONS = [
    ("Copy", [
        "M11 9H19A2 2 0 0 1 21 11V19A2 2 0 0 1 19 21H11A2 2 0 0 1 9 19V11A2 2 0 0 1 11 9Z",
        "M5 15H4a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h9a2 2 0 0 1 2 2v1",
    ], []),
    ("Eye", [
        "M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7S2 12 2 12z",
    ], [(12.0, 12.0, 3.0)]),
    ("EyeOff", [
        "M10.7 5.1A10.4 10.4 0 0 1 12 5c6.5 0 10 7 10 7a17 17 0 0 1-2.2 3.1",
        "M6.6 6.6C3.6 8.6 2 12 2 12s3.5 7 10 7a9.7 9.7 0 0 0 5.4-1.6",
        "M9.9 9.9a3 3 0 0 0 4.2 4.2",
        "M2 2L22 22",
    ], []),
    ("Refresh", [
        "M21 12a9 9 0 0 0-9-9 9.75 9.75 0 0 0-6.74 2.74L3 8",
        "M3 3v5h5",
        "M3 12a9 9 0 0 0 9 9 9.75 9.75 0 0 0 6.74-2.74L21 16",
        "M16 16h5v5",
    ], []),
]

NUM = re.compile(r"[-+]?(?:\d*\.\d+|\d+)(?:[eE][-+]?\d+)?")
CMD = re.compile(r"([MmLlHhVvCcSsQqTtAaZz])")


def tokenize(d):
    out, parts = [], CMD.split(d)
    i = 1
    while i < len(parts):
        nums = [float(n) for n in NUM.findall(parts[i + 1])] if i + 1 < len(parts) else []
        out.append((parts[i], nums))
        i += 2
    return out


def cubic(p0, p1, p2, p3, steps):
    pts = []
    for i in range(1, steps + 1):
        t = i / steps
        u = 1 - t
        x = u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0]
        y = u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1]
        pts.append((x, y))
    return pts


def arc_points(x0, y0, rx, ry, rot, large, sweep, x1, y1, steps):
    if rx == 0 or ry == 0 or (x0 == x1 and y0 == y1):
        return [(x1, y1)]
    phi = math.radians(rot)
    cs, sn = math.cos(phi), math.sin(phi)
    dx2, dy2 = (x0 - x1) / 2.0, (y0 - y1) / 2.0
    x1p, y1p = cs * dx2 + sn * dy2, -sn * dx2 + cs * dy2
    rx, ry = abs(rx), abs(ry)
    lam = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry)
    if lam > 1:
        s = math.sqrt(lam)
        rx, ry = rx * s, ry * s
    num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p
    den = rx * rx * y1p * y1p + ry * ry * x1p * x1p
    co = math.sqrt(max(0.0, num / den)) if den else 0.0
    if large == sweep:
        co = -co
    cxp, cyp = co * rx * y1p / ry, -co * ry * x1p / rx
    cx = cs * cxp - sn * cyp + (x0 + x1) / 2.0
    cy = sn * cxp + cs * cyp + (y0 + y1) / 2.0

    def ang(ux, uy, vx, vy):
        dot = ux * vx + uy * vy
        n = math.hypot(ux, uy) * math.hypot(vx, vy)
        a = math.acos(max(-1.0, min(1.0, dot / n))) if n else 0.0
        return -a if ux * vy - uy * vx < 0 else a

    th0 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry)
    dth = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry)
    if not sweep and dth > 0:
        dth -= 2 * math.pi
    elif sweep and dth < 0:
        dth += 2 * math.pi

    pts = []
    for i in range(1, steps + 1):
        t = th0 + dth * (i / steps)
        ex, ey = rx * math.cos(t), ry * math.sin(t)
        pts.append((cs * ex - sn * ey + cx, sn * ex + cs * ey + cy))
    return pts


def flatten(d, csteps=10, asteps=8):
    """-> list of (points, closed). A new M starts a new subpath."""
    subs, cur, closed = [], [], False
    x = y = 0.0
    sx = sy = 0.0
    prev_c = None   # last cubic control point, for S/s
    prev_q = None   # last quadratic control point, for T/t

    def flush():
        nonlocal cur, closed
        if len(cur) > 1:
            subs.append((cur, closed))
        cur, closed = [], False

    for letter, n in tokenize(d):
        low, rel = letter.lower(), letter.islower()
        if low == "m":
            flush()
            for i in range(0, len(n), 2):
                x, y = (x + n[i], y + n[i + 1]) if rel else (n[i], n[i + 1])
                if i == 0:
                    sx, sy = x, y
                cur.append((x, y))
            prev_c = prev_q = None
        elif low == "l":
            for i in range(0, len(n), 2):
                x, y = (x + n[i], y + n[i + 1]) if rel else (n[i], n[i + 1])
                cur.append((x, y))
            prev_c = prev_q = None
        elif low == "h":
            for v in n:
                x = x + v if rel else v
                cur.append((x, y))
            prev_c = prev_q = None
        elif low == "v":
            for v in n:
                y = y + v if rel else v
                cur.append((x, y))
            prev_c = prev_q = None
        elif low == "c":
            for i in range(0, len(n), 6):
                c1 = (x + n[i], y + n[i + 1]) if rel else (n[i], n[i + 1])
                c2 = (x + n[i + 2], y + n[i + 3]) if rel else (n[i + 2], n[i + 3])
                p = (x + n[i + 4], y + n[i + 5]) if rel else (n[i + 4], n[i + 5])
                cur.extend(cubic((x, y), c1, c2, p, csteps))
                prev_c, (x, y) = c2, p
            prev_q = None
        elif low == "s":
            for i in range(0, len(n), 4):
                c1 = (2 * x - prev_c[0], 2 * y - prev_c[1]) if prev_c else (x, y)
                c2 = (x + n[i], y + n[i + 1]) if rel else (n[i], n[i + 1])
                p = (x + n[i + 2], y + n[i + 3]) if rel else (n[i + 2], n[i + 3])
                cur.extend(cubic((x, y), c1, c2, p, csteps))
                prev_c, (x, y) = c2, p
            prev_q = None
        elif low == "q":
            for i in range(0, len(n), 4):
                q = (x + n[i], y + n[i + 1]) if rel else (n[i], n[i + 1])
                p = (x + n[i + 2], y + n[i + 3]) if rel else (n[i + 2], n[i + 3])
                c1 = (x + 2.0 / 3 * (q[0] - x), y + 2.0 / 3 * (q[1] - y))
                c2 = (p[0] + 2.0 / 3 * (q[0] - p[0]), p[1] + 2.0 / 3 * (q[1] - p[1]))
                cur.extend(cubic((x, y), c1, c2, p, csteps))
                prev_q, (x, y) = q, p
            prev_c = None
        elif low == "t":
            for i in range(0, len(n), 2):
                q = (2 * x - prev_q[0], 2 * y - prev_q[1]) if prev_q else (x, y)
                p = (x + n[i], y + n[i + 1]) if rel else (n[i], n[i + 1])
                c1 = (x + 2.0 / 3 * (q[0] - x), y + 2.0 / 3 * (q[1] - y))
                c2 = (p[0] + 2.0 / 3 * (q[0] - p[0]), p[1] + 2.0 / 3 * (q[1] - p[1]))
                cur.extend(cubic((x, y), c1, c2, p, csteps))
                prev_q, (x, y) = q, p
            prev_c = None
        elif low == "a":
            for i in range(0, len(n), 7):
                rx, ry, rot, la, sw, dx, dy = n[i:i + 7]
                nx, ny = (x + dx, y + dy) if rel else (dx, dy)
                cur.extend(arc_points(x, y, rx, ry, rot, int(la), int(sw), nx, ny, asteps))
                x, y = nx, ny
            prev_c = prev_q = None
        elif low == "z":
            closed = True
            x, y = sx, sy
            flush()
    flush()
    return subs


def main():
    out = [
        "// Generated by tools/gen_icons.py -- do not edit by hand.",
        "//",
        "// Lucide glyphs (24x24 box), flattened from their SVG paths into polylines. Each subpath keeps",
        "// its own closed flag because these are open strokes, not filled outlines.",
        "#pragma once",
        "",
        "namespace citron::icons {",
        "",
        "struct Stroke { const float (*pts)[2]; int count; bool closed; };",
        "struct Circle { float cx, cy, r; };",
        "struct Glyph  { const Stroke* strokes; int strokeCount; const Circle* circles; int circleCount; };",
        "",
        "inline constexpr float kViewBox = 24.0f;",
        "inline constexpr float kStroke  = 1.9f;",
        "",
    ]
    total = 0
    for name, paths, circles in ICONS:
        subs = []
        for d in paths:
            subs.extend(flatten(d))
        for i, (pts, closed) in enumerate(subs):
            total += len(pts)
            out.append("inline constexpr float k%s_s%d[][2] = {" % (name, i))
            for px, py in pts:
                out.append("    { %.4ff, %.4ff }," % (px, py))
            out.append("};")
        out.append("inline constexpr Stroke k%s_strokes[] = {" % name)
        for i, (pts, closed) in enumerate(subs):
            out.append("    { k%s_s%d, %d, %s }," % (name, i, len(pts), "true" if closed else "false"))
        out.append("};")
        if circles:
            out.append("inline constexpr Circle k%s_circles[] = {" % name)
            for cx, cy, r in circles:
                out.append("    { %.4ff, %.4ff, %.4ff }," % (cx, cy, r))
            out.append("};")
            out.append("inline constexpr Glyph k%s{ k%s_strokes, %d, k%s_circles, %d };"
                       % (name, name, len(subs), name, len(circles)))
        else:
            out.append("inline constexpr Glyph k%s{ k%s_strokes, %d, nullptr, 0 };" % (name, name, len(subs)))
        out.append("")
    out += ["}  // namespace citron::icons", ""]
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out))
    print("wrote %s (%d icons, %d points)" % (OUT, len(ICONS), total))


main()

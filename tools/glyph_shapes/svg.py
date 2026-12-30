# Copyright (C) 2026 fyrlin
# SPDX-License-Identifier: GPL-3.0-or-later
"""Small, deliberately restricted KeyGlyph SVG sampler. Coordinates are complex x + yj."""
import math
import re
import xml.etree.ElementTree as ET
from collections import defaultdict
from itertools import pairwise

NUMBER = r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)"
TAU = math.tau
IDENTITY = (1, 1j, 0j)


def point(matrix, z):
    x, y, offset = matrix
    return offset + x * z.real + y * z.imag


def transform(matrix, text):
    while text.strip():
        m = re.match(r"\s*(translate|scale|rotate)\(([^()]*)\)\s*,?", text)
        if not m:
            raise ValueError(f"Unknown transform {text}")
        name, params = m.groups()
        v = list(map(float, params.replace(",", " ").split()))
        x, y, offset = matrix
        if name == "translate" and len(v) in (1, 2):
            matrix = x, y, point(matrix, complex(*v))
        elif name == "scale" and len(v) in (1, 2):
            matrix = x * v[0], y * v[-1], offset
        elif name == "rotate" and len(v) in (1, 3):
            center = complex(*v[1:])
            a = math.radians(v[0])
            c, s = math.cos(a), math.sin(a)
            x, y = x*c + y*s, y*c - x*s
            matrix = x, y, point(matrix, center) - x*center.real - y*center.imag
        else:
            raise ValueError(f"Bad transform {text}")
        text = text[m.end():]
    return matrix


def arc(center, radius, start=0, angle=TAU):
    # At most 5 degrees per segment. Include both ends.
    count = max(1, math.ceil(abs(angle) * 72 / TAU))
    return [center + radius * complex(math.cos(a), math.sin(a))
            for a in (start + angle*i/count for i in range(count+1))]


def rectangle(e):
    x, y, w, h = (float(e.get(k, 0)) for k in ("x", "y", "width", "height"))
    r = min(float(e.get("rx", 0)), w/2, h/2)
    if w <= 0 or h <= 0 or r < 0:
        raise ValueError("Invalid rectangle")
    corners = ((x+w-r, y+r), (x+w-r, y+h-r), (x+r, y+h-r), (x+r, y+r))
    path = []
    for i, center in enumerate(corners):
        path.extend(arc(complex(*center), r, (i-1)*TAU/4, TAU/4) if r else [complex(*center)])
    return [path + [path[0]]]


def paths(data):
    if re.sub(NUMBER + r"|[MHVLQaZ,\s]", "", data):
        raise ValueError("Unsupported SVG path command")
    tokens = re.findall(NUMBER + r"|[MHVLQaZ]", data)[::-1]
    result, op = [], None
    while tokens:
        if tokens[-1].isalpha():
            op = tokens.pop()
        if op == "Z" and result:
            result[-1].append(result[-1][0])
            op = None
            continue
        n = {"M": 2, "L": 2, "H": 1, "V": 1, "Q": 4, "a": 7}.get(op, 0)
        if not n or len(tokens) < n or (op != "M" and not result):
            raise ValueError("Malformed SVG path")
        v = [float(tokens.pop()) for _ in range(n)]
        if op == "M":
            result.append([complex(*v)])
            op = "L"  # following pairs are implicit lines
            continue
        line = result[-1]
        z = line[-1]
        if op == "L":
            line.append(complex(*v))
        elif op == "H":
            line.append(complex(v[0], z.imag))
        elif op == "V":
            line.append(complex(z.real, v[0]))
        elif op == "Q":
            control, end = complex(*v[:2]), complex(*v[2:])
            for t in (i/20 for i in range(1, 21)):
                line.append(z*(1-t)**2 + control*2*t*(1-t) + end*t*t)
        elif op == "a":
            r, ry, rot, large, sweep, dx, dy = v
            if r <= 0 or r != ry or abs(dx) != r or abs(dy) != r or (rot, large, sweep) != (0, 0, 1):
                raise ValueError("Only clockwise quarter circles are supported")
            center = z + complex(dx, dy) * (1+1j)/2
            line.extend(arc(center, z-center, 0, TAU/4)[1:])
    if not result:
        raise ValueError("Missing path data")
    return result


def prefix(line, progress):
    if not 0 <= progress <= 1:
        raise ValueError("Progress must be in [0,1]")
    if progress == 0:
        return []
    remaining = progress * sum(abs(b-a) for a, b in pairwise(line))
    part = [line[0]]
    for a, b in pairwise(line):
        length = abs(b-a)
        if remaining < length:
            part.append(a + (b-a)*remaining/length)
            break
        remaining -= length
        part.append(b)
    return part


def stroke(line, radius):
    # The pack uses round caps/joins, or smooth closed curves. All outlines
    # wind in the same direction, so the nonzero fill takes their union.
    for a, b in pairwise(line):
        if abs(b-a) > 1e-8:
            d = (b-a)*1j*radius/abs(b-a)
            yield [a-d, b-d, b+d, a+d]
    for z in line:
        yield arc(z, radius)


def rgb(color):
    if not re.fullmatch("#[0-9a-fA-F]{6}", color):
        raise ValueError(f"Expected an opaque RGB colour, got {color}")
    return tuple(bytes.fromhex(color[1:]))


def paint(pixels, outlines, matrix, color, gradients):
    """Scan nonzero-winding contours together, so letters keep their counters."""
    size = len(pixels)
    cuts = defaultdict(list)
    top, bottom = math.inf, -math.inf
    for outline in outlines:
        line = [point(matrix, z) for z in outline]
        a = line[-1]
        for b in line:
            lo, hi = (a, b) if a.imag < b.imag else (b, a)
            top, bottom = min(top, lo.imag), max(bottom, hi.imag)
            for y in range(max(0, math.ceil(lo.imag-.5)), min(size, math.ceil(hi.imag-.5))):
                x = lo.real + (hi.real-lo.real)*(y+.5-lo.imag)/(hi.imag-lo.imag)
                cuts[y].append((max(0, min(size, math.ceil(x-.5))), 1 if a == lo else -1))
            a = b
    gradient = gradients.get(color)
    solid = None if gradient else rgb(color)
    for y, row in cuts.items():
        fill = solid
        if gradient:
            t = (y+.5-top)/(bottom-top)
            fill = tuple(round(a+(b-a)*t) for a, b in zip(*gradient))
        winding = start = 0
        for x, direction in sorted(row):
            if not winding:
                start = x
            winding += direction
            if not winding:
                pixels[y][start:x] = [fill] * (x-start)


def parse(text):
    if "<!" in text.replace("<!--", ""):
        raise ValueError("No XML declarations or entities in input")
    root = ET.fromstring(text)
    for e in root.iter():
        e.tag = e.tag.removeprefix("{http://www.w3.org/2000/svg}")
    if root.tag != "svg":
        raise ValueError("Expected SVG")
    return root


def box(root):
    x, y, w, h = map(float, root.attrib["viewBox"].split())
    if not (w > 0 and h > 0):
        raise ValueError("Empty viewBox")
    return x, y, w, h


def draw(icon, size, ring=None, progress=0):
    """Sample a square cell, preserving aspect ratio. A ring expands the viewBox."""
    pixels = [[None] * size for _ in range(size)]
    x, y, w, h = box(icon if ring is None else ring)
    scale = size/max(w, h)
    matrix = scale, 1j*scale, complex((size-w*scale)/2-x*scale, (size-h*scale)/2-y*scale)
    gradients = {}

    def visit(e, parent, inherited):
        attrs = {
            "svg": {"width", "height", "viewBox", "fill"},
            "g": {"transform", "fill"},
            "path": {"d", "transform", "fill", "stroke", "stroke-width", "stroke-linecap", "stroke-linejoin",
                     "class", "pathLength", "stroke-dasharray", "stroke-dashoffset"},
            "rect": {"x", "y", "width", "height", "rx", "fill", "stroke", "stroke-width", "transform"}
        }
        if e.tag == "title":
            return
        if e.tag == "defs":
            for g in e:
                if (g.tag != "linearGradient" or len(g) != 2 or any(s.tag != "stop" for s in g)
                        or g.attrib != dict(id=g.get("id"), x1="0%", x2="0%", y1="0%", y2="100%")
                        or g[0].get("offset", "0") != "0" or g[1].get("offset") != "1"
                        or any(s.attrib.keys() - {"stop-color", "offset"} for s in g)):
                    raise ValueError("Expected a two-stop vertical face gradient")
                gradients["url(#" + g.attrib["id"] + ")"] = [rgb(s.attrib["stop-color"]) for s in g]
            return
        if e.tag not in attrs or e.attrib.keys() - attrs[e.tag]:
            raise ValueError(f"Unsupported SVG element or attributes on {e.tag}")
        local = transform(parent, e.get("transform", ""))
        fill = e.get("fill", inherited)
        if e.tag in ("svg", "g"):
            for child in e:
                visit(child, local, fill)
            return
        contours = rectangle(e) if e.tag == "rect" else paths(e.attrib["d"])
        if fill != "none":
            if fill in gradients and (e.tag != "rect" or local[0].imag or local[1].imag <= 0):
                raise ValueError("Only unrotated gradient rectangles are supported")
            paint(pixels, contours, local, fill, gradients)
        if e.get("stroke"):
            color = e.attrib["stroke"]
            if e.get("stroke-linejoin", "round") != "round" or e.get("stroke-linecap", "round") != "round":
                raise ValueError("Only round strokes are supported")
            if e.get("class") not in (None, "progress"):
                raise ValueError("Unsupported stroke class")
            if e.get("class") == "progress":
                if (len(contours) != 1 or e.get("pathLength") != "100" or e.get("stroke-dasharray") != "100"
                        or e.get("stroke-dashoffset", "0") != "0"):
                    raise ValueError("Unsupported hold path")
                contours = [prefix(contours[0], progress)]
                if progress == 1:
                    color = "#fffdf7"
            elif "stroke-dasharray" in e.attrib or "stroke-dashoffset" in e.attrib:
                raise ValueError("Only the progress ring can use dashes")
            radius = float(e.attrib["stroke-width"])/2
            paint(pixels, (poly for line in contours for poly in stroke(line, radius)), local, color, gradients)

    visit(icon, matrix, "#000000")
    if ring is not None:
        visit(ring, matrix, "none")
    return pixels

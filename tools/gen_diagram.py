#!/usr/bin/env python3
"""Generate docs/controls.svg, the README's picture of the Launch Control 3
with what each control does. Python standard library only.

    python3 tools/gen_diagram.py

The panel's layout is that of the diagrams of carve4 (same author).
"""
import os
from html import escape

W, H = 1290, 560
OX, OY = 262, 112                     # the controller's corner
PANEL_W, PANEL_H = 1000, 320
KNOB_X0, KNOB_DX, KNOB_Y, KNOB_R = 300, 88, (66, 154), 26
BUTTON_Y, BUTTON_W, BUTTON_H = 246, 72, 38
SCREEN = (30, 22, 192, 96)
NAV = {                               # x, y, width, label, arrow, in use
    "page up":    (40, 134, 60, "Page", "up", True),
    "page down":  (110, 134, 60, "Page", "down", True),
    "track left": (40, 176, 60, "Track", "left", True),
    "track right": (110, 176, 60, "Track", "right", False),
    "shift":      (40, 218, 60, "Shift", None, False),
    "mode":       (110, 218, 60, "Mode", None, False),
    "function":   (40, 260, 130, "Function", None, True),
}
NAV_H = 30

FONT = "Helvetica, Arial, 'DejaVu Sans', sans-serif"
CARD, PANEL, INK, SOFT = "#f4f4f5", "#1c1d20", "#202024", "#5a5a62"
KEY, KEY_OFF, LABEL, LABEL_OFF = "#3a3b41", "#27282c", "#e4e4e8", "#66666e"
ACCENT, LED = "#00917e", "#ff5000"    # the plugin's green; page 1's orange

# An example page: the LEDs are as bright as the values are high
KNOBS = [.5, .9, .2, .7, 1, .35, .6, .1, .3, .8, .55, 0, .75, .4, .95, .65]
GATES = [1, 0, 0, 1, 0, 0, 1, 0]

out = []


def rect(x, y, w, h, r, fill, more=""):
    out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" {more}/>')


def text(x, y, s, size, fill, anchor="middle", weight="normal", font=FONT):
    out.append(f'<text x="{x}" y="{y}" font-family="{font}" font-size="{size}" fill="{fill}" '
               f'text-anchor="{anchor}" font-weight="{weight}">{escape(s)}</text>')


def line(*points):
    d = " L ".join(f"{x} {y}" for x, y in points)
    out.append(f'<path d="M {d}" fill="none" stroke="{ACCENT}" stroke-width="2.5" '
               'stroke-linejoin="round" stroke-linecap="round"/>')


def outline(x, y, w, h, r=9, pad=5):
    rect(x - pad, y - pad, w + 2 * pad, h + 2 * pad, r, "none", f'stroke="{ACCENT}" stroke-width="2.5"')


def callout(x, y, title, lines, anchor="start", note=None):
    """The lines are one sentence; the note after them is a second one."""
    text(x, y, title, 20, ACCENT, anchor, "bold")
    for i, s in enumerate(lines):
        text(x, y + 23 + 21 * i, s, 17, INK, anchor)
    if note:
        text(x, y + 23 + 21 * len(lines), note, 17, SOFT, anchor)


def arrow(cx, cy, way, fill):
    turn = {"up": 0, "right": 90, "down": 180, "left": 270}[way]
    out.append(f'<path d="M {cx - 5} {cy + 4} L {cx} {cy - 5} L {cx + 5} {cy + 4} Z" fill="{fill}" '
               f'transform="rotate({turn} {cx} {cy})"/>')


def led_opacity(level):
    return round(0.15 + 0.85 * level * level, 2)


def controller():
    rect(OX, OY, PANEL_W, PANEL_H, 18, PANEL)
    x, y, w, h = SCREEN
    rect(OX + x, OY + y, w, h, 5, "#000", 'stroke="#3a3b41" stroke-width="2"')
    mono = "'DejaVu Sans Mono', Menlo, Consolas, monospace"
    text(OX + x + w / 2, OY + y + 41, "PAGE 1/3", 21, "#fff", font=mono)
    text(OX + x + w / 2, OY + y + 71, "KNB1 5.000V", 21, "#fff", font=mono)
    for i, level in enumerate(KNOBS):
        cx, cy = OX + KNOB_X0 + i % 8 * KNOB_DX, OY + KNOB_Y[i // 8]
        out.append(f'<circle cx="{cx}" cy="{cy}" r="{KNOB_R}" fill="#3e3f44"/>')
        out.append(f'<circle cx="{cx}" cy="{cy}" r="{KNOB_R - 5}" fill="#55565c"/>')
        text(cx, cy + 5.5, str(i + 1), 15, LABEL)
        rect(cx - 10, cy + KNOB_R + 8, 20, 6, 3, LED, f'opacity="{led_opacity(level)}"')
    for i, on in enumerate(GATES):
        x, y = OX + KNOB_X0 - BUTTON_W / 2 + i * KNOB_DX, OY + BUTTON_Y
        rect(x, y, BUTTON_W, BUTTON_H, 6, KEY)
        rect(x, y, BUTTON_W, BUTTON_H, 6, LED, f'opacity="{0.9 if on else 0.15}"')
        text(x + BUTTON_W / 2, y + 25, str(i + 1), 16, "#fff", weight="bold")
    for x, y, w, label, way, used in NAV.values():
        fill = LABEL if used else LABEL_OFF
        rect(OX + x, OY + y, w, NAV_H, 5, KEY if used else KEY_OFF)
        cx = OX + x + w / 2
        text(cx - (7 if way else 0), OY + y + 20, label, 14, fill)
        if way:
            arrow(cx + 21, OY + y + 15, way, fill)


def callouts():
    # Above: the screen and the knobs
    x, y, w, h = SCREEN
    outline(OX + x, OY + y, w, h)
    sx = OX + x + 20
    line((sx, OY + y - 5), (sx, 84))
    callout(sx - 5, 34, "SCREEN", ["page, and the last", "control touched"])
    x0, x1 = OX + KNOB_X0 - KNOB_R - 14, OX + KNOB_X0 + 7 * KNOB_DX + KNOB_R + 14
    outline(x0, OY + KNOB_Y[0] - KNOB_R - 8, x1 - x0, KNOB_Y[1] - KNOB_Y[0] + 2 * KNOB_R + 26, 16)
    line((x0 + 20, OY + KNOB_Y[0] - KNOB_R - 13), (x0 + 20, 84))
    callout(x0 + 15, 34, "KNOBS 1–16", ["the page's 16 CV outputs"],
            note="LEDs: the page's color, brighter as the value is higher")

    # Left: the buttons beside the knobs
    tx = 212
    px, py = OX + 40, OY + 134
    outline(px, py, 130, NAV_H, pad=3)
    line((px - 3, py + 15), (tx + 28, py + 15), (tx + 28, 163), (tx + 10, 163))
    callout(tx, 158, "PAGE", ["next / previous", "page"], "end")
    ty = OY + 176
    outline(px, ty, 60, NAV_H, pad=3)
    line((px - 3, ty + 15), (tx + 10, ty + 15))
    callout(tx, ty + 7, "HOLD", ["outputs stand still;", "changes come out", "when it ends"], "end")
    fy = OY + 260
    outline(px, fy, 130, NAV_H, pad=3)
    line((px - 3, fy + 15), (tx + 28, fy + 15), (tx + 28, 421), (tx + 10, 421))
    callout(tx, 428, "TEMP", ["try changes;", "values go back", "when it ends"], "end")

    # Below: the buttons
    x0, x1 = OX + KNOB_X0 - BUTTON_W / 2, OX + KNOB_X0 + 7 * KNOB_DX + BUTTON_W / 2
    outline(x0, OY + BUTTON_Y, x1 - x0, BUTTON_H)
    line((x0 + 20, OY + BUTTON_Y + BUTTON_H + 5), (x0 + 20, 462))
    callout(x0 + 15, 484, "BUTTONS 1–8", ["the page's 8 gate outputs, 10 V"],
            note="each momentary or toggle")


rect(0, 0, W, H, 16, CARD)
controller()
callouts()
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "controls.svg")
os.makedirs(os.path.dirname(path), exist_ok=True)
with open(path, "w") as f:
    f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}">\n'
            '<!-- generated by tools/gen_diagram.py -->\n' + "\n".join(out) + "\n</svg>\n")

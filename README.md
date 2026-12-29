# LC3

A VCV Rack plugin that turns a **Novation Launch Control 3** into pages of
knobs and buttons: 16 CVs and 8 gates per page.

- **LC3** connects to the controller and is page 1.
- **LC3+** is one more page. Attach it to the right of LC3, or of another
  LC3+, as many as you like.

## Controls

![The Launch Control 3 and what each control does](docs/controls.svg)

| Controller | What it does |
|---|---|
| Knobs 1–16 | the page's 16 CV outputs; the step size is a setting |
| Buttons 1–8 | the page's 8 gate outputs, 10 V |
| Page up / down | next / previous page |
| Function | Temp: see below |
| Track ◀ | Hold: see below |
| Track ▶, Shift | not used |

Each row of jacks is a column of the controller: upper knob, lower knob,
button. Pages that aren't on the controller keep their voltages, and a gate
held while the page changes ends when the button is released.

The bottom row has the same signals as polyphonic cables: knobs 1–8, knobs
9–16, and buttons 1–8.

Each page has its color, on the controller's LEDs and on the panel: an LED is
as bright as its knob is high, and never quite dark. The small screen shows
the page and the last control touched.

### Temp

**Function** turns Temp on: from then, changes are temporary. The knobs and
toggle buttons of **every** page are memorized, and return when Temp ends.
Momentary buttons aren't part of it: they follow the finger. The Function LED
is bright while Temp is on.

### Hold

**Track ◀** turns Hold on: the outputs of every page stand still while you
prepare new values, which the LEDs and the screen show. They all come out
together when Hold ends. Momentary buttons stay live.

Temp acts on the values and Hold on the outputs, so they combine. Prepare a
variation with both on, then end Hold to bring it in and Temp to go back; or
end Temp first, and nobody has heard a thing.

## Right-click menu

On every module:

- **Knob ranges**: 0–10, 0–5, 0–2, 0–1, ±1, ±2, ±5 or ±10 V, for all knobs, a
  row, or one. A knob keeps its voltage when its range changes, if it fits.
- **Knob steps**: how far one step goes, for all knobs, a row, or one. Coarse
  (range / 100), fine (range / 1000), ultrafine (0.001 V), or for 1 V/oct a
  semitone or a cent. A knob moves onto the new grid at its next turn.
- **Knob slew**: off, or 50 ms to 2 s for an output to glide to a new value,
  for all knobs, a row, or one. The screen and LEDs show where it is going.
  The end of Temp or Hold is always immediate.
- **Button modes**: momentary or toggle, for all buttons or one.
- **All 16 knobs on both poly outputs**: each carries 16 channels instead of 8.
- **Page color**: by page number, or fixed.

On LC3:

- **Temp**, **Hold**: each auto, momentary (on while held) or toggle (press for
  on, again for off). Auto, the default, is both: a tap turns it on until the
  next press; if a control moves while the button is held, it ends with the
  release.
- **Connect to Launch Control 3**

## Connecting

LC3 finds the controller by itself when it is added to a patch. It uses the
**DAW** port, not the MIDI one, and puts the device in DAW mode, which it
leaves when the module is removed or Rack closes. If the controller was
plugged in later, or unplugged, choose *Connect to Launch Control 3* in the
right-click menu, or pick the DAW ports on the panel.

## Patches

Instruments to play with the controller, in [`patches/`](patches). Each has
its controls written inside. Open one with *File > Open*, then choose your
device in its audio module.

| Patch | What it is |
|---|---|
| [simple_techno](patches/simple_techno.vcv) | An 8-step bass line, an 8-voice pad and drums, on two pages. Needs [Valley](https://library.vcvrack.com/Valley) for the reverb. |

## Building

    make install                # RACK_DIR = the Rack SDK's folder
    make -C test check          # offline test with a simulated controller
    uv run --script tools/gen_panel.py    # regenerate the panels
    python3 tools/gen_diagram.py          # regenerate the picture above

GitHub builds and tests every push, for Linux, Windows and macOS (x64 and
arm64). To release, set `version` in `plugin.json`, commit, and push the tag of
the same name; the release appears with all four packages attached:

    git tag -a v2.0.0 -m "Version 2.0.0"
    git push origin main v2.0.0

## License

GPL-3.0-or-later. Not affiliated with Novation. The panel typeface is
Montserrat (SIL OFL 1.1, see `tools/fonts/OFL.txt`).

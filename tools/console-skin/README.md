# Analog Desk skin

The console's Analog Desk skin is drawn from pre-rendered pictures in `Resources/ConsoleSkin`
(at 2x): knob filmstrips (61 positions), fader caps, lit switches, the VU face and bezel, and the
panel, fader plate, meter bridge and armrest textures.

To change the look, edit `parts.py` / `knobs2.py` / `make_assets.py` and run:

    python3 tools/console-skin/make_assets.py      # needs numpy, opencv-python, Pillow

`render_mockup.py` renders the whole desk as one picture, for trying ideas out.

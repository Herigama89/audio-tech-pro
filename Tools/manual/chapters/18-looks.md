tab: More
title: Looks and Themes
---
# Looks and Themes

**View > Theme...** changes how the whole app looks.

![The Theme panel](img/theme.jpg)

- **Theme for** - edit the mixer's theme (and the rest of the app), or give the editor, the toolbar or the MultiMeter a theme of its own.
- **Skin** - **Console** (the default, below), **Liquid Glass Dark** (smoked glass, amber highlights) or **Liquid Glass Light** (frosted white glass, blue highlights). The Liquid Glass skins use the dark fader caps, LED-ring knobs, the black compression meter on every strip and smooth meters. Settings from older versions switch to Liquid Glass.
- **Presets** - Default, Warm, Cool Blue, High Contrast, Soft Light, Studio White, Xenon, Pro Tools, Ableton and Dark VU: click one to try it.
- **Colours** - hue, lightness, contrast, text, accent, meters, grid; the locator and marker colours; how waveforms are coloured (the track's colour, your own colour, or a gradient).
- **Parts** - the **fader caps**, **knobs**, channel **keys** and **meters** whatever the skin (Xenon with black long-throw caps, say), an amber **VU meter** at the top of each mixer strip, and LED or smooth level meters.

![Xenon](img/look-xenon.jpg)

![White](img/look-white.jpg)

![Flat](img/look-flat.jpg)

## Console

![Console: the mixer](img/look-slate.jpg)

**Console** is Audio Terminal's own look, and the one it starts with: a hardware mixing console in brushed blue-grey metal.

- **Channel strips** - brushed-metal strips with a dark gap between them, each lit along its top and casting a shadow. Top to bottom: the channel number with its power and **EQ** keys, a small picture of the channel EQ's curve (click it to open the channel strip), **Setting**, the input, the **Inserts** and **Sends** (each headed), the output, **PRE**, **TAPE**, **TRN** (transients) and **WID** (width) each with its knob, the pan knob with its setting, **Solo** and **Mute**, **R**, **I** and the automation mode, then the fader with its meters and its level under it.
- **Knobs** - black knurled knobs raised off the panel with a soft shadow, a lit rim, a silver cap set into the top, a glossy highlight and a white pointer outlined in black. Two small dots mark the ends of the turn.
- **Faders** - a dark ridged cap with a white line across it, casting a long soft shadow, in a slot cut into the metal. The master's cap has a red line.
- **Meters** - two columns of LED segments in a black housing beside each fader: green, yellow near the top, red at 0 dB.
- **Keys** - grey hardware keys with a shadow; lit in their colour when on (**Solo** yellow, **Mute** red), with dark letters.
- **Slots** - the inserts, sends and other slots are glossy black windows with a shine across their top half; one in use has a green light.
- **Displays** - amber numbers on black (the position, tempo, levels).
- **The Tool Panel** - down the right of the tracks area: **Editor**, every tool in a list (click one to use it; the one in use is lit), and **Media**, which opens the **Browser**, the **Loop Browser** and the **Library**. **View > Show Tool Panel** shows or hides it (or click its X).
- **The master section** - in the middle of the channels, as on a console (half the channels to its left, half to its right; it scrolls with them), a column with four keys at the top: **Scope**, **Bus Comp**, **MultiMeter** and **LUFS**. Each shows or hides its part; when they don't all fit, the column scrolls.
  - **Stereo Scope** - the mix's stereo image.
  - **Bus Compressor** - the master bus compressor. At the top, the **compression meter**: a black glass face in a dark bezel with a screw under it, white ticks from 0 to 20 dB and a white needle. Under it, six silver knobs: **Threshold**, **Ratio** and **Attack**, then **Release**, **Make-up** and **Mix**, its gain reduction as a slim amber bar beside them, how much it's taking off now (**GR**) and the most in the last 2 seconds (**max**), the compressor chooser, and **COLOR**, **Grit** and **IN**.
  - **MultiMeter** - the spectrum, the correlation (-1 out of phase, +1 mono), and the peak and RMS of each side.
  - **Loudness** - momentary, short-term and integrated LUFS, the loudest peak, the loudness range, and a history against -14 LUFS (double-click it to start measuring again).
  - **Master Vol** - the big ring knob at the foot is the master fader: turning it moves the master strip's fader, and moving the fader turns it. Drag up and down (Shift for finer steps), double-click for 0 dB.

![Console: the tracks](img/look-slate-tracks.jpg)

## Window layout

- **View > Show All Panels / Hide All Panels**.
- **Show Control Bar**, **Show Toolbar**, **Show Status Bar**, **Show Track Headers**, **Show Input and Output Meters**.
- **View > Show Inserts in Edit Window** and **Show I/O in Edit Window** - each track's insert slots, input and output beside its header.
- Open the **mixer** (`Cmd/Ctrl+2`) and the **editor** (`Cmd/Ctrl+4`) in their own windows to use a second screen.
- **Draw with the Graphics Card** - the window is drawn by the graphics card: smoother meters and scrolling with many tracks. On a Mac with a screen faster than 60 Hz (a 120 Hz or 144 Hz display) the app turns this off by itself after starting, so it is drawn by macOS at the screen's full rate; choose it again here to keep it on.

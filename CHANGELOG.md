# Changelog

## 0.1.0 (2026-12-08)

First version under version control. It covers development to date:

### Scope
- Two-channel continuous-ADC scope with min/max columns, timebases from 1 ms to 5 s/div, and
  AUTO/NORM/ROLL modes with pre-trigger.
- Touch UI: timebase swipe, edge swipes for V/div, trigger and position drags, and bottom-bar
  channel controls.
- Ported from the ES3C28P (2.8", ILI9341) to the ES3C40P (4.0", ST7796, 480x320).
- DMA display pipeline on the second core at 80 MHz SPI, about 30 fps.
- Settings saved in NVS, restored at power-up (RUN/STOP always starts in RUN).
- Trigger line and trigger-point marker in half-bright magenta.

### Visualizers
- 15 visualizers.
- Feedback effects share a mesh warp engine, with bilinear sampling, anti-aliased lines and a 2x
  upscale in the display task.
- Swipe navigation, with touch debouncing.

### Inputs
- SIM TEST and SIM MUSIC generators, and the board microphone (ES8311) as CH1 or CH2.

### Hardware design
- Input stage, power, schematic, assembly diagram, BoM and Digi-Key BoM for rev 0.3.

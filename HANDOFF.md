# synthdata: handoff (2026-12-08)

Eurorack 2-channel scope module on an ESP32-S3 touch display board, behaving much like the Mordax DATA
scope, plus a Winamp-style music visualizer mode. Touch-only UI. The firmware runs on hardware;
the analog front end and panel are designed but not built (Digi-Key order pending).

## Hardware

- **Board:** ES3C40P (ESP32-S3 N16R8). 4.0" IPS ST7796S 480x320 on SPI pins 10-13 (DC 46, BL 45).
  FT6336U touch at I2C 0x38 (SDA 16, SCL 15, RST 18, INT 17). ES8311 codec at I2C 0x18 on the same
  bus, I2S on MCLK 4 / BCLK 5 / WS 7 / DIN 6 / DOUT 8. Speaker amp enable GPIO1, active low (kept off).
  The data pack is in `hardware/4.0inch_IPS_ESP32-S3_ST7796_ES3C40P_V1.0/`.
  - It replaced the original ES3C28P (2.8" ILI9341, 320x240) mid-project for the bigger screen.
- **Connected on:** COM17.
- **Inputs:** CH1 = GPIO2 (ADC1_CH1), CH2 = GPIO3 (ADC1_CH2). Board sockets P3-1 / P3-2. 5 V goes in
  on P2-1, GND on P2-2, 3V3 comes out on P4-1. All three sockets are 1.25 mm 4-pin.
- **Front end** (per channel, designed): an inverting op-amp, gain -0.14 (100k in, 14k feedback,
  560 pF anti-alias), 1.40 V bias, rail-to-rail op-amp on 3.3 V. That maps ±10 V to about
  0.2-3.0 V. Then 1k + BAT54S clamp + 1 nF at the pin. Software undoes the inversion with
  `mvToVolts`; per-channel `Cal` values are captured on the module (CALIBRATE mode) and kept in NVS
  key "cal", apart from the settings struct.
- **Power:** +12 V through reverse protection to a TSR-style 12->5 V buck, into P2-1. USB is safe
  while rack-powered, because D8 on the board blocks back-feed.
- **Panel:** 24 HP (the module is mounted landscape).
- **Jacks:** Tensility 54-00080 (839-54-00080-ND). Panel mount with solder eyelets, so they need a
  9.5 mm panel hole, not the eurorack-standard 6 mm.
- **Design files:** `design/schematic.py` -> schematic.svg, `design/assembly.py` -> assembly.svg
  (run with any python), `design/BOM.md`, and `design/digikey_bom.csv` (Digi-Key part numbers;
  rows marked ⚠ are unverified).

## Build and flash

```
~/.platformio/penv/Scripts/pio.exe run -e esp32s3 -t upload
```

- **Serial:** 115200 on COM17. Once a second it prints `NN fps  CH1 pin .. mV = .. V (S/s) ...`
  (the calibration readout).
- **Serial bench commands:**
  - `v1`..`v15` picks a visualizer; `v0` returns to the scope.
  - `s0`..`s4` sets SIM off / TEST / MUSIC / MIC CH1 / MIC CH2.
- **Host tests:** `test/test_scope` needs gcc on the PC, which isn't installed. They have never run.
- **Gotcha:** writing C++ through a bash heredoc turns `\n` inside string literals into real
  newlines, which breaks the build. Fix those lines with the Edit tool.

## Code map

| File | What |
|---|---|
| `src/main.cpp` | Sampling task, scope render, touch UI, visualizer loop, settings save/restore, serial commands |
| `src/st7796.h` | Adafruit_SPITFT subclass with the vendor init sequence (used only to init the panel) |
| `src/lcd_dma.h` | Display task on core 0: DMA frame push at 80 MHz; ring offsets, fade-back, 2x upscale, overlay composite |
| `src/vis.h` | All 15 visualizers, the feedback warp engine, and the `VIS[]` table |
| `src/mic.h` | ES8311 setup over Wire, I2S RX at 32 kHz, resampler to ~40 kHz |
| `lib/scope/scope.h` | Pure scope logic: buckets, timebases, AC filter, trigger state machine |
| `lib/vis/visfft.h` | Radix-2 FFT, 48 log bands, smoothing |
| `lib/vis/sim.h` | SIM TEST / SIM MUSIC signal generators and the SimMode enum |

## Key decisions

- **Two channels**, overlaid on one graticule (CH1 yellow, CH2 cyan), ±10 V fixed range, 40 kS/s
  per channel by continuous ADC DMA. Slow timebases show min/max per column.
- **Timebase** 1 ms .. 5 s/div. 10 divisions x 48 px across, 12 divisions x 23 px down.
- **Trigger modes:** AUTO / NORM / ROLL. Rising edge only. The trigger point sits 1 division from
  the left, so pre-trigger samples are visible.
- **Default** 1 V/div, so ±6 V fits.
- **Touch UI** (no pot; the GPIO14 pot fallback was never needed):
  - Top bar: tap −/+ for timebase, tap the mode label (AUTO -> NORM -> ROLL -> VIS), tap T1/T2 for
    trigger source, tap RUN/STOP to toggle, long-press RUN/STOP to cycle SIM/MIC.
  - Trace area:
    - Horizontal swipe changes the timebase.
    - Vertical swipe in the left/right sixth scales CH1/CH2 V/div in 0.1 steps over 0.1-2 V;
      swipe up = more V/div.
    - Vertical drag near the trigger line moves the trigger level; elsewhere it moves the
      nearest trace.
    - A centre swipe for both channels was tried and reverted at the user's request.
  - Bottom bar, using its full 24 px height: the left third is CH1 and the right third CH2. Tap for
    the next V/div preset, long-press to toggle AC/DC; the middle third toggles the readouts
    between min..max and Vpp.
    - AC coupling is software only (a high-pass filter); the front end stays DC-coupled.
    - Channel hide (double tap) was removed: the 12 px strips it used were too small to hit.
- **Trigger line and trigger-point triangle:** both half-bright magenta (0x780F).
- **USB CDC:** `Serial.setTxTimeoutMs(0)` is required. Without it, prints block when no PC is
  reading, and touch stops working.
- **Touch release** is debounced by 80 ms, because the FT6336 drops reports mid-swipe. Visualizer
  gestures: tap or swipe right = next, swipe left = previous, long press = back to the scope.
  Drags of 20-50 px are ignored.
- **Display pipeline:**
  - Two 300 KB PSRAM frame buffers; the display task sends one by DMA while the loop draws the next.
  - Scope ~29 fps; every visualizer 26-30 fps. 30 fps is the 80 MHz link ceiling.
  - The 80 MHz panel clock was checked visually and looks clean.
- **Visualizer order:** Milkdrop, Milkdrop Duo, Milkdrop Tre, Spectrum, 3D Grid, 3D Bars, XY,
  Waterfall, Spectrogram, Superscope (AVS-style), Swirl (Geiss), Flow (G-Force/WhiteCap),
  Tunnel (Goom), Stereo Field (Synaesthesia), Particles (Magnetosphere).
  - The user chose to keep these style names, not the products' names.
  - Feedback effects (the Milkdrops, Superscope, Swirl, Flow, Tunnel, Particles, 3D Bars) draw at
    240x160 into internal RAM, and the display task scales them up 2x with bilinear filtering.
  - XY, Waterfall, Spectrogram and Stereo Field stay full resolution, drawn in place. The display
    task applies the ring offset and does the fade.
  - The visualizer name is composited by the display task, so it never sticks in the image.
- **Visualizer tuning the user asked for:**
  - 3D Grid's dark tiles are barely visible (value 0.07).
  - 3D Bars has no axis lines; height = sqrt(CH1 band x CH2 band).
  - Milkdrop Tre: CH1 level drives the zoom, CH2 level the spin, both eased.
  - Tunnel: lines at 35% and 65% of the height, fade 30/32.
  - Particles cycles big bang -> crunch (gravity ramps back in over 5 s, re-bangs when the clump
    spread is under 15 px, force constant 20, ~13-31 s cycles). The user will retune it once
    they've heard it with real music.
  - Anti-aliasing on the feedback effects: bilinear warp, Wu lines, smooth upscale.
- **Inputs for development:** SIM TEST (CH1 200 Hz sine, CH2 100 Hz saw, ±5 V) and SIM MUSIC
  (a 2-bar 120 BPM loop) are synthesised outside the sample-task lock.
  - MIC CH1/CH2 use the board microphone in place of that one channel. Software gain is 16x; the
    user confirmed the level is good.
- **Settings in NVS** (`Preferences`, namespace "scope", key "s", `Settings` struct with a version
  byte): saved 5 s after the last change, restored at boot. RUN/STOP isn't saved; it always starts
  in RUN.

## History (condensed)

1. **First scope** on the ES3C28P: one channel, polled reads. Then the plan for 2 channels, a touch
   UI and DATA-like behaviour; front end and power designed; schematic, assembly diagram and BoM
   generated.
2. **Switched to the ES3C40P:**
   - Ported to the ST7796 and widened the graph.
   - Fixed the touch mapping; fixed touch freezing (Serial TX timeout).
   - Added edge swipes for V/div (direction flipped on request; a centre swipe was added, then
     reverted).
   - Schematic and BoM revised for the new board's connectors.
   - Speaker amp turned off.
   - Digi-Key BoM written; the jacks became the Tensility 54-00080.
3. **Visualizer mode:**
   - Five first (Spectrum, Milkdrop, Spectrogram, XY, 3D Grid), then Waterfall, Milkdrop Duo and
     Tre, and 3D Bars.
   - Reordered; then the six Winamp-era-inspired ones.
   - Swipe navigation added, with debounce and direction fixes.
4. **Performance:**
   - 40 -> 80 MHz SPI (10 -> 14 fps).
   - DMA double buffering on core 0 (31 fps).
   - Packed RGB565 bilinear warp; O2 for vis.h.
   - Upscale moved into the display task.
   - SIM synthesis moved out of the sample-task critical section; that was what held the display
     task back.
   - 3D Bars at half resolution with back-face culling (11 -> 30 fps).
   - Ring buffers, fade-back and overlay compositing in the display task (keep-frame visualizers
     21 -> 26-30 fps).
5. **SIM inputs, MIC input, NVS settings;** trigger marker colours.

## Open items

- Front end and power are built and both channels work (2026-12-22; faults found: missing VB link,
  solder bridge row 23/24). Calibrate each channel on the module: CALIBRATE mode, 0 V then +5 V
  (see README). Open-jack pins read ~1525 mV before calibration.
- Confirm the pin 1 orientation of the 1.25 mm board sockets, and the buck's pin order.
- ⚠ Digi-Key part numbers still unverified: R8, R3/R4, C3/C4, R5/R6 (see BOM.md).
- The assembly diagram's jack wiring notes still assume generic jacks; update them for the
  Tensility eyelets.
- Install gcc and run `pio test -e native`, including the FFT test.
- Retune Particles once heard with real music.
- With nothing connected, the CH2 reading moved to ~35 mV after the mic started; recheck it once
  real inputs are connected.
- Not built: falling-edge trigger, XY scope mode (distinct from the XY visualizer), tuner.

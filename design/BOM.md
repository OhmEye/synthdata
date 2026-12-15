# BoM: Eurorack scope, power + input front end (rev 0.3, through-hole, 2026-12-08)

Matches [schematic.svg](schematic.svg) (regenerate with `python design/schematic.py`) and
[assembly.svg](assembly.svg), the perfboard layout (regenerate with `python design/assembly.py`).
For ordering, [digikey_bom.csv](digikey_bom.csv) uploads straight into Digi-Key's BOM Manager.
Quantities are for **one module**. Not included: the ESP32-S3 display board (ES3C40P, 4.0" 480x320).
Every part is through-hole so the build can go on perfboard (and later become a kit).

**DK PN status:** ✓ = confirmed on a Digi-Key listing (2026-12-04 / 2026-12-08). ⚠ = follows Digi-Key's numbering
for that maker's series, or was reported by a parts aggregator, but I didn't see it on a Digi-Key listing:
confirm by MPN. CT = cut tape.

| Ref | Qty | Value / function | Package | Manufacturer | MPN | Digi-Key PN | |
|---|---|---|---|---|---|---|---|
| **Board** | | | | | | | |
| PB1 | 1 | Perfboard, breadboard layout, 30 rows, 4 power rails, plated, 3 × 3 mm mounting holes | 81.3 x 50.8 mm | DigiKey Standard | DKS-SOLDERBREAD-02 | DKS-SOLDERBREAD-02-ND | ✓ |
| **Power** | | | | | | | |
| J1 | 1 | Eurorack power header, 2x5 shrouded, 2.54 mm | THT | Sullins | SBH11-PBPC-D05-ST-BK | S9169-ND | ✓ |
| D1 | 1 | Reverse-polarity Schottky, 40 V 1 A | DO-41 axial | onsemi | 1N5819RLG | 1N5819RLGOSCT-ND | ✓ |
| U1 | 1 | 12 → 5 V buck, 1 A, 7805 pinout | SIP-3 | Traco Power | TSR 1-2450 | 1951-2747-ND | ✓ |
| C1, C2 | 2 | 10 µF 25 V X5R (buck in/out) | radial, 5 mm | TDK | FG28X5R1E106MRT06 | 445-181284-1-ND | ✓ |
| **Bias (VB = 1.40 V)** | | | | | | | |
| R7 | 1 | 10.0 kΩ 1% ¼ W metal film | axial | Yageo | MFR-25FBF52-10K | 10.0KXBK-ND | ✓ |
| R8 | 1 | 7.32 kΩ 1% ¼ W metal film | axial | Yageo | MFR-25FBF52-7K32 | 7.32KXBK-ND | ⚠ |
| C5 | 1 | 10 µF 25 V X5R | radial, 5 mm | TDK | FG28X5R1E106MRT06 | (as C1) | |
| **Input channels (x2)** | | | | | | | |
| U2 | 1 | Dual op-amp, rail-to-rail I/O, 1 MHz | DIP-8 | Microchip | MCP6002-I/P | MCP6002-I/P-ND | ✓ |
| XU2 | 1 | DIP-8 socket, 0.3" | THT | On Shore | ED08DT | ED3044-5-ND | ✓ |
| C8 | 1 | 100 nF 50 V X7R (U2 decoupling) | radial, 5 mm | TDK | FG28X7R1H104KNT06 | 445-173588-1-ND | ✓ |
| R1, R2 | 2 | 100 kΩ 1% ¼ W (input) | axial | Yageo | MFR-25FBF52-100K | 100KXBK-ND | ✓ |
| R3, R4 | 2 | 14.0 kΩ 1% ¼ W (feedback) | axial | Yageo | MFR-25FBF52-14K | 14.0KXBK-ND | ⚠ |
| C3, C4 | 2 | 560 pF 50 V C0G (anti-alias) | radial, 5 mm | TDK | FG28C0G1H561JNT06 | 445-173504-1-ND | ⚠ |
| R5, R6 | 2 | 1.00 kΩ 1% ¼ W (ADC series) | axial | Yageo | MFR-25FBF52-1K | 1.00KXBK-ND | ⚠ |
| C6, C7 | 2 | 1 nF 100 V C0G (ADC hold) | radial, 5 mm | TDK | FG28C0G2A102JNT06 | 445-173524-1-ND | ✓ |
| D2–D5 | 4 | Schottky clamp, 30 V 200 mA, 0.5 µA leakage | DO-35 axial | Vishay | BAT43-TAP | 112-BAT43-TAPCT-ND | ✓ |
| J3, J4 | 2 | 3.5 mm mono jack, panel mount, solder eyelets, M9x0.75 thread, nut + lockwasher | panel | Tensility | 54-00080 | 839-54-00080-ND | ✓ |
| (J3, J4 alt) | 2 | 3.5 mm mono jack, eurorack standard | THT | Thonk | Thonkiconn PJ398SM | not stocked by Digi-Key | |
| **Power cable (16 → 10 pin, make one)** | | | | | | | |
| P1 | 1 | IDC socket, 16 pos, 2x8, 2.54 mm, keyed (bus end) | IDC | 3M | 89116-0001 | MSC16A-ND | ✓ |
| P2 | 1 | IDC socket, 10 pos, 2x5, 2.54 mm, keyed (module end, mates J1) | IDC | 3M | 89110-0001 | MSC10A-ND | ✓ |
| W10 | 1 ft | Ribbon cable, 10 conductor, 1.27 mm, 28 AWG, grey with red pin-1 marker | flat | 3M | 3365/10 | MC10G-1-ND (1 ft) | ⚠ |
| **Board leads (to the display board's 1.25 mm sockets)** | | | | | | | |
| W11 | 1 | Cable, 4 pos, 1.25 mm PicoBlade socket both ends, 150 mm: cut in half for two leads | — | Molex | 0151340402 | WM15258-ND | ✓ |
| **Optional** | | | | | | | |
| RV1 | 0 (DNP) | 10 kΩ linear pot, timebase fallback | 9 mm vertical | TBD | TBD | TBD | |

## Notes

- **Perfboard:** the DKS-SOLDERBREAD-02 has the same layout as a half-size solderless breadboard. That means the
  bench prototype can be built on a breadboard using exactly the hole positions in `assembly.svg`, then moved
  across part by part. At 81.3 x 50.8 mm it sits behind the display board on M3 standoffs through its three
  3 mm mounting holes (H1–H3, on the centre line, 35.56 mm apart). The layout keeps a 6.6 mm circle around
  each hole clear, and `assembly.py` checks that. Leave about 25 mm of depth for the header and ribbon
  plug.
- **Clamp diodes:** the SMD BAT54S is replaced by two BAT43 per channel. D2/D4 clamp to 3V3 and D3/D5 clamp
  to GND. The BAT85 is end-of-life, so it's not used.
- **10 µF capacitors:** the FG28 radial ceramic (445-181284-1-ND) was out of stock with a 24-week lead time in
  some Digi-Key regions on 2026-12-08. Any 10 µF ≥ 16 V
  radial part works. A 10 µF 25 V electrolytic is fine for C1, C2 and C5 if you mind the polarity.
- **Jacks:** the Tensility 54-00080 is wired to the perfboard (W6–W9), not board-mounted. It takes a
  1.0–4.8 mm panel, so it suits a 3 mm panel, but it needs a **9.5 mm panel hole** (listed 9.2–10.5 mm),
  not the 6 mm eurorack-standard hole. A Thonkiconn (6 mm hole) only fits panels up to about 2 mm. The design
  needs no switch contact: an unplugged input reads 0 V through the inverting stage.
- **R7/R8 tolerance** only shifts the 0 V point. The per-channel calibration in firmware removes it.
- **Power cable:** Digi-Key doesn't sell a ready-made eurorack 16-to-10 cable; Thonk, Tindie sellers and
  most synth shops do, for a few dollars. To make one:
  1. Cut about 25 cm of the 10-way ribbon square.
  2. In the 16-pin socket, align the red-marked wire with pin 1 (the triangle on the socket) so the ribbon
     fills pins 1–10. Pins 11–16 (+5 V, CV, gate) stay empty, which is fine because this module doesn't use them.
  3. Fit the 10-pin socket at the other end, red wire to its pin 1 as well.
  4. Press each socket closed evenly in a bench vise between two flat pieces of wood (or an IDC crimp tool)
     until the cover latches.
  5. Check before plugging in: with a meter, the red wire must reach pin 1 at both ends, and no two
     neighbouring pins may be shorted. Red stripe goes to −12 V on the bus and to row 3 on J1.
- **Not in this BoM:** the front panel,
  standoffs and screws, hookup wire (22–26 AWG solid for links, stranded for the panel wires), and the RV1 knob.
- **Display board connections (ES3C40P):** three 4-pin 1.25 mm sockets.
  - P2 (UART): pin 1 = 5 V in, pin 2 = GND. The board's Q5 passes P2-1 onto its 5 V rail.
  - P3 (expansion IO): pin 1 = GPIO2 (CH1), pin 2 = GPIO3 (CH2), pin 3 = GPIO14 (RV1, if fitted).
  - P4 (I2C): pin 1 = 3V3 out, pin 2 = GND.
  - Leads: the board ships with one 1.25 mm → 2.54 mm Dupont lead; W11 cut in half gives two more.
    Solder the cut ends to the perfboard. "MX1.25" sockets are usually PicoBlade-compatible, but check the
    fit before cutting. Match pin 1 to the board's silkscreen.
- **USB while rack-powered** is safe: the board feeds USB VBUS to its 5 V rail through Schottky D8, so the
  rack's 5 V can't back-feed the PC.
- **Power budget:** the board draws about 240 mA at 5 V with only the display on (spec sheet). Through the
  buck that's roughly 115 mA from +12 V, plus a few mA for the front end. −12 V and +5 V bus: 0 mA.
- **Panel width:** the ES3C40P is 112 x 61 x 10.8 mm, mounted landscape, so it needs a **24 HP** panel
  (121.9 mm). The display's active area is 83.5 x 55.7 mm.

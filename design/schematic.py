"""Draws design/schematic.svg (front end + power for the eurorack scope).

Regenerate:  python -m pip install schemdraw   then   python design/schematic.py
Ref designators and values must match design/BOM.md.
"""
import os
import schemdraw
import schemdraw.elements as elm

schemdraw.use('svg')
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'schematic.svg')
RAIL, SIG, NOTE = '#c0392b', '#1f4e9a', '#555555'


def net(at, name, left=False, color=SIG):
    """Short stub ending in an open dot + net name: same name = same wire."""
    ln = elm.Line().at(at).length(0.6)
    ln = ln.left() if left else ln.right()
    elm.Dot(open=True).at(ln.end)
    elm.Label().at(ln.end).label(name, loc='left' if left else 'right', color=color, fontsize=11)


def supply(at, name):
    elm.Vdd().at(at).label(name, color=RAIL, fontsize=10)


def channel(x, y, n, refs, pins, adc_net, gpio_note):
    """One inverting attenuator: ±10 V at the jack -> ~3.0..0.2 V at the ADC pin."""
    Rin, Rf, Cf, Rs, Cs, D, J, U = refs
    op = elm.Opamp(leads=True).right().anchor('in1').at((x, y))
    elm.Label().at((op.center[0] + 0.6, op.center[1] - 1.5)).label(f'{U}  MCP6002', fontsize=10)
    for anchor, pin, dy in (('in1', pins[0], 0.25), ('in2', pins[1], -0.25), ('out', pins[2], 0.25)):
        p = op.absanchors[anchor]
        elm.Label().at((p[0] - 0.25 if anchor != 'out' else p[0] + 0.25, p[1] + dy)).label(pin, fontsize=8, color=NOTE)

    # Input: jack tip -> Rin -> inverting input
    elm.Dot().at(op.in1)
    rin = elm.Resistor().at(op.in1).left().length(3).label(f'{Rin}\n100k', loc='top', fontsize=10)
    jl = elm.Line().at(rin.end).left().length(1.5)
    jack = elm.AudioJack().right().anchor('tip').at(jl.end)  # body left, tip top-right, sleeve bottom-right
    elm.Label().at((jl.end[0] - 1.2, jl.end[1] + 0.6)).label(f'{J}  IN {n}  (3.5 mm)', fontsize=10, color=SIG)
    elm.Line().at(jack.sleeve).right().length(0.5)
    elm.Ground()

    # Feedback: Rf parallel Cf, out -> inverting input
    fx = op.out[0]
    elm.Line().at(op.in1).up().length(1.25)
    rf = elm.Resistor().right().tox(fx).label(f'{Rf}  14.0k', loc='top', fontsize=10)
    elm.Line().down().toy(op.out)
    elm.Dot().at(op.out)
    elm.Dot().at((op.in1[0], op.in1[1] + 1.25))
    elm.Dot().at(rf.end)
    elm.Line().at((op.in1[0], op.in1[1] + 1.25)).up().length(1.5)
    elm.Capacitor().right().tox(fx).label(f'{Cf}  560p C0G', loc='top', fontsize=10)
    elm.Line().down().toy(rf.end)

    # Non-inverting input sits at VB (1.40 V)
    net(op.in2, 'VB', left=True, color=RAIL)

    # Output: series R, hold cap, clamp diodes, to the ESP32 pin
    rs = elm.Resistor().at(op.out).right().length(2.5).label(f'{Rs}\n1.00k', loc='top', fontsize=10)
    node = rs.end
    elm.Dot().at(node)
    elm.Capacitor().at(node).down().length(2).label(f'{Cs}\n1n C0G', loc='bottom', fontsize=10)
    elm.Ground()
    w = elm.Line().at(node).right().length(1.8)
    elm.Dot().at(w.end)
    elm.Schottky().at(w.end).up().length(1.6)
    supply(elm.Line().up().length(0.2).end, '+3V3')
    elm.Line().at(w.end).down().length(0.01)
    elm.Schottky().at(w.end).down().length(1.6).reverse()
    elm.Ground()
    elm.Label().at((w.end[0] + 0.5, w.end[1] + 1.0)).label(f'{D}  BAT43', fontsize=10, halign='left')
    o = elm.Line().at(w.end).right().length(3.2)
    net(o.end, adc_net)
    elm.Label().at((o.end[0] - 0.2, o.end[1] - 0.35)).label(gpio_note, fontsize=9, color=NOTE, halign='right')


with schemdraw.Drawing(file=OUT, show=False) as d:
    d.config(unit=2.5, fontsize=11, font='Arial')

    elm.Label().at((0, 4.2)).label('Eurorack scope: power + input front end   (rev 0.3 through-hole, ES3C40P, 2026-12-08)',
                                   fontsize=15, halign='left')
    elm.Label().at((0, 3.4)).label('Wires that end in the same net name (open dot) are connected.  '
                                   'Values and parts: design/BOM.md',
                                   fontsize=10, color=NOTE, halign='left')

    # ---------------- Power ----------------
    elm.Label().at((0, 2.2)).label('POWER', fontsize=12, halign='left', color=NOTE)
    # Ic lists pins bottom-up: GND at the bottom so its ground symbol crosses nothing.
    j1 = elm.Ic(pins=[elm.IcPin(name='GND', pin='3-8', side='right'),
                      elm.IcPin(name='−12V', pin='1,2', side='right'),
                      elm.IcPin(name='+12V', pin='9,10', side='right')],
                size=(2.2, 2.4)).at((0, -1.6)).label('J1  Eurorack 2x5 power', loc='top', fontsize=10)
    elm.NoConnect().at(j1.absanchors['−12V'])
    elm.Line().at(j1.absanchors['GND']).right().length(0.8)
    elm.Ground()
    d1 = elm.Schottky().at(j1.absanchors['+12V']).right().length(2.5) \
        .label('D1  1N5819\nreverse-polarity', loc='top', fontsize=10)
    elm.Dot().at(d1.end)
    elm.Capacitor().at(d1.end).down().length(1.8).label('C1\n10µ 25V', loc='bottom', fontsize=10)
    elm.Ground()
    l = elm.Line().at(d1.end).right().length(1.2)
    u1 = elm.Ic(pins=[elm.IcPin(name='Vin', pin='1', side='left'),
                      elm.IcPin(name='GND', pin='2', side='bottom'),
                      elm.IcPin(name='Vout', pin='3', side='right')],
                size=(2.4, 1.6)).anchor('Vin').at(l.end).label('U1  TSR 1-2450\n12→5 V buck', loc='top', fontsize=10)
    elm.Line().at(u1.absanchors['GND']).down().length(0.4)
    elm.Ground()
    v5 = elm.Line().at(u1.absanchors['Vout']).right().length(1.2)
    elm.Dot().at(v5.end)
    elm.Capacitor().at(v5.end).down().length(1.8).label('C2\n10µ 10V', loc='bottom', fontsize=10)
    elm.Ground()
    net(v5.end, '+5V', color=RAIL)

    # ---------------- VB reference ----------------
    bx = 22
    elm.Label().at((bx - 1, 2.2)).label('BIAS  VB = 3.3 × 7.32k / 17.32k = 1.40 V', fontsize=12,
                                        halign='left', color=NOTE)
    supply((bx, 1.2), '+3V3')
    elm.Resistor().at((bx, 1.2)).down().length(2.2).label('R7  10.0k', loc='bottom', fontsize=10)
    vb = d.here
    elm.Dot().at(vb)
    elm.Resistor().at(vb).down().length(2.2).label('R8  7.32k', loc='bottom', fontsize=10)
    elm.Ground()
    c = elm.Line().at(vb).right().length(2.6)
    elm.Dot().at(c.end)
    elm.Capacitor().at(c.end).down().length(2.2).label('C5\n10µ', loc='bottom', fontsize=10)
    elm.Ground()
    net(c.end, 'VB', color=RAIL)

    # U2 decoupling
    ux = 30
    elm.Label().at((ux - 0.5, 2.2)).label('U2 SUPPLY', fontsize=12, halign='left', color=NOTE)
    supply((ux, 1.2), '+3V3')
    elm.Line().at((ux, 1.2)).down().length(0.6)
    elm.Dot()
    elm.Label().at((ux + 0.4, 0.6)).label('U2 pin 8', fontsize=9, color=NOTE, halign='left')
    elm.Capacitor().down().length(1.8).label('C8\n100n', loc='bottom', fontsize=10)
    elm.Dot()
    elm.Label().at((ux + 0.4, -1.2)).label('U2 pin 4', fontsize=9, color=NOTE, halign='left')
    elm.Ground()

    # ---------------- Channels ----------------
    elm.Label().at((0, -5.0)).label('INPUT CHANNELS  (inverting, gain −0.14, 100k input impedance)',
                                    fontsize=12, halign='left', color=NOTE)
    channel(9, -8.5, 1, ('R1', 'R3', 'C3', 'R5', 'C6', 'D2, D3', 'J3', 'U2A'), ('2', '3', '1'),
            'CH1_ADC', 'to GPIO2 (ADC1_CH1)')
    channel(9, -16.5, 2, ('R2', 'R4', 'C4', 'R6', 'C7', 'D4, D5', 'J4', 'U2B'), ('6', '5', '7'),
            'CH2_ADC', 'to GPIO3 (ADC1_CH2)')

    # ---------------- ESP32-S3 board + optional pot ----------------
    ex = 31
    elm.Label().at((ex - 2.5, -5.0)).label('ESP32-S3 DISPLAY BOARD (ES3C40P)', fontsize=12,
                                           halign='left', color=NOTE)
    pins = [('+5V', 'P2-1 5V in', RAIL), ('+3V3', 'P4-1 3V3 out', RAIL), ('CH1_ADC', 'P3-1 GPIO2', SIG),
            ('CH2_ADC', 'P3-2 GPIO3', SIG), ('TB_POT', 'P3-3 GPIO14', SIG), ('GND', 'P2-2 GND', RAIL)]  # top to bottom
    j2 = d.add(elm.Ic(pins=[elm.IcPin(name=p, anchorname='p_' + p.replace(' ', '_'), side='left')
                            for _, p, _ in reversed(pins)],
                      size=(3.0, 4.4)).at((ex, -12.0)).label('P2 / P3 / P4  board connectors (1.25 mm, 4-pin)', loc='top', fontsize=10))
    # (d.add places it now so its anchors exist for the stubs below)
    for netname, pin, col in pins:
        if netname == 'GND':
            elm.Line().at(j2.absanchors['p_' + pin.replace(' ', '_')]).left().length(0.8)
            elm.Ground()
        else:
            net(j2.absanchors['p_' + pin.replace(' ', '_')], netname, left=True, color=col)

    px = ex - 1
    elm.Label().at((px - 1.5, -15.0)).label('TIMEBASE POT  (DNP: fit only if touch timebase\n'
                                            'control is not good enough)', fontsize=10,
                                            halign='left', color=NOTE)
    supply((px, -16.4), '+3V3')
    pot = elm.Potentiometer().at((px, -16.4)).down().length(2.6)
    elm.Ground()
    elm.Label().at((px - 0.5, -17.7)).label('RV1  10k lin\nDNP', fontsize=10, halign='right')
    net(elm.Line().at(pot.tap).right().length(1.0).end, 'TB_POT')

    # ---------------- Notes ----------------
    notes = [
        'NOTES',
        '1. Transfer: V_pin = 1.60 V − 0.14 × V_jack   (+10 V → 0.20 V,  0 V → 1.60 V,  −10 V → 3.00 V).',
        '   Firmware undoes the inversion: V = (zeroMv − mV) / mvPerVolt, calibrated per channel (lib/scope/scope.h).',
        '2. Unplugged input reads 0 V on its own (no current in Rin, so the output sits at VB). No normalling needed.',
        '3. Protection: U2 runs on 0/3.3 V so its output cannot leave the ADC range; R5/R6 + BAT43 clamps are a second layer.',
        '   A ±12 V fault at a jack pushes only 120 µA through the 100k input resistor.',
        '4. Rf ∥ Cf = 14.0k ∥ 560 pF: −3 dB at ~20 kHz, at the 40 kS/s-per-channel Nyquist limit.',
        '5. −12 V is not used. 5 V enters at P2-1 (UART connector; Q5 on the board passes it to the 5 V rail).',
        '6. USB may stay plugged in while rack-powered: the board feeds USB VBUS through Schottky D8, so it cannot back-feed the PC.',
    ]
    for i, t in enumerate(notes):
        elm.Label().at((0, -22.5 - i * 0.55)).label(t, fontsize=12 if i == 0 else 10,
                                                    halign='left', color='#222222' if i == 0 else NOTE)

print('wrote', OUT)

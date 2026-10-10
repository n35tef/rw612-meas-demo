# Wiring: FRDM-RW612 meas-demo (no soldering)

Jumper wires and a breadboard only. Pin numbers come from the FRDM-RW612 user manual UM12160
(tables 14 to 17); the Arduino sockets are also labelled on the board silkscreen
(A0, A1, A2, 3V3, GND). If a manual number and a silkscreen label disagree, trust the label.

## Summary

| Function | Connect | Notes |
|---|---|---|
| Test loopback | **A1** socket to **A0** socket (J4 pins 4 and 2) | DAC sine output into the scope input |
| Frequency pot | wiper to **A2** (J4 pin 6), see circuit below | sets the sine frequency |
| User button | on-board **SW2**, nothing to wire | shown on the page as "User button SW2" |

On-board SW1 resets the chip and SW3 selects the ISP boot mode, so neither works as an input.
SW2 is the only usable user key. Zephyr maps it to GPIO11, which is also Arduino D2. This is
untested: press SW2 and check that the chip on the page lights.

## Frequency pot (breadboard)

Use a 10 kOhm linear pot and a series resistor of 12 kOhm or more.

**Do not wire the pot straight across 3.3 V.** The ADC input range is 0 V to 1.8 V at most,
and the header only offers 3.3 V.

```
 3V3 (Arduino power header J3) ---[ R >= 12 kOhm ]---+
                                                     |
                                                  pot end 1
                                                  pot wiper -----> A2 (J4 pin 6)
                                                  pot end 3
                                                     |
 GND (Arduino power header J3) ----------------------+
```

- Nominal wiper maximum is `3.3 V x pot / (pot + R)`: about 1.5 V with 10 kOhm + 12 kOhm,
  about 1.0 V with 10 kOhm + 22 kOhm.
- Keep the pot at 10 kOhm or below. The ADC wants 8 kOhm or less of source resistance.
- An optional 100 nF capacitor from wiper to GND reduces noise.

## Behaviour

The firmware reads A2 at 100 Hz (smoothed) and maps the wiper voltage linearly to the sine
frequency on A1: `CONFIG_OSC_FREQ_MIN_HZ` (5 Hz) at `CONFIG_OSC_POT_VMIN_MV` (0 mV) up to
`CONFIG_OSC_FREQ_MAX_HZ` (200 Hz) at `CONFIG_OSC_POT_VMAX_MV` (1500 mV). Voltages outside that
range are clamped. The values live in `app/meas_demo/Kconfig`.

The web page shows the live pot voltage ("Pot (A2)") and the generated frequency
("Generator"). Turn the pot to its top end, read the voltage, and set `OSC_POT_VMAX_MV` to
match so the full travel covers 5 to 200 Hz. With nothing connected to A2 the pin floats and
the frequency wanders.

## Pins at a glance

| Header | Pin | Signal | Used for |
|---|---|---|---|
| J4 | 2 | A0 (GPIO42, ADC0 ch0) | scope input |
| J4 | 4 | A1 (GPIO43, DAC_B) | sine output |
| J4 | 6 | A2 (GPIO45, ADC0 ch3) | pot wiper |
| J3 | silkscreen 3V3, GND | power | pot supply |
| (board) | SW2 | GPIO11 / D2 | user button |

## Open points

- Whether SW2 really reaches GPIO11 (Zephyr says yes; the data sheet lists GPIO24 and GPIO25
  as the always-on wake pins).
- Absolute maximum ratings of the analog pads are not checked. The series resistor keeps the
  wiper at or below about 1.7 V.

# RW612 / FRDM-RW612: ADC and DAC notes

Sources:
- RW612 data sheet Rev. 9.0 (`docs/RW612.pdf`): sections 3.19.1, 3.19.2, 12.5.3 (ADC), Table 89 (DAC), analog pin tables.
- FRDM-RW612 board user manual UM12160 Rev. 1.0, header pinout tables 14-19 (https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/7169/UM12160.pdf).
- Zephyr v4.4.2 board/driver files (`boards/nxp/frdm_rw612`, `drivers/adc/adc_mcux_gau_adc.c`).

Not checked: the board schematic, and the data sheet's absolute maximum ratings for the analog pads.

## ADC (GAU ADC0 / ADC1)

- Two-step converter, 12 to 16 bit, 8 external and 6 internal sources, single-ended or differential.
- Gain 1x/2x plus PGA 4x/8x/16x/32x. Scan sequences up to 16 conversions. DMA supported.
- Sampling clock 2 MHz (fast mode), derived from a 64 MHz ADC main clock.

| Setting | Data rate @ 2 MHz | SNDR (typ) |
|---|---|---|
| 12-bit | 2000 kS/s | 64 dB |
| 14-bit | 181.8 kS/s | 70 dB |
| 16-bit | 57.14 kS/s | 76 dB |
| 16-bit audio | 15.27 kS/s | 82 dB |

- The feature list also mentions 5 MS/s, which contradicts the table above. The table is used here.
- Resolution (typ/max): single-ended 11/15 bit, differential 12/16 bit.
- Offset error at 16-bit: +-30 LSb before calibration, +-4 LSb after. Calibrate after each power-up.
- **Input range: 0 V to VREF** (0.2 V to VREF - 0.2 V with the input buffer enabled). VREF is the internal 1.22 V, the 1.8 V analog supply, or an external reference of at most 1.8 V. 3.3 V signals are out of range.
- Max source resistance for 16-bit settling at 2 MHz: 8 kOhm without the input buffer, 46 kOhm with it.
- Analog input bandwidth (-3 dB): 130 MHz without the buffer, 31 MHz with it. An anti-alias filter is needed.

## DAC

- Two channels, 10-bit, up to 500 kS/s (62.5 / 125 / 250 / 500 kHz conversion rates).
- Output range 0.12 V to 1.6 V single-ended. Minimum load 5 kOhm, maximum 50 pF.
- Built-in waveform generator (sine, triangle, noise). Event trigger from GPT or GPIO. DMA supported.

## Pins on FRDM-RW612

| Signal | Chip pin | Board location |
|---|---|---|
| ADC0_0 | GPIO42 | J4 pin 2 (Arduino A0) |
| ADC0_1 and DAC_B | GPIO43 | J4 pin 4 (Arduino A1) |
| ADC0_3 and EXT_VREF_ADC0_DAC | GPIO45 | J4 pin 6 (Arduino A2) |
| DAC_A and ADC0_2 | GPIO44 | LCD SPI header (LCD_SPI_RESETn) |
| ADC0_4 to ADC0_7 | GPIO46-49 | LCD SPI header |
| ADC1_x | GPIO58 and others | not traced on the board |

- mikroBUS `AN` is GPIO61 ("ADC1_ME_AN" in the manual). The data sheet's analog pin table does not list GPIO61, so whether it works as an ADC input is unverified.
- These pads are in the VIO_6 domain.

## Phase 1 plan

- Test signal: DAC_B (A1) wired to ADC0_0 (A0) with a jumper wire. No soldering needed.
- Zephyr already has `adc0` and `dac0` enabled for the board. The sample overlays (`samples/drivers/adc/adc_dt/boards/frdm_rw612.overlay`, `samples/drivers/dac/boards/frdm_rw612.overlay`) use ADC0 channels 0/1 with a 1.8 V reference and 16-bit resolution, and DAC channel 1 at 500 kS/s.
- The Zephyr GAU ADC driver supports single-ended channels only and appears to defer reads to a work queue. High sample rates will probably need the HAL with DMA. To be confirmed.

## Open questions

- Absolute maximum ratings of the analog pads (needed before connecting anything above 1.8 V).
- Whether ADC and DAC can be active on the shared A1 pad at the same time.
- Real achievable sample rate through Zephyr and through the HAL with DMA.

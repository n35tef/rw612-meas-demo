# rw612-meas-demo

A small real-time data-streaming demo for the NXP **FRDM-RW612** board (Zephyr RTOS). The board is
its own Wi-Fi access point and streams live samples from ADC input A0 to a web page that plots them
as they arrive. A DAC sine on A1 (jumpered to A0) is the test signal, and a potentiometer on A2 sets
its frequency.

- `app/meas_demo/` firmware (Zephyr app, also the west manifest `app/west.yml`)
- `app/adc_dac_test/` early ADC/DAC throughput experiment
- `web/index.html` the page; it is embedded (gzipped) into the firmware and served at `/`
- `docs/` wiring, ADC/DAC notes, board and chip documents
- `tools/udev/` udev rule for the on-board MCU-Link (J-Link firmware) probe

## Use

1. Join the Wi-Fi network `rw612-meas-demo` (passphrase from your `secrets.conf`).
2. Browse to `http://192.168.10.1/`. The page connects by itself.
3. Wire as in [docs/wiring.md](docs/wiring.md): jumper A1 to A0, pot wiper on A2.

The ADC is read at 10 kS/s, 12-bit, through Zephyr's one-shot GAU ADC driver (measured limit about
100 kS/s at 12-bit with that driver). Prototype quality: single viewer at a time.

## Build and flash

```sh
python3 -m venv .venv && source .venv/bin/activate
pip install west
west init -l app && west update            # fetches Zephyr v4.4.2 and the needed modules
pip install -r zephyr/scripts/requirements-base.txt
west blobs fetch hal_nxp                   # interactive license prompt (Wi-Fi firmware)

export ZEPHYR_TOOLCHAIN_VARIANT=gnuarmemb
export GNUARMEMB_TOOLCHAIN_PATH=/opt/arm-toolchain   # Arm GNU toolchain 14.2.rel1

cp app/meas_demo/secrets.conf.example app/meas_demo/secrets.conf   # set the AP passphrase
west build -b frdm_rw612 app/meas_demo -d build/meas_demo -- -DEXTRA_CONF_FILE=secrets.conf
west flash -d build/meas_demo --runner jlink   # needs SEGGER J-Link software on PATH
```

The console is the on-board USB serial port at 115200 baud (`/dev/ttyACM0`).

# Setup and wiring

[Project home](../README.md) · [CLI usage](usage.md)

## Build and upload

Clone or download the repository, install Arduino CLI, then run these commands from the repository folder. The board index URL is from [Seeed's XIAO nRF52840 setup guide](https://wiki.seeedstudio.com/XIAO_BLE/).

```sh
SEEED_INDEX=https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json
arduino-cli core update-index --additional-urls "$SEEED_INDEX"
arduino-cli core install Seeeduino:nrf52@1.1.13 --additional-urls "$SEEED_INDEX"
arduino-cli lib install "Adafruit TinyUSB Library@1.7.0"
arduino-cli compile --fqbn Seeeduino:nrf52:xiaonRF52840Sense XiaoSws
```

For the standard nRF52840 model, use `Seeeduino:nrf52:xiaonRF52840` in place of the Sense board ID. If the compiler fails on a path containing spaces, move the checkout to a path without spaces.

For a stock XIAO bootloader, follow [Seeed's Arduino upload instructions](https://wiki.seeedstudio.com/XIAO_BLE/) using `XiaoSws/XiaoSws.ino` and the matching XIAO model. If your board has a custom bootloader, use its supported upload procedure. Once the sketch starts, identify its serial port before running the CLI.

## Wire the target

Disconnect power from both boards before wiring. Confirm the SWS and ground points from the target schematic or reliable measurements, and check the target signal voltage. Use appropriate level translation if the target signal is incompatible with the XIAO's 3.3 V GPIO.

| XIAO pin | Target connection | Notes |
| --- | --- | --- |
| D2 / P0.28 | Verified SWS | A 470 Ω series resistor is recommended to reduce contention risk |
| GND | Verified ground | Common reference for both boards |
| D3 / P0.29 | Verified active-low RESET | Optional. Used only with `attach --reset` |

Power the XIAO by USB and the target from its own supply. Leave XIAO 3V3 and 5V disconnected from target power. Before disconnecting the wiring at the end of a session, power down both boards.

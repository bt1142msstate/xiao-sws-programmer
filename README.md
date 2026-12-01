# XIAO SWS Programmer

Use a Seeed Studio XIAO nRF52840 (or XIAO nRF52840 Sense) as a USB serial reader for Telink TLSR82xx chips that expose the SWS debug interface.

The first public version is deliberately **read-only**. It identifies the target, reads external SPI flash twice, and saves a backup only when the two complete reads match. It does not erase or write the target radio, change flash protection, access OTP, or talk to Bluetooth. A successful read has been demonstrated on one TLSR8258-based module with 512 KiB JEDEC C8:60:13 flash. The public refactor has not yet been hardware-qualified as a separate build; see [qualification notes](docs/qualification.md).

## Hardware

- Seeed Studio XIAO nRF52840 or XIAO nRF52840 Sense.
- A target exposing **SWS** and ground. Confirm the target's pinout from its schematic or reliable measurements; do not guess from header position.
- A stable, normal supply for the target board. USB powers only the XIAO.
- Common ground between the XIAO and target.
- A 470 Ω series resistor on the SWS lead is recommended to reduce contention risk.

| XIAO | Target |
| --- | --- |
| D2 / P0.28 | Verified SWS pin |
| GND | Verified GND |
| D3 / P0.29 (optional) | Verified active-low RESET; use only with `--reset` |

Wire only while both devices are unpowered. Do **not** connect XIAO 3V3 or 5V to target power. Confirm the target signal is safe for a 3.3 V XIAO input/output before connecting it. The target CPU is stopped when attaching and stays stopped until `run`, `release`, or a power cycle.

## Build and upload

Install Arduino CLI, the Seeed nRF52 board package, and Adafruit TinyUSB Library 1.7.0, then compile:

```sh
arduino-cli core update-index
arduino-cli core install Seeeduino:nrf52@1.1.13
arduino-cli lib install "Adafruit TinyUSB Library@1.7.0"
arduino-cli compile --fqbn Seeeduino:nrf52:xiaonRF52840Sense XiaoSws
```

For the non-Sense XIAO, use `Seeeduino:nrf52:xiaonRF52840`. Upload using the method supported by your XIAO bootloader. This project does not include a vendor-specific signed DFU package, signing keys, or bootloader replacement procedure.

## Read a backup

Install Python 3.10+ on macOS or Linux. No third-party Python packages are needed. Find the XIAO USB serial port (`/dev/cu.usbmodem…` on macOS or `/dev/ttyACM…` on many Linux systems), then:

```sh
python3 sws_cli.py --port /dev/cu.usbmodemXXXX info
python3 sws_cli.py --port /dev/cu.usbmodemXXXX attach
python3 sws_cli.py --port /dev/cu.usbmodemXXXX dump radio-backup.bin
```

The default dump length is 512 KiB. The tool reads the complete image twice and refuses to save if the reads differ. It creates the binary and a `.manifest.json` file with mode `0600`; choose a new output name for each backup. For a shorter known flash, provide `--length 0x40000` or another verified capacity.

If a verified reset lead is connected to D3, `attach --reset` briefly pulls it low and releases it before attaching. Otherwise use the two-wire SWS/GND connection.

After a dump, use a separate terminal to resume the target:

```sh
python3 sws_cli.py --port /dev/cu.usbmodemXXXX run
```

Or power-cycle the target. Do not unplug only the XIAO while the target remains connected unless the SWS wire has been disconnected first.

## Safety and scope

- This is an in-circuit debug reader. Attaching stops the target CPU and changes SWS control registers; it is not a passive logic-analyzer capture.
- Verify chip identity and flash capacity before trusting a dump. This release recognizes TLSR8258 ID `0x5562` and a 512 KiB flash family; other variants are not qualified.
- Keep original backups private. Radio images may contain pairing data, device identifiers, or other personal configuration.
- This release has no target flash erase/write commands. Do not use it to install an image.
- Reversing protection, changing reset/power wiring, or attaching to an unknown board is outside the supported workflow.
- Follow local laws and only inspect hardware you own or are authorized to service.

## Project background

The SWS frame and flash-access behavior were cross-checked against the public [pvvx/TLSRPGM](https://github.com/pvvx/TLSRPGM) project and the [ngxson/flipper-telink](https://github.com/ngxson/flipper-telink) reference. This XIAO implementation is a separate USB reader and is not affiliated with Seeed, Telink, Richmat, or any bed manufacturer.

## License

MIT. See [LICENSE](LICENSE).

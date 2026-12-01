# XIAO SWS Programmer

**Read, back up, and program Telink TLSR8258 flash using a Seeed Studio XIAO nRF52840 over USB.**

[Getting started](#getting-started) · [Write an image](docs/usage.md#write-an-image) · [Troubleshooting](docs/usage.md#troubleshooting) · [Hardware validation](docs/qualification.md) · [MIT license](LICENSE)

The programmer connects to the target's Telink Single Wire (SWS) interface. The Python CLI reads flash twice before saving a backup. When writing, it compares the backup against the target, updates changed sectors, and verifies the full flash afterward.

```mermaid
flowchart LR
    Host["Mac or Linux<br/>Python CLI"] <-->|USB serial| Xiao["Seeed XIAO<br/>nRF52840"] <-->|Wired SWS| Target["Telink TLSR8258<br/>512 KiB SPI flash"]
```

## Compatibility

| Component | Supported setup |
| --- | --- |
| Programmer | Seeed Studio XIAO nRF52840 or XIAO nRF52840 Sense |
| Target | Telink TLSR8258 with SWS chip ID `0x5562` and 512 KiB flash, JEDEC `C8:60:13` |
| Host | macOS or Linux with Python 3.10 or later |
| Firmware build | Arduino CLI with Seeed nRF52 Boards 1.1.13 and Adafruit TinyUSB Library 1.7.0 |

The original XIAO Sense implementation read and wrote a physical TLSR8258 module. The public sketch compiled for the Sense and still needs a separate hardware read/write test. See the [qualification notes](docs/qualification.md).

## Getting started

1. [Build and upload the sketch](docs/setup.md#build-and-upload) to the XIAO.
2. [Wire the target](docs/setup.md#wire-the-target). The two required connections are **D2 → SWS** and **GND → GND**. Use the target's own power supply and check its signal voltage before wiring.
3. Close other serial monitors, substitute your port below, and make a backup.

```sh
PORT=/dev/cu.usbmodemXXXX  # On Linux, often /dev/ttyACM0
python3 sws_cli.py --port "$PORT" info
python3 sws_cli.py --port "$PORT" attach
python3 sws_cli.py --port "$PORT" dump radio-backup.bin
```

Keep the binary and its `.manifest.json` together. Attachment stops the target CPU. Run `python3 sws_cli.py --port "$PORT" run` when you finish the read session.

## Guide

| I want to… | Where to look |
| --- | --- |
| Install the board package or check the pinout | [Setup and wiring](docs/setup.md) |
| Read, program, or restore a verified backup | [CLI usage](docs/usage.md) |
| Understand what has been verified on hardware | [Qualification notes](docs/qualification.md) |
| Browse the code | [XIAO sketch and SWS driver](XiaoSws/) · [Python CLI](sws_cli.py) |

## References

The SWS framing and flash access behavior were cross-checked against [TLSRPGM](https://github.com/pvvx/TLSRPGM) and [flipper-telink](https://github.com/ngxson/flipper-telink). See the [GigaDevice GD25LQ40C documentation](https://www.gigadevice.com/product/flash/spi-nor-flash/gd25lq40c) for flash geometry and protection.

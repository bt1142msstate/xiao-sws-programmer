# XIAO SWS Programmer

Use a Seeed Studio XIAO nRF52840 or XIAO nRF52840 Sense as a USB serial flash programmer for the Telink TLSR8258 with JEDEC `C8:60:13` 512 KiB flash.

The CLI backs up flash with two matching reads and programs compatible raw images over a wired SWS connection. The original XIAO implementation read and wrote a physical module with this chip and flash combination. The current public build needs its own hardware qualification. See the [qualification notes](docs/qualification.md).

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

Wire only while both devices are unpowered. Do **not** connect XIAO 3V3 or 5V to target power. Confirm the target signal is safe for the XIAO's 3.3 V GPIO, or use appropriate level translation. Attach stops the target CPU. Use `run` to request a restart after a successful operation. `release` only releases the pins and clears the session.

## Build and upload

Install Arduino CLI, the Seeed nRF52 board package, and Adafruit TinyUSB Library 1.7.0, then compile:

```sh
arduino-cli core update-index
arduino-cli core install Seeeduino:nrf52@1.1.13
arduino-cli lib install "Adafruit TinyUSB Library@1.7.0"
arduino-cli compile --fqbn Seeeduino:nrf52:xiaonRF52840Sense XiaoSws
```

For the non-Sense XIAO, use `Seeeduino:nrf52:xiaonRF52840`. If the board package's compiler fails on a path containing spaces, build from a checkout whose path contains no spaces. Upload using the method supported by your XIAO bootloader. This project does not include a vendor-specific signed DFU package, signing keys, or bootloader replacement procedure.

## Read a backup

Install Python 3.10+ on macOS or Linux. No third-party Python packages are needed. Find the XIAO USB serial port (`/dev/cu.usbmodem…` on macOS or `/dev/ttyACM…` on many Linux systems), then:

```sh
python3 sws_cli.py --port /dev/cu.usbmodemXXXX info
python3 sws_cli.py --port /dev/cu.usbmodemXXXX attach
python3 sws_cli.py --port /dev/cu.usbmodemXXXX dump radio-backup.bin
```

The default dump length is 512 KiB. The tool reads the requested range twice and refuses to save if the reads differ. It creates the binary and a `.manifest.json` file with mode `0600`. Choose a new output name for each backup. Use `--length` for a partial capture. Writing requires the full 512 KiB backup.

If a verified reset lead is connected to D3, `attach --reset` briefly pulls it low and releases it before attaching. Otherwise use the two-wire SWS/GND connection.

After a read session, resume the target if you are finished:

```sh
python3 sws_cli.py --port /dev/cu.usbmodemXXXX run
```

Or power-cycle the target. Do not unplug only the XIAO while the target remains connected unless the SWS wire has been disconnected first.

## Write a compatible image

Upload the current XIAO sketch first. Close other serial monitors and make a full backup of this target using the commands above. Keep the backup and its manifest together.

```sh
python3 sws_cli.py --port /dev/cu.usbmodemXXXX write radio-image.bin \
  --backup radio-backup.bin --allow-flash-changes
```

The image is written at flash address zero by default. Use `--offset 0x20000` only if that address is correct for your image and target. The CLI checks the backup hash and compares the entire backup against the attached flash before erasing. It only erases changed sectors, preserves bytes outside the image, and verifies the entire flash afterward. Use a raw binary built for your exact hardware and flash layout.

The writer requires flash that already allows writes. It preserves flash protection settings and refuses to proceed when block protection is active. An interrupted write can leave an incomplete image. Keep the original backup and the wired connection available. If writing fails, leave the target stopped. To restore through this CLI, first capture the current contents to a new full backup, then use the original binary as the image and the new capture as the matching backup.

## Safety and scope

- Attaching in circuit stops the target CPU and changes volatile SWS control registers.
- The firmware requires chip ID `0x5562` and JEDEC ID `C8:60:13`.
- Keep original backups private. Radio images may contain pairing data, device identifiers, or other personal configuration.
- Reversing protection, changing reset/power wiring, or attaching to an unknown board is outside the supported workflow.
- Follow local laws and only inspect hardware you own or are authorized to service.

## Project background

The SWS frame and flash-access behavior were cross-checked against [pvvx/TLSRPGM](https://github.com/pvvx/TLSRPGM) and [ngxson/flipper-telink](https://github.com/ngxson/flipper-telink). For flash geometry and protection, see the [GigaDevice GD25LQ40C documentation](https://www.gigadevice.com/product/flash/spi-nor-flash/gd25lq40c).

## License

MIT. See [LICENSE](LICENSE).

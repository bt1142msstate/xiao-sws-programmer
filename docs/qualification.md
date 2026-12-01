# Qualification notes

## Demonstrated on hardware

The original XIAO nRF52840 Sense programmer firmware was used to connect to one TLSR8258-based radio board. On that combination, the reader:

- identified SWS chip ID `0x5562` and JEDEC ID `C8:60:13`;
- read the target's 512 KiB external flash twice and compared the complete images;
- matched the resulting readback against the programmer's signed application image on the XIAO.

These observations qualify the original project build and that specific hardware setup only. They do not establish compatibility with all XIAO revisions, TLSR82xx variants, flash vendors, voltage levels, or board pinouts.

## Public-source status

The source has been separated from the private Door Unlocker firmware and signing workflow. Private firmware packages, keys, controller captures, and live radio dumps are not part of this repository. The public refactor removes target erase/write commands and private USB bootloader hooks. It has not yet been loaded onto hardware after that refactor, so treat this public build as experimental until someone verifies it on their exact board and contributes a reproducible qualification report.

## Not qualified

- Erasing or programming radio flash.
- Recovering a target after an interrupted flash operation.
- Reading OTP or protected device regions.
- Any connection to a live bed, motor, or actuator system.
- Device variants other than the tested TLSR8258 / JEDEC C8:60:13 pairing.

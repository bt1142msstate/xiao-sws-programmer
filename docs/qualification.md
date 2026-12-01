# Qualification notes

## Demonstrated on hardware

The original XIAO nRF52840 Sense programmer firmware was used on a TLSR8258-based radio board. On that combination, the programmer:

- identified SWS chip ID `0x5562` and JEDEC ID `C8:60:13`;
- read the target's 512 KiB flash twice and compared the complete images;
- programmed a compatible radio image through wired SWS and verified the installed image against a full flash readback.

These observations qualify the original project build and that specific hardware setup only. They do not establish compatibility with all XIAO revisions, TLSR82xx variants, flash vendors, voltage levels, or board pinouts.

## Public-source status

The public writer adapts the original sector erase and page program operations. It uses the public project's USB serial protocol and requires a matching full backup. This version has not been loaded onto hardware after the refactor. Hardware results from the original version do not qualify the current public firmware and CLI.

## Not qualified

- Physical erase or program with this exact public build.
- Recovering a target after an interrupted flash operation.
- Reading OTP or protected device regions.
- Any connection to a live bed, motor, or actuator system.
- Device variants other than the tested TLSR8258 / JEDEC C8:60:13 pairing.

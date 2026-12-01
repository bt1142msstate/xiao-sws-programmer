# CLI usage

[Project home](../README.md) · [Setup and wiring](setup.md)

Use Python 3.10 or later on macOS or Linux. The CLI uses the Python standard library. Set `PORT` to the serial port assigned to your XIAO before using the commands below.

```sh
PORT=/dev/cu.usbmodemXXXX  # On Linux, often /dev/ttyACM0
```

## Read and back up

```sh
python3 sws_cli.py --port "$PORT" info
python3 sws_cli.py --port "$PORT" attach
python3 sws_cli.py --port "$PORT" dump radio-backup.bin
```

The default dump reads the full 512 KiB twice. The CLI saves the backup and its SHA-256 manifest only if the reads match. Choose a new output name for each dump. A partial dump made with `--length` can be used for inspection. Writing requires a full backup.

Use `attach --reset` only when D3 is wired to a verified active-low RESET pin. If you are finished, `run` requests that the target resume execution. The `release` command releases the pins and clears the session, leaving the target stopped.

## Write an image

Use the current public XIAO sketch, a full backup of the target with its matching manifest, and a raw binary built for that target and flash layout. Close any other serial monitor first.

```sh
python3 sws_cli.py --port "$PORT" write radio-image.bin --backup radio-backup.bin --allow-flash-changes
```

The CLI writes at flash address zero by default. Specify `--offset` only when the image belongs at another address. The CLI attaches and compares the entire flash with the backup before any erase. It preserves bytes outside the image range, rewrites only changed sectors, and verifies the entire flash. It leaves the target stopped until you explicitly resume it.

The target's flash must already allow writing. The programmer preserves its protection settings and refuses to write when block protection is active.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| Serial port missing or busy | Check for a data-capable USB cable and confirm that the application sketch is running. Close other serial monitors and check port permissions. |
| Chip or flash identity rejected | Verify common ground, pinout, signal voltage, and the target's power supply. Compare the chip and flash IDs with the compatibility table. |
| Backup differs from the target | Make a new full dump of the attached target. Keep the original backup and its manifest for recovery. |
| Flash is protected | Check the target's supported programming workflow. The public writer requires write-enabled flash. |
| Write interrupted or readback failed | Leave the target stopped. If it still attaches and can be read, capture its current flash to a new full backup. Use the original binary as the restore image and the new capture as the matching backup. |

Firmware backups can contain device identifiers or pairing data. Keep raw images and manifests out of public issue reports.

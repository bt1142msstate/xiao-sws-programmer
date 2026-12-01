#!/usr/bin/env python3
"""Read and program Telink flash over XIAO USB serial (macOS/Linux)."""
import argparse
import fcntl
import hashlib
import json
import os
import select
import sys
import termios
import time
from pathlib import Path

FLASH_SIZE = 512 * 1024
SECTOR_SIZE = 4096
CHUNK_SIZE = 64
WRITER_ID = "OK XiaoSws-programmer-v1"
TARGET_ID = "OK attached chip=5562 jedec=c86013"


class USB:
    def __init__(self, port: str):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        try:
            fcntl.ioctl(self.fd, termios.TIOCEXCL)
            attrs = termios.tcgetattr(self.fd)
            attrs[0] = attrs[1] = attrs[3] = 0
            attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
            attrs[4] = attrs[5] = termios.B115200
            attrs[6][termios.VMIN] = attrs[6][termios.VTIME] = 0
            termios.tcsetattr(self.fd, termios.TCSANOW, attrs)
            termios.tcflush(self.fd, termios.TCIFLUSH)
        except BaseException:
            self.close()
            raise

    def close(self):
        os.close(self.fd)

    def command(self, text: str, timeout: float = 12.0) -> str:
        deadline = time.monotonic() + timeout
        pending = memoryview((text + "\n").encode("ascii"))
        while pending:
            remaining = deadline - time.monotonic()
            if remaining <= 0 or not select.select([], [self.fd], [], remaining)[1]:
                raise TimeoutError("USB command send timed out")
            try:
                pending = pending[os.write(self.fd, pending):]
            except BlockingIOError:
                continue
        received = bytearray()
        while time.monotonic() < deadline:
            if select.select([self.fd], [], [], 0.1)[0]:
                try:
                    received.extend(os.read(self.fd, 4096))
                except BlockingIOError:
                    continue
                if b"\n" in received:
                    line = bytes(received).split(b"\n", 1)[0].decode("ascii", "replace").strip()
                    if line.startswith("ERR"):
                        raise RuntimeError(line)
                    return line
        raise TimeoutError(f"{text.split()[0]} timed out")


def read_chunk(device: USB, address: int, length: int) -> bytes:
    reply = device.command(f"read 0x{address:x} {length}")
    if not reply.startswith("DATA "):
        raise RuntimeError(f"Unexpected read reply: {reply}")
    data = bytes.fromhex(reply[5:])
    if len(data) != length:
        raise RuntimeError(f"Short read at 0x{address:x}: expected {length}, got {len(data)}")
    return data


def read_range(device: USB, address: int, length: int) -> bytes:
    return b"".join(
        read_chunk(device, address + offset, min(CHUNK_SIZE, length - offset))
        for offset in range(0, length, CHUNK_SIZE)
    )


def expect(device: USB, command: str, expected: str):
    reply = device.command(command)
    if reply != expected:
        raise RuntimeError(f"Unexpected {command.split()[0]} reply: {reply}")


def write_image(device: USB, image_path: Path, backup_path: Path, offset: int):
    image = image_path.read_bytes()
    backup = backup_path.read_bytes()
    manifest = json.loads(backup_path.with_suffix(backup_path.suffix + ".manifest.json").read_text())
    if not image or offset < 0 or offset + len(image) > FLASH_SIZE:
        raise ValueError("image is empty or exceeds flash bounds")
    if (len(backup) != FLASH_SIZE or manifest.get("matchingReads") != 2 or
            manifest.get("bytes") != FLASH_SIZE or
            hashlib.sha256(backup).hexdigest() != manifest.get("sha256")):
        raise ValueError("a verified full double-read backup is required")

    # A fresh attach clears any old arming state and identifies the hardware.
    expect(device, "attach", TARGET_ID)
    print("Comparing current flash with the backup before writing.", flush=True)
    for address in range(0, FLASH_SIZE, SECTOR_SIZE):
        if read_range(device, address, SECTOR_SIZE) != backup[address:address + SECTOR_SIZE]:
            raise RuntimeError(f"Backup differs from target at sector 0x{address:x}. Create a fresh dump.")

    desired = backup[:offset] + image + backup[offset + len(image):]
    changed = [address for address in range(0, FLASH_SIZE, SECTOR_SIZE)
               if desired[address:address + SECTOR_SIZE] != backup[address:address + SECTOR_SIZE]]
    erased = b"\xff" * CHUNK_SIZE
    try:
        # Write sector zero last when the image changes it.
        for address in sorted(changed, key=lambda address: (address == 0, address)):
            block = desired[address:address + SECTOR_SIZE]
            expect(device, "arm ALLOW_FLASH_CHANGES", "OK armed")
            expect(device, f"erase 0x{address:x}", "OK erased")
            for start in range(0, SECTOR_SIZE, CHUNK_SIZE):
                chunk = block[start:start + CHUNK_SIZE]
                if chunk != erased:
                    expect(device, "arm ALLOW_FLASH_CHANGES", "OK armed")
                    expect(device, f"program 0x{address + start:x} {chunk.hex()}", "OK programmed")
            if read_range(device, address, SECTOR_SIZE) != block:
                raise RuntimeError(f"Readback mismatch at sector 0x{address:x}")
            print(f"Verified sector 0x{address:x}", flush=True)

        if changed:
            print("Verifying the entire flash.", flush=True)
            for address in range(0, FLASH_SIZE, SECTOR_SIZE):
                if read_range(device, address, SECTOR_SIZE) != desired[address:address + SECTOR_SIZE]:
                    raise RuntimeError(f"Final readback mismatch at sector 0x{address:x}")
    except (Exception, KeyboardInterrupt):
        print("Write incomplete or unverified. Leave the target stopped and retain the original backup.",
              file=sys.stderr)
        raise
    print(f"Verified {len(changed)} changed sectors. Target remains stopped.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="USB serial device, e.g. /dev/cu.usbmodemXXXX")
    sub = parser.add_subparsers(dest="action", required=True)
    sub.add_parser("info")
    sub.add_parser("run", help="resume the target CPU after a read session")
    sub.add_parser("release", help="put the XIAO SWS pin back into high-impedance input mode")
    attach = sub.add_parser("attach")
    attach.add_argument("--reset", action="store_true", help="D3 must be wired to a verified active-low target RESET")
    dump = sub.add_parser("dump", help="double-read target flash and save only if both reads match")
    dump.add_argument("output", type=Path)
    dump.add_argument("--length", type=lambda value: int(value, 0), default=FLASH_SIZE)
    write = sub.add_parser("write", help="program a compatible raw image and verify it")
    write.add_argument("image", type=Path)
    write.add_argument("--backup", required=True, type=Path)
    write.add_argument("--offset", type=lambda value: int(value, 0), default=0)
    write.add_argument("--allow-flash-changes", required=True, action="store_true")
    args = parser.parse_args()

    device = USB(args.port)
    try:
        identity = device.command("info")
        if identity.split()[:2] not in [WRITER_ID.split(), ["OK", "XiaoSws-reader"]]:
            raise RuntimeError(f"Unexpected programmer identity: {identity}")
        if args.action == "info":
            print(identity)
            return
        if args.action in {"run", "release"}:
            print(device.command(args.action))
            return
        if args.action == "attach":
            print(device.command("attach reset" if args.reset else "attach"))
            return
        if args.action == "write":
            if identity.split()[:2] != WRITER_ID.split():
                raise RuntimeError("Install the read/write XIAO sketch before using write")
            write_image(device, args.image, args.backup, args.offset)
            return
        if not 0 < args.length <= FLASH_SIZE:
            raise ValueError("length must be between 1 and 512 KiB")
        manifest_path = args.output.with_suffix(args.output.suffix + ".manifest.json")
        if args.output.exists() or manifest_path.exists():
            raise FileExistsError("output or manifest already exists; choose a new path")

        scans = []
        for pass_number in (1, 2):
            image = bytearray()
            for address in range(0, args.length, 64):
                amount = min(64, args.length - address)
                image.extend(read_chunk(device, address, amount))
                if address % 4096 == 0:
                    print(f"pass {pass_number}: {address}/{args.length}", flush=True)
            scans.append(bytes(image))
        if scans[0] != scans[1]:
            raise RuntimeError("two flash reads differ; no backup was saved")

        digest = hashlib.sha256(scans[0]).hexdigest()
        fd = os.open(args.output, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "wb") as stream:
            stream.write(scans[0])
        manifest = {
            "programmer": identity,
            "bytes": len(scans[0]),
            "sha256": digest,
            "matchingReads": 2,
            "targetFlashModified": False,
        }
        manifest_fd = os.open(manifest_path, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(manifest_fd, "w", encoding="utf-8") as stream:
            json.dump(manifest, stream, indent=2)
            stream.write("\n")
        print(json.dumps(manifest, indent=2))
    finally:
        device.close()


if __name__ == "__main__":
    main()

#!/usr/bin/env python3
"""Read-only USB CLI for the XIAO SWS reader (macOS/Linux)."""
import argparse
import hashlib
import json
import os
import select
import termios
import time
from pathlib import Path


class USB:
    def __init__(self, port: str):
        self.fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = attrs[1] = attrs[3] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[4] = attrs[5] = termios.B115200
        attrs[6][termios.VMIN] = attrs[6][termios.VTIME] = 0
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)

    def close(self):
        os.close(self.fd)

    def command(self, text: str, timeout: float = 12.0) -> str:
        os.write(self.fd, (text + "\n").encode("ascii"))
        received = bytearray()
        deadline = time.monotonic() + timeout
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
    dump.add_argument("--length", type=lambda value: int(value, 0), default=0x80000)
    args = parser.parse_args()

    device = USB(args.port)
    try:
        identity = device.command("info")
        if not identity.startswith("OK XiaoSws-reader"):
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
        if not 0 < args.length <= 0x80000:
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

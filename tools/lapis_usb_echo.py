#!/usr/bin/env python3
"""Verify the Lapis USB probes, or stage a payload with the USB loader.

The bulk echo/getvar modes exercise the one-shot probe.  With --stage the
host speaks the subset of the fastboot protocol implemented by the loader
build: download:<size>, then oem run (and optionally reboot).
"""

import argparse
import ctypes
import fcntl
import os
from pathlib import Path
import re
import struct
import sys
import time


class BulkTransfer(ctypes.Structure):
    _fields_ = [
        ("endpoint", ctypes.c_uint),
        ("length", ctypes.c_uint),
        ("timeout", ctypes.c_uint),
        ("data", ctypes.c_void_p),
    ]


def usb_ioctl(direction, number, size):
    # Linux asm-generic ioctl encoding (x86-64 and arm64 hosts).
    return (direction << 30) | (size << 16) | (ord("U") << 8) | number


def transfer(fd, endpoint, buffer, length):
    request = BulkTransfer(endpoint, length, 3000, ctypes.addressof(buffer))
    command = usb_ioctl(3, 2, ctypes.sizeof(request))
    return fcntl.ioctl(fd, command, bytearray(bytes(request)))


def wait_for_probe(port, seconds):
    node = Path("/sys/bus/usb/devices") / port
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        try:
            identity = (node / "idVendor").read_text().strip(), (node / "idProduct").read_text().strip()
            if identity == ("1209", "0001"):
                bus = int((node / "busnum").read_text())
                device = int((node / "devnum").read_text())
                device_path = Path(f"/dev/bus/usb/{bus:03}/{device:03}")
                if device_path.exists() and (node / "bConfigurationValue").read_text().strip() == "1":
                    # The interface directory is a sibling of the device's,
                    # e.g. /sys/bus/usb/devices/1-4:1.0 (not node/1-4:1.0).
                    interface = Path("/sys/bus/usb/devices") / f"{port}:1.0"
                    interface_id = tuple(
                        (interface / name).read_text().strip().lower()
                        for name in ("bInterfaceClass", "bInterfaceSubClass", "bInterfaceProtocol")
                    )
                    return device_path, interface_id == ("ff", "42", "03")
        except FileNotFoundError:
            pass
        time.sleep(0.05)
    raise TimeoutError(f"no Lapis test device on {port}")


class Fastboot:
    def __init__(self, fd):
        self.fd = fd

    def write(self, data):
        buffer = ctypes.create_string_buffer(data)
        sent = transfer(self.fd, 0x01, buffer, len(data))
        if sent != len(data):
            raise RuntimeError(f"bulk OUT sent {sent} of {len(data)} bytes")

    def read(self, length=512):
        buffer = ctypes.create_string_buffer(length)
        got = transfer(self.fd, 0x81, buffer, length)
        if got < 0:
            raise RuntimeError("bulk IN failed")
        return buffer.raw[:got]

    def command(self, text):
        self.write(text.encode())
        return self.read()

    def expect(self, text, prefix):
        reply = self.command(text)
        if not reply.startswith(prefix):
            raise RuntimeError(f"{text!r} -> {reply!r} (wanted {prefix!r})")
        return reply


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="Linux USB path, such as 1-4")
    parser.add_argument("--wait", type=float, default=55, help="seconds to wait for enumeration")
    parser.add_argument("--getvar-product", action="store_true", help="expect OKAYlapis from the getvar probe")
    parser.add_argument("--stage", help="stage this SWEETXNU payload with the USB loader")
    parser.add_argument("--run", action="store_true", help="send oem run after --stage")
    parser.add_argument("--reboot", action="store_true", help="send reboot to the loader")
    parser.add_argument("--command", help="send one fastboot command and print the reply")
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9]+-[0-9]+(?:\.[0-9]+)*", args.port) or not 0 < args.wait <= 120:
        parser.error("expected a USB port path and a wait between 0 and 120 seconds")
    if args.run and not args.stage:
        parser.error("--run needs --stage")

    if args.stage:
        with Path(args.stage).open("rb") as payload:
            data = payload.read(0x4000000 + 1)
        if not data.startswith(b"SWEETXNU"):
            raise RuntimeError(f"{args.stage} is not a SWEETXNU payload")
        if len(data) > 0x4000000:
            raise RuntimeError(f"{args.stage} is larger than the 64 MiB download limit")

    print(f"Waiting for the Lapis USB test device on {args.port}", flush=True)
    device, fastboot_interface = wait_for_probe(args.port, args.wait)

    if args.stage or args.command or args.reboot:
        if not fastboot_interface:
            raise RuntimeError("the device is not advertising the fastboot ff/42/03 interface")
        stage = "open test device"
        fd = None
        try:
            fd = os.open(device, os.O_RDWR)
            interface = struct.pack("I", 0)
            stage = "claim interface"
            fcntl.ioctl(fd, usb_ioctl(2, 15, len(interface)), interface)
            fb = Fastboot(fd)
            if args.command:
                stage = f"send {args.command!r}"
                reply = fb.command(args.command)
                print(f"{args.command!r} -> {reply!r}")
            if args.stage:
                # Two short commands first: this proves the loader can reuse
                # its bulk queues before committing to the large download.
                stage = "query product"
                reply = fb.expect("getvar:product", b"OKAY")
                if reply != b"OKAYlapis":
                    raise RuntimeError(f"getvar:product -> {reply!r}")
                stage = "query maximum download size"
                reply = fb.expect("getvar:max-download-size", b"OKAY")
                if reply != b"OKAY0x4000000":
                    raise RuntimeError(f"getvar:max-download-size -> {reply!r}")
                print("loader preflight: product=lapis, max-download-size=64 MiB", flush=True)
                print(f"staging {len(data)} bytes from {args.stage}", flush=True)
                stage = "negotiate download"
                size_hex = f"{len(data):08x}"
                reply = fb.expect(f"download:{size_hex}", b"DATA")
                if reply != f"DATA{size_hex}".encode():
                    raise RuntimeError(f"loader offered {reply!r} for {len(data)} bytes")
                print(f"device ready for data: {reply.decode(errors='replace')}", flush=True)
                for offset in range(0, len(data), 65536):
                    chunk = data[offset:offset + 65536]
                    stage = f"send payload at byte {offset} of {len(data)}"
                    fb.write(chunk)
                    done = offset + len(chunk)
                    if done % (4 * 1024 * 1024) < 65536 or done == len(data):
                        print(f"  {done}/{len(data)} bytes", flush=True)
                stage = "confirm download"
                reply = fb.read()
                if reply != b"OKAY":
                    raise RuntimeError(f"download -> {reply!r}")
                print(f"payload staged on {args.port}", flush=True)
            if args.run:
                stage = "request payload boot"
                reply = fb.expect("oem run", b"OKAY")
                print(f"oem run accepted: {reply.decode(errors='replace')}", flush=True)
            if args.reboot:
                stage = "request reboot"
                reply = fb.expect("reboot", b"OKAY")
                print(f"reboot accepted: {reply.decode(errors='replace')}", flush=True)
        except OSError as error:
            raise RuntimeError(f"{stage}: {error}") from error
        finally:
            if fd is not None:
                os.close(fd)  # usbfs releases interface 0.
        return

    getvar = args.getvar_product or fastboot_interface
    payload = b"getvar:product" if getvar else b"Lapis bulk echo\0\xa5\xff"
    expected = b"OKAYlapis" if getvar else payload
    print("Sending getvar:product" if getvar else "Sending bulk echo payload", flush=True)
    send = ctypes.create_string_buffer(payload)
    receive = ctypes.create_string_buffer(512)
    interface = struct.pack("I", 0)
    stage = "open test device"
    fd = None
    try:
        fd = os.open(device, os.O_RDWR)
        stage = "claim interface"
        fcntl.ioctl(fd, usb_ioctl(2, 15, len(interface)), interface)
        stage = "bulk OUT"
        sent = transfer(fd, 0x01, send, len(payload))
        stage = "bulk IN"
        got = transfer(fd, 0x81, receive, len(receive))
    except OSError as error:
        raise RuntimeError(f"{stage}: {error}") from error
    finally:
        if fd is not None:
            os.close(fd)  # usbfs releases interface 0.
    if sent != len(payload) or receive.raw[:got] != expected:
        raise RuntimeError(f"USB reply mismatch: sent {sent}, received {receive.raw[:got]!r}")
    if getvar:
        print(f"USB getvar product verified on {args.port}: lapis")
    else:
        print(f"USB bulk echo verified on {args.port}: {got} bytes matched")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, TimeoutError) as error:
        raise SystemExit(str(error)) from error
